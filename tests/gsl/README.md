# GSL (GNU Scientific Library) Test Case

## Source

- **Project**: [GSL](https://www.gnu.org/software/gsl/), the GNU Scientific Library
- **Version**: 2.8, from `https://ftp.gnu.org/gnu/gsl/gsl-2.8.tar.gz`
  (SHA-256 `6a99eeed15632c6354895b1dd542ed5a855c0f15d9ad1326c6fe2b2c9e423190`)
- **License**: GPL-3.0-or-later, for the library and for the ported upstream
  tests. `test_case/COPYING` is the upstream license text.

## What This Tests

A numerical library of about 1,000 C files: special functions, linear algebra,
eigensystems, FFT, random number generators and distributions, statistics,
least-squares fitting, minimization, root finding, ODEs, interpolation,
wavelets, sparse matrices, and CBLAS. Much of it is written as C preprocessor
templates (`templates_on.h` and `*_source.c` files that upstream includes
several times, once per element type), so the translator sees the same
function body in 10+ type variants.

The program has two dimensions:

- the shared library `libgsl.so`, with the CBLAS sources linked in
  (upstream builds `libgsl` and `libgslcblas` separately);
- the command-line program `gsl-histogram`.

`test_case/` has about 166,000 lines of C code (139,000 in `.c` files, 27,000
in headers; blank lines and comments not counted): 781 compiled library
sources plus the files that they include, and the two upstream command-line
programs.

## Source Files

All files under `test_case/` are **verbatim** upstream GSL 2.8 files. The
only files that are not upstream are:

- `CMakeLists.txt`: builds `libgsl.so` and the two command-line programs;
- `config.h`: the result of the upstream `./configure` run, written out once
  (see Adaptations).

The file set is exactly what the upstream build compiles into `libgsl` and
`libgslcblas` plus the files these include. A file that the upstream build
does not use is not here (tests, demos, `siman_tsp.c`, and the replacement
`memcpy`/`strdup` files in `utils/`).

`gsl-randist.c` is built too, but has no test. A manifest can declare only one
executable, and `gsl-histogram` is the one with an upstream test.

## Tests: `gtest_suite/`

### Library tests (57)

GSL has 57 upstream test programs (the `check_PROGRAMS` of the module
`Makefile.am` files: one `test` per module, plus `matrix/test_static`,
`vector/test_static`, and `complex/test_c11`). Each is one gtest case,
`GslUpstream.<module>`. The sources are in `gtest_suite/upstream/`, byte for
byte as upstream, with the same relative layout (`upstream/linalg/test_qr.c`
and so on).

- Each program is its own executable (`gsl_test_<module>`), built by
  `gtest_suite/CMakeLists.txt` from the unchanged sources, with the library
  under test linked in. The upstream programs have their own `main()` and
  share global names, so they cannot be one executable.
- `tests.cc` runs the program in a fresh scratch directory and checks that it
  exits with status 0 and prints no `FAIL:` line.
- The scoring functions of the upstream harness (`gsl_test`, `gsl_test_rel`,
  ... in `test/results.c`) are part of `libgsl` upstream. Each test program
  gets its own copy from the unchanged upstream file, so the library under
  test does not decide what passes: the executable's own definitions take
  precedence over the library's.

The programs make about 117 million assertions in total (counted with
`GSL_TEST_VERBOSE=1`, which prints a `PASS:` line for each). Every test passes
or fails as a whole program: there is no per-assertion verdict yet. The
verbose mode is not used by the suite: printing 117 million lines makes the
three largest programs (`specfunc`, `linalg`, `bspline`) 20 to 90 times
slower. The default mode prints only failures.

All the library symbols that the programs use are declared in the public
headers (`upstream/include/gsl/`). The programs use 3,592 of the 5,683
exported symbols. No test uses a library-internal function. Five programs
include a library-internal header or source file (`fft/bitreverse.c`,
`min/min.h`, `roots/roots.h`, `ode-initval*/odeiv_util.h`,
`fft/complex_internal.h`); these hold macros, or code that is compiled into
the test program itself, and they are in `upstream/` as upstream has them.

### CLI tests (13)

`GslHistogramCli.*`, in `cli_tests.cc`, run `gsl-histogram` through
`glue/harvest_bin.h` (copied unchanged from `runner/support/`).

- `UpstreamScript` is `test_gsl_histogram.sh` (copy in `upstream/`) written in
  C++: `echo 1 2 2.5 4 | gsl-histogram 1 5 4`, with the same expected output.
  It is the only CLI test that upstream has.
- The other 12 are **not upstream**. They were written for this suite from
  `gsl-histogram.c` and the histogram chapter of the manual: the usage text
  (no argument, one argument, four arguments), the default number of bins
  `(int)(xmax - xmin)`, the exclusive upper bound, values outside the range,
  reading that stops at the first non-number, empty input, `%g` output for
  fractional edges, a negative range, scientific notation, and 1,000 values.
  Each expected output is derived from that behavior, not copied from a run.

## Adaptations

| Change | Why |
|---|---|
| CMake build, `test_case/CMakeLists.txt` | Upstream uses autotools. The source list is the set of files that the autotools build compiles. The C build exports exactly the same 5,683 symbols as the upstream `libgsl.so` plus `libgslcblas.so`. |
| CBLAS linked into `libgsl.so` | A suite links one library file. |
| `-O2` for Release builds | Upstream builds with `-O2` (the autoconf default). Under CMake's Release default `-O3`, the `rng` test (`random32-bsd`, `random64-bsd`, `random32-libc5`, `random64-libc5` fail 4 assertions) and the `spmatrix` test (about 1,700 float comparisons fail) do not pass on the C build, because the compiler vectorizes or fuses the arithmetic differently. Both `CMakeLists.txt` files set `-O2`. |
| Static `config.h` | The output of upstream `./configure` on Linux (glibc, aarch64). The two CPU-dependent macros, `HAVE_GNUX86_IEEE_INTERFACE` and `HAVE_FPU_X86_SSE`, are chosen by compiler macros (`__x86_64__`, `__SSE__`), so one file serves x86_64 and aarch64. |
| `gtest_suite/upstream/include/gsl/*.h` | Copies of the 266 public headers (the suite must build without `test_case/`). They are the `gsl/` header directory that upstream builds out of symlinks; `gsl_version.h` and `gsl_types.h` are the ones in the release tarball. |

## Excluded

- `pkgconfig.test`: checks installed `pkg-config` files, not the library.
- `multifit/test_nelson.c`: a file in the upstream tree that no upstream test
  program uses.
- `doc/` (the reference manual and the 95 example programs): not copied.
- `gsl-randist` is not tested (see above).

## Determinism

No upstream test program reads the clock. Five of them call
`gsl_rng_env_setup()`, which reads `GSL_RNG_TYPE` and `GSL_RNG_SEED`; the suite
unsets both (and `GSL_TEST_VERBOSE`) and sets `LC_ALL=C`, so they use the
default generator and seed. Floating point tolerances are the upstream ones.
The CLI tests read all input from stdin and use no random numbers.

## Validation

- `harvest-bench verify tests/gsl`: 70 of 70 tests pass on the C build (57
  library, 13 CLI), on Debian trixie (aarch64, gcc 14.2, CMake 3.31, 6 cores in
  a Linux VM on an M-series Mac). The whole run, build included, took 39
  seconds on an idle machine and 66 seconds while another build was running.
  The upstream `make check` passes all of its 59 tests (57 programs,
  `test_gsl_histogram.sh`, `pkgconfig.test`) in the same environment.
- Budgets: `manifest.json` was written by `harvest-bench gen-manifest` from one
  run against the C build, and not edited. The baselines add up to 33 seconds
  for the 70 tests. The slowest are `rstat` (4.4 s), `linalg` (4.2 s),
  `multifit_nlinear` (3.5 s), and `ode_initval2` (3.1 s); 47 tests take 0.1 s
  or less. With the manifest defaults (`default_factor` 3, `min_seconds` 10),
  every test gets at least 10 seconds. The baselines come from the aarch64
  machine above, so an emulated or much slower machine may need larger
  budgets.
- Sensitivity: two seeded bugs in the C library (a wrong running-mean update in
  `statistics/mean_source.c`, and a doubled count in the first histogram bin in
  `histogram/add.c`) fail 5 and 15 tests respectively, among them CLI tests.
- x86_64: the same 70 tests pass on Debian trixie x86_64 (gcc 14.2, CMake
  3.31), built with plain CMake and run with plain GoogleTest (no runner), in 358
  seconds. That machine was an x86_64 container emulated by QEMU on the aarch64
  Mac, not native hardware, so a run on native x86_64 is still worth doing.
- Not done: a translation of the program (C2Rust or another).
