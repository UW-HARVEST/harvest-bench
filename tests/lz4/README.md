# LZ4 Test Case

## Source

- **Project**: [lz4](https://github.com/lz4/lz4) — Extremely fast compression algorithm
- **Version**: v1.10.0 (commit `ebb370c`)
- **License**: BSD 2-Clause (library). The command-line program
  (`test_case/programs/`) and the ported upstream tests are GPL-2.0-or-later.
- **Author**: Yann Collet

## What This Tests

The program has two dimensions, both built from `test_case/`:

- the shared library `liblz4.so`, the complete LZ4 library;
- the command-line program `lz4` (upstream `programs/`), which compresses and
  decompresses files and streams in the LZ4 frame and legacy formats.

`test_case/` contains **only** verbatim upstream sources plus its
`CMakeLists.txt`. There is no dispatch wrapper and no other adaptation code
in the translation input. The translated Rust cdylib must export the symbols
that the C library exports (see Exported symbols). The test
suite links against individual symbols directly
(`LZ4_compress_default`, `LZ4_compress_HC`, streaming/dictionary APIs,
`LZ4F_*` frame APIs, ...).

## Source Files

All files are taken **verbatim** from the lz4 v1.10.0 release with **no
modifications** (byte-identical to upstream `lib/`).

| File | Lines | Role |
|------|-------|------|
| `lz4.c` + `lz4.h` | 3,713 | Core block compression/decompression |
| `lz4hc.c` + `lz4hc.h` | 2,606 | High compression variant |
| `lz4frame.c` + `lz4frame.h` + `lz4frame_static.h` | 2,934 | Frame format |
| `lz4file.c` + `lz4file.h` | 434 | File I/O wrapper |
| `xxhash.c` + `xxhash.h` | 1,358 | xxHash (vendored, used for frame CRC) |
| **Total** | **~11,045** | |

`test_case/programs/` is upstream `programs/`, also verbatim (6,955 lines;
`COPYING` is its GPL-2.0 license text):

| File | Lines | Role |
|------|-------|------|
| `lz4cli.c` | 887 | Option parsing, mode selection, behavior by program name (`lz4cat`, `unlz4`, `lz4c`) |
| `lz4io.c` + `lz4io.h` | 3,032 | File and stream I/O, frame and legacy formats, sparse output, `--list`, dictionaries |
| `bench.c` + `bench.h`, `lorem.c` + `lorem.h` | 1,331 | `-b` benchmark mode and its generated input (no build switch removes it) |
| `util.c` + `util.h`, `timefn.c` + `timefn.h`, `platform.h`, `lz4conf.h` | 1,207 | File lists, timing, platform and default settings |
| `threadpool.c` + `threadpool.h` | 498 | Thread pool; this build compiles only its single-threaded stub |

The only non-upstream file is `test_case/CMakeLists.txt`. It compiles the
library sources once (`XXH_NAMESPACE=LZ4_`) into an object library and links
the objects into both artifacts: the shared library (target `lz4`,
`liblz4.so`) and the program (target `lz4cli`, file `lz4`). So both are
products of one build, and the program does not depend on the library file
at run time; upstream's CMake build also compiles the library sources into
the program. The program is built single-threaded (`LZ4IO_MULTITHREAD=0`,
no pthread), as upstream's CMake build does and as the library is.

## Exported symbols

`liblz4.so` exports 116 symbols; the program `lz4` exports none. The build
uses upstream's export control: the library objects are compiled with hidden
visibility (`-fvisibility=hidden`, as upstream `lib/Makefile` does for the
shared library), and the headers give default visibility to the functions
that they mark with `LZ4LIB_API` and `LZ4FLIB_API`.

- **Static-linking-only section.** `lz4.h`, `lz4hc.h`, `lz4frame.h` and
  `lz4file.h` declare 16 functions with `LZ4LIB_STATIC_API` or
  `LZ4FLIB_STATIC_API` (for example `LZ4F_createCompressionContext_advanced`,
  `LZ4F_uncompressedUpdate`, `LZ4_setCompressionLevel`, and the `lz4file.h`
  functions). A plain upstream shared library hides them (100 exports). The
  build defines `LZ4_PUBLISH_STATIC_FUNCTIONS` and
  `LZ4F_PUBLISH_STATIC_FUNCTIONS`, which export them (116). Upstream builds
  the shared library with these two macros for programs that link it
  (`programs/Makefile`, target `liblz4`; meson option `unstable`). Reason:
  the upstream tests `frametest.c` and `fuzzer.c` call these functions.
- **xxhash is not exported.** The 19 `LZ4_XXH*` functions of `xxhash.c` are
  internal: `xxhash.h` has no export macro and upstream does not install it.
  The suite needs xxhash only to check results, so it compiles its own copy
  (see Tests).
- **`LZ4_compress_destSize_extState` is not exported.** `lz4.h` declares it
  in the static-linking-only section, but without `LZ4LIB_STATIC_API`, so no
  upstream shared library exports it. The build makes no exception for it.
  One upstream test needs it and is not in the suite (see Deliberately not
  ported).
- The other 7 hidden functions are internal helpers
  (`LZ4_loadDict_internal`, `LZ4_compress_forceExtDict`,
  `LZ4_decompress_safe_forceExtDict`,
  `LZ4_decompress_safe_partial_forceExtDict`, `LZ4HC_searchExtDict`,
  `LZ4F_compressBegin_internal`, `LZ4F_compressBegin_usingDictOnce`).

## Tests: `gtest_suite/`

Validation is a GoogleTest suite that the repository runner executes against
the shared library and the executable (C build or translation). It has 57
library tests and 91 executable tests (`Lz4Cli*`, see below).

### Library tests

The suite wraps verbatim copies of the upstream lz4 test programs through the
`glue_*.c` translation units. The upstream files are **unmodified**. Each
glue TU includes one of them with `main` renamed and exposes deterministic
`harvest_*` entry points. `upstream_tests.cc` wraps those entry points as
test cases. Coverage includes streaming, dictionaries, ring buffers, the
LZ4F frame API, and a 17-level round-trip sweep.

| File | Origin | Role |
|---|---|---|
| `fuzzer.c` | `tests/fuzzer.c` | Block/HC/stream API tests (unit section) |
| `frametest.c` | `tests/frametest.c` | LZ4F frame API tests (unit section + fixed-seed fuzz loop) |
| `roundTripTest.c` | `tests/roundTripTest.c` | Compress/decompress round trip (pinned level + pinned buffer) |
| `decompress-partial.c` | `tests/decompress-partial.c` | Partial-decode checks |
| `decompress-partial-usingDict.c` | `tests/decompress-partial-usingDict.c` | Partial-decode with dictionary |
| `util.h`, `platform.h` | `programs/` | Self-contained helper headers the tests include |
| `include/*.h` | copies of `test_case/include/` | Public lz4 headers (the suite must build without `test_case/`) |
| `lib/xxhash.c` | `lib/xxhash.c` | The suite's own xxhash (see below) |

The upstream tests compute xxhash checksums of their data to compare results.
xxhash is a helper of the tests here, not a function under test, and the
library does not export it. The suite therefore compiles
`upstream/lib/xxhash.c` into the test binary (`XXH_NAMESPACE=LZ4_`, as
upstream's `tests/Makefile` builds its tests with `xxhash.o`).

### Determinism

All randomness is pinned. The fuzz loop of `frametest.c` takes an explicit
seed with the wall-clock cutoff disabled. The round-trip test uses a fixed LCG buffer and
explicit compression levels. Upstream's default picks the level from a
content hash. Upstream gates the `fuzzer.c` unit-test section behind "no
seed given". The glue calls the section directly instead, which keeps it
deterministic.

### Scenario-level reporting for the unit-test monoliths

Upstream packs dozens of independent scenarios into a single unit-test
function that aborts at the first failure. One GoogleTest case per such
function would collapse all of them into a single pass/fail bit. Each
scenario is therefore exposed as its own test case. The runner enumerates
them with `--gtest_list_tests`, which keeps one gtest case equal to one
scoring point and needs no protocol change.

The upstream function still executes only once per library under test:

- The glue TU intercepts the progress banners that upstream already prints,
  and records each scenario boundary. It defines `fprintf` as a macro before
  it includes the upstream file, so the upstream `DISPLAY` macro routes
  through the hook. The upstream sources are not modified.
- Language split: only the translation units that `#include` an upstream test
  source are C, because those sources are not valid C++ (implicit `void*`
  conversions, and whatever C-only constructs upstream may add later). Those
  TUs stay as thin as possible. The recording machinery
  (`scenario_record.cc`) and the scenario tables/banner parsing live in C++
  files behind a plain C interface. Nothing may throw across that boundary.
  An exception that unwinds through upstream C frames is undefined behavior,
  so every entry point is `noexcept`.
- The run happens in a **forked child** that appends to a record file and
  flushes after every scenario. A crashing or hanging library still leaves a
  usable partial record. The parent survives, so scenarios that already
  succeeded still report as passing.
- The runner computes the timeout of the current invocation from
  `manifest.json` and exports it as `HARVEST_TEST_SOFT_TIMEOUT_SECS`. The
  child uses that value as its deadline, so the partial record reaches disk
  before the runner kills the process. `manifest.json` is the single
  authority on time.
- The record is keyed to the library under test (path, mtime, size) and
  reused by later test processes. One recording therefore serves all
  scenario reads, and `manifest.json` groups each monolith and its scenario
  reads into one `suite`-mode process.

Verdicts: a scenario followed by another start (or by the run completing)
passed. The last scenario that started before an abort failed. Scenarios
that never started are reported as **failures, not skips**. Skipped tests
leave the denominator, which would let an early crash score better than a
late one.

### Executable tests (91)

`cli_tests.cc` is the upstream command-line tests written in C++. Copies of
the upstream scripts are in `gtest_suite/upstream/cli/`. Each shell line
becomes one step of a test: `|` passes the captured output on as stdin,
`< file`, `> file` and `>> file` use `harvest_bin`'s `stdin_file` and
`stdout_file` (the program sees a regular file, as under the shell), and
`diff`, `cmp`, `test -f` and `wc -c` become comparisons in the test. The
aliases `lz4cat`, `unlz4` and `lz4c` start the same executable with that name
as `argv[0]` (`Request::argv0`); the program changes its behavior by that
name. Comments in `cli_tests.cc` give the upstream file and line of each
step.

| Tests | Upstream | What it covers |
|---|---|---|
| `Lz4CliRoundTrip.*` (22) | `test-lz4-basic.sh` pipelines, `test-lz4-opt-parser.sh`, Makefile `test-lz4c` | `datagen \| lz4 OPTS \| lz4 -t` over levels 1-12, block sizes and modes, checksum options, `-T`, 256 MB streams, `lz4c` |
| `Lz4CliBasic.*` (12) | `test-lz4-basic.sh` | stdin from a file, `--rm`, `lz4cat`/`unlz4`, names starting with `-`, refusals, `--list`, trailing garbage, block checksum, `--fast` levels |
| `Lz4Cli.ContentSize` | `test-lz4-contentSize.sh` | `--content-size` from files, stdin files and pipes |
| `Lz4CliDict.*` (4), `Lz4CliDictLoading.*` (16) | `test-lz4-dict.sh` | dictionary round trips, efficiency, empty inputs, benchmark with a dictionary, the last 64 KB of a dictionary file |
| `Lz4Cli.FrameConcatenation` | `test-lz4-frame-concatenation.sh` | concatenated frames with an empty frame |
| `Lz4CliMultiple.*` (2) | `test-lz4-multiple.sh`, `test-lz4-multiple-legacy.sh` | `-m` with frame and legacy format, to files and stdout, missing inputs |
| `Lz4Cli.SkippableFrames` | `test-lz4-skippable.sh` | skippable frames (`goldenSamples/skip.bin`) |
| `Lz4CliSparse.*` (4) | `test-lz4-sparse.sh` | `--sparse` output for block sizes 4-7, odd sizes, pipes, appending output |
| `Lz4CliTestMode.*` (4) | `test-lz4-testmode.sh` | `-b`/`-bd` mode, `-t` on non-lz4 input, pass-through `-dcf`, missing sources |
| `Lz4CliBlockSize.*` (14), `Lz4Cli.BlockSize31IsRejected` | `test_custom_block_sizes.sh` | `-B#` custom block sizes, checked by `checkFrame` |
| `Lz4CliList.*` (9) | `test-lz4-list.py` | `--list` columns (frames, type, sizes, ratio, checksum) |

The upstream test helpers are C programs of the suite, built from unchanged
upstream sources and never translated: `datagen` (`datagen.c`,
`datagencli.c`, `loremOut.c`, and its own copy of `programs/lorem.c`) makes
the test data and does not use the lz4 library; `checkFrame` links a private
copy of the library sources (`gtest_suite/upstream/lib/`), never the library
under test.

#### Adaptations

- Every step must exit with status 0, and a step that upstream marks with
  `&& exit 1` must exit with a nonzero status (not die on a signal). The
  shell checked only the last command of a pipeline.
- `test-lz4-dict.sh` lines 41-46 write `$$l` (Makefile escaping) in a shell
  script, so the loop used a PID-based name and `datagen` received a bad
  size and wrote nothing. The port uses the loop variable, the 16 sizes the
  loop lists.
- `test-lz4-list.py` fills its files with `os.urandom`; the port uses fixed
  pseudo-random bytes (splitmix64, fixed seeds). File lists are sorted
  (Python's `glob` order is the directory order).
- `test-lz4-list.py` verbose tests parsed the block of the second file
  listed instead of `test_list_concat-all.lz4` (its start index stays 0 for
  the first block), so their expectations depended on directory order. The
  port parses the `test_list_concat-all.lz4` block, as the script's comment
  says it intends.
- `test-lz4-list.py` `test_block` (non-verbose and verbose) is not ported:
  its condition (`"--BD"` in the file name) never matches the generated
  names (`...-1f-BD.lz4`), so it asserts nothing.
- `test_custom_block_sizes.sh` writes its files to `/tmp`; the port writes
  them to the test's own directory. Upstream runs this script from no
  Makefile target.
- `test-lz4-sparse.sh` `ls -ls` lines only print block usage; not ported.
- `test-lz4-skippable.sh` reads `goldenSamples/skip.bin` relative to the
  working directory; the test copies the file there at run time.

### Deliberately not ported

- **`UpstreamFuzzer.FuzzLoopSeed42`, the fuzz loop of `fuzzer.c`
  (`FUZ_test`, the randomized loop over the block API).** The suite had this
  test and no longer has it.
  - Reason: `FUZ_test` calls `LZ4_compress_destSize_extState`. `lz4.h`
    declares this function without an export macro, so no shared library of
    upstream exports it (see Exported symbols); upstream builds `fuzzer` from
    the library objects. The call uses acceleration 8, and no exported
    function takes an acceleration for a destination-size compression
    (`LZ4_compress_destSize` always uses 1), so no exported function can
    replace it.
  - Coverage that is lost: 14 exported functions, and
    `LZ4_compress_destSize_extState` itself, now have no library test that
    calls them directly.
    - 10 still run inside functions that the library tests call:
      `LZ4_compress_fast_extState` (from `LZ4_compress_default`),
      `LZ4_compress_HC_extStateHC` (from `LZ4_compress_HC`),
      `LZ4_decompress_fast` (from `LZ4_decompress_fast_continue`), and from
      the frame API `LZ4_compress_fast_extState_fastReset`,
      `LZ4_compress_HC_extStateHC_fastReset`, `LZ4_attach_dictionary`,
      `LZ4_attach_HC_dictionary`, `LZ4_loadDict`, `LZ4_sizeofState`,
      `LZ4_sizeofStateHC`. No test checks their own arguments and return
      values.
    - 4 are not called by any test or by the library:
      `LZ4_compress_HC_continue_destSize`, `LZ4_decompress_fast_usingDict`,
      `LZ4_createHC`, `LZ4_freeHC`.
    - The executable tests do not cover the gap for the library: the program
      has its own copy of the library code. Of these functions, the program
      sources call only `LZ4_attach_dictionary` and
      `LZ4_attach_HC_dictionary` (`bench.c`, benchmark with a dictionary);
      the program reaches the others only through the same inner calls as
      above.
  - What stays: the unit section of `fuzzer.c` (`FUZ_unitTests`, 17
    scenarios at two compression levels).
  - `fuzzer.c` is compiled as a whole, so `glue/glue_fuzzer.c` gives the
    loop's call a local function that no test reaches.
- `test-lz4-fast-hugefile.sh`, `test-lz4hc-hugefile.sh` — stream 4-6 GB and
  write two 3 GB sparse files.
- Makefile `test-interop-32-64`, `test-lz4c32`, `test-lz4c32-basic` — need a
  32-bit (`-m32`) build; `test-interop-32-64` and `test-lz4c32-basic` also
  stream 6 GB.
- Makefile `test-platform` — its first three pipelines repeat
  `test-lz4-basic.sh` lines 15-27 (16 KB at `-9`, the default size, 256 MB at
  `-vqB4D`), and its fourth streams 3 GB. (Its `QEMU_SYS` prefix is empty in
  a native run.)
- `test-lz4-versions.py`, `test-lz4-abi.py`, `test-lz4-speed.py` — clone
  other lz4 versions from the network (speed: also a benchmark that sends
  e-mail).
- Makefile `test-mem` — runs the programs under valgrind.
- `test_install.sh`, `unicode_lint.sh`, `checkTag.c` — check `make install`,
  source text and release tags, not the program.
- Other builds of the program (upstream's Makefile `lz4`, which is
  multithreaded; `lz4-nomt`, the Makefile's single-threaded variant;
  `lz4-wlib`, linked to the shared library) — build variants; the program is
  built once, single-threaded. The multithreaded build ignores custom `-B#`
  sizes and fails 8 of the 14 `Lz4CliBlockSize` tests.
- `fullbench.c` — performance benchmark (policy excludes perf tests).
- `abiTest.c` — cross-version ABI check. Needs multiple installed versions.
- `freestanding.c` — freestanding-environment build test.
- `lz4_all.c` — amalgamated-build compile test.

### Test license

Upstream `tests/` and `programs/` files are **GPL-2.0-or-later** (see
`gtest_suite/upstream/COPYING` and `test_case/programs/COPYING`), unlike the
lz4 library itself (BSD 2-Clause). `test_case/` therefore contains GPL
sources (`programs/`). In the suite, `upstream/lorem.c` and `upstream/lorem.h`
are copies of `programs/` files (GPL-2.0-or-later); the copied `include/`
headers and the library sources in `upstream/lib/` (`lz4.c`, `lz4hc.c`,
`lz4frame.c`, `xxhash.c`, built into `checkFrame`; `xxhash.c` also into the
test binary) are from the library and stay BSD 2-Clause.

## Build

```bash
cmake -S test_case -B build-ninja -G Ninja -DCMAKE_C_COMPILER=clang
cmake --build build-ninja
```

## Running Tests

```bash
# Standalone against the C build (from this directory):
cmake -S test_case -B c_build -DCMAKE_BUILD_TYPE=Release
cmake --build c_build -j
cmake -S gtest_suite -B gtest_build -DCMAKE_BUILD_TYPE=Release \
      -DTEST_LIB_PATH=$(pwd)/c_build/liblz4.so \
      -DTEST_BIN_PATH=$(pwd)/c_build/lz4 -DTEST_BIN_NAME=lz4
cmake --build gtest_build -j
LD_LIBRARY_PATH=$(pwd)/c_build ./gtest_build/harvest_gtest

# Through the repository runner (manifest-aware):
harvest-bench run --suite gtest_suite --lib <path-to-your-liblz4.so> \
      --bin <path-to-your-lz4>
```
