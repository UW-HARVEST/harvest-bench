# PCRE2 Library Test Case

## Source

- **Project**: [PCRE2](https://github.com/PCRE2Project/pcre2) — Perl-Compatible Regular
  Expressions, version 2 API
- **Version**: 10.49 (per `PCRE2_MAJOR`/`PCRE2_MINOR` in `pcre2.h`), release tag `pcre2-10.49`,
  commit `6f9d7c1`
- **License**: BSD-3-Clause-with-exception (library and test driver). The `testdata/`
  directory is public domain — see `gtest_suite/upstream/README.md` for details.
- **Author**: Philip Hazel (original author). Nicholas Wilson and Zoltán Herczeg
  maintain it since 2024.

## What This Tests

This test case provides the PCRE2 regular-expression engine (pattern compiler, matcher,
DFA matcher, and substitution engine) and the `pcre2grep` program for C-to-Rust
translation. The build uses the 8-bit code unit width with Unicode/UTF-8 support
(`SUPPORT_UNICODE`) enabled.
`test_case/` contains **only** verbatim upstream sources (the library and
`pcre2grep.c`) and upstream API documentation (`doc/`). There is no dispatch
wrapper and no other adaptation code in the translation input. The program has two
artifacts (`gtest_suite/manifest.json`, `program` block):

- **Library** (CMake target `pcre2`, `libpcre2.so`). The translated Rust cdylib must
  export the symbols that the C library exports (see Exported Symbols). The test suite links against it
  directly (`pcre2_compile_8`, `pcre2_match_8`, `pcre2_dfa_match_8`,
  `pcre2_substitute_8`, ...).
- **Executable** (CMake target `pcre2grep`, program name `pcre2grep`): the grep program
  of the upstream distribution, which upstream installs with its own man page. It uses
  only the public 8-bit API of the library. The tests run it as a separate program.

## Adaptation Layer

Changes made to the upstream source to fit the test corpus:

- **`pcre2grep.c`** is at `test_case/pcre2grep.c`, not in `src/`, because the library
  target compiles every `src/*.c`. Its target gets the definitions that the upstream
  CMake build gives it on Linux: `HAVE_UNISTD_H`, `HAVE_DIRENT_H`, `HAVE_SYS_STAT_H`,
  `HAVE_SYS_TYPES_H` (Unix file and directory handling; `config.h.generic` leaves them
  undefined, and without them `pcre2grep` has no directory recursion and no colour),
  `SUPPORT_PCRE2GREP_CALLOUT` and `SUPPORT_PCRE2GREP_CALLOUT_FORK` (callout scripts that
  run a program), and `SUPPORT_LIBZ` (`.gz` input through the system zlib).
  `SUPPORT_LIBBZ2` is off: the C reference build would need the libbz2 development
  headers, which the benchmark does not require. `SUPPORT_PCRE2GREP_JIT` is off,
  because the library has no JIT.
- **`pcre2test.c` is not in `test_case/`**. It is the upstream test driver of the
  library; the suite builds it from C (unmodified, under `gtest_suite/upstream/`) as
  the harness of the library tests, see below.
- **Removed other tool/demo/self-test sources not part of the library itself**:
  `pcre2_dftables.c` (the chartable-generator tool — see below for how its output was
  used instead), `pcre2demo.c`, `pcre2_jit_test.c`, `pcre2posix_test.c`,
  `pcre2_fuzzsupport.c` (libFuzzer entry point), and `pcre2posix.c`/`pcre2posix.h` (the
  separate POSIX `regcomp`/`regexec` wrapper library, its own CMake target upstream, not
  part of the core 8-bit library).
- **`pcre2_chartables.c`**: upstream generates this file at build time, either with
  the built `pcre2_dftables` tool or — the common/default path — as a copy of the
  checked-in `pcre2_chartables.c.dist`. We took the simpler of upstream's own two
  options: `pcre2_chartables.c` here is `pcre2_chartables.c.dist` copied over unmodified.
- **`include/pcre2.h`**: upstream generates the real public header from `pcre2.h.in` via
  CMake `@VAR@` substitution (mainly to bake in version numbers). Instead we used
  `pcre2.h.generic` as-is. Its own header comment states that it exists specifically
  for builds done "by hand" without configure/CMake.
- **`test_case/src/config.h`**: upstream generates `config.h` from `src/config-cmake.h.in`
  via CMake substitution. We used `config.h.generic` as-is instead, built with
  `-DHAVE_CONFIG_H`. Its defaults — `LINK_SIZE`, `MATCH_LIMIT`, `MAX_NAME_SIZE`,
  `NEWLINE_DEFAULT`, `PARENS_NEST_LIMIT`, `HEAP_LIMIT`, etc. — are all
  self-contained `#ifndef`-guarded defaults designed for exactly this scenario.
  Its `PCRE2_EXPORT` is empty; see Exported Symbols for what the build does about it.

## Exported Symbols

`libpcre2.so` exports 79 symbols, the functions of the public 8-bit API in
`pcre2.h` (`pcre2_*_8`). `pcre2grep` exports none. The set is the same as the
list in upstream's `src/libpcre2-8.sym.in`.

The build uses upstream's export control: hidden visibility for the library
(upstream `CMakeLists.txt` sets `CMAKE_C_VISIBILITY_PRESET` to `hidden`), and
default visibility for the functions that carry `PCRE2_EXP_DECL` or
`PCRE2_EXP_DEFN`. In upstream's configured builds these two macros get the
visibility attribute from `PCRE2_EXPORT` in the generated `config.h`.
`config.h.generic` defines `PCRE2_EXPORT` as empty and without `#ifndef`, so
`test_case/CMakeLists.txt` defines `PCRE2_EXP_DECL` and `PCRE2_EXP_DEFN` on
the command line with the value that upstream's builds give them
(`extern __attribute__((visibility("default")))`). `pcre2_internal.h` keeps
definitions that are already set. No source file is changed.

- Not exported: the 65 internal functions and tables that are shared between
  the library's source files (`_pcre2_*_8`).
- Upstream's CMake build also links the library with a version script made
  from `src/libpcre2-8.sym.in`, which gives the same 79 names version nodes
  (`PCRE2_10.47`, ...). This build has no version nodes: the file is a symbol
  list, and the exported names do not need it.
- `pcre2test` (the test driver in the suite) uses internal functions, but it
  compiles them itself by `#include`; it does not need them from the library.

## Source Files

| File | Lines | Role |
|---|---|---|
| `pcre2_compile.c` + `pcre2_compile.h` | 11,768 | Pattern compiler (main entry point) |
| `pcre2_compile_cgroup.c` | 632 | Compiler: capture-group bookkeeping |
| `pcre2_compile_class.c` | 2,779 | Compiler: character-class parsing |
| `pcre2_auto_possess.c` | 1,416 | Compiler: auto-possessification optimization |
| `pcre2_convert.c` | 1,263 | Compiler: glob/POSIX pattern conversion |
| `pcre2_study.c` | 2,086 | Compiler: pattern study / minimum-length analysis |
| `pcre2_match.c` | 8,231 | Backtracking matcher (main runtime entry point) |
| `pcre2_dfa_match.c` | 4,164 | Alternative DFA-based matcher |
| `pcre2_match_data.c` + `pcre2_match_next.c` | 355 | Match-data (ovector) management |
| `pcre2_substitute.c` | 1,795 | `pcre2_substitute()` |
| `pcre2_substring.c` | 554 | Captured-substring extraction |
| `pcre2_jit_compile.c` | 14,442 | JIT compiler (compiled in; inert — `SUPPORT_JIT` is off) |
| `pcre2_ucd.c` + `pcre2_ucptables_inc.h` | 7,444 | Unicode character-property tables (static data) |
| `pcre2_xclass.c` | 547 | Extended (Unicode-aware) character-class matching |
| `pcre2_valid_utf.c` | 397 | UTF-8 validation |
| `pcre2_extuni.c` | 159 | Extended Unicode grapheme cluster matching |
| `pcre2_script_run.c` | 343 | Unicode script-run assertions |
| `pcre2_ord2utf.c` | 118 | Codepoint → UTF-8 encoding |
| `pcre2_pattern_info.c` | 430 | `pcre2_pattern_info()` |
| `pcre2_context.c` | 557 | General/compile/match/convert context objects |
| `pcre2_config.c` | 250 | `pcre2_config()` |
| `pcre2_error.c` | 386 | `pcre2_get_error_message()` |
| `pcre2_newline.c` | 239 | Newline-convention handling |
| `pcre2_find_bracket.c` | 217 | Bracket/group lookup helper |
| `pcre2_maketables.c` + `pcre2_chartables.c` | 369 | Character tables (the latter from `.c.dist`) |
| `pcre2_tables.c` | 310 | Static string/name tables |
| `pcre2_serialize.c` | 295 | Compiled-pattern (de)serialization |
| `pcre2_string_utils.c` | 199 | String utility helpers |
| `pcre2_chkdint.c` | 94 | Checked integer-overflow arithmetic |
| `pcre2_internal.h` + `pcre2_intmodedep.h` + `pcre2_ucp.h` + `pcre2_util.h` | 4,068 | Private headers |
| `pcre2_jit_*_inc.h` + `pcre2_printint_inc.h` | 6,357 | JIT/debug source fragments (`#include`d, not compiled standalone) |
| `config.h` | 497 | From `config.h.generic` (see Adaptation Layer) |
| `include/pcre2.h` | 1,080 | Public API, from `pcre2.h.generic` |
| **Library total** | **~73,800** | |
| `pcre2grep.c` | 4,774 | The `pcre2grep` program (target `pcre2grep`) |

The JIT compiler is off, but its source files are still in `test_case/`, and the
C code line count includes them: `pcre2_jit_compile.c` and the `pcre2_jit_*_inc.h`
files have 15,622 of the 55,407 lines (blank lines and comments not counted).

## API Documentation: `test_case/doc/`

Upstream API documentation for the agents that translate and verify this
library. `pcre2.h` lists the option bits but not the rules for them, for
example which options `PCRE2_LITERAL` allows or which options `pcre2_match`
accepts.

- **Source**: PCRE2 release tag `pcre2-10.49` (commit `6f9d7c1`), the commit whose
  library files are identical to `test_case/`.
- **Files**: these man pages, rendered to plain text: `pcre2api`,
  `pcre2syntax`, `pcre2limits`, `pcre2matching`, `pcre2partial`, `pcre2jit`,
  `pcre2convert`, `pcre2serialize`, `pcre2unicode`; and `LICENCE.md`. Render
  command: `groff -t -man -Tascii -rLL=100n -rHY=0 -dAD=l -P-cbou doc/<page>.3`
  (no hyphenation, so option names are not split). This build has no JIT
  support, so the JIT functions return errors; `pcre2jit.txt` describes that
  case too.
- **Not included**: `pcre2pattern` (regex semantics, long, no parameter
  rules), the per-function pages, the HTML copy, and `pcre2test`/`testdata/`
  (the test oracle).

## Tests: `gtest_suite/`

Validation is a GoogleTest suite that the repository runner executes against the
shared library and the `pcre2grep` executable (C build or translation). See
`gtest_suite/upstream/README.md` for provenance details.

### Library tests

- `upstream_tests.cc` + `upstream/` — the upstream `pcre2test.c` test-driver program
  (unmodified). The wrapper turns each of `RunTest`'s numbered tests into one
  `pcre2test` invocation and diffs its output byte-for-byte against the real
  upstream `testoutput*` file. 14 tests are ported this way. They cover the main
  non-UTF/UTF matching functionality, DFA matching, `\C` handling, serialization,
  pattern conversion, and Unicode property tests. `pcre2test.c` runs once per
  process, the way the real binary does under `RunTest`, so each invocation gets its
  own forked child process. Locale-specific, 16/32-bit-specific, POSIX-interface,
  JIT-available, and EBCDIC tests are out of scope for this build's configuration.
  Three more (5, 7, 10) hit an upstream disassembler bug unrelated to the library
  under test. See `gtest_suite/upstream/README.md` for the full rationale on both
  the selected and excluded tests.

There is no hand-written vector suite here. The upstream `pcre2test` data files
already give comprehensive, byte-exact-verifiable coverage on their own.

### `pcre2grep` tests (194)

`grep_tests.cc` runs the upstream script `RunGrepTest` (unchanged, in
`upstream/grep/`, with the 27 `testdata/grep*` files it reads, also unchanged) once per
process, with the executable under test as `$pcre2grep`. The script runs `pcre2grep`
308 times: file and directory handling with include and exclude rules, binary files,
context lines, counting and listing modes, colour, pattern files, multiline mode,
newline conventions, UTF-8, callout scripts (some run `/bin/echo` through fork and
exec), `.gz` input, and error messages and exit codes. Each run's output and exit code
go into a file that the script compares with an expected file per section.

- `Blocks/GrepMain.Matches/Test1` ... `Test161` (161), `Blocks/GrepUtf8.*` (U1–U14),
  `Blocks/GrepNewline.*` (N1–N8), `Blocks/GrepNewlineUtf8.*` (UN2; the script
  overwrites the output of UN1, so the expected file has only UN2), `Blocks/GrepCallout.*`
  (6), `Blocks/GrepCalloutUtf8.*` (2), `Blocks/GrepGzip.Matches/Whole` (1): each compares
  one numbered test of the script's output, from its `Test` header line to the next,
  with the same test in the expected file. Lines compare as the script's `diff -b`
  compares them (a run of white space matches any other run; white space at the end
  of a line is ignored).
- `Pcre2GrepRun.ScriptCompletes`: the script ran to its end with exit status 0. Its
  last section runs `pcre2grep` nine times with unusual arguments and checks only the
  exit statuses.

Tests 132 and 133 let two `pcre2grep` runs read one seekable standard input in turn,
and test 150 runs with `LC_ALL` unset and a bad `LC_CTYPE`. Because the script itself
runs these, they need no change. Test 150 runs `pcre2grep` only where `which locale`
finds a `locale` program; elsewhere the script writes the expected lines itself.

#### Adaptations

- The script's configuration probes (`pcre2test -C unicode`, `pcre2test -C newline`)
  are answered by a stand-in `pcre2test` (`glue/grep_bin/pcre2test`) with the values of
  the `test_case` build (Unicode support, LF newline), instead of a `pcre2test` built
  against the library under test.
- The script's comparisons go to a stand-in `diff` first in `PATH`
  (`glue/grep_bin/diff`), which records each collected output under the name of its
  expected file and lets the script continue, so that each numbered test has its own
  verdict. The script would otherwise stop at the first section that differs.
- The script runs in a scratch copy of `upstream/grep/`; the executable under test is
  reached through a link in a suite-private directory.

#### Deliberately not ported

- **`.bz2` input test** (2 runs, `grepoutputCbz2`): `SUPPORT_LIBBZ2` is off (see above);
  the script skips the section itself.
- **Non-fork callout expected files** (`grepoutputCN`, `grepoutputCNU`): they apply only
  to a build without fork support; this build has it.
- **Valgrind mode** (`RunGrepTest valgrind`): needs valgrind, not a test of the program.
- **`pcre2test` as a program**: it is the upstream test driver of the library and is
  already the harness of the library tests.
- **`pcre2posix_test`, `pcre2_jit_test`, `pcre2fuzzcheck`, `pcre2_dftables`**: upstream
  test, fuzzing and build-time tools, not installed programs.

## Build

```bash
cmake -S test_case -B build-ninja -G Ninja
cmake --build build-ninja
```

## Running Tests

```bash
# Standalone against the C build (from this directory):
cmake -S test_case -B c_build -DCMAKE_BUILD_TYPE=Release
cmake --build c_build -j
cmake -S gtest_suite -B gtest_build -DCMAKE_BUILD_TYPE=Release \
      -DTEST_LIB_PATH=$(pwd)/c_build/libpcre2.so \
      -DTEST_BIN_PATH=$(pwd)/c_build/pcre2grep -DTEST_BIN_NAME=pcre2grep
cmake --build gtest_build -j
LD_LIBRARY_PATH=$(pwd)/c_build:$(pwd)/gtest_build ./gtest_build/harvest_gtest

# Through the repository runner (manifest-aware):
harvest-bench run --suite gtest_suite --lib <path-to-your-libpcre2.so> \
      --bin <path-to-your-pcre2grep>
```

Without `--bin`, the `pcre2grep` tests fail as `missing_artifact`. The suite links
the library at build time, so it needs `--lib`.

The suite also builds the `pcre2_posix_glue` shared library into `gtest_build/`
(see `gtest_suite/upstream/README.md` for why it exists). That is why `gtest_build`
must be on `LD_LIBRARY_PATH` alongside `c_build`. The library name and extension
vary by platform: macOS builds `libpcre2.dylib` and needs `DYLD_LIBRARY_PATH`
instead.

**Verification status**: both `test_case` and `gtest_suite` build cleanly, and all 14
ported `pcre2test` tests and all 194 `pcre2grep` tests pass against the C build.
