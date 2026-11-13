# PHP 8.4 Test Case

## Source

- **Project**: [PHP](https://www.php.net/), the command-line interpreter
- **Version**: 8.4.27, from the php.net release tarball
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
`--disable-all --disable-cgi --disable-phpdbg --without-pear`. PHP 8.5 was not used because it
forces `uri` and `lexbor` on (about 360k more lines).

## Tests: `gtest_suite/`

One gtest case per upstream `.phpt` file: `Upstream/Phpt_Test.Run/<path with _>`, **11,053 tests**.
`upstream/` has the `.phpt` files and their support files byte for byte as upstream, with the same
relative layout (51 MB).

`tests.cc` is a C++ implementation of the `run-tests.php` semantics, independent of the `php` under test:
sections `FILE`, `EXPECT`, `EXPECTF` (all wildcards `%s %S %a %A %w %i %d %x %f %c %e %0`, `%r..%r`),
`INI` (with the `run-tests.php` overwrite list), `ARGS`, `ENV`, `STDIN`, `SKIPIF`, `CLEAN`, `XFAIL`.
The command runs as `php -d ... file 2>&1` with the PHP source root as working directory, as upstream.
A scratch copy of the test directories that a process needs is made in `HARVEST_TEST_TMPDIR`, so the
tests, which write files next to themselves, never touch `upstream/`. A test whose `SKIPIF` says skip
counts as a failure (the suite lists only tests that run on this build).

`manifest.json`: 216 `suite` invocations, each a name-prefix group of at most 296 tests (one process
per group, since 11,053 processes would each copy a test tree). Budgets are the measured seconds of the
group (sum of its tests); with `default_factor` 3 and `min_seconds` 10, every group gets at least 10 s.

### Excluded (`excluded.txt`, 91 of the 11,144 candidates)

- 85 tests that need the network or a socket peer;
- 4 tests that exhaust memory on purpose (the container may kill them);
- 2 tests that use `%r` regex with PCRE-only syntax that `std::regex` cannot run.

`EXPECTREGEX` tests are not in the list (not supported by the runner). Other upstream tests that are
not in `tests.candidates.txt`: CGI-only tests, tests of extensions not built, and tests that skip on
this build.

## Validation

- **Runner vs upstream**: PHP's own `run-tests.php` on 12,152 `.phpt` files with the stock build:
  11,190 pass, 959 skip, 3 xfail, 0 fail. The suite runner agrees with these verdicts on the stock build
  for all 11,053 tests (3 consecutive passes, 0 failures).
- **CMake build vs stock build**: `-v`, `-m`, 705 functions, classes, constants, ini defaults, exported
  symbols and 20 scripts are identical; `run-tests.php` gives the same result on the CMake build (one test
  flaked when both runs shared a port; it passes alone). The suite passes 11,053/11,053 on it.
- `harvest-bench verify tests/php`: **11,053 of 11,053 pass** on Debian trixie (aarch64, gcc 14.2,
  CMake 3.31, 6 cores in a Linux VM). 3 min 21 s in total, including the PHP build; the tests alone take
  about 106 s.
- Environment note: the scratch directory must be on a normal file system. On the virtiofs mount that
  colima uses for the repo, `std::filesystem::copy` produced unreadable (mode 0200) files and every test
  failed with "cannot copy tests: Permission denied"; the same suite on a local directory passes.
- Not done: x86_64 run of this suite (only the build configuration was merged from an x86_64 configure
  run); mutation checks of the C build; a translation of the program (C2Rust or another).
