# Tcl 9.1 Test Case

## Source

- **Project**: [Tcl](https://www.tcl-lang.org/), the Tool Command Language interpreter
- **Version**: 9.1.0, the release tarball `tcl-core9.1.0-src.tar.gz` from
  `https://prdownloads.sourceforge.net/tcl/tcl-core9.1.0-src.tar.gz`
  (SHA-256 `ba11ae7035ec4b0caf2c489b20d5aa2abb1cf001a7e65b0fa2fbac86908c643b`)
- **License**: the BSD-style Tcl license (`test_case/license.terms`), which also covers the tests.
  The bundled zlib and utf8proc are under their own permissive licenses (in their directories).

## What This Tests

The Tcl interpreter: the parser, the bytecode compiler and the execution engine, the object
system (TclOO), namespaces, coroutines, channels and I/O, `clock`, `regexp`, `string`, `dict`,
`list`, `expr` with big integers (libtommath), encodings, Unicode normalization (utf8proc),
`zlib`, `zipfs`, file commands, `exec` and pipes, packages and `load`, and safe interpreters.

`test_case/` has 218,625 lines of C (192,488 in `.c` files, 26,137 in headers; blank lines and
comments not counted, `cloc`): the files that the build compiles plus the files they include. By
directory (`.c` and headers): `generic/` 169k, `unix/` 10k, `libtommath/` 4k, `utf8proc/` 18k,
`compat/` (bundled zlib and small replacements) 16k. The parts:

- `libtcl9.1.so` (188 sources: `generic/`, `unix/`, libtommath, utf8proc, bundled zlib);
- `tclsh`, the command-line shell (`unix/tclAppInit.c`);
- `tcltest`, the same shell built with `-DTCL_TEST` plus the seven test-support sources
  (`tclTest*.c`, `tclThreadTest.c`, `tclMutexTest.c`, `tclUnixTest.c`) that define the `test*`
  commands the upstream tests use;
- `library/`, the Tcl script library that the shell reads at run time (6 MB: `init.tcl`, the
  `tcltest` package, encodings, time zone data, message catalogs).

## Source Files

All files under `test_case/` are **verbatim** Tcl 9.1.0 files, except:

- `CMakeLists.txt`: builds the targets above;
- `generated/tclUuid.h`: the header that the upstream Makefile writes from `manifest.uuid`.

The file set is what the upstream build compiles for these targets plus the files they include
(plus the four `generic/*.decls` files, which `tclStubInit.c` and `tclOOStubInit.c` name in
`#pragma GCC dependency`), and the whole upstream `library/` directory. The shell finds the
script library through `TCL_LIBRARY` (for example `TCL_LIBRARY=test_case/library`). Files that
the Unix build does not use (Windows and macOS code, the `win/` and `macosx/` trees, `doc/`,
`pkgs/`) are not here, and neither are the `unix/dltest/` test fixtures (the suite builds them).
Tcl has no `config.h`: the configuration is a list of `-D` flags, which the `CMakeLists.txt`
carries.

## Tests: `gtest_suite/`

The upstream tests are Tcl scripts (`tests/*.test`) that the interpreter under test runs with the
`tcltest` package. Each `test` command in a file is a sub-test. The suite scores each sub-test on
its own: **46,658 sub-test cases** from 154 test files, plus one case per file, **46,812 cases**
in all.

`upstream/tests/` has the whole upstream `tests/` directory, byte for byte (13 MB), and
`upstream/library/` a copy of the script library, so the suite does not depend on `test_case/`.
`upstream/unix/dltest/`, the stub library sources and the headers they include in
`upstream/generic/`, `upstream/unix/` and `upstream/libtommath/` are upstream files for the
fixture modules (see below). `glue/harvest_bin.h` is an unchanged copy of
`runner/support/harvest_bin.h`, which runs the executable.

### How a file runs

A test file runs once per process. `tests.cc` makes a scratch directory with a copy of
`upstream/tests`, a `-tmpdir`, `HOME`, and `bin/` with the executable under test and the fixture
modules in `bin/dltest/`. It runs `tcltest <file>.test -tmpdir <dir> -verbose bpste` there. With
these flags `tcltest` prints a start line when a sub-test starts and a `PASSED`, `FAILED` or
`SKIPPED` line for its result. The output is the record of the file; all cases of the file read it.
A few sub-test names contain a path that the file makes at run time (`clock-1.5.1.` names one
after a time zone file); the record writes the directory of the suite as `<upstream>` and the
scratch directory as `<run>`, so the names do not depend on where the suite is.

- `Upstream/TclSubTest.Passes/<file>__<sub-test>`: passes when the record has the start line of
  the sub-test, then its `PASSED` line, and no `FAILED` line. A sub-test that is skipped, fails,
  or is not reported fails. The verdict does not use the summary line of `tcltest`.
- `Upstream/TclFile.Run/<file>`: passes when the file runs to its end in one run: exit status 0,
  the summary line of the file, and no `Test file error`. The four files with more than 10,000
  passing sub-tests (`unicodeNormalize`, `grapheme`, `cmdAH`, `listTypes`: 472,968 sub-tests) have
  no per-sub-test cases. For them this case also requires that every sub-test that the C build
  passes passes: `tests.txt` has the count and an FNV-1a digest of their sorted names.

When the run stops inside a sub-test (a crash, an `exit`, more than 64 MiB of output, or no
record line for half of the time that is left), that sub-test fails, and the file runs again with
`-skip` for it and for the sub-tests already reported. This repeats until the file completes or
its time is used up, so a crash or a hang costs the sub-test in which it happens, not the rest of
the file.

Environment of each run: `LC_ALL=C.UTF-8` (upstream tests need a UTF-8 system encoding: without
it `cmdAH.test` and `main.test` stop with an error), `TZ=UTC`, `TCL_LIBRARY=upstream/library`,
`HOME` and `TMPDIR` in the scratch directory, and `bin/` at the front of `PATH`. Tcl derives
`info nameofexecutable` from `argv[0]` (`tcltest`) through `PATH`; the `exec` tests (which start
the shell again) and the `dltest` lookup need it.

The program under test is `tcltest`, not `tclsh`. Many sub-tests use the `test*` commands that
only `tcltest` has; `tclsh` skips them, and they fail.

### The scored list

`tests.txt` lists the scored sub-tests and `excluded.txt` the rest, both made by
`tests/tcl/tools/baseline.py`. It runs every file of `tests.candidates.txt` (the 175
`tests/*.test` files) through the suite three times in a row against the C build, on Linux x86_64
as a non-root user (the second run from a copy of the suite in another directory), and scores a
sub-test only if it passes in all three runs under the same name. Root changes which
sub-tests run (the `notRoot` and `root` constraints), so the list is for a non-root user, and
as root `harvest_gtest` exits with an error without running or listing a test.
`manifest.json` has one `suite` invocation per file; its budget is the longest of the three runs,
with `default_factor` 10 and `min_seconds` 10. To make the three files again (about 12 minutes),
from `tests/tcl` with the suite built against the C build in `build/gtest`:
`python3 tools/baseline.py --gtest build/gtest/harvest_gtest --work <dir>`.

`binary.test` needs the most memory of the suite, 4.4 GB: sub-test `binary-80.5`, which builds a
2 GB string, needs 4.3 GB alone, and `binary-17.4`, which builds a 2 GB binary string, 2.2 GB. When
`binary-80.5` cannot allocate the string, or `ulimit -d` is 4,400,000 KB or less, it skips,
which counts as a failure: on such a host it fails for the C build and a translation alike.

Some sub-tests start programs of the host through `PATH` (`cat`, `ps`, `grep`, `sleep`, `sh`, `ls`,
`echo`); on a host without them these sub-tests fail for the C build and a translation alike.

`excluded.txt` (21 files and 1,516 sub-tests):

- `icu.test`: needs the ICU library of the system, which Tcl loads at run time;
- `socket.test`: local TCP sockets; the results depend on the network setup and on other
  processes on the machine;
- 19 files in which no sub-test passes: 3 that report no sub-tests (`clock-no-tzdata`,
  `safe-stock86`: they run tests only under a constraint that no upstream invocation sets;
  `macOSXLoad`: macOS only), 9 Windows-only or macOS-only files (`win*`, `registry`,
  `macOSXFCmd`), `http11.test` (a local HTTP server; 86 sub-tests fail on the C build too), and 6
  files in which every sub-test is skipped by its constraints on this build (`bigdata`,
  `httpPipeline`, `httpcookie`, `thread`, `unixForkEvent`, `unixNotfy`);
- in the files that the suite runs, 1,516 sub-tests that are skipped by their constraints (the
  largest groups: `bigdata`, `win`, `thread`, `memory`, `localeRegexp`, `bigEndian`, `knownBug`).

### Fixture modules and the stubs ABI

`load.test`, `unload.test` and `pkgMkIndex.test` load small extension modules (upstream
`unix/dltest/`, `tcl9pkg*.so`) from `[file dirname [info nameofexecutable]]/dltest`. They are test
fixtures, not part of the program under test: the suite's `CMakeLists.txt` builds them, and the
stub library that they link, from the upstream sources with the upstream flags, and each run puts
them next to the executable under test. A module reaches the interpreter only through the Tcl
stubs mechanism: `Tcl_InitStubs` reads the stubs table pointer from the `Tcl_Interp` structure and
then calls every Tcl function through that table. A translation passes the 39 sub-tests that load
them only if it provides Tcl's stubs extension ABI: the `stubTable` field of the interpreter
structure and the stubs tables that `test_case/generic/*.decls` declare, with the same slots and
signatures.

## Adaptations

| Change | Why |
|---|---|
| CMake build, `test_case/CMakeLists.txt` | Upstream uses autotools. The flags are those of `make -n -B` for the shared build; the build exports exactly the same 966 symbols from `libtcl9.1.so` as the upstream build. |
| `-O2` (Release) | Upstream's default; the flags in `CMakeLists.txt` are the upstream ones except warnings. |
| No `-D__CHAR_UNSIGNED__` | `configure` sets it on aarch64; the compiler predefines it where `char` is unsigned, so it is left to the compiler (x86_64 has signed `char`). |
| `-I compat/zlib` for all files | Upstream adds it only for `tclZlib.c`; `tclEvent.c` also includes `zlib.h`, so the stock Makefile does not build with the bundled zlib unless the flag is given by hand. |
| No zip archive attached to `libtcl9.1.so` | The upstream shared build appends a zip file with the script library (zipfs) to the library. Here the library is a plain shared object and the shell reads the script library from `TCL_LIBRARY`. With the archive attached, as in the upstream shared build, 25 sub-tests of `zipfs.test` fail. |
| `tcltest` is built by the same CMake project as `libtcl9.1.so` | The tests need the test-support commands. |
| The `dltest` fixture modules and their stub library are built by `gtest_suite/CMakeLists.txt` | They are test fixtures, not part of the program under test. |
| The script library is in `test_case/library/` and, as a copy, in `gtest_suite/upstream/library/` | The shell needs it at run time; the suite stays self-contained. |

## Build and run

Requirements: Linux, C/C++17 compilers, CMake, GoogleTest 1.17.0 (fetched at configure time), and
a non-root user (the scored list is for a non-root user).

```sh
cargo build --release
./target/release/harvest-bench verify tests/tcl
./target/release/harvest-bench run --suite tests/tcl/gtest_suite --bin /abs/path/to/tcltest
```

The program under test has no library dimension, so the run takes only `--bin`. With plain CMake:

```sh
cmake -S tests/tcl/test_case -B tests/tcl/build/c -DCMAKE_BUILD_TYPE=Release
cmake --build tests/tcl/build/c -j8
cmake -S tests/tcl/gtest_suite -B tests/tcl/build/gtest -DCMAKE_BUILD_TYPE=Release \
  -DTEST_BIN_PATH="$PWD/tests/tcl/build/c/tcltest" -DTEST_BIN_NAME=tcltest
cmake --build tests/tcl/build/gtest -j8
./tests/tcl/build/gtest/harvest_gtest
```

A plain run runs every file in one process (about four minutes on the C build). To run one file:
`--gtest_filter='Upstream/TclFile.Run/append:Upstream/TclSubTest.Passes/append__*'`.
