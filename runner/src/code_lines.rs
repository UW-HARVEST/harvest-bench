//! The C code lines of a source tree: the size measure of a test program,
//! counted by cloc. One fixed command serves every program; it has no
//! per-program configuration.

use std::path::Path;
use std::process::{Command, Stdio};

use crate::Result;

/// The program that counts.
const CLOC: &str = "cloc";

/// The cloc options. `--include-lang` and `--exclude-dir` select what is
/// counted: the languages "C" and "C/C++ Header", without directories named
/// `doc`. `--quiet` and `--json` select only the form of the report.
const CLOC_OPTIONS: &[&str] = &[
    "--quiet",
    "--json",
    "--include-lang=C,C/C++ Header",
    "--exclude-dir=doc",
];

/// The C code lines of a source tree, as cloc reports them.
#[derive(Debug, Clone, PartialEq, Eq, serde::Serialize)]
pub struct CCodeLines {
    /// The `code` value of the `SUM` entry of cloc's report.
    pub count: usize,
    /// The program that counted and its version, from the same report: for
    /// example `cloc 2.06`.
    pub counter: String,
}

/// Counts the C code lines of the source tree `dir` with cloc:
///
/// ```text
/// cloc --quiet --json --include-lang=C,"C/C++ Header" --exclude-dir=doc <dir>
/// ```
///
/// The count is the `code` value of the `SUM` entry of the report, without
/// any change. Needs `cloc` on the `PATH`. It is an error when `dir` is not
/// a directory, when cloc cannot be run, and when the report has no `SUM`
/// entry (cloc found no C file).
pub fn c_code_lines(dir: &Path) -> Result<CCodeLines> {
    if !dir.is_dir() {
        return Err(format!("{} is not a directory", dir.display()).into());
    }
    let output = Command::new(CLOC)
        .args(CLOC_OPTIONS)
        .arg(dir)
        .stdin(Stdio::null())
        .output()
        .map_err(|e| format!("failed to run {} on {}: {}", CLOC, dir.display(), e))?;
    if !output.status.success() {
        return Err(format!(
            "{} failed on {}:\n{}",
            CLOC,
            dir.display(),
            String::from_utf8_lossy(&output.stderr)
        )
        .into());
    }
    let report: serde_json::Value = serde_json::from_slice(&output.stdout)
        .map_err(|e| format!("{} gave a report for {} that is not JSON: {}", CLOC, dir.display(), e))?;
    let count = report["SUM"]["code"].as_u64();
    let version = report["header"]["cloc_version"].as_str();
    match (count, version) {
        (Some(count), Some(version)) => Ok(CCodeLines {
            count: count as usize,
            counter: format!("{} {}", CLOC, version),
        }),
        _ => Err(format!(
            "the report of {} for {} has no SUM code count or no version (no C file?)",
            CLOC,
            dir.display()
        )
        .into()),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::fs;

    /// Runs the real cloc; does nothing on a machine without it.
    #[test]
    fn counts_c_sources_and_headers_without_doc() {
        if Command::new(CLOC).arg("--version").output().is_err() {
            eprintln!("skipped: no {} on the PATH", CLOC);
            return;
        }
        let dir = std::env::temp_dir().join(format!("harvest_bench_code_lines_{}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        fs::create_dir_all(dir.join("doc")).unwrap();
        fs::write(dir.join("a.c"), "/* comment */\n\nint a;\nint b; // tail\n").unwrap();
        fs::write(dir.join("a.h"), "int c;\n").unwrap();
        fs::write(dir.join("doc/example.c"), "int d;\n").unwrap();
        fs::write(dir.join("tool.py"), "e = 1\n").unwrap();
        let counted = c_code_lines(&dir);
        let missing = c_code_lines(&dir.join("missing"));
        fs::remove_dir_all(&dir).unwrap();
        let counted = counted.unwrap();
        assert_eq!(counted.count, 3);
        assert!(counted.counter.starts_with("cloc "), "{}", counted.counter);
        assert!(missing.is_err());
    }
}
