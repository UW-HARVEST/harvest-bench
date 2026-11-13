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
include. The C code alone is just under 200,000 lines; with headers, as for the other programs,
it is above. By directory (C lines): `generic/` 163k, `unix/` 10k, `libtommath/` 2k, `utf8proc/` 18k,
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
- `tcltest` prints its summary line `<file>: Total N Passed N Skipped N Failed 0` with N > 0,
- no `==== ... FAILED` block and no `Test file error` is in the output.

The upstream files make about 526,000 test results in total (passed + skipped + failed, counted
per file with the stock build), so a case is a whole file, not one `test`; there is no per-`test`
verdict yet. A failing case prints the first failed tests as `tcltest` shows them.

Environment of each run: `LC_ALL=C.UTF-8` (upstream tests need a UTF-8 system encoding: without
it `cmdAH.test` and `main.test` stop with an error), `TCL_LIBRARY=upstream/library`, `HOME` and
`TMPDIR` inside the scratch directory, and the directory of the executable at the front of `PATH`.
The last one matters: `harvest_bin.h` starts the program with the bare name `tcltest` as
`argv[0]`, and Tcl derives `info nameofexecutable` from `argv[0]` through `PATH`; the `exec`
tests (which start the shell again) and the `dltest` lookup need it.

### Excluded (`excluded.txt`, 22 of 175 files)

- `http11.test` and `socket.test`: local servers and sockets (they also fail 86 and 8 tests
  on the stock build);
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
| No zip archive attached to `libtcl9.1.so` | The upstream shared build appends a zip file with the script library (zipfs) to the library. Here the library is a plain shared object and the shell reads the script library from `TCL_LIBRARY`. |
| `tcltest` and the `dltest` libraries are built by the same CMake project | The tests need the test-support commands and look for `dltest/` next to the executable. |

## Validation

- `harvest-bench verify tests/tcl`: **153 of 153 tests pass** on the C build, on Debian trixie
  (aarch64, gcc 14.2, CMake 3.31, 6 cores in a Linux VM on an M-series Mac). The whole run, build
  included, took 3 min 34 s. The suite is run from a directory on a local file system (see below).
- Stability: 3 further full passes of the suite on the CMake build, 153 of 153 each time. The
  case runs are sequential; the whole suite takes about 3 min 10 s.
- Budgets: `manifest.json` was written by `harvest-bench gen-manifest` from one run against the C
  build and not edited. The baselines add up to 200 s for the 153 tests. The slowest are `io`
  (36 s), `main` (24 s), `chanio` (19 s), `timer` (18 s) and `unicodeNormalize` (17 s); most files
  take less than a second. With the manifest defaults (`default_factor` 3, `min_seconds` 10), `io`
  gets 108 s and every file at least 10 s. Several of the slow files wait on timers and `after`
  (their wall time is much larger than their CPU time), so a loaded machine mostly changes the
  slow files less than the others, but budgets come from this machine.
- CMake build vs the upstream build: the same 966 exported symbols in `libtcl9.1.so`. Running every
  `tests/*.test` file in its own process (175 files, 526,251 results) gives 519,527 passed, 6,630
  skipped and 94 failed on the CMake build, against 519,541 passed, 6,591 skipped and 119 failed on
  the upstream shared build. All failures are in the excluded files `http11.test` (86) and
  `socket.test` (8), except 25 in `zipfs.test` that the upstream shared build fails and the CMake
  build passes (the upstream library has the zip archive attached; the cause of the difference was
  not investigated). The skip count differs by the `dltest` libraries: the first CMake build without them
  skipped 17 tests in `load.test`, 20 in `unload.test` and 2 in `pkgMkIndex.test`; with them, those
  files match the upstream results (30, 27 and 27 passed).
- Plain `tclsh` cannot run the suite: all 175 files give 201,130 results with 101 failures, because
  the tests use the `test*` commands that only `tcltest` has. That is why the program under test is
  `tcltest` and the test-support sources are part of `test_case/`.
- The suite does not pass on the upstream shared build in one case: `zipfs.test` (see above); the
  other 152 files pass on it.
- Environment note: as for the PHP test, the scratch directory must be on a normal file system: on
  the virtiofs mount that colima uses for the repository, `std::filesystem::copy` produces unreadable
  files and every case fails.
- x86_64: the same 153 tests pass on Debian trixie x86_64 (gcc 14.2, CMake 3.31): `test_case/` built
  with plain CMake, the suite built with plain CMake and GoogleTest, and run without the runner
  (`HARVEST_TEST_SOFT_TIMEOUT_SECS=900`), in 8 min 45 s. That machine was an x86_64 container **emulated
  by QEMU** on the aarch64 Mac, not native hardware, so a run on native x86_64 is still worth doing.
  Five `make` invocations during the emulated build ended in a compiler (`cc1`) segmentation fault (the same
  QEMU flake as for GSL; a retry of `make` continued each time); the build
  that was used completed without a source change. The flags carry no CPU-specific definition
  (`__CHAR_UNSIGNED__` is left to the compiler: unsigned on aarch64, signed on x86_64), and both CPUs pass.
- Sensitivity: three seeded bugs in the C library, each applied alone to a copy of `test_case/`,
  built, and run against the whole suite (the unmutated build passes all 153 in 3 further passes):

  | Mutation | Tests that fail |
  |---|---|
  | `generic/tclExecute.c`, `INST_MOD`: `(w1 < 0 && w2 > 0)` becomes `(w1 < 0 && w2 < 0)` in the rule that gives `%` Tcl's sign convention | 2: `expr`, `mathop` |
  | `generic/tclCmdIL.c`, `lreverse`: returns its argument unchanged | 6: `abstractlist`, `cmdIL`, `grapheme`, `listTypes`, `lseq`, `safe` |
  | `generic/tclDictObj.c`, `Tcl_DictObjRemove`: no longer invalidates the string representation | 1: `dict` |

  The mutations were chosen before running, in three areas (expression engine, list commands,
  dict), and all three were caught. Three mutations are a small sample: this shows that the suite
  detects faults of these kinds, not how many faults it would miss.
- Not done: a translation of the program (C2Rust or another).
