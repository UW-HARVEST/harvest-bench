# PHP 8.4 Test Case

## Source

- **Project**: [PHP](https://www.php.net/), the command-line interpreter
- **Version**: 8.4.27, from `https://www.php.net/distributions/php-8.4.27.tar.xz`
  (SHA-256 `dcf93923b0e38e0d5252b25b796520b5a47761a08b3488b6d0b5d1115764d3f0`)
- **License**: PHP License 3.01 (`test_case/LICENSE`); the Zend engine files carry the Zend license text.

## What This Tests

The `php` executable with the extensions Core, date, hash, json, pcre, random, Reflection, SPL and
standard: the Zend engine (compiler, VM, GC, object model), the string, array, file and math functions,
dates, regular expressions (bundled PCRE2), hashing, and the SPL data structures.

`test_case/` has about 321,500 lines of C code (509,600 with headers; blank lines and comments not
counted, `tokei`): 281 compiled sources plus the files they include. The program has one dimension, the
executable `php` (no library artifact).

## Source Files

Every file under `test_case/` is **verbatim** PHP 8.4.27. The files that are not upstream:

- `CMakeLists.txt`: builds `php` from 21 object groups (Zend, main, sapi/cli, one group per extension and
  bundled library such as PCRE2, timelib, hash). Per-group include directories, definitions and options
  and the assembly files by CPU are the ones that `make -n -B` shows for the stock build. Flags:
  `-O2 -ffp-contract=off -fvisibility=hidden`.
- `main/php_config.h`: the static result of upstream `./configure`, merged from an aarch64 and an
  x86_64 run (14 lines depend on the CPU and use compiler macros).
- Generated headers and sources that upstream writes at configure/build time, written out once:
  `Zend/zend_config.h`, `ext/date/lib/timelib_config.h`, `main/build-defs.h`,
  `main/internal_functions_cli.c`.

Configure line of the stock build used as the reference:
`--disable-all --disable-cgi --disable-phpdbg --without-pear`. The CMake build matches the stock
build: the same functions, classes, constants, ini defaults and exported symbols.

## Tests: `gtest_suite/`

One gtest case per upstream `.phpt` file: `Upstream/Phpt_Test.Run/<path with _>`, **11,053 tests**.
`upstream/` has the `.phpt` files and their support files byte for byte as upstream, with the same
relative layout (51 MB).

`tests.cc` is a C++ implementation of the `run-tests.php` semantics, independent of the `php` under test:
sections `FILE`, `EXPECT`, `EXPECTF` (all wildcards `%s %S %a %A %w %i %d %x %f %c %e %0`, `%r..%r`),
`INI` (with the `run-tests.php` overwrite list), `ARGS`, `ENV`, `STDIN`, `SKIPIF`, `CLEAN`. No
listed test has an `XFAIL` section. On the reference build, `tests.cc` gives the same verdict as
`run-tests.php` for every listed test.
The command runs as `php -d ... file 2>&1` with the PHP source root as working directory, as upstream.
A scratch copy of the test directories that a process needs is made in `HARVEST_TEST_TMPDIR`, so the
tests, which write files next to themselves, never touch `upstream/`. A test whose `SKIPIF` says skip
counts as a failure (the suite lists only tests that run on this build).

`manifest.json`: 216 `suite` invocations, each a name-prefix group of at most 296 tests (one process
per group, since 11,053 processes would each copy a test tree). Budgets are the measured seconds of the
group (sum of its tests); with `default_factor` 3 and `min_seconds` 10, every group gets at least 10 s.

### Excluded (`excluded.txt`, 91 of the 11,144 candidates)

- 85 tests that need the network or a socket peer;
- 4 tests that exhaust memory on purpose;
- 2 tests that use `%r` regex with PCRE-only syntax that `std::regex` cannot run.

`EXPECTREGEX` tests are not in the list (not supported by `tests.cc`). Other upstream tests that are
not in `tests.candidates.txt`: CGI-only tests, tests of extensions not built, and tests that skip on
this build.

## Determinism

`tests.cc` runs each test in a small fixed environment, the one of `run-tests.php`, with
`LC_ALL=C` and an empty `TZ`.

## Build and run

Requirements: Linux, C/C++17 compilers, CMake, GoogleTest 1.17.0 (fetched at configure time).

```sh
cargo build --release
./target/release/harvest-bench verify tests/php
./target/release/harvest-bench run --suite tests/php/gtest_suite --bin /abs/path/to/php
```

The program has no library, so the run takes only `--bin`. With plain CMake:

```sh
cmake -S tests/php/test_case -B tests/php/build/c -DCMAKE_BUILD_TYPE=Release
cmake --build tests/php/build/c -j8
cmake -S tests/php/gtest_suite -B tests/php/build/gtest -DCMAKE_BUILD_TYPE=Release \
  -DTEST_BIN_PATH="$PWD/tests/php/build/c/php" -DTEST_BIN_NAME=php
cmake --build tests/php/build/gtest -j8
./tests/php/build/gtest/harvest_gtest
```
