# Zstandard Test Case

## Source

- **Project**: [zstd](https://github.com/facebook/zstd) — Zstandard, a fast lossless compression algorithm
- **Version**: v1.5.7
- **License**: dual BSD-3-Clause OR GPL-2.0 at the user's option. The copies here are used under the BSD license.
- **Author**: Yann Collet (Meta)

## What This Tests

The zstd library and the `zstd` command-line program, for C-to-Rust
translation. The program has both artifacts (`manifest.json`: `lib` is the
CMake target `zstd`, `bin` is the target `zstd_cli`, named `zstd`).

- **Library** (`libzstd.so`): the translated cdylib must export the symbols
  that the C library exports (see Exported symbols). The library tests link
  against individual symbols directly (single-shot and streaming
  compression/decompression, contexts and advanced parameters, dictionary
  APIs, `ZDICT_*` training, error helpers, ...).
- **Executable** (`zstd`): the upstream command-line program. The executable
  tests run it through the upstream CLI test scripts.

`test_case/` contains only verbatim upstream sources. There is no dispatch
wrapper and no other adaptation code in the translation input.

The library build is single-threaded and pins the upstream build options:
`ZSTD_LEGACY_SUPPORT=5` (decode v0.5+ legacy frames), `XXH_NAMESPACE=ZSTD_`,
`DYNAMIC_BMI2=0`, and no `ZSTD_MULTITHREAD`. See "Single-threaded library
shim" below for how the library tests absorb the MT difference.

## Source Files

All files are taken **verbatim** from the zstd v1.5.7 release with **no
modifications**. `lib/` and `programs/` have the upstream layout, because the
program sources include library headers by relative path
(`#include "../lib/zstd.h"`). `lib/include/` holds a second copy of the three
public headers as the public include directory.

| Directory | Files | Lines | Role |
|---|---|---|---|
| `lib/common/` | 25 | 12,475 | Shared internals (entropy coders, xxhash, error handling) |
| `lib/compress/` | 29 | 23,366 | Compression |
| `lib/decompress/` | 7 | 7,164 | Decompression |
| `lib/dictBuilder/` | 6 | 5,323 | Dictionary training (`ZDICT_*`) |
| `lib/deprecated/` | 4 | 484 | Deprecated zbuff API |
| `lib/legacy/` | 15 | 26,295 | Legacy format decoders |
| `lib/zstd.h`, `lib/zdict.h`, `lib/zstd_errors.h` | 3 | 3,786 | Public headers (also copied to `lib/include/`) |
| `programs/zstdcli.c`, `zstdcli_trace.*` | 3 | 1,854 | Command line, `--trace` hooks |
| `programs/fileio*` | 6 | 4,700 | File and stream (de)compression, sparse output, `--list`, asynchronous I/O |
| `programs/util.*`, `timefn.*`, `platform.h` | 5 | 2,449 | File lists, directory recursion, file metadata, timers |
| `programs/benchzstd.*`, `benchfn.*` | 4 | 1,901 | Benchmark mode (`-b`) |
| `programs/dibio.*` | 2 | 479 | Dictionary training front end (`--train`) |
| `programs/datagen.*`, `lorem.*` | 4 | 541 | Sample data for the benchmark mode |
| **Total** | | **~90,800** | |

The only non-upstream file is `test_case/CMakeLists.txt`. It builds the
library sources into `libzstd.so` (target `zstd`) and all of `programs/`
into the executable `zstd` (target `zstd_cli`), as upstream's CMake build
does. One difference is deliberate: the executable links `libzstd.so`, where
upstream's CMake links a static library by default
(`ZSTD_PROGRAMS_LINK_SHARED` is `OFF`). The test case declares the library
and the executable as one program, so the executable uses the library
artifact that the library tests verify rather than a second copy of it.

Two parts of the release that contain program code are not in `test_case/`:

- `lib/decompress/huf_decompress_amd64.S`, the x86-64 BMI2 assembly version of
  the Huffman decoder. `DYNAMIC_BMI2=0` turns it off, and the library uses the
  C version. (With a compiler flag that enables BMI2, such as `-mbmi2`, the
  headers select the assembly version, so do not build with such a flag.)
- `zlibWrapper/`, a separate zlib-compatible interface to zstd.

The C code still has SSE2 and NEON paths and some inline assembly, which the
compiler selects for the CPU. They are not removed.

### Build switches of the executable

- Single-threaded (no `ZSTD_MULTITHREAD`), like the library: a multi-threaded CLI sets `ZSTD_c_nbWorkers`, which this library rejects ("Unsupported parameter").
- gzip, xz/lzma and lz4 formats off (no `ZSTD_GZ*`, `ZSTD_LZMA*`, `ZSTD_LZ4*`), as in upstream's CMake default; turned on, they would need the C libraries zlib, liblzma and liblz4.
- `zstd-frugal` (a second executable of upstream's CMake build, not installed) is not built: the program has one executable.
- `--trace` stays on: `zstdcli_trace.c` defines the `ZSTD_trace_*` hooks, which the library declares weak; the dynamic linker binds them to the executable's definitions at load time, so `--trace FILE` writes its CSV with the shared library too.
- The executable uses three library internals that `libzstd.so` does not export: the thread pool `POOL_*` (synchronous without `ZSTD_MULTITHREAD`), the threading layer, and `XXH64` (as `ZSTD_XXH64`). It compiles `lib/common/pool.c`, `threading.c` and `xxhash.c` itself, as upstream's `zstd-dll` target does (`programs/Makefile`: `ZSTDLIB_LOCAL_SRC = xxhash.c pool.c threading.c`). So these three files are part of both artifacts. The rest of what the executable uses is exported, including the static-linking-only API.

## Exported symbols

`libzstd.so` exports 206 symbols. The build uses upstream's export control:
the library is compiled with hidden visibility (`-fvisibility=hidden`, as
upstream `lib/Makefile` does for the shared library), and the headers give
default visibility to the functions that they mark with `ZSTDLIB_API`,
`ZSTDLIB_STATIC_API`, `ZDICTLIB_API`, `ZDICTLIB_STATIC_API` and
`ZSTDERRORLIB_API`.

- 173 `ZSTD_*` and 12 `ZDICT_*` functions: the stable API and the
  static-linking-only API of `zstd.h`, `zdict.h` and `zstd_errors.h`.
  Upstream exports the static-linking-only API from the shared library by
  default.
- 21 `ZBUFF_*` functions, the deprecated buffered streaming API of
  `lib/deprecated/zbuff.h`. Upstream's default library build does not compile
  `lib/deprecated/` (185 exports). This test case compiles it, so the
  functions are part of the translation and of the exports.
- Not exported: the internal functions that have no export macro. They are
  the legacy decoders (`ZSTDv01_*` to `ZSTDv07_*` and their `FSEv*`, `HUFv*`
  and `ZBUFFv*` helpers), internal `ZSTD_*` functions, the entropy coders
  (`FSE_*`, `HUF_*`, `HIST_*`), `ZSTDMT_*`, `POOL_*`, xxhash (`ZSTD_XXH*`),
  and the dictionary builder internals (`COVER_*`, `divsufsort`). None of
  them is declared in the three installed headers.

The executable `zstd` exports 4 symbols: the `ZSTD_trace_*` hooks that
`zstdcli_trace.c` defines for the library (see Build switches of the
executable).

## Tests: `gtest_suite/`

Validation is a GoogleTest suite that the repository runner executes against
the shared library and the executable (C build or translation). It has 308
library tests and 105 executable tests.

### Library tests

The suite wraps verbatim copies of the upstream zstd test programs (tag
v1.5.7) through the `glue/glue_*.c` translation units. The files in
`upstream/` are **unmodified**. Each glue TU includes one of them with `main`
renamed and exposes deterministic `harvest_*` entry points (for `fuzzer.c`
and `zstreamtest.c`, the generated copies described in "Scenario-level
reporting" below). `upstream_tests.cc` wraps
those entry points as test cases. `golden_tests.cc` drives the golden data
sets through the library API directly. Upstream only consumes those data sets
through CLI tests.

| File | Origin | Role |
|---|---|---|
| `fuzzer.c` | `tests/fuzzer.c` | Single-shot / block / dictionary / advanced-parameter tests (unit sections + fixed-seed fuzz loop) |
| `zstreamtest.c` | `tests/zstreamtest.c` | Streaming API tests, old and new API surfaces (unit section + fixed-seed fuzz loops) |
| `longmatch.c` | `tests/longmatch.c` | Long-distance match handling (streaming) |
| `invalidDictionaries.c` | `tests/` | Malformed dictionaries must be rejected |
| `seqgen.c/.h`, `external_matchfinder.c/.h` | `tests/` | zstreamtest dependencies (sequence generator, external sequence producer) |
| `datagen.c/.h`, `util.c/.h`, `timefn.c/.h`, `platform.h` | `programs/` | Support code, compiled in per upstream's own `*-dll` recipes |
| `lib/**` | copies of `test_case/lib` | Library headers (incl. internal ones the tests include), the oracle-side xxhash implementation, and the library sources that `decodecorpus` (executable tests) compiles in |
| `golden-*/`, `dict-files/` | `tests/` | Golden data sets, driven by `golden_tests.cc` and read by the executable tests |
| `cli/tests/`, `cli/programs/` | `tests/`, `programs/` | Executable tests: see below |

### Executable tests

`cli_tests.cc` runs the upstream CLI tests (in `upstream/cli/`) against the
executable. Each test works in a fresh directory under the runner's scratch
directory, with a private `bin` directory of links to the executable under
test placed first in `PATH`, so the scripts never reach a system `zstd`.
The alias names that the scripts start (`zstdcat`, `zcat`, `gzcat`, ...) are
links to the same executable there, created at run time.

| Tests | Origin | What they cover |
|---|---|---|
| `ZstdPlayTests.Section/*` (67) | `tests/playTests.sh`, one test per section | Compression and decompression options, levels, `--fast`, file removal and overwrite rules, multiple files, `--output-dir-*`, `--filelist`, permissions and timestamps, fifo, pass-through, `zstdcat`/`zcat` names, `/dev/full`, symbolic links, sparse output, `--stream-size`/`--size-hint`, dictionaries and `--train*`, integrity checks, golden files, suffixes, `.tzst`, round trips, long distance matching, `--list`, `--trace`, asynchronous I/O; from the large-data part: `--patch-from`, round trips of 18-270 MB at levels 1-19, `--long` round trips up to 700 MB and window log 29, the cover dictionary builder |
| `ZstdCliTests.Script/*` (36) | `tests/cli-tests/`, one test per script | Help and version text, arguments, `--memory`, output directories, `zstdgrep` and `zstdless`, compression options, golden files, error detection, pass-through, dictionary builder errors, file metadata calls (`--trace-file-stat`), progress display, the `zstdcat` name; stdout and stderr checked byte-exact (`.exact`) or by line patterns (`.glob`), as upstream's `run.py` does |
| `ZstdDecodecorpusCli.*` (2) | `tests/Makefile` target `test-decodecorpus-cli` | Decompression of generated frames, with and without a dictionary |

Test helpers, built in C by the suite from the upstream sources and never
translated: `datagen` (`programs/datagen.c`, `lorem.c`, `tests/datagencli.c`,
`loremOut.c`) and `decodecorpus` (`tests/decodecorpus.c` with its own copy of
the library sources in `upstream/lib/`). Neither uses the library or the
executable under test. The upstream shell scripts (`zstdgrep`, `zstdless`,
the cli-tests helpers in `bin/`) are copied into the test directory and made
executable at run time; scripts run through `/bin/sh`.

Adaptations:

- `playTests.sh` runs per section: the preamble (lines 1-185) plus the section's lines, instead of one run of the whole script; the section list is in `cli_tests.cc`.
- A section that reads files left by an earlier section first runs the upstream lines that created them (line 365 `datagen > tmp`; lines 1603-1606 for `tmp1`..`tmp3`), and sections that read `GZIPMODE`/`LZMAMODE`/`LZ4MODE` first run the upstream format probes (lines 1328-1329, 1371-1372, 1432-1433).
- Each section script ends with `exit 0`: a section may end with `cmd && die`, whose failed `cmd` would otherwise become the exit status.
- `ZSTD_LIB_EXCLUDE_COMPRESSORS_DFAST_AND_UP=0` is set (the library has every compressor), so the optimal-parser size checks of long distance matching (lines 1693-1709) run; unset, the script's numeric test errors and skips them. Upstream's own runs never execute these lines: `lib/libzstd.mk:59` sets the variable without exporting it, and the only CI use sets it to 1.
- The large-data part (lines 1751-1925) runs without the `--test-large-data` switch, as its own sections; long blocks are split so that each test stays under about 30 s on the C build (round trips by level groups, one test per shrink-dict training run); a split-off section first runs the upstream lines that create the files it reads (lines 1889-1892 for `tmpDict`).
- The ported large-data blocks each stay under 3 GB of memory and 1 GB of data: the largest are the 550 MB dictionary of `--patch-from` (lines 1811-1817, 650 MB on disk) and the 600-700 MB streams at `--long=29` (lines 1866-1867, 560 MB of memory).
- The playTests data (`$TESTDIR/*.c`, `$PRGDIR/*.[ch]` as dictionary training samples, golden files) are copies of upstream `tests/` and `programs/` files: those that the library tests also use are in `upstream/`, the others in `upstream/cli/`; each test copies both sets into its directory.
- `cli-tests/run.py` is replaced by `cli_tests.cc`, which follows it: the same environment variables, `setup_once`/`setup`, exit code from `.exit` (default 0), `.exact` byte comparison, `.glob` line patterns (Python `fnmatch` semantics, `...` skips lines).
- `upstream/cli/tests/cli-tests/` is the upstream directory without `run.py`, `.gitignore`, the `bin/` symlinks and the five excluded scripts below.
- `bin/zstdcat` and `bin/unzstd` (upstream symlinks to the `bin/zstd` wrapper) and `bin/symlinks/` are created at run time.
- Programs that a test starts get only stdin, stdout and stderr (other descriptors are close-on-exec), as under `run.py`: the `--trace-file-stat` traces print descriptor numbers.
- `decodecorpus` runs with the fixed seed `-s335`; upstream seeds it from `time()`.

### Determinism

The unit-test sections run with constant seed 0, exactly what upstream's own
`main()` does ("constant seed for predictability"). Fuzz loops take a pinned
seed. The wall-clock cutoff is disabled and cycle counts are fixed. The
golden tests are pure data-driven. No test depends on time or randomness.
The executable tests generate their data with upstream's seeded `datagen`
and a fixed `decodecorpus` seed; output that contains timings (`--trace`
files, progress lines) is not compared.

### Single-threaded library shim

The library under test is built **without ZSTD_MULTITHREAD**. That is the
translation contract of this test case. Upstream always builds these tests
against an MT library and unconditionally sets the MT-only parameters
(`ZSTD_c_nbWorkers`, `ZSTD_c_jobSize`, `ZSTD_c_overlapLog`,
`ZSTD_c_rsyncable`). `glue_mt_shim.c` interposes the two parameter-setting
entry points at link level and clamps those four parameters to 0
(synchronous mode). Compressed-output semantics do not change. MT job
scheduling itself goes unexercised. The `#ifdef ZSTD_MULTITHREAD` test
sections (threadPoolTests etc.) compile out.

### Scenario-level reporting for the unit-test monoliths

Upstream packs dozens of scenarios into a single unit-test function that
aborts at the first failure. One GoogleTest case per such function would
collapse all of them into a single pass/fail bit, and one defect would hide
every scenario after it. Each scenario is therefore exposed as its own test
case, and a failed scenario does not stop the ones after it. The runner
enumerates them with `--gtest_list_tests`, which keeps one gtest case equal
to one scoring point and needs no protocol change.

The upstream function still executes only once per library under test:

- The glue TU intercepts the progress banners that upstream already prints,
  and records each scenario boundary. It defines `fprintf` as a macro before
  it includes the upstream file, so the upstream `DISPLAY` macro routes
  through the hook.
- Language split: only the translation units that `#include` an upstream test
  source are C, because those sources are not valid C++ (implicit `void*`
  conversions, and whatever C-only constructs upstream may add later). Those
  TUs stay as thin as possible. The recording machinery
  (`scenario_record.cc`) and the scenario tables/banner parsing live in C++
  files behind a plain C interface. Nothing may throw across that boundary.
  An exception that unwinds through upstream C frames is undefined behavior,
  so every entry point is `noexcept`.
- **Resume points.** The glue includes `glue/fuzzer_split.c` and
  `glue/zstreamtest_split.c` instead of the files in `upstream/`.
  `tools/gen_split_sources.py` generates them from the pristine upstream
  files. The only change is a call to `sr_resume_point()` in front of each
  scenario banner of `basicUnitTests`, on the same line, so upstream line
  numbers stay valid. The checks are not changed. The generated files are
  checked in, and the configure step stops when they no longer match
  `upstream/` (re-run the generator after an upstream change).
- **Checkpoints.** The function runs in a forked child that streams its
  progress to the parent through a pipe. At each resume point the child
  forks again: the parent stays as a checkpoint of the state before the
  scenario, and its child runs the scenario. When the run ends inside a
  scenario for any reason (a failed check, a non-zero return through
  `goto _output_error`, an `assert`, a crash, or the scenario's time limit),
  the checkpoint records the failure and continues after that scenario. A
  failed check still ends its scenario at once, as upstream does, and no
  scenario runs twice.
- The runner computes the timeout of the current invocation from
  `manifest.json` and exports it as `HARVEST_TEST_SOFT_TIMEOUT_SECS`. Each
  scenario also has its own time limit, derived from its time on the C
  reference (`tools/scenario_times.py`), so a slow or hung scenario fails
  alone. `manifest.json` groups each monolith and its scenario reads into one
  `suite`-mode process.

Verdicts: a scenario passes when the run reaches the next resume point (or
the function returns 0 after it). It fails when the run ends inside it, also
when the function returns non-zero. Scenarios that never started are reported
as **failures, not skips**. Skipped tests leave the denominator, which would
let an early crash score better than a late one.

Scenarios are not fully independent: a few read a buffer or a context that
an earlier scenario produced. The checkpoint continues with the state from
before the failed scenario, so such a dependent scenario fails too.

### Deliberately not ported

- Scenarios 206 and 207 of `fuzzer.c` `basicUnitTests` ("testing
  FSE_normalizeCount() PR#1255" and "testing FSE_writeNCount() PR#2779").
  They call the internal functions `FSE_normalizeCount` and
  `FSE_writeNCount` of `lib/common/fse.h`, which the library does not export
  (see Exported symbols). Upstream builds `fuzzer` from the library sources;
  its build against the shared library (`tests/Makefile`, target `dll`) has
  the note "broken : requires symbols unavailable from dynamic library". The
  public API reaches the FSE coder in every compression. The other 203
  scenarios of `basicUnitTests` stay. `basicUnitTests` runs as a whole, so
  `glue/glue_fuzzer.c` gives the two calls local functions that do nothing,
  and `glue/scenario_list.h` does not list the two scenarios.
- `bigdict.c` — streaming compression and decompression of 11 GB of generated data in 1 GB steps with a 2 GiB window (`windowLog` 31), using 1 GiB and 2 GiB buffers; it needs about 7.9 GB of memory on the C reference, over the benchmark's 5 GB limit. The file stays in `upstream/cli/tests/` as a dictionary training sample of `playTests.sh`.
- `largeDictionary.c` — the same program as `bigdict.c` except for its error cleanup; about 7.9 GB of memory on the C reference, over the 5 GB limit. The file stays in `upstream/cli/tests/` as a training sample.
- `legacy.c` — its embedded test input is a single concatenated stream that
  starts with a v0.4.3 frame. The library build is `ZSTD_LEGACY_SUPPORT=5`
  (v0.5+ only), which rejects that frame with "Unknown frame descriptor",
  and the stream cannot be subset without changes to the upstream file.
  This becomes portable if the library contract ever changes to
  `ZSTD_LEGACY_SUPPORT=4`.
- `decodecorpus.c` as a library test (`-t`) — statically embeds the library
  sources (`#include "compress/zstd_compress.c"`). It would test its own
  embedded copy of upstream C rather than the shared library under test. It
  is a test helper of the executable tests.
- `fuzz/` + `regression/` — libFuzzer harnesses with a different execution
  model.
- `fullbench.c`, `paramgrill.c`, `*speed*.py` — performance benchmarks
  (policy excludes perf tests).
- `poolTests.c` — thread-pool only. The library under test is
  single-threaded.
- `checkTag.c`, `check_size.py`, `libzstd_builds.sh`, `versions` scripts —
  release and build infrastructure.
- `roundTripCrash.c` — libFuzzer-corpus companion tool (file-at-a-time crash
  reproducer).

Not ported from the CLI tests:

- Upstream's `make test` runs `playTests.sh --test-large-data` (`tests/Makefile:81`); `make check` runs it without. Of the large-data part (lines 1751-1925), these blocks are not ported:
  - Lines 1760-1776 (`--adapt`, `--rsyncable`) and 1870-1884 (zstdmt round trips): multi-threaded only; they skip themselves on this build.
  - Lines 1854-1857: round trips of 3.7-5 GB streams and a 4.1 GB file.
- `playTests.sh` `-b` lines (319-320, 1294-1317, 1676-1677): every `-b` run exits 1 on this single-threaded C build ("ZSTD_CCtx_setParameter(ctx, ZSTD_c_nbWorkers, ...) Unsupported parameter"); upstream's `make zstd-nomt` build fails the same way.
- `playTests.sh` sudo sections (692-720): need root (`DEVNULLRIGHTS`, `READFROMBLOCKDEVICE`).
- `playTests.sh` gzip, xz/lzma and lz4 sections (1326-1465): the formats are off in this build.
- `playTests.sh` zstdmt sections (1550-1598): need a multi-threaded build (on this build they only print a skip note).
- `playTests.sh` terminal block (255-260): needs a terminal on stdin and stdout; it stays in its section and skips itself.
- `cli-tests/compression/levels.sh`: `zstd --max` needs about 8.4 GB of memory.
- `cli-tests/compression/window-resize.sh`: writes a 1 GB file and needs 1.1 GB of memory.
- `cli-tests/compression/adapt.sh`: `--adapt` depends on timing and needs a multi-threaded build (it fails on the single-threaded C build).
- `cli-tests/compression/multi-threaded.sh`: on the single-threaded C build the script exits 0, but its `.stderr.exact` expects "Warning : decompression does not support multi-threading", which this build never prints, so it fails on the C reference.
- `cli-tests/compression/gzip-compat.sh`: with gzip off its guard fails and the whole body is skipped, so it asserts nothing; `compression/format.sh` and `compression/basic.sh` run only their zstd parts.
- `tests/gzip/`: GNU gzip's test scripts with `zstd` as `gzip`; the gzip format is off, and no upstream target runs them.
- `test-zstd-versions.py`, `test-variants.sh`, `libzstd_builds.sh`: other zstd versions (network) and build-variant checks.
- `tests/Makefile` `test-lz4`: zstd as `lz4`/`unlz4` against the lz4 tool; the lz4 format is off.
- `tests/Makefile` `test-valgrind`: runs the programs under valgrind.
- `tests/Makefile` `test-zstd32`, `test-zstd-nolegacy`, `test-zstd-dll`: `playTests.sh` on other builds of the program (32-bit, without legacy formats, dynamically linked with an extended library).
- `test-license.py`: checks the license headers of the source files.
- `automated_benchmarking.py`: performance comparison of open pull requests (network).
- The `readelf` executable-stack check in `playTests.sh` (329-334) is kept: it holds for any Linux executable and skips itself without `readelf`.

Host tools the executable tests use: `sh`, coreutils (`md5sum`, `cmp`,
`stat`, `dd`, `split`, ...), `diff`, `grep`, `tar`, `mkfifo`, `less`
(`zstdless`), and `readelf` if present.

### Test license

zstd, including `tests/` and `programs/`, is dual-licensed **BSD-3-Clause OR
GPL-2.0** at the user's option (see `gtest_suite/upstream/LICENSE`). These
copies are used under the BSD license.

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
      -DTEST_LIB_PATH=$(pwd)/c_build/libzstd.so \
      -DTEST_BIN_PATH=$(pwd)/c_build/zstd -DTEST_BIN_NAME=zstd
cmake --build gtest_build -j
LD_LIBRARY_PATH=$(pwd)/c_build ./gtest_build/harvest_gtest

# Through the repository runner (manifest-aware):
harvest-bench run --suite gtest_suite --lib <path-to-your-libzstd.so> \
      --bin <path-to-your-zstd>
```

A bare run (or a `--gtest_filter` that crosses monolith boundaries)
re-records each unit-test monolith once. Expect tens of seconds for the
recording tests. Filter one whole suite at a time for interactive debugging.
