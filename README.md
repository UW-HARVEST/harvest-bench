# Harvest Bench

Harvest Bench is a benchmark that validates C library reimplementations.
It contains real C libraries, their upstream test suites, and a runner that
scores a reimplementation against those tests.

We built the benchmark to check the quality of C-to-Rust translations. The
scope is wider than Rust. Library tests link against one shared library file
and call its exported C symbols. Executable tests run one executable file and
check its output, exit status, and the files it writes. Any implementation
that compiles to a shared library with the same ABI as the original C
library, or to an executable with the same behavior, can take the test. This
includes translations of C to other languages, reimplementations of C in C,
and equivalence checks between two implementations of the same API.

## Repository layout

```
tests/            One directory per test program
  lz4/
    README.md     Provenance, adaptation notes, and usage for this test
    test_case/    The C program source and its CMake build (some tests also
                  have upstream API documentation in test_case/doc/)
    gtest_suite/  The GoogleTest suite and its manifest.json
  jansson/
  mujs/
  pcre2/
  zstd/
  sqlite/
  ...
runner/           The runner: a Rust library and the harvest-bench CLI
  support/        harvest_bin.h, the helper that executable tests use
  fixtures/       Small programs that the runner's own regression test uses
doc/              Detailed documentation for suite authors
```

Each test directory is self-contained. The suite fetches its own pinned
GoogleTest at configure time and needs no files outside its directory.

## Programs

| Program | Version | k SLOC | Type | Lib exports | Bin exports | Tests | Lib tests | Bin tests |
|---|---|---:|---|---:|---:|---:|---:|---:|
| jansson | 2.15.0 | 10.0 | lib | 83 | - | 134 | 134 | 0 |
| lz4 | 1.10.0 | 11.9 | lib+bin | 116 | 0 | 148 | 57 | 91 |
| mujs | 1.3.11 | 16.0 | lib | 240 | - | 260 | 260 | 0 |
| libpng | 1.6.59 | 24.5 | lib | 256 | - | 6,521 | 6,521 | 0 |
| libsodium | 1.0.23 (snapshot 7014b204) | 41.4 | lib | 758 | - | 104 | 104 | 0 |
| pcre2 | 10.49 | 55.4 | lib+bin | 79 | 0 | 7,555 | 7,361 | 194 |
| zstd | 1.5.7 | 58.8 | lib+bin | 206 | 4 | 413 | 308 | 105 |
| gsl | 2.8 | 165.9 | lib+bin | 5,683 | 0 | 70 | 57 | 13 |
| sqlite | 3.54.0 (snapshot 924626e6) | 178.5 | lib+bin | 370 | 0 | 1,278 | 1,188 | 90 |
| tcl | 9.1.0 | 218.6 | bin | - | 4 | 46,812 | 0 | 46,812 |
| php | 8.4.27 | 453.1 | bin | - | 2,320 | 11,073 | 0 | 11,073 |
| ruby | 3.2.8 | 648.9 | bin | - | 2,010 | 34,889 | 0 | 34,889 |
| php-large | 8.5.14 | 1,236.3 | bin | - | 4,497 | 14,458 | 0 | 14,458 |

