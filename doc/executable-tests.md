# Writing executable tests

Executable tests run the program's executable and check its output, exit
status, and the files that it writes. They use the helper
`runner/support/harvest_bin.h`. For how a program declares its executable,
see [programs.md](programs.md). A suite that runs an upstream test harness
can let that harness start the executable instead, if the suite gives it the
same name, working directory and fixed environment (`sqlite` does
this in `gtest_suite/glue/cli.h`).

## Setup

Copy `harvest_bin.h` into the suite unchanged. The suite turns the two CMake
variables of the executable into compile definitions:

```cmake
if(NOT DEFINED TEST_BIN_PATH)
  message(FATAL_ERROR "Pass -DTEST_BIN_PATH=/abs/path/to/toy (executable under test)")
endif()
if(NOT DEFINED TEST_BIN_NAME)
  message(FATAL_ERROR "Pass -DTEST_BIN_NAME=<program.bin.name in manifest.json> with TEST_BIN_PATH")
endif()
target_compile_definitions(harvest_gtest PRIVATE
    HARVEST_BIN_PATH="${TEST_BIN_PATH}"
    HARVEST_BIN_NAME="${TEST_BIN_NAME}")
```

The files of a suite must not depend on executable bits, symbolic links or
empty directories: a suite can be copied by tools that drop all three. Start
an upstream shell script as `/bin/sh <file>`, and make links, private bin
directories and empty directories at run time under the run's scratch
directory.

Put the directory of the copy on the include path. A test then runs the
executable and checks the result:

```cpp
#include <harvest_bin.h>

TEST(ToyBin, UpperFromStdin) {
  harvest_bin::Request q;
  q.args = {"upper"};          // argv[1..]; argv[0] is HARVEST_BIN_NAME
  q.stdin_data = "hello\n";    // omit for /dev/null
  auto r = harvest_bin::run(q);
  ASSERT_TRUE(r.exited(0)) << r.describe();
  EXPECT_EQ(r.out, "HELLO\n");
  EXPECT_EQ(r.err, "");
}
```

`harvest_bin::read_output_file` reads a file that the executable wrote.

The header also documents optional hooks: `Request::exe` runs another file
(for example a copy of the executable), `Request::argv0` gives the executable
another `argv[0]`, `Request::stdin_file` gives it a file as stdin and
`Request::stdout_file` (with `stdout_append`) sends its stdout to a file, as
the shell's `< file`, `> file` and `>> file` do (the executable sees a
regular, seekable file, which matters for programs that seek or check the
file type), and `Request::watch` sees the output while the executable
runs and can stop it (`Result::stopped`).

### Aliases

Some programs change their behavior by the name that they are started under:
`lz4` started as `lz4cat` decompresses to stdout. One executable serves all
these names, so a test starts the same executable with the alias name in
`argv[0]`:

```cpp
q.argv0 = "lz4cat";
```

Use `argv0` only for names that the program itself checks. The program name
is still `bin.name` from the manifest.

## Run environment

Each run gets a new working directory and `HOME` under the invocation's
scratch directory (`HARVEST_TEST_TMPDIR`). Each invocation gets a new scratch
directory, and the runner removes it after the invocation, also when a test
made directories in it read-only. The environment is small and fixed
(`LC_ALL=C`, `TZ=UTC`). The helper reads stdout and stderr while it writes
stdin, so large input and output cannot block.

The fixed `PATH` contains `/usr/bin`, where the system may have its own copy
of the program. A test that lets a script, or the executable itself, find
the program under test through `PATH` must make a suite-private directory
with links to the executable under test (under each alias name that the
script uses) and put it first in `PATH` through `Request::env`. Otherwise the
test can pass on the system copy.

A run has a timeout: by default the invocation's granted timeout
(`HARVEST_TEST_SOFT_TIMEOUT_SECS`, that is `max(budget × default_factor,
min_seconds)`) less one second, so a hung executable fails as an assertion
before the runner kills the process group. `Request::timeout_secs` changes
it.

## Process cleanup

Put executable tests in `case` mode. The runner then kills the process group
of the test after each test, which also stops every child process that the
executable left.

Known limitation: a child process that leaves the process group (`setsid`,
or a daemon) is not stopped and stays after the run.

## Examples

`runner/fixtures/toy` is a small program with a library and an executable,
with a suite that tests both. The runner's regression test uses it:

```bash
cargo test --release --test fixtures -- --ignored --nocapture
```
