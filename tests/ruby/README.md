# Ruby 3.2 Test Case

## Source

- **Project**: [Ruby](https://www.ruby-lang.org/), the reference interpreter (CRuby, also named MRI)
- **Version**: 3.2.8, the release tarball `ruby-3.2.8.tar.gz` from
  `https://cache.ruby-lang.org/pub/ruby/3.2/ruby-3.2.8.tar.gz`
  (SHA-256 `77acdd8cfbbe1f8e573b5e6536e03c5103df989dc05fa68c70f011833c356075`)
- **License**: the Ruby license or the 2-clause BSD license, at your option (`test_case/COPYING`,
  `test_case/BSDL`). `test_case/LEGAL` lists the files under other terms. Of the files here:
  the regular expression engine Onigmo and the encodings (`reg*.c`, `enc/*.c`: BSD), `ccan/`
  (CC0, `list.h` MIT), `coroutine/` (MIT), `parse.c` (GPL with the Bison exception),
  `missing/crypt.c`, `missing/setproctitle.c`, `vsnprintf.c` and `missing/mt19937.c` (BSD),
  `missing/dtoa.c` (its own permissive notice), `st.c` and `strftime.c` (public domain), and the
  mapping tables under `enc/trans/` (Unicode terms and other permissive notices).
  RubySpec (`gtest_suite/upstream/spec/ruby/LICENSE`) and MSpec
  (`gtest_suite/upstream/spec/mspec/LICENSE`) are under the MIT license. The other upstream
  tests are under the license of Ruby.

## What This Tests

The `ruby` executable: the parser, the bytecode compiler and the virtual machine, the garbage
collector, the object model, the core classes (`String`, `Array`, `Hash`, `Integer` with big
integers, `Float`, `Rational`, `Complex`, `Range`, `Struct`, `Proc`, `Time`, ...), exceptions,
`Fiber`, `Thread` and `Ractor`, the regular expression engine, `IO`, `File`, `Dir`, `Process` and
signals, `Marshal`, `pack`, and 103 encodings with their transcoders.

The program has one dimension, the executable `ruby` (no library artifact). It is a static build:
the interpreter, all encodings and transcoders, and these extensions are linked into the
executable: `continuation`, `etc`, `fcntl`, `io/nonblock`, `io/wait`, `monitor`, `objspace`,
`pathname`, `rbconfig/sizeof`, `socket`, `stringio`, `strscan`. It has no JIT compiler, and it
needs no library other than the C library (`libc`, `libm`).

`test_case/` has 648,851 lines of C (568,664 in `.c` files, 80,187 in headers; blank lines
and comments not counted, `cloc`): the 171 `.c` files that the build compiles, the 18 `.c` files
and the headers that they include. The transcoding tables are 324,000 of these lines
(`enc/trans/*.c`), and the Unicode property and case tables 52,000 (`enc/unicode/15.0.0/`).

The count does not have the 26 generated files with the extensions `.inc`, `.rbinc` and `.dmyh`
that the `.c` files include (`vm.inc`, `insns_info.inc`, `builtin_binary.inc`, the `*.rbinc`
files, ...): 18,600 more lines of C, which `cloc` does not count as C.

## Source Files

Every file under `test_case/` is a **verbatim** Ruby 3.2.8 file at its upstream path, except:

- `CMakeLists.txt`: builds `ruby`;
- `generated/`: the 21 files that the upstream build writes into its build directory, unchanged
  (see below).

`tests/ruby/tools/make_test_case.py` makes `test_case/` from the release tarball and a finished
upstream build.

Configure line of the upstream build:

```sh
../src/configure --disable-install-doc --without-gmp --disable-yjit --disable-jit-support \
  --disable-shared --enable-load-relative --with-static-linked-ext \
  --with-ext=monitor,stringio,strscan,io/wait,io/nonblock,etc,fcntl,rbconfig/sizeof,pathname,socket,continuation,objspace \
  ac_cv_lib_z_uncompress=no ac_cv_lib_crypt_crypt=no ac_cv_header_crypt_h=no ac_cv_func_crypt_r=no \
  debugflags=-g0 CC="gcc -std=gnu17"
```

The file set has four parts.

1. **The files of the build**: the sources that the link of `ruby` uses and the files that they
   include (also the `.inc`, `.rbinc` and `.def` files), and `coroutine/amd64/Context.S`. Sources
   of the upstream build that are not here: `mjit.c` and `mjit_c.c` (they compile to nothing
   without the JIT), `debug_counter.c`, `regsyntax.c` and `dmyext.c` (the link does not use their
   objects), and the sources of the build tool `miniruby`. Code for other platforms is not here.
2. **`generated/`**: `ruby/config.h` (the result of `configure`), `verconf.h`, `encdb.h`,
   `transdb.h`, `probes.h`, `enc/encinit.c` and `ext/extinit.c` (they call the `Init` function of
   each linked encoding, transcoder and extension), one `extconf.h` for each extension,
   `builtin_binary.inc` and `rbconfig.rb`. The four files that depend on the CPU are in
   `generated/x86_64-linux/`: `ruby/config.h`, `builtin_binary.inc`, `rbconfig.rb` and
   `ext/rbconfig/sizeof/extconf.h`.
3. **The script library**: `lib/` (the whole upstream directory, 7 MB), the `lib/` directory of
   each linked extension (`ext/socket/lib/socket.rb`, ...), and `generated/x86_64-linux/rbconfig.rb`.
   The interpreter reads these files at run time (`require`).
4. **Generators and their inputs** (236 files, 9 MB). Many files of the build are the output of a
   script that is in the upstream tree. The build does not run these scripts: it uses the outputs
   that the tarball ships. The scripts and their inputs are here as a description of the
   generated files, for a reader who wants to make the tables again and not to read them:

   | Generated files | Generator | Input |
   |---|---|---|
   | `insns.inc`, `insns_info.inc`, `optinsn.inc`, `vm.inc`, `vmtc.inc` | `tool/insns2vm.rb`, `tool/ruby_vm/` | `insns.def`, `defs/opt_operand.def`, `defs/opt_insn_unif.def` |
   | `parse.c`, `parse.h` | Bison 3.8.2, `tool/id2token.rb`, `tool/ytab.sed` | `parse.y`, `defs/id.def` |
   | `id.c`, `id.h`, `known_errors.inc`, `vm_call_iseq_optimized.inc` | `tool/generic_erb.rb`, `template/*.tmpl` | `defs/id.def`, `defs/known_errors.def` |
   | `lex.c`, `enc/jis/props.h` | gperf | `defs/keywords`, `defs/lex.c.src`, `enc/jis/props.kwd` |
   | `node_name.inc`, `probes.dmyh` | `tool/node_name.rb`, `tool/gen_dummy_probes.rb` | `node.h`, `probes.d` |
   | the 17 `*.rbinc` files | `tool/mk_builtin_loader.rb` | the `*.rb` file of the same name (`array.rb`, `kernel.rb`, ...) |
   | `generated/x86_64-linux/builtin_binary.inc` | `miniruby`, `template/builtin_binary.inc.tmpl` | the same `*.rb` files and `gem_prelude.rb` |
   | `enc/trans/*.c` (21 files) | `tool/transcode-tblgen.rb` | `enc/trans/*.trans`, `enc/trans/*-tbl.rb`, `enc/trans/{CP,EMOJI,GB,JIS,ucm}/` |
   | `enc/unicode/15.0.0/name2ctype.h`, `casefold.h` | `tool/enc-unicode.rb`, `tool/enc-case-folding.rb` | the Unicode data files, which the tarball does not have |
   | `ext/socket/constdefs.{c,h}`, `ext/etc/constdefs.h` | `ext/*/mkconstants.rb` | in the script |
   | `ext/rbconfig/sizeof/sizes.c`, `limits.c` | `tool/generic_erb.rb`, `template/{sizes,limits}.c.tmpl` | `configure.ac`, `ext/rbconfig/sizeof/extconf.rb` |
   | `generated/encdb.h`, `transdb.h`, `verconf.h`, `ext/extinit.c`, `enc/encinit.c` | `tool/generic_erb.rb`, `template/*.tmpl`, `enc/make_encmake.rb` | `enc/*.c`, `enc/trans/*.trans`, `rbconfig.rb` |
   | `generated/x86_64-linux/rbconfig.rb` | `tool/mkconfig.rb` | the result of `configure` |

`builtin_binary.inc` holds the compiled bytecode of the classes and methods that Ruby defines in
Ruby (`array.rb`, `kernel.rb`, ...). Upstream makes it with `miniruby`, a first interpreter that
the build links without this file. The file is here as a generated file, so the CMake build has
one target and runs no interpreter. The bytecode has the platform name and the word size of the
CPU, and the interpreter checks them when it loads the file.

## Adaptations

| Change | Why |
|---|---|
| CMake build, `test_case/CMakeLists.txt` | Upstream uses autotools and builds `miniruby` first to generate files. The CMake build compiles the same 172 sources with the flags of `make V=1`, one object library for each set of flags. With GCC 15.2 on x86_64, every object file is the same as that of the upstream build, and the executable exports the same symbols. |
| No JIT: `--disable-jit-support`, `--disable-yjit` | MJIT writes C source and runs a C compiler at run time, and YJIT writes machine code. With `--disable-jit-support`, `config.h` has `USE_MJIT 0`: `mjit.c` and `mjit_c.c` compile to nothing and are not here. Ruby 3.2 has no `--disable-mjit` option. What stays: `mjit.h` and `yjit.h` (included, they declare empty stubs), and 119 small `static` functions `mjit_compile_invokebuiltin_for_*` in 14 `*.rbinc` files, which `tool/mk_builtin_loader.rb` writes with or without the JIT. No code calls them. |
| No GMP, zlib or libcrypt | The program must not need libraries of the host. `--without-gmp`: big integers use Ruby's own code. `ac_cv_lib_z_uncompress=no`: zlib was used only to read compressed debug sections for crash backtraces (`addr2line.c`). `ac_cv_lib_crypt_crypt=no` and the two other `crypt` settings: `String#crypt` uses Ruby's own `missing/crypt.c` (traditional DES). |
| `--enable-load-relative` | The interpreter finds its script library from the place of its executable (`<root>/bin/ruby` reads `<root>/lib/ruby/3.2.0/`) and not in `/usr/local`, where the host can have other files. |
| Extensions and encodings linked statically (`--with-static-linked-ext`, `--disable-shared`) | One executable is the whole program. Upstream loads them as shared objects at run time. |
| `CC="gcc -std=gnu17"`, in CMake `C_STANDARD 17` with GNU extensions | `config.h` holds the results of `configure` for one C standard. GCC 15 has the default `gnu23`, with which `configure` does not find `stdbool.h`. |
| `-O3 -fno-fast-math`, no `-DNDEBUG`, no debug information | Upstream's default optimisation flags. The other flags in `CMakeLists.txt` are the upstream ones except warnings. |
| `-ffp-contract=off` | The compiler does not merge a multiplication and an addition into one fused instruction, so floating-point results do not depend on the CPU. The x86_64 objects do not change. |
| `-fmacro-prefix-map` | `__FILE__` is `../src/<file>`, as in an upstream build in a directory beside the sources, and not a path of the host. |
| No run path (`-Wl,-rpath,/usr/local/lib`) | The executable must not load libraries from a directory that depends on the host. |
| GCC only | `ext/rbconfig/sizeof/sizes.c` uses the types that `configure` found for GCC (`__float80`, `_Decimal32`, ...), and `debug_counter.h` includes itself through `__FILE__`. Clang does not compile them with these files. |
| x86_64 only | `generated/x86_64-linux/` and `coroutine/amd64/Context.S` (the context switch of `Fiber`, 20 lines of assembly) are for one CPU. To add aarch64, add `generated/aarch64-linux/` and `coroutine/arm64/` from an aarch64 build, and one branch in `CMakeLists.txt`. The aarch64 build was not made. |

### Exported symbols

`ruby` exports 2,010 symbols, the same as the upstream build. Upstream compiles the
interpreter with `-fvisibility=hidden` and gives default visibility to its C API (the functions
that C extensions call, marked with `RUBY_SYMBOL_EXPORT_BEGIN` and `RUBY_FUNC_EXPORTED`: 1,688
names start with `rb_` or `ruby_`). The link uses `-rdynamic`, so that extensions that the
interpreter loads at run time find these functions in the executable. The encodings and the
linked extensions are compiled without `-fvisibility=hidden`, so all their global symbols are in
the count too. No test of the suite loads a C extension.

## Tests: `gtest_suite/`

**34,889 test cases** from three upstream test suites:

| Upstream suite | Files | Scored unit | Cases |
|---|---:|---|---:|
| RubySpec, `spec/ruby/core` and `spec/ruby/language`, run by MSpec | 1,925 | one example (`it`) | 24,417 |
| `test/ruby`, run by Test::Unit | 134 | one test method | 6,619 |
| `bootstraptest` | 34 | one assertion | 1,794 |
| one case for each RubySpec and Test::Unit file | | | 2,059 |

`upstream/` has the upstream files unchanged (33 MB): `spec/ruby/{core,language,shared,fixtures}`
and `spec/mspec/lib` (RubySpec and its runner MSpec), `test/ruby`, `test/runner.rb`,
`test/excludes`, `test/lib`, `tool/lib` and `tool/test` (the upstream tests and the Test::Unit of
the Ruby tree), `bootstraptest`, and `lib` with the script library (upstream `lib/` and the
`lib/` files of the linked extensions), so the suite does not depend on `test_case/`.
`upstream/arch/x86_64-linux/rbconfig.rb` is the `rbconfig.rb` of the C build.
`glue/harvest_bin.h` is an unchanged copy of `runner/support/harvest_bin.h`, which runs the
executable.

### The run environment

For each process, `tests.cc` makes a scratch directory with the layout of an installation:
`bin/ruby` (a link to the executable under test) and `lib/ruby/3.2.0/` (links to `upstream/lib`
and `rbconfig.rb`). The interpreter finds the script library from the place of its executable.
Each run has a new working directory, `HOME` and `TMPDIR` in the scratch directory, `TZ=UTC`,
`LC_ALL=C.UTF-8` (the upstream tests expect UTF-8 as the encoding of the locale) and
`RUBYOPT=--disable-gems` (RubyGems reads directories of the host and the home directory; the
upstream test runs of the interpreter use the same option).

More than 1,000 tests start `ruby` again. `bin/` is at the front of `PATH`, and the variables `RUBY`
and `RUBY_EXE`, from which the upstream test helpers take the interpreter, name `bin/ruby`. So
these tests start the executable under test and not a `ruby` of the host. A system call trace
of the whole suite on a host with another Ruby in `/usr/bin` shows no start of that one.

### RubySpec and Test::Unit: tests that the interpreter under test runs

These two suites are Ruby programs. As upstream does, the interpreter under test runs the test
framework and the tests. A file runs in one process. A probe (`glue/mspec_probe.rb`,
`glue/testunit_probe.rb`, with `glue/record.rb`) loads the framework and writes a record to a
file while the tests run: a start record when an example or a test method starts, and an end
record with its result. The probe takes the result from the framework's events for that one
item. For RubySpec an example passes when its body, its `before` and `after` blocks and its mock
checks raise nothing.

- `Upstream/RubySpec.Passes/<dir>__<file>__<description>` and
  `Upstream/RubyTest.Passes/<dir>__<file>__<Class_method>`: passes when the record has one start
  record of the item, then one end record with the pass flag. An item that fails, is skipped, has
  no record, or has more than one, fails. The verdict does not use the summary or the exit status
  of the framework.
- `Upstream/RubySpecFile.Run/<dir>__<file>` and `Upstream/RubyTestFile.Run/<dir>__<file>`: passes
  when the first process of the file loads the test framework, starts an item, and comes to its
  end (its last record), no signal ends it, and no exception is raised outside of an example.

Only the listed items run: the probe gets them as a selection. A RubySpec example is identified
by its file, its full description and, because 66 files have examples with the same description,
its number among the examples with that description. A test method is identified by
`Class#method`.

When the process stops inside an item (a crash, an `exit`, more than 64 MiB of output, or no
record for half of the time that is left), that item fails, and the file runs again with the
items that have no end record yet. This repeats until the file completes or its time is used up.
The file also stops when two processes in a row start no item. So a crash or a hang costs the
item in which it happens, not the rest of the file.

A file is not split into smaller batches. Examples of a file can share state: in
`core/array/fill_spec.rb` a `before :all` block of the first group sets a variable that later
groups read, and three examples fail when the file is split after 32 examples.

What these tests can and cannot show: the test framework and the probes run inside the
interpreter under test, as the `tcltest` package does in the `tcl` suite. Each record line has a
token that the suite makes for the run, and the suite reads the records from a file of its own,
so the output of a test cannot be taken for a record. But an interpreter that cannot load MSpec
or Test::Unit passes none of these cases, whatever else it can do. The `bootstraptest` cases do
not have this dependency.

### bootstraptest: tests that the suite drives

An assertion of `bootstraptest` is a small Ruby program with its expected output. Upstream runs
them with a driver that a second, trusted Ruby runs. The suite has no second Ruby: `bootstrap.txt`
holds the program and the expected result of each assertion (made by
`tools/bootstrap_dump.rb` from the upstream files), and `tests.cc` does what the upstream driver
does: it writes `print(begin; <program>; end)` to a file and runs `ruby -W0 <file>` in a new
directory.

`Upstream/RubyBootstrap.Passes/<file>__L<line>` passes as upstream: the output is equal to the
expected text (`assert_equal`, 1,693 assertions), matches a pattern (`assert_match`), `ruby -c`
prints `Syntax OK`, no signal ends the program (`assert_normal_exit`), or the program ends in its
time (`assert_finish`). Two checks are added: the exit status must be that of the C build, and
every assertion has a time limit. These cases need only an interpreter that can run a script and
print. They give a score also when the test frameworks do not load.

### The scored lists

`tests.txt` lists the scored examples and test methods, `bootstrap.txt` the scored assertions,
and `excluded.txt` the rest with reasons. `tests/ruby/tools/baseline.py` makes the three files
and the budgets in `manifest.json` from runs of the C build, on Linux x86_64 as a non-root user:

1. one run of every candidate file finds the items and their results;
2. one run with 8 files at a time removes the items that do not pass on a loaded machine;
3. the list runs again until three runs in a row pass completely. Every second run uses a copy of
   the suite in another directory with a long path.

An item is scored only if it passes in all these runs under the same name. Root changes results
(file permission tests), so the lists are for a non-root user, and as root `harvest_gtest` exits
with an error without running or listing a test. To make the files again (about 15 minutes), from
`tests/ruby` with the suite built against the C build in `build/gtest`:
`python3 tools/baseline.py --gtest build/gtest/harvest_gtest --work <dir>`.

The candidates are the 2,044 `*_spec.rb` files of `spec/ruby/core` and `spec/ruby/language`, the
157 `test_*.rb` files of `test/ruby`, and the 34 files of `bootstraptest`. `excluded.txt` has what
is not scored (357 entries: 142 files and 215 items). All 1,794 assertions of `bootstraptest` are
scored (its diagnostic `show_limit` is not an assertion).

- 5 test files of a JIT compiler, which the program does not have;
- 9 test files that need an extension that the program does not have: 7 need a test extension of
  upstream `ext/-test-` (C code that uses the C API of the interpreter), 1 `fiddle`, 1 `bigdecimal`;
- 4 test files (`test/ruby/enc/`) that read the Unicode data files, which the release tarball
  does not have: without them their tests check nothing;
- `test/ruby/test_require_lib.rb`: the names of its tests contain the directory of the suite;
- 119 RubySpec files and 4 test files in which no item is scored: in 37 no item runs on this
  build (guards for other platforms and versions), in 78 no item passes (most have only an
  example without a check, "needs to be reviewed for spec completeness"), 3 raise an exception
  outside of an example (two need `bigdecimal` when they load), and in 5 every item is in a
  group below;
- in the files that the suite runs, 215 items:
  - 154 that do not pass on the C build (101 are examples without a check; the others need a
    library that the program does not have, are skipped on Linux, or fail in this environment);
  - 29 that depend on the user database of the host (`/etc/passwd`, `/etc/group`, the `id`
    program);
  - 20 that need the time zone database of the host (`TZ=America/New_York`, ...);
  - 6 that read the process table of the host with `ps` or `pgrep`, 2 that need a controlling
    terminal, 2 that open a TCP socket on the local host, 1 that runs `git`, and 1 that makes a
    UNIX socket in the scratch directory (a socket path has at most 107 bytes, so the result
    depends on where the suite is).

The runs on a loaded machine and the repeated runs removed no other item. Tests that the
upstream runner leaves out are left out here too: the methods that `test/excludes/` names, and
the memory leak tests (`--name=!/memory_leak/`, as in upstream's `make test-all`).

Not candidates: the other upstream test directories. `spec/ruby/library`, `test/<library>` and
`test/-ext-` test libraries and C extensions that the program does not have or the C API;
`spec/ruby/command_line` and `spec/ruby/security` were not examined; `spec/ruby/optional/capi`
needs a C compiler at test time.

Some scored tests start programs of the host through `PATH` (`sh`, `echo`, `cat`, `stat`,
`chmod`, `date`, `pwd`, `sleep`, `ls`, `yes`, `env`), and all need the `C.UTF-8` locale. On a
host without them these tests fail for the C build and a translation alike.

### Time limits

- A file has its own limit: its time on the C build (in `tests.txt`, the longest of three runs)
  times the manifest's `default_factor`, at least 10 s. The runs after a crash use what is left
  of it. A `bootstraptest` assertion has a limit of the same kind (its time is in
  `bootstrap.txt`).
- `manifest.json` has 246 `suite` invocations: one for each RubySpec directory, one for
  each Test::Unit file and one for each `bootstraptest` file. The budget of an invocation is not
  a measured time: it is the sum of the limits of its files or assertions (plus a small margin)
  divided by `default_factor`, so a slow or hung file fails alone and does not use up the time
  of the others.

## Determinism

Each run has the fixed environment above. Test::Unit runs the methods of a class in alphabetic
order (`--test-order=alpha`; the upstream default is a random order), and MSpec runs the examples
in file order. The lists hold only tests that pass in every baseline run.

## Build and run

Requirements: Linux x86_64, GCC (C17 with GNU extensions) and a C++17 compiler, CMake,
GoogleTest 1.17.0 (fetched at configure time), the `C.UTF-8` locale, and a non-root user (the
scored lists are for a non-root user).

```sh
cargo build --release
./target/release/harvest-bench verify tests/ruby
./target/release/harvest-bench run --suite tests/ruby/gtest_suite --bin /abs/path/to/ruby
```

The program under test has no library dimension, so the run takes only `--bin`. With plain CMake:

```sh
cmake -S tests/ruby/test_case -B tests/ruby/build/c -DCMAKE_BUILD_TYPE=Release
cmake --build tests/ruby/build/c -j8
cmake -S tests/ruby/gtest_suite -B tests/ruby/build/gtest -DCMAKE_BUILD_TYPE=Release \
  -DTEST_BIN_PATH="$PWD/tests/ruby/build/c/ruby" -DTEST_BIN_NAME=ruby
cmake --build tests/ruby/build/gtest -j8
./tests/ruby/build/gtest/harvest_gtest
```

A plain run runs every file in one process (about three minutes on the C build). To run
one RubySpec file:
`--gtest_filter='Upstream/RubySpecFile.Run/core_array__fill:Upstream/RubySpec.Passes/core_array__fill__*'`.

To run the built `ruby` by hand, give it the script library:

```sh
TC=$PWD/tests/ruby/test_case
RUBYLIB=$TC/lib:$TC/ext/monitor/lib:$TC/ext/objspace/lib:$TC/ext/pathname/lib:$TC/ext/socket/lib:$TC/generated/x86_64-linux \
  tests/ruby/build/c/ruby -e 'puts RUBY_DESCRIPTION'
```
