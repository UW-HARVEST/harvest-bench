//! The exported symbols of a built artifact: the names that other programs
//! can link against. One fixed rule serves every program; it has no
//! per-program configuration.

use std::fs;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

use crate::{Artifacts, Dimension, Result};

/// Symbols that the linker and the C runtime start files define in every
/// executable or shared library. They are not part of a program's interface.
const RUNTIME_SYMBOLS: &[&str] = &[
    "_start",
    "main",
    "_init",
    "_fini",
    "__bss_start",
    "_edata",
    "_end",
    "__data_start",
    "data_start",
    "_IO_stdin_used",
    "__libc_csu_init",
    "__libc_csu_fini",
    // Extra names of the same linker-defined section bounds on AArch64.
    "__bss_start__",
    "__bss_end__",
    "_bss_end__",
    "__end__",
];

/// Version prefix of the symbols that glibc owns. An executable that reads a
/// glibc variable (`stdout`, `environ`, ...) gets a copy of it (a copy
/// relocation), which then shows as a defined symbol of the executable.
const GLIBC_VERSION_PREFIX: &str = "GLIBC_";

/// Lists the exported symbols of an ELF shared library or executable:
/// sorted (byte order), unique, without version suffixes.
///
/// The rule, the same for every artifact:
///
/// 1. Take the defined symbols of the dynamic symbol table, functions and
///    data alike (`nm -D --defined-only`).
/// 2. Drop absolute symbols (nm type `A`). The linker makes one for each
///    version node of a version script; it is neither a function nor data.
/// 3. Drop symbols whose version starts with `GLIBC_`: copies of glibc
///    variables in an executable. A copy of a data symbol of another library
///    stays in the list.
/// 4. Remove the version suffix (`@VERSION`, `@@VERSION`) from the name.
/// 5. Drop the linker and C runtime names, which are the entries of
///    `RUNTIME_SYMBOLS` in this file.
///
/// An artifact without a dynamic symbol table (a static executable) has no
/// exported symbols. Needs `nm` of GNU binutils on the `PATH`.
pub fn exported_symbols(artifact: &Path) -> Result<Vec<String>> {
    let output = Command::new("nm")
        .args(["-D", "--defined-only", "--with-symbol-versions"])
        .arg(artifact)
        .env("LC_ALL", "C")
        .stdin(Stdio::null())
        .output()
        .map_err(|e| format!("failed to run nm on {}: {}", artifact.display(), e))?;
    if !output.status.success() {
        return Err(format!(
            "nm failed on {}:\n{}",
            artifact.display(),
            String::from_utf8_lossy(&output.stderr)
        )
        .into());
    }
    Ok(parse_nm_output(&String::from_utf8_lossy(&output.stdout)))
}

/// Applies the rule of [`exported_symbols`] to the output of
/// `nm -D --defined-only --with-symbol-versions`, whose lines are
/// `<address> <type> <name>[@[@]<version>]`.
fn parse_nm_output(text: &str) -> Vec<String> {
    let mut names: Vec<String> = text
        .lines()
        .filter_map(|line| {
            let mut fields = line.split_whitespace();
            let (_address, kind, symbol) = (fields.next()?, fields.next()?, fields.next()?);
            if kind == "A" {
                return None;
            }
            let (name, version) = match symbol.split_once('@') {
                Some((name, version)) => (name, version.trim_start_matches('@')),
                None => (symbol, ""),
            };
            if version.starts_with(GLIBC_VERSION_PREFIX) || RUNTIME_SYMBOLS.contains(&name) {
                return None;
            }
            Some(name.to_string())
        })
        .collect();
    names.sort();
    names.dedup();
    names
}

/// The exported symbols of one artifact of the reference C build.
#[derive(Debug, Clone, PartialEq, serde::Serialize)]
pub struct ArtifactExports {
    /// Which declared artifact this is.
    pub artifact: Dimension,
    /// The artifact's file.
    pub path: PathBuf,
    /// Number of exported symbols (see [`exported_symbols`]).
    pub count: usize,
    /// The file that lists them, one name per line.
    pub list: PathBuf,
}

/// Counts the exported symbols of each given artifact and writes each list
/// to `<dir>/<artifact file name>.txt`, one name per line. Lists that an
/// earlier call left in `dir` are removed first, so `dir` holds only the
/// lists of these artifacts. The lists are for readers; nothing reads them
/// back.
pub fn write_export_lists(artifacts: &Artifacts, dir: &Path) -> Result<Vec<ArtifactExports>> {
    fs::create_dir_all(dir)?;
    for entry in fs::read_dir(dir)? {
        let path = entry?.path();
        if path.extension().is_some_and(|ext| ext == "txt") {
            fs::remove_file(&path)?;
        }
    }
    let mut out = Vec::new();
    for dim in [Dimension::Lib, Dimension::Bin] {
        let Some(path) = artifacts.get(dim) else {
            continue;
        };
        let symbols = exported_symbols(path)?;
        let file_name = path
            .file_name()
            .ok_or_else(|| format!("artifact path {} has no file name", path.display()))?;
        let list = dir.join(format!("{}.txt", file_name.to_string_lossy()));
        let mut text = symbols.join("\n");
        if !text.is_empty() {
            text.push('\n');
        }
        fs::write(&list, text)?;
        out.push(ArtifactExports {
            artifact: dim,
            path: path.clone(),
            count: symbols.len(),
            list,
        });
    }
    Ok(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn rule_drops_noise_and_strips_versions() {
        let nm = "\
0000000000000000 A PNG16_0
0000000000004010 T png_access_version_number@@PNG16_0
0000000000004020 T toy_upper
0000000000004020 T toy_upper@@TOY_1
0000000000004030 T old_name@TOY_0
0000000000008000 D toy_table
0000000000008010 B toy_counter
0000000000004040 W toy_weak
0000000000004050 i toy_ifunc
0000000000004000 T _start
0000000000004100 T main
0000000000004200 T _init
0000000000004300 T _fini
0000000000009000 B __bss_start
0000000000009000 D _edata
0000000000009100 B _end
0000000000008000 D __data_start
0000000000008000 W data_start
0000000000005000 R _IO_stdin_used
0000000000009010 B stdout@GLIBC_2.2.5
0000000000009018 V environ@@GLIBC_2.17
";
        assert_eq!(
            parse_nm_output(nm),
            [
                "old_name",
                "png_access_version_number",
                "toy_counter",
                "toy_ifunc",
                "toy_table",
                "toy_upper",
                "toy_weak",
            ]
        );
    }

    #[test]
    fn no_symbols_is_an_empty_list() {
        assert!(parse_nm_output("").is_empty());
    }

    #[test]
    fn a_file_that_is_not_an_object_is_an_error() {
        let path = std::env::temp_dir().join(format!("harvest_bench_not_elf_{}", std::process::id()));
        fs::write(&path, "not an object file\n").unwrap();
        let result = exported_symbols(&path);
        fs::remove_file(&path).unwrap();
        assert!(result.is_err());
    }
}
