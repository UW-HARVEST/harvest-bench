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

`test_case/` has about 226,000 lines of code (199,000 in `.c` files, 26,000 in headers; blank
lines and comments not counted, `tokei`): the files that the build compiles plus the files they
include. By directory (C lines): `generic/` 163k, `unix/` 10k, `libtommath/` 2k, `utf8proc/` 18k,
`compat/` (bundled zlib and small replacements) 5k. The parts:

- `libtcl9.1.so` (188 sources: `generic/` 163k lines, `unix/`, libtommath, utf8proc, bundled zlib);
- `tclsh`, the command-line shell (`unix/tclAppInit.c`);
- `tcltest`, the same shell built with `-DTCL_TEST` plus the seven test-support sources
  (`tclTest*.c`, `tclThreadTest.c`, `tclMutexTest.c`, `tclUnixTest.c`) that define the `test*`
  commands the upstream tests use;
- eight small fixture libraries (`unix/dltest/`, `tcl9pkg*.so`) that the `load`, `unload` and
  `pkgMkIndex` tests load.

## Source Files

All files under `test_case/` are **verbatim** Tcl 9.1.0 files, except:

- `CMakeLists.txt`: builds the targets above;
- `generated/tclUuid.h`: the header that the upstream Makefile writes from `manifest.uuid`.

The file set is what the upstream build compiles for these targets plus the files they include
(plus the four `generic/*.decls` files, which `tclStubInit.c` and `tclOOStubInit.c` name in
`#pragma GCC dependency`). Files that the Unix build does not use (Windows and macOS code,
the `win/` and `macosx/` trees, `doc/`, `pkgs/`) are not here. Tcl has no `config.h`: the
configuration is a list of `-D` flags, which the `CMakeLists.txt` carries.

## Tests: `gtest_suite/`

One gtest case per upstream test file: `Upstream/Tcl_Test.Run/<file name>`, **153 tests**, from
the 175 `tests/*.test` files of the release. `upstream/tests/` has the whole upstream `tests/`
directory, byte for byte (13 MB), and `upstream/library/` the Tcl script library (6 MB: `init.tcl`,
`tcltest`, encodings, time zone data) that the shell needs at run time.

Each case (`tests.cc`) copies `upstream/tests` to a scratch directory, runs
`tcltest <file>.test -tmpdir <scratch>/tmp` there through `glue/harvest_bin.h`, and passes when

- the process exits with status 0,
- `tcltest` prints its summary line `<file>: Total T Passed P Skipped S Failed F` with T > 0 and
  F = 0 (T includes skipped tests, so a skipped test counts as passed),
- no `==== ... FAILED` block and no `Test file error` is in the output.

The upstream files make about 526,000 test results (passed, skipped and failed). A case is a whole
file, not one `test`. A failing case prints the first failed tests as `tcltest` shows them.

Environment of each run: `LC_ALL=C.UTF-8` (upstream tests need a UTF-8 system encoding: without
it `cmdAH.test` and `main.test` stop with an error), `TCL_LIBRARY=upstream/library`, `HOME` and
`TMPDIR` inside the scratch directory, and the directory of the executable at the front of `PATH`.
The last one matters: `harvest_bin.h` starts the program with the bare name `tcltest` as
`argv[0]`, and Tcl derives `info nameofexecutable` from `argv[0]` through `PATH`; the `exec`
tests (which start the shell again) and the `dltest` lookup need it.

The program under test is `tcltest`, not `tclsh`. Many tests use the `test*` commands that only
`tcltest` has. With plain `tclsh`, these tests are skipped.

### Excluded (`excluded.txt`, 22 of 175 files)

- `http11.test` and `socket.test`: local servers and sockets (they fail on the upstream build
  too);
- 2 files that report no results (`clock-no-tzdata.test`, `safe-stock86.test`: they run tests only
  under a constraint that no upstream invocation sets);
- 18 files in which every test is skipped on Linux in this build (Windows-only, macOS-only, or
  constraint-gated), so they cannot fail: `win*.test`, `registry.test`, `macOSX*.test`,
  `httpPipeline`, `httpcookie`, `icu`, `thread`, `unixFCmd`, `unixForkEvent`, `unixNotfy`, `bigdata`.

Tests inside the 153 files that need a server, a root user, Windows or the network are skipped
by their `tcltest` constraints and count as passed for the case (the files report them as `Skipped`).

## Adaptations

| Change | Why |
|---|---|
| CMake build, `test_case/CMakeLists.txt` | Upstream uses autotools. The flags are those of `make -n -B` for the shared build; the build exports exactly the same 966 symbols from `libtcl9.1.so` as the upstream build. |
| `-O2` (Release) | Upstream's default; the flags in `CMakeLists.txt` are the upstream ones except warnings. |
| No `-D__CHAR_UNSIGNED__` | `configure` sets it on aarch64; the compiler predefines it where `char` is unsigned, so it is left to the compiler (x86_64 has signed `char`). |
| `-I compat/zlib` for all files | Upstream adds it only for `tclZlib.c`; `tclEvent.c` also includes `zlib.h`, so the stock Makefile does not build with the bundled zlib unless the flag is given by hand. |
| No zip archive attached to `libtcl9.1.so` | The upstream shared build appends a zip file with the script library (zipfs) to the library. Here the library is a plain shared object and the shell reads the script library from `TCL_LIBRARY`. With the archive attached, as in the upstream shared build, 25 tests of `zipfs.test` fail. |
| `tcltest` and the `dltest` libraries are built by the same CMake project | The tests need the test-support commands and look for `dltest/` next to the executable. |

Budgets are measured C times with a factor of 3 and a 10-second minimum.

## Build and run

Requirements: Linux, C/C++17 compilers, CMake, GoogleTest 1.17.0 (fetched at configure time).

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
