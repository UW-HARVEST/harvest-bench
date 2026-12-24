# PHP 8.5 Test Case with a Large Extension Set

## Source

- **Project**: [PHP](https://www.php.net/), the command-line interpreter
- **Version**: 8.5.14, from `https://www.php.net/distributions/php-8.5.14.tar.xz`
  (SHA-256 `1aa2b57cb65747377cb76c54c21780b6fb5b1906af431f8e2812e5ab3435e17e`)
- **License**: PHP License 3.01 (`test_case/LICENSE`). The Zend engine is under the Zend Engine
  License (`Zend/LICENSE`). Bundled libraries have their own licenses: lexbor (Apache 2.0,
  `ext/lexbor/LICENSE` and `NOTICE`), uriparser (BSD, `ext/uri/uriparser/COPYING.BSD-3-Clause` and
  the two `COPYING` files), libmbfl and libbcmath (LGPL 2.1), timelib (MIT), libavifinfo (BSD),
  the context switch code from Boost (`Zend/asm/LICENSE`), TSRM (`TSRM/LICENSE`).
  `README.REDIST.BINS` has the terms of PCRE2 and of the other included code.

`tests/php` is another test case: PHP 8.4 with a small extension set.

## What This Tests

The `php` executable with the extensions Core, bcmath, calendar, ctype, date, dom, exif, filter,
hash, json, lexbor, libxml, mbstring, pcre, random, Reflection, session, SimpleXML, SPL, standard,
tokenizer, uri, xml, xmlreader and xmlwriter. This is the Zend engine (compiler, VM, GC, object
model), the string, array, file and math functions, dates, regular expressions (bundled PCRE2),
hashing, the SPL data structures, XML and HTML5 documents, CSS selectors, multibyte strings in about
80 encodings, URLs and URIs, decimal arithmetic, image metadata and sessions.

`test_case/` has 1,236,260 lines of C code (710,490 in `.c` files, 525,770 in headers; blank lines
and comments not counted, `cloc`): 631 compiled sources plus the files that they include. The program
has one dimension, the executable `php` (no library artifact). It has one external library, libxml2.

About half of the lines are tables. The two largest files have 41% of all lines:

| File | Lines | Size | Content |
|---|---:|---:|---|
| `ext/lexbor/lexbor/encoding/multi.c` | 298,236 | 10.4 MB | Maps between Unicode and the East Asian encodings Big5, EUC-KR, GB18030, JIS X 0208 and JIS X 0212, for HTML documents. One value on each line, about half of them "no character". |
| `ext/lexbor/lexbor/unicode/res.h` | 206,508 | 6.3 MB | Unicode normalization and IDNA (international host names), for `Uri\WhatWg\Url`. 188,627 lines are maps from a code point to an entry, one on each line. |

The upstream tests read very few entries of these two tables: 7 of `multi.c` and 105 of `res.h`. So
a wrong value in them is in most cases not found by this suite (mbstring has its own tables, and
its tests compare them with the mapping files of `ext/mbstring/tests/data/`).

## Source Files

Every file under `test_case/` is a **verbatim** PHP 8.5.14 file at its upstream path, except the
three PCRE2 JIT files (see Adaptations). The files that are not upstream:

- `CMakeLists.txt`: builds `php` with one object library for each directory with one set of include
  directories and flags. The sources and flags are those of the upstream build. Flags:
  `-O2 -fno-common -ffp-contract=off -fvisibility=hidden -DNDEBUG`, and `-fwrapv` for timelib.
- `main/php_config.h`: the result of upstream `./configure` on Linux x86_64 with GCC, with three
  changes (see Adaptations).
- `main/internal_functions_cli.c`: the generated list of the extensions, without opcache.
- `main/build-defs.h`, `Zend/zend_config.h`, `ext/date/lib/timelib_config.h` and
  `ext/mbstring/libmbfl/config.h`: files that upstream writes at configure time, written out once.

Configure line of the upstream build that is the reference:

```sh
../src/configure CC="gcc -std=gnu17" \
  --disable-all --disable-cgi --disable-phpdbg --without-pear --without-pcre-jit \
  --disable-opcache-jit --disable-huge-code-pages --with-libxml --enable-dom --enable-simplexml \
  --enable-xml --enable-xmlreader --enable-xmlwriter --enable-mbstring --disable-mbregex \
  --enable-bcmath --enable-ctype --enable-tokenizer --enable-calendar --enable-exif \
  --enable-filter --enable-session
```

PHP 8.5 always builds uri and lexbor. The CMake build matches the upstream build, apart from opcache:
the same sources, functions, classes, constants, ini defaults and exported symbols. 613 of the 631
object files are identical (GCC 15.2, x86_64). The other 18 differ only because of the changed
generated files and the build date that `main/main.c` contains.

`tools/make_test_case.py` makes `test_case/` from the release tarball and a finished upstream build.
`--check` compares `test_case/` with a new copy, and `--check-objects` compares the object files:

```sh
mkdir work && cd work && tar xf php-8.5.14.tar.xz && mv php-8.5.14 src && mkdir build && cd build
../src/configure ...            # the line above
make > make.log 2>&1
cd <harvest-bench>/tests/php-large
python3 tools/make_test_case.py --tarball <work>/php-8.5.14.tar.xz --build <work>/build --check
```

`--check-objects` needs a CMake build that has the list of its compile commands:

```sh
cmake -S test_case -B <work>/cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build <work>/cmake -j8
python3 tools/make_test_case.py --tarball <work>/php-8.5.14.tar.xz --build <work>/build \
  --check-objects <work>/cmake
```

### What is not here

The full release has 1,664,651 lines of C by the same count. Not here:

- the extensions that the configuration does not build (316,202 lines), the largest are opcache with
  its JIT compiler (78,978), gd (38,894), fileinfo (20,141), soap (15,814), mysqlnd (15,713), intl
  (14,957 and C++ code) and phar (14,214);
- the JIT compiler of PCRE2: 53,767 lines, the difference between `ext/pcre/pcre2lib/` of the release
  and the one here. These are `sljit/`, the JIT parts of the `pcre2_jit_*` files, and
  `pcre2_printint.c` (debug output that this build does not compile);
- the other SAPIs (35,123): fpm, phpdbg, cgi, litespeed, apache2handler, embed, fuzzer;
- files for Windows (`win32/`, 5,382), and files of the built parts that no source includes on Linux;
- mbregex, the part of mbstring that needs the library Oniguruma;
- the inputs and scripts of generated sources: `Zend/zend_vm_def.h` and `zend_vm_gen.php` (the VM),
  `*.y` (Bison), `*.l` and `*.re` (re2c), `*.stub.php` (`*_arginfo.h`), `ext/mbstring/ucgendat/`. The
  generated files are here, as in the release.

### Lines that the build does not compile

Verbatim files contain code for other configurations. The largest blocks:

- 51,256 lines of `Zend/zend_vm_execute.h`: a second copy of the virtual machine that uses tail
  calls. Upstream uses it only with a compiler that has the calling convention `preserve_none`, when
  global register variables are not available. `main/php_config.h` does not define
  `HAVE_PRESERVE_NONE`, so no compiler compiles this copy here. GCC compiles the "hybrid" machine, and
  Clang the "call" machine.
- 45,049 lines of `ext/date/lib/timezonedb.h`: a second copy of the time zone database in the larger
  "fat" format. `parse_tz.c` selects the "slim" copy.

`Zend/Optimizer/` (20,132 lines) is compiled and linked, as upstream does, but only opcache calls its
passes, so nearly no code of it runs. `main/main.c` includes `ext/opcache/ZendAccelerator.h`, so
three headers of opcache (372 lines) are here.

## Adaptations

| Change | Why |
|---|---|
| No opcache | From PHP 8.5, opcache is always built in. It needs shared memory, file locks and, for its JIT compiler, machine code that it writes at run time, and it is off by default in the command-line interpreter. Two lines of the generated `main/internal_functions_cli.c` are removed: the include of `zend_accelerator_module.h` and the entry `phpext_opcache_ptr`. No upstream file changes. The functions `opcache_*` and the ini settings `opcache.*` do not exist, and the module is not in `php -m`. |
| PCRE JIT off (`--without-pcre-jit`) | The JIT writes machine code for the CPU at run time; without it PCRE2 interprets every pattern, with the same results. The files that only the JIT uses are not here. |
| PCRE2 JIT sources reduced to the stubs that the non-JIT build compiles | `pcre2_jit_compile.c`, `pcre2_jit_match.c` and `pcre2_jit_misc.c` keep only the upstream text outside `SUPPORT_JIT` (license header, the API functions that return an error, the includes): the object file is the same as that of the upstream files with JIT off. |
| `main/php_config.h`: `PHP_UNAME` and `PHP_BUILD_SYSTEM` are `"Linux"` | They have the name of the build machine. |
| `main/php_config.h`: `HAVE_MEMSET_EXPLICIT` not defined | Only glibc 2.43 and later has `memset_explicit()`. Without the macro PHP uses `explicit_bzero()`, and the build needs glibc 2.38, as `tests/php` does. |
| `main/php_config.h`: `HAVE_GCC_GLOBAL_REGS` not defined for Clang | Upstream `configure` finds the same with Clang, which does not have global register variables. So Clang can compile the sources. The reference compiler is GCC. |
| `-fmacro-prefix-map` | `__FILE__` is a path relative to `test_case/`, not a path of the host. |
| x86_64 only | `main/php_config.h` has the results of `configure` for this CPU, and `Zend/asm/` has the context switch of fibers for it. The CMake build stops on another CPU. A build for aarch64 was not made. |

### libxml2

dom, libxml, SimpleXML, xml, xmlreader and xmlwriter use libxml2, which PHP does not bundle. The build
links the library of the system (`find_package(LibXml2)`). PHP 8.5 needs libxml2 2.9.4 or later.

The lists of this suite were made with libxml2 **2.15.2**. With another version, some tests can fail
for the C build and a translation alike: libxml2 changed the text of error messages, some serialized
output and some defaults between versions, and tests with a variant for each version skip by
`LIBXML_VERSION`. A translation must be compared with a C build that uses the same libxml2.

### Exported symbols

`php` exports 4,497 symbols: the functions and variables with default visibility (`PHPAPI`,
`ZEND_API` and the public functions of the bundled libraries), because upstream links with
`-export-dynamic` for extensions that are loaded at run time. Four of the names are copies of
libxml2 variables that the linker puts into the executable: `xmlFree`, `xmlMalloc`,
`xmlParserVersion` and `xmlStringText`. No test of the suite loads an extension.

## Tests: `gtest_suite/`

One gtest case per upstream `.phpt` file: `Upstream/Phpt_Test.Run/<path with _>`, **14,458 tests**.
(If two paths give the same name, the second name ends in `_2`.)

`upstream/` has the complete test directories of the release for the program, byte for byte and with
the same relative layout (30 MB, apparent size): `Zend/tests`, `tests` and `ext/<name>/tests` of every
extension of the program (lexbor has none). All their .phpt files are candidates. Every candidate is in
`tests.txt` (scored) or in `excluded.txt` (with the reason).

| Directory | Scored | Candidates |
|---|---:|---:|
| `Zend/tests` | 5,302 | 5,440 |
| `ext/standard/tests` | 3,225 | 3,951 |
| `ext/dom/tests` | 901 | 922 |
| `ext/spl/tests` | 796 | 803 |
| `tests` | 759 | 898 |
| `ext/date/tests` | 697 | 710 |
| `ext/reflection/tests` | 536 | 544 |
| `ext/mbstring/tests` | 359 | 453 |
| `ext/uri/tests` | 329 | 335 |
| `ext/session/tests` | 252 | 277 |
| `ext/bcmath/tests` | 169 | 170 |
| `ext/simplexml/tests` | 166 | 168 |
| `ext/pcre/tests` | 163 | 175 |
| `ext/filter/tests` | 107 | 130 |
| `ext/exif/tests` | 106 | 106 |
| `ext/json/tests` | 95 | 97 |
| `ext/hash/tests` | 78 | 86 |
| `ext/random/tests` | 69 | 70 |
| `ext/xml/tests` | 62 | 73 |
| `ext/xmlreader/tests` | 61 | 63 |
| `ext/tokenizer/tests` | 54 | 54 |
| `ext/xmlwriter/tests` | 52 | 52 |
| `ext/ctype/tests` | 48 | 49 |
| `ext/calendar/tests` | 48 | 54 |
| `ext/libxml/tests` | 24 | 32 |
| **Total** | **14,458** | **15,712** |

Not candidates: the tests of extensions that the program does not have (also `ext/opcache/tests`), and
`sapi/cli/tests` (124 tests, as in `tests/php`): half of them start the web server of `php`,
and the others test command-line options and the process.

`tests.cc` is a C++ implementation of the `run-tests.php` semantics of PHP 8.5.14, independent of the
`php` under test: sections `FILE`, `FILEEOF`, `EXPECT`, `EXPECTF` (all wildcards
`%s %S %a %A %w %i %d %x %f %c %e %0`, `%r..%r`), `EXPECTREGEX`, the `_EXTERNAL` form of these
sections (the text is in another file), `INI` (with the `run-tests.php` overwrite list, `{PWD}`,
`{TMP}` and `{MAIL:}`), `ARGS`, `ENV`, `STDIN`, `SKIPIF`, `CLEAN`. On the C build, `run-tests.php`
gives "PASSED" for every listed test. As in `run-tests.php`:

- the command runs as `php -n -d ... -f file 2>&1` with the PHP source root as working directory;
- if a signal ends `php`, a line `Termsig=<number>` is added to the output. So a crash after the
  correct output fails the test. A few tests expect such a line (`php` ends itself with SIGKILL at
  the hard memory limit);
- a test fails if its `CLEAN` part writes output, or its `SKIPIF` part writes something other than
  `skip` or `info`.

Differences: a test whose `SKIPIF` says skip counts as a failure (the suite lists only tests that
run on this build), a failed test does not run a second time, and `EXTENSIONS` is not read (the
program has the extensions of every listed test). The patterns of `%r..%r` and `EXPECTREGEX` are
PCRE patterns; `tests.cc` rewrites them for `std::regex`, in a child process.

One check is added: before its first test, a process runs a script that prints a line, and if the
output is wrong, all its tests fail. 67 tests expect no output (or accept it), and an executable that
cannot run a script must not pass them.

A scratch copy of the test directory that a process needs is made in `HARVEST_TEST_TMPDIR`, so the
tests, which write files next to themselves, never touch `upstream/`. The tests that start `php`
again take its path from the environment variable `TEST_PHP_EXECUTABLE`. A system call trace shows
that no scored test starts another `php`, opens an Internet socket, or writes a file outside the
scratch directory.

The suite must run as a user that is not root: as root, tests that check file permissions skip (root
can read and write every file), so as root `harvest_gtest` exits with an error without running or
listing a test.

Time limits:

- Each test has its own limit: its `php` time on the C build (third column of `tests.txt`, the
  maximum of three runs as a non-root user) times the manifest's `default_factor`, at least 2 s.
  It covers the `SKIPIF`, `FILE` and `CLEAN` runs; `CLEAN` always gets at least 2 s.
- `manifest.json` has 293 `suite` invocations, each a name-prefix group of at most 300 tests (one
  process per group, since one process per test would copy a test directory each time).
- A group's budget is not a measured time: it is the sum of its tests' limits (plus a small margin)
  divided by `default_factor`, so a slow or hung test fails alone and does not use up the time of
  the others. As with `harvest_bin.h`, no test runs past the group's timeout less 1 s.

### Host requirements

- Disk: `ext/standard/tests/file/bug81145.phpt` copies a file larger than 4 GB and needs about 8.5 GB
  of free disk in the scratch directory. Its `SKIPIF` skips when less than 0x220000000 bytes are
  free. `ext/standard/tests/file/ftruncate_bug76422.phpt` skips with less than 4.1 GB of free disk.
- Open files: a limit of 1,024 (`ulimit -n`) is enough. With 256, `php_fd_wrapper_04.phpt` of
  `ext/standard/tests/file` fails, because it names the file descriptor 1023.
- Memory: no `php` process of the suite uses more than 0.6 GB.
- The `C.UTF-8` locale (4 tests, for example `ext/pcre/tests/bug76850.phpt`). No scored test needs
  another locale.
- `/bin/sh`, `/bin/cat`, `/bin/sleep`, `tee`, `ls`, `rm`, `touch`, `tr`, `sort`, `sed`, `sleep` and
  `fallocate`, `/proc/self/fd`, and the loopback network interface `lo`
  (`net_get_interfaces_001.phpt`).

On a host without them, the tests that use them fail for the C build and a translation alike.

### Excluded (`excluded.txt`, 1,254 of the 15,712 candidates)

Tests that `run-tests.php` does not pass on the C build (1,142):

- 354 that are for Windows or another system, and 125 for 32-bit platforms;
- 190 that need `php-cgi` or `phpdbg`, other executables;
- 182 that need an extension that the program does not have (109 of them `zend_test`, the test extension
  of the engine), and 89 that need a function or a feature that it does not have (`pcntl_fork`,
  `posix_*`, the JIT compilers, Argon2, zlib);
- 85 that need mbregex;
- 27 that need a locale other than `C.UTF-8`;
- 20 variants for other versions of libxml2 or for the XML parser Expat;
- 18 that need a terminal, 17 that are online tests, 14 that upstream runs only on request
  ("resource-heavy"), and 10 for other reasons;
- 6 that upstream expects to fail (`XFAIL`), and 5 whose `SKIPIF` needs files of `sapi/cgi` or
  `ext/dl_test`.

Tests that the rules of `tools/baseline.py` remove (112):

- 89 network tests. The rule goes by the functions that a test calls: functions that open a client or
  server socket or look up a host name (`fsockopen()`, `stream_socket_server()`,
  `gethostbyname()`, `dns_get_record()`, ...), or the web server of `php`. 11 of these tests open no
  socket on the C build. 24 others also do not pass on the C build, because their helper files are not
  in `upstream/`: 17 need `ext/openssl/tests/ServerClientTestCase.inc`, and 7 need helpers of
  `sapi/cli/tests`. Tests with a local socket pair (`stream_socket_pair()`) are scored;
- 8 that depend on the locales of the host: 6 run `locale -a`, 2 need a locale such as `en_US.UTF-8`;
- 5 that read `/etc/services` or `/etc/protocols`, and 1 that runs `ps`;
- 2 that depend on when the file system updates access times;
- 1 that makes paths of a fixed length (259 to 261 characters) and fails when the path of the suite is
  long;
- 3 that write files with fixed names in `/tmp` of the host (`file/bug39367`, `mail/mail_basic2` and
  `mail/mail_variation2` of `ext/standard/tests`), so two runs at the same time disturb each other;
- 2 that upstream marks as flaky (`FLAKY`);
- 1 whose `%r` pattern must match about 100 kB of output, more than `std::regex` can do.

No test was removed because its result changed between runs.

## Determinism

`tests.cc` runs each test in a small fixed environment, the one of `run-tests.php`, with
`LC_ALL=C` and an empty `TZ`. `tools/baseline.py` makes `tests.txt`, `excluded.txt` and the budgets in
`manifest.json` from runs of the C build:

1. `run-tests.php` of the release runs every candidate. Only the tests that it passes stay.
2. The rules in the script remove the tests that depend on the network or the host.
3. The suite runs with 8 groups at a time (a test that fails there runs again alone), and then again
   and again until all tests pass in three runs in a row. Every second run uses a copy of the
   suite in another directory with a long path.

```sh
python3 tools/baseline.py --tarball php-8.5.14.tar.xz --gtest build/gtest/harvest_gtest --work <dir>
```

(from `tests/php-large`, with the suite built against the C build in `build/gtest`, as a non-root
user; about 20 minutes and 10 GB of disk). It also checks that `upstream/` is equal to the release;
with `--write-upstream` it makes `upstream/`. With `--keep-times`, after a change of the rules that
only removes tests, it makes the three files again without step 3, with the times of `tests.txt`.

## Build and run

Requirements: Linux x86_64 (glibc 2.38 or later), GCC and a C++17 compiler, CMake, the development
files of libxml2 (`libxml2-dev`), GoogleTest 1.17.0 (fetched at configure time).

```sh
cargo build --release
./target/release/harvest-bench verify tests/php-large
./target/release/harvest-bench run --suite tests/php-large/gtest_suite --bin /abs/path/to/php
```

The program has no library, so the run takes only `--bin`. With plain CMake:

```sh
cmake -S tests/php-large/test_case -B tests/php-large/build/c -DCMAKE_BUILD_TYPE=Release
cmake --build tests/php-large/build/c -j8
cmake -S tests/php-large/gtest_suite -B tests/php-large/build/gtest -DCMAKE_BUILD_TYPE=Release \
  -DTEST_BIN_PATH="$PWD/tests/php-large/build/c/php" -DTEST_BIN_NAME=php
cmake --build tests/php-large/build/gtest -j8
mkdir -p tests/php-large/build/tmp
TMPDIR="$PWD/tests/php-large/build/tmp" ./tests/php-large/build/gtest/harvest_gtest
```

The runner gives each process a scratch directory under `build/`. A plain run makes it in `TMPDIR`
or, without this variable, in `/tmp`, which on many hosts is in memory and too small for
`bug81145.phpt`.
