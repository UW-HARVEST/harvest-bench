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

`test_case/` has about 269,000 lines of C code (453,100 with headers; blank lines and comments not
counted, `cloc`): 281 compiled sources plus the files they include. The program has one dimension, the
executable `php` (no library artifact).

The full PHP 8.4.27 release has 1,379,758 lines of C by the same count, so `test_case/` keeps about
one third of them. `--disable-all` leaves the nine extensions above, which every PHP build has. It turns
off the 18 extensions that upstream enables by default: ctype, dom, fileinfo, filter, iconv, libxml,
opcache, PDO, pdo_sqlite, phar, posix, session, SimpleXML, sqlite3, tokenizer, xml, xmlreader and
xmlwriter. Extensions that are off by default, such as mbstring and gd, are not here either. The largest
parts that are not here are `ext/dom` (409,000 lines), `ext/opcache` with its JIT (76,000), `ext/mbstring`
(73,000), the PCRE2 JIT (41,000) and `ext/gd` (39,000). The other server interfaces (`cgi`, `fpm`,
`phpdbg`, ...) and the Windows code are also not here.

PHP still has code for specific CPUs: SIMD versions of some string, base64, CRC32 and hash functions,
inline assembly in the Zend engine, and the assembly files for the context switch of fibers.

The line count includes two parts that this build does not use. `ext/date/lib/timezonedb.h` holds the
time zone database in two formats, and the build compiles only one: the other is 45,053 lines.
`Zend/Optimizer/` (20,086 lines) is compiled, but apart from its startup and shutdown functions only
opcache calls it, and opcache is not here.

## Source Files

Every file under `test_case/` is **verbatim** PHP 8.4.27, except the three PCRE2 JIT files (see
Adaptations). The files that are not upstream:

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
`--disable-all --disable-cgi --disable-phpdbg --without-pear --without-pcre-jit`. The CMake build
matches the stock build: the same functions, classes, constants, ini defaults and exported symbols.

## Adaptations

| Change | Why |
|---|---|
| PCRE JIT off (`--without-pcre-jit`) | The JIT writes machine code for the CPU at run time; without it PCRE2 interprets every pattern, with the same results. `ext/pcre/pcre2lib/sljit/`, the JIT-only headers `pcre2_jit_simd_inc.h` and `pcre2_jit_neon_inc.h`, and the `Zend/asm/` files for CPUs and formats other than x86_64 and aarch64 ELF are deleted: the build does not use them. Tests that need the JIT skip and are not in the list. |
| PCRE2 JIT sources reduced to the stubs that the non-JIT build compiles | `pcre2_jit_compile.c`, `pcre2_jit_match.c` and `pcre2_jit_misc.c` keep only the upstream text outside `SUPPORT_JIT` (license header, the API functions that return an error, the includes): the preprocessed source is the same as that of the upstream files with JIT off. `pcre2_printint.c`, which only a disabled debug block includes, is deleted. |

## Tests: `gtest_suite/`

One gtest case per upstream `.phpt` file: `Upstream/Phpt_Test.Run/<path with _>`, **11,073 tests**.
`upstream/` has the `.phpt` files and their support files byte for byte as upstream, with the same
relative layout (15 MB, apparent size).

`tests.cc` is a C++ implementation of the `run-tests.php` semantics, independent of the `php` under test:
sections `FILE`, `EXPECT`, `EXPECTF` (all wildcards `%s %S %a %A %w %i %d %x %f %c %e %0`, `%r..%r`),
`INI` (with the `run-tests.php` overwrite list), `ARGS`, `ENV`, `STDIN`, `SKIPIF`, `CLEAN`. No
listed test has an `XFAIL` section. On the reference build, `tests.cc` gives the same verdict as
`run-tests.php` for every listed test.
The command runs as `php -d ... file 2>&1` with the PHP source root as working directory, as upstream.
A scratch copy of the test directories that a process needs is made in `HARVEST_TEST_TMPDIR`, so the
tests, which write files next to themselves, never touch `upstream/`. A test whose `SKIPIF` says skip
counts as a failure (the suite lists only tests that run on this build).

The suite must run as a user that is not root: as root, 30 listed tests that check file
permissions skip (root can read and write every file), so as root `harvest_gtest` exits with an
error without running or listing a test.

`ext/standard/tests/file/bug81145.phpt` copies a file larger than 4 GB and needs about 8.5 GB of
free disk in the scratch directory. Its `SKIPIF` skips when less than 0x220000000 bytes are free,
which counts as a failure: on a host with less free disk this test fails for the C build and a
translation alike.

Other listed tests skip, and so fail for the C build and a translation alike, on a host without:

- more than 4.1 GB of free disk in the scratch directory (`ext/standard/tests/file/ftruncate_bug76422.phpt`);
- the `C.UTF-8` locale (`ext/pcre/tests/bug76850.phpt`: `php` sets `LC_CTYPE` to it, and the test
  skips in the `C` locale);
- `/bin/cat` (3 tests), `/proc/self/fd` (3 tests), `/etc/services` (3 tests), `/etc/protocols` (2 tests);
- the programs `ps` (`ext/standard/tests/general_functions/proc_nice_basic.phpt`) and `locale`
  (`ext/standard/tests/strings/setlocale_variation2.phpt`).

`manifest.json`: 216 `suite` invocations, each a name-prefix group of at most 296 tests (one process
per group, since 11,073 processes would each copy a test tree).

Time limits:

- Each test has its own limit: its `php` time on the C build (third column of `tests.txt`, the
  maximum of three runs as a non-root user) times the manifest's `default_factor`, at least 2 s.
  It covers the `SKIPIF`, `FILE` and `CLEAN` runs; `CLEAN` always gets at least 2 s.
- A group's budget is not a measured time: it is the sum of its tests' limits (plus a small margin)
  divided by `default_factor`, so a slow or hung test fails alone and does not use up the time of
  the others. As with `harvest_bin.h`, no test runs past the group's timeout less 1 s.

### Excluded (`excluded.txt`, 93 of the 11,166 candidates)

- 85 tests that need the network or a socket peer;
- 4 tests that exhaust memory on purpose;
- 1 test that was observed to be flaky: it compares the access time of a directory;
- 1 test that skips when a file system of the host is mounted with `noatime` (it reads the
  output of `mount`);
- 2 tests that use `%r` regex with PCRE-only syntax that `std::regex` cannot run.

Other upstream tests that are not in `tests.candidates.txt`: tests with a section that `tests.cc` does
not support (`EXPECTREGEX`, `FILE_EXTERNAL`, `EXPECT_EXTERNAL`, `EXPECTHEADERS`, `{MAIL:}` in `INI`),
CGI-only tests, tests of extensions not built, tests that skip on this build, and tests that depend on
the machine (installed locales, a pseudo-terminal, `FLAKY`).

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
