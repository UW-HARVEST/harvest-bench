# Choice of the second program above 200k lines: Tcl 9.1

**Decision: Tcl 9.1.0** (`core-9-1-0`, `https://github.com/tcltk/tcl/archive/refs/tags/core-9-1-0.tar.gz`).

None of the candidates that look natural reaches 200k lines of C once the tests are left out, so
size decided first. Measured with `tokei` (code lines, no blanks or comments; `C` / `C + headers`):

| Candidate | Version | Library + CLI + bundled deps | Verdict |
|---|---|---|---|
| libgit2 | 1.9.7 | 144k / 178k (`src` 92k, `deps` 51k) | below 200k |
| curl | 8.23.0 | 134k / 151k (`lib`, `src`) | below 200k; tests are `runtests.pl` with local servers |
| Mbed TLS | 4.2.0 | about 100k for `library` + `tf-psa-crypto` | below 200k |
| OpenSSL | not measured | far above 500k | too big |
| Lua + extensions | not measured | well below 100k | too small |
| **Tcl** | 9.1.0 | estimate from the source tree: about 218k C. Measured on the compiled set after the build: 199k C, 226k with headers (see `tests/tcl/README.md`) | **chosen** |

One paragraph: Tcl is C, it is the only candidate that reaches the target size without being too big
(about 199k lines of C and 226k with headers in the compiled set; the others are 100k to 178k), and it has the same shape as GSL (a library, `libtcl`, and a command-line program, `tclsh`),
so the library and CLI dimensions both exist. Its license (`license.terms`) is a plain permissive
BSD-style grant, with no copyleft and no linking exception to read around. The build needs only
libc and libm: zlib is bundled in `compat/zlib`, `libtommath` and `utf8proc` are in the tarball, and
nothing needs a network, a TTY or a container. The upstream suite is `tests/*.test` (197 files, run
by the `tcltest` package from the program itself), which is non-interactive and mostly pure
computation, so it maps well to a gtest case per test file or per test group; the tests that need
sockets, threads, `exec` of other programs or a terminal are guarded by `tcltest` constraints and
can be excluded as the brief asks. libgit2 and curl were rejected on size (and curl's tests also
need Perl and local servers), Mbed TLS on size, OpenSSL on size and build weight, and Lua on size.

Risks that were checked while building it (resolved in `tests/tcl/README.md`):

- Many `tests/*.test` files use the `test*` commands that only the test-enabled shell has
  (`tclTest*.c`, built into `tcltest` by `make test`), so the program under test may need to be that
  shell, which adds about 25k lines of test-support C. Decide after counting what is skipped without it.
- The compiled set may be smaller than the `tokei` count (the platform files that the Unix build does
  not use are not in `generic`, but `tclTest*.c` and some `compat/` files are).
- The Tcl build is autotools (`unix/configure`); the CMake file would be written from `make -n`, as for GSL and PHP.