Version: the upstream release of the sources of `test_case/`; for sources that
are not a release, the version that they report (the version macros or strings
of the program) and the upstream commit ("snapshot"). k SLOC: thousands of C
code lines of `test_case/` (see [C code lines](#c-code-lines)). Type: the
artifacts that the manifest's `program` block declares. Lib exports, Bin exports: the exported symbols of the
library and of the executable (see [Exported symbols](#exported-symbols)).
Tests: the gtest cases of the suite, split into
library and executable tests by the manifest's `test_types`.

### C code lines

The C code lines of a program are the code lines (`SUM`, `code`) that
cloc 2.06 reports for this command:

```bash
cloc --quiet --json --include-lang=C,"C/C++ Header" --exclude-dir=doc tests/<name>/test_case
```

The `c_code_lines` field of `gtest_suite/manifest.json` holds the exact
number. `gen-manifest` writes it and `verify` checks it against a new count
of `test_case/`.

### Exported symbols

The export count of an artifact is the number of defined symbols (functions
and data) in its dynamic symbol table, without the symbols of the linker, the
C runtime start files and glibc.

The default build of each `test_case/` uses the export control of the
upstream project's own build. The README
of each program states the rule and its special cases.

## Where the tests come from

Each suite uses the test suite of the upstream C project when the project has
one. When the upstream project has no usable suite, the test ports vectors
from similar sources instead. The README inside each test directory states
the exact provenance and what was excluded.

We changed the upstream tests as little as possible. The largest change is a
split of monolithic test programs into many small test cases. The split runs
the upstream program once, records its progress, and parses the record into
one verdict per scenario. The checks of each scenario stay identical to
upstream; the README of each test directory states what the split changes.
Fixed seeds replace time-based seeds, so every run is deterministic.

## How to run the tests

Every suite is a standard GoogleTest program. You can build and run it with
CMake and nothing else. The runner adds three things on top: per-test process
isolation, time budgets that catch pathological slowness, and batched
invocations that keep large suites fast.

### With the runner

Build the runner once:

```bash
cargo build --release
export PATH="$PWD/target/release:$PATH"
```

To check that a test passes against its reference C library:

```bash
harvest-bench verify tests/lz4
```

`verify` fails when a test fails or skips on the reference.

To check every test in the repository:

```bash
harvest-bench verify tests/
```

The runner builds with one job for each available processor. Set the
environment variable `CMAKE_BUILD_PARALLEL_LEVEL` to use another number.

`verify` also prints how many symbols each artifact of the reference exports
(see [Exported symbols](#exported-symbols)) and writes their names to
`tests/<name>/build/c/exports/`, and prints the C code lines of `test_case/`
with the cloc version (see [C code lines](#c-code-lines)). It fails when the manifest's
`c_code_lines` is absent or is not that number; the message gives the number
to write. `exports` gives the export counts without the
suite run, and counts any library or executable file that you give it:

```bash
harvest-bench exports tests/lz4
harvest-bench exports --list /path/to/your/liblz4.so
```

To score your own implementation, point the runner at your shared library,
and for a program that also has an executable, at the executable with
`--bin`:

```bash
harvest-bench run --suite tests/lz4/gtest_suite \
      --lib /path/to/your/liblz4.so --bin /path/to/your/lz4
```

For a library-only program, give only `--lib`.

The runner reads `gtest_suite/manifest.json` and turns it into process-level
invocations. A `case` entry runs each matched test in its own process, so a
crash in your library fails one test and not the whole run. A `suite` entry
runs a group of tests in one process, which keeps suites with thousands of
small cases fast. Each entry carries a time budget measured against the
reference C library. A test that exceeds its budget fails, because slowness
far beyond the C baseline is a defect. Add `--json report.json` to get a
machine-readable report.

### With plain GoogleTest

Each suite accepts the CMake variable `TEST_LIB_PATH`, with the absolute
path of the library under test. A suite for a program with an executable
also accepts `TEST_BIN_PATH` and `TEST_BIN_NAME` (see
[doc/programs.md](doc/programs.md)). For lz4, which has both:

```bash
cd tests/lz4
cmake -S test_case -B build/c -DCMAKE_BUILD_TYPE=Release
cmake --build build/c -j
cmake -S gtest_suite -B build/gtest -DCMAKE_BUILD_TYPE=Release \
      -DTEST_LIB_PATH=$PWD/build/c/liblz4.so \
      -DTEST_BIN_PATH=$PWD/build/c/lz4 -DTEST_BIN_NAME=lz4
cmake --build build/gtest -j
LD_LIBRARY_PATH=$PWD/build/c ./build/gtest/harvest_gtest
```

All GoogleTest flags work as usual, for example `--gtest_filter` and
`--gtest_list_tests`. This path loses the runner's extras: no crash
isolation between tests, no time budgets, and no batching. A hard crash in
the library under test ends the whole run and GoogleTest writes no report.

## Programs with an executable

A test program can have a shared library, an executable, or both. For
example, SQLite produces `libsqlite3.so` and the `sqlite3` shell, which links
the same engine. The suite's `manifest.json` declares the artifacts in a
`program` block and marks each test as a library test or an executable test.
Every suite declares its `program` block explicitly.
Executable tests use the helper `runner/support/harvest_bin.h`, which runs
the executable in its own directory with a timeout.

- [doc/programs.md](doc/programs.md): the `program` block, test types, and
  what happens when an artifact is missing.
- [doc/executable-tests.md](doc/executable-tests.md): how to write executable
  tests with the helper, and the example in `runner/fixtures/`.

## Requirements

- CMake 3.14 or newer, a C11 compiler, and a C++17 compiler for the suites.
- Network access on the first configure, to fetch the pinned GoogleTest. For
  offline builds, pre-populate the source once and pass
  `-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=/path/to/googletest-1.17.0`.
- Rust 1.99 for the runner (pinned in `rust-toolchain.toml`).
- `nm` of GNU binutils, for the export counts.
- cloc 2.06, for the C code lines (`verify` and `gen-manifest`).
- `awk` for `libpng` (its build generates the linker version script).
- Tcl 8.6 runtime and development headers for `sqlite`.
- zlib development files (`zlib.h` and `libz.so`) for `pcre2` (`pcre2grep`)
  and `libpng`.
- GCC as the C compiler, an x86_64 CPU and the `C.UTF-8` locale for `ruby`.
- libxml2 development files (headers and `libxml2.so`), an x86_64 CPU and the `C.UTF-8` locale
  for `php-large`. Its lists were made with libxml2 2.15.2.
- Linux. The aggregate suites and `harvest_bin.h` use `fork`, and the runner
  assumes ELF shared libraries.

### Resource requirements

A test may need at most 5 GB of memory and 10 GB of disk; tests that need
more are excluded (each program's README lists them). The runner runs the
invocations of a suite one at a time, and each invocation's scratch
directory is under the suite's build directory (`<build dir>/harvest_tmp/`),
so the disk need falls on the file system of the build directory.

## Notes for suite authors

To add a test program:

1. Put the C program and its CMake build under `tests/<name>/test_case/`.
2. Port the upstream test suite into `tests/<name>/gtest_suite/` with a
   `harvest_gtest` executable target that links `TEST_LIB_PATH`. For a
   program with an executable, also see
   [Programs with an executable](#programs-with-an-executable).
3. Run `harvest-bench gen-manifest` against the C build to measure baseline
   budgets and to count `c_code_lines`, then group aggregate suites into
   `suite` entries by hand. A new run of `gen-manifest` keeps these
   batches (see [doc/programs.md](doc/programs.md#measuring-budgets)).
4. Run `harvest-bench verify tests/<name>` and make sure every test passes.
   After a change to the C files of `test_case/`, `verify` gives the new
   value of `c_code_lines`; write it into the manifest.
5. Document provenance, exclusions, and adaptations in `tests/<name>/README.md`.
6. Keep every test within the
   [resource requirements](#resource-requirements) (5 GB of memory, 10 GB of
   disk), and record each test excluded for its needs in the README.
