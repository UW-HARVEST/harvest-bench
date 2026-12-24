#!/usr/bin/env python3
"""Make test_case/ from the PHP release tarball and a finished upstream build.

  python3 tools/make_test_case.py --tarball php-8.5.14.tar.xz --build <build>

(paths from tests/php-large). <build> is the directory of a finished
out-of-tree build of the unpacked tarball, with the output of make in
<build>/make.log:

  mkdir build && cd build
  ../src/configure CC="gcc -std=gnu17" <the options of CONFIGURE below>
  make > make.log 2>&1

The script does not change the build. Every upstream file comes from the
tarball, whose SHA-256 is checked. The steps:

  - the sources and their flags are those of the compile commands in make.log,
    without ext/opcache/;
  - the files that configure and make write (GENERATED) come from the build,
    with the changes of generated();
  - the PCRE2 files of JIT_FILES are reduced to the text that a compiler reads
    without SUPPORT_JIT (without_jit());
  - the preprocessor runs on every source of the resulting tree (gcc -M), and a
    file is kept when a source includes it. The license files are added;
  - CMakeLists.txt is written with one object library for each set of include
    directories and flags. The warning and debug flags are not copied.

The script stops if a file that is not from the tarball contains a path of the
build, the home directory or the host name.

  --check               writes nothing: makes the tree in a temporary directory
                        and compares it with test_case/ byte by byte
  --check-objects DIR   writes nothing: compares each object file of the CMake
                        build DIR of test_case/ (configured with
                        -DCMAKE_EXPORT_COMPILE_COMMANDS=ON) with that of the
                        upstream build. The upstream sources are compiled
                        again with their logged commands, without debug
                        information and with the source and build directories
                        removed from __FILE__
  --out DIR             another directory than test_case/. It is replaced.

Needs the compiler of the upstream build, and strip of GNU binutils.
"""
import argparse
import filecmp
import hashlib
import json
import os
import re
import shlex
import shutil
import socket
import subprocess
import sys
import tarfile
import tempfile
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
TEST_CASE = os.path.join(os.path.dirname(HERE), 'test_case')
JOBS = min(8, os.cpu_count() or 1)

VERSION = '8.5.14'
SHA256 = '1aa2b57cb65747377cb76c54c21780b6fb5b1906af431f8e2812e5ab3435e17e'
CONFIGURE = (
    '--disable-all --disable-cgi --disable-phpdbg --without-pear --without-pcre-jit '
    '--disable-opcache-jit --disable-huge-code-pages --with-libxml --enable-dom '
    '--enable-simplexml --enable-xml --enable-xmlreader --enable-xmlwriter --enable-mbstring '
    '--disable-mbregex --enable-bcmath --enable-ctype --enable-tokenizer --enable-calendar '
    '--enable-exif --enable-filter --enable-session').split()

# Sources of the upstream build that are not in test_case/.
NOT_BUILT = 'ext/opcache/'

# Files that configure and make write into the build directory.
GENERATED = ['main/php_config.h', 'main/build-defs.h', 'main/internal_functions_cli.c',
             'Zend/zend_config.h', 'ext/date/lib/timelib_config.h', 'ext/mbstring/libmbfl/config.h']

JIT_FILES = ['ext/pcre/pcre2lib/pcre2_jit_%s.c' % x for x in ('compile', 'match', 'misc')]

LICENSES = ['LICENSE', 'README.REDIST.BINS', 'TSRM/LICENSE', 'Zend/LICENSE', 'Zend/asm/LICENSE',
            'ext/bcmath/libbcmath/LICENSE', 'ext/date/lib/LICENSE.rst', 'ext/lexbor/LICENSE',
            'ext/lexbor/NOTICE', 'ext/mbstring/libmbfl/LICENSE',
            'ext/standard/libavifinfo/LICENSE', 'ext/standard/libavifinfo/PATENTS',
            'ext/uri/uriparser/COPYING.BSD-3-Clause', 'ext/uri/uriparser/include/uriparser/COPYING',
            'ext/uri/uriparser/src/COPYING']

CONFIG_NOTE = '''\
/* main/php_config.h for PHP %s on Linux x86_64 (glibc), NTS, CLI: the output of
   the upstream ./configure with the options of CONFIGURE_COMMAND in
   main/build-defs.h, with these changes:
   - PHP_UNAME and PHP_BUILD_SYSTEM (the build machine) are the fixed string "Linux";
   - HAVE_MEMSET_EXPLICIT is not defined, so that the build does not need a C
     library that has memset_explicit() (glibc 2.43). ZEND_SECURE_ZERO() then
     uses explicit_bzero();
   - HAVE_GCC_GLOBAL_REGS is defined only for GCC. Clang does not have global
     register variables, and configure finds this. */
'''


# ---------------------------------------------------------------- the sources

def replace_once(text, old, new):
    if text.count(old) != 1:
        raise SystemExit('expected one time in a generated file: %r' % old)
    return text.replace(old, new)


def generated(build, rel):
    """The text of a file of GENERATED, with the changes for test_case/."""
    with open(os.path.join(build, rel), encoding='utf-8') as f:
        text = f.read()
    if rel == 'main/php_config.h':
        text, n = re.subn(r'^#define (PHP_UNAME|PHP_BUILD_SYSTEM) ".*"$', r'#define \1 "Linux"',
                          text, flags=re.M)
        assert n == 2, n
        text = re.sub(r'^#define HAVE_MEMSET_EXPLICIT 1$', '/* #undef HAVE_MEMSET_EXPLICIT */',
                      text, flags=re.M)
        text = replace_once(text, '\n#define HAVE_GCC_GLOBAL_REGS 1\n',
                            '\n#ifndef __clang__\n#define HAVE_GCC_GLOBAL_REGS 1\n#endif\n')
        # The second copy of the virtual machine in zend_vm_execute.h (tail
        # calls) is compiled only if this macro is defined.
        assert re.search(r'^/\* #undef HAVE_PRESERVE_NONE \*/$', text, re.M)
        text = CONFIG_NOTE % VERSION + text
    elif rel == 'main/internal_functions_cli.c':
        text = replace_once(text, '#include "ext/opcache/zend_accelerator_module.h"\n', '')
        text = replace_once(text, '\tphpext_opcache_ptr,\n', '')
    elif rel == 'main/build-defs.h':
        want = " '../src/configure'  " + ' '.join("'%s'" % x for x in CONFIGURE)
        got = re.search(r'^#define CONFIGURE_COMMAND "(.*)"$', text, re.M).group(1)
        got = re.sub(r" '(CC|CFLAGS)=[^']*'", '', got)
        if got != want:
            raise SystemExit('the build has other configure options:\n%s\nexpected:\n%s'
                             % (got, want))
        text = re.sub(r"^(#define CONFIGURE_COMMAND) .*$", lambda m: '%s "%s"' % (m.group(1), want),
                      text, flags=re.M)
    return text


def without_jit(text):
    """The text that a compiler reads when SUPPORT_JIT is not defined: the #if
    groups on SUPPORT_JIT lose their directives and their JIT branch."""
    out, stack = [], []  # stack of [is a SUPPORT_JIT group, the branch is kept]
    for line in text.splitlines(keepends=True):
        m = re.match(r'\s*#\s*(ifdef|ifndef|if|elif|else|endif)\b\s*(\w*)', line)
        live = all(k for _, k in stack)
        if m:
            d, name = m.groups()
            if d in ('if', 'ifdef', 'ifndef'):
                jit = d != 'if' and name == 'SUPPORT_JIT'
                stack.append([jit, d == 'ifndef' or not jit])
                if jit:
                    continue
            elif d == 'endif':
                if stack.pop()[0]:
                    continue
            elif stack[-1][0]:
                assert d == 'else', line
                stack[-1][1] = not stack[-1][1]
                continue
        if live:
            out.append(line)
    assert not stack
    return ''.join(out)


def compiles(build):
    """The compile commands of make.log: (source, include directories,
    definitions, options, logged command), with paths relative to the source
    root or the build root, which are one directory in test_case/."""
    with open(os.path.join(build, 'Makefile')) as f:
        src = re.search(r'^top_srcdir = (.*)$', f.read(), re.M).group(1)
    src = os.path.realpath(os.path.join(build, src))
    logged_build = None
    res = []

    def rel(path):
        p = os.path.normpath(os.path.join(logged_build, path))
        for root in (src, logged_build):
            if p == root:
                return '.'
            if p.startswith(root + '/'):
                return p[len(root) + 1:]
        return None

    with open(os.path.join(build, 'make.log'), errors='replace') as f:
        for line in f:
            if '--mode=compile ' not in line:
                continue
            logged_build = os.path.realpath(build)
            a = shlex.split(line.split('--mode=compile ', 1)[1])
            source, incs, defs, opts = None, [], [], []
            i = 0
            while i < len(a):
                x = a[i]
                if x in ('-o', '-MF', '-MT'):
                    i += 2
                    continue
                i += 1
                if re.search(r'\.[cS]$', x):
                    assert source is None, line
                    source = rel(x)
                elif x.startswith('-I'):
                    d = rel(x[2:])
                    if d and d not in incs:
                        incs.append(d)
                elif x.startswith('-D'):
                    defs.append(x[2:])
                elif re.match(r'-W(?!l,|a,|p,)', x) or x in ('-c', '-MMD', '-g', 'gcc', '-std=gnu17',
                                                             '-O2'):
                    pass
                else:
                    assert x.startswith('-f'), x
                    opts.append(x)
            res.append((source, incs, defs, opts, a))
    assert res and all(r[0] for r in res)
    return src, res


def link_options(build):
    """The options of the final link that are not objects, compile flags or libraries."""
    with open(os.path.join(build, 'make.log'), errors='replace') as f:
        links = [l for l in f if '--mode=link ' in l and l.rstrip().endswith('-o sapi/cli/php')]
    assert len(links) == 1, links
    a = shlex.split(links[0].split('--mode=link ', 1)[1])
    opts = [x for x in a if x.startswith('-Wl,')]
    libs = sorted({x[2:] for x in a if x.startswith('-l')})
    assert '-export-dynamic' in a and libs == ['m', 'xml2'], (opts, libs)
    return opts


# ------------------------------------------------------------------ the tree

def make_tree(tarball, build, out):
    """Writes the tree to the new directory `out`. Returns the upstream paths."""
    with open(tarball, 'rb') as f:
        if hashlib.sha256(f.read()).hexdigest() != SHA256:
            raise SystemExit('the tarball is not php-%s.tar.xz of php.net' % VERSION)
    src, units = compiles(build)
    units = [u for u in units if not u[0].startswith(NOT_BUILT)]
    with tempfile.TemporaryDirectory() as tmp:
        with tarfile.open(tarball) as t:
            t.extractall(tmp, filter='data')
        stage = os.path.realpath(os.path.join(tmp, 'php-' + VERSION))
        for rel in GENERATED:
            text = generated(build, rel)
            assert not os.path.exists(os.path.join(stage, rel)), rel
            with open(os.path.join(stage, rel), 'w', encoding='utf-8') as f:
                f.write(text)
        for rel in JIT_FILES:
            with open(os.path.join(stage, rel), encoding='utf-8') as f:
                text = without_jit(f.read())
            with open(os.path.join(stage, rel), 'w', encoding='utf-8') as f:
                f.write(text)

        # What the sources include.
        xml = subprocess.run(['pkg-config', '--cflags', 'libxml-2.0'], capture_output=True,
                             text=True, check=True).stdout.split()

        def deps(u):
            source, incs, defs, opts, _ = u
            cmd = (['gcc', '-std=gnu17', '-O2', '-w', '-M'] + ['-I' + d for d in incs] + xml +
                   ['-D' + d for d in defs] + opts + [source])
            r = subprocess.run(cmd, cwd=stage, capture_output=True, text=True)
            if r.returncode:
                raise SystemExit('%s: %s' % (source, r.stderr))
            res = set()
            for x in r.stdout.replace('\\\n', ' ').split(':', 1)[1].split():
                p = os.path.normpath(os.path.join(stage, x))
                if p.startswith(stage + '/'):
                    res.add(p[len(stage) + 1:])
            return res

        files = set(LICENSES)
        with ThreadPoolExecutor(JOBS) as ex:
            for d in ex.map(deps, units):
                files |= d
        assert set(GENERATED) <= files, set(GENERATED) - files
        # An include directory without a kept file is not needed.
        for rel in sorted(files):
            p = os.path.join(out, rel)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            shutil.copyfile(os.path.join(stage, rel), p)
            os.chmod(p, 0o644)
    with open(os.path.join(out, 'CMakeLists.txt'), 'w') as f:
        f.write(cmake_text(units, link_options(build), out))

    # No string of the build host in the files that are not upstream files.
    bad = {os.path.realpath(build), src, os.path.expanduser('~') + '/', socket.gethostname()}
    for rel in GENERATED + ['CMakeLists.txt']:
        with open(os.path.join(out, rel), encoding='utf-8') as f:
            text = f.read()
        for s in bad:
            if len(s) > 3 and re.search(r'(?<![\w])' + re.escape(s) + r'(?![\w])', text):
                raise SystemExit('%s contains %r, a string of the build host' % (rel, s))
    return files, units


# ------------------------------------------------------------- CMakeLists.txt

def cmake_text(units, link_opts, out):
    common_defs = [d for d in units[0][2] if all(d in u[2] for u in units)]
    common_opts = [o for o in units[0][3] if all(o in u[3] for u in units)]
    # The include directories that every source has; the others are those of
    # the group, which come first in every command.
    common_incs = [d for d in units[0][1] if all(d in u[1] for u in units)]

    def has_file(d):
        return any(fs for _, _, fs in os.walk(os.path.join(out, d)))

    groups = {}
    for source, incs, defs, opts, _ in units:
        own = [d for d in incs if d not in common_incs]
        # A directory that all sources have (Zend, TSRM, ...) comes first when
        # it is the directory of the extension or part.
        if incs[0] in common_incs and incs[0] != common_incs[0]:
            own = [incs[0]]
        key = (os.path.dirname(source), tuple(own),
               tuple(d for d in defs if d not in common_defs),
               tuple(o for o in opts if o not in common_opts))
        groups.setdefault(key, []).append(source)

    L = []
    w = L.append
    w('cmake_minimum_required(VERSION 3.14)')
    w('project(php C ASM)')
    w('')
    w('# PHP %s, the command-line interpreter (CLI SAPI) with the extensions Core,' % VERSION)
    w('# bcmath, calendar, ctype, date, dom, exif, filter, hash, json, lexbor, libxml,')
    w('# mbstring (without mbregex), pcre (bundled PCRE2, no JIT), random, Reflection,')
    w('# session, SimpleXML, SPL, standard, tokenizer, uri, xml, xmlreader, xmlwriter.')
    w('# NTS (no threads). libxml2 is the only external library.')
    w('#')
    w('# The source lists and the flags are those of the upstream build (configure,')
    w('# then make): one object library for each directory with one set of flags.')
    w('# The configure options are in main/build-defs.h. The files that upstream writes')
    w('# during configure and make are in this tree: main/php_config.h,')
    w('# main/build-defs.h, main/internal_functions_cli.c, Zend/zend_config.h,')
    w('# ext/date/lib/timelib_config.h and ext/mbstring/libmbfl/config.h. The generated')
    w('# sources that are in the release (parsers, scanners, the virtual machine,')
    w('# *_arginfo.h) are used as they are.')
    w('')
    w('# main/php_config.h has the results of configure for this platform.')
    w('if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR')
    w('   NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")')
    w('  message(FATAL_ERROR "php: this build supports only Linux on x86_64, not "')
    w('    "${CMAKE_SYSTEM_NAME} on ${CMAKE_SYSTEM_PROCESSOR}")')
    w('endif()')
    w('')
    w('if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)')
    w('  set(CMAKE_BUILD_TYPE Release)')
    w('endif()')
    w('# The upstream optimisation flag, not the CMake default for Release (-O3).')
    w('set(CMAKE_C_FLAGS_RELEASE "-O2")')
    w('set(CMAKE_ASM_FLAGS_RELEASE "")')
    w('set(CMAKE_C_STANDARD 17)')
    w('set(CMAKE_C_EXTENSIONS ON)')
    w('')
    w('find_package(LibXml2 REQUIRED)')
    w('')
    w('# Include directories, definitions and options of every source.')
    w('set(PHP_INCLUDES')
    for d in common_incs:
        if has_file(d):
            w('  "${CMAKE_CURRENT_SOURCE_DIR}%s"' % ('' if d == '.' else '/' + d))
    w(')')
    w('set(PHP_DEFINITIONS %s)' % ' '.join(common_defs))
    w('# -fmacro-prefix-map: __FILE__ is a path relative to this directory.')
    w('set(PHP_OPTIONS %s' % ' '.join(common_opts))
    w('  "-fmacro-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}/=")')
    w('')
    w('# php_objects(<name> SOURCES ... [INCLUDES ...] [DEFINITIONS ...] [OPTIONS ...])')
    w('# makes one object library. INCLUDES come before PHP_INCLUDES.')
    w('set(PHP_OBJECTS)')
    w('function(php_objects name)')
    w('  cmake_parse_arguments(A "" "" "SOURCES;INCLUDES;DEFINITIONS;OPTIONS" ${ARGN})')
    w('  add_library(${name} OBJECT ${A_SOURCES})')
    w('  list(TRANSFORM A_INCLUDES PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")')
    w('  target_include_directories(${name} PRIVATE ${A_INCLUDES} ${PHP_INCLUDES})')
    w('  target_compile_definitions(${name} PRIVATE ${PHP_DEFINITIONS} ${A_DEFINITIONS})')
    w('  target_compile_options(${name} PRIVATE ${PHP_OPTIONS} ${A_OPTIONS})')
    w('  target_link_libraries(${name} PRIVATE LibXml2::LibXml2)')
    w('  set(PHP_OBJECTS ${PHP_OBJECTS} $<TARGET_OBJECTS:${name}> PARENT_SCOPE)')
    w('endfunction()')
    seen = {}
    for (d, own, defs, opts), sources in sorted(groups.items()):
        name = 'php_' + d.replace('/', '_').replace('-', '_')
        seen[name] = seen.get(name, 0) + 1
        if seen[name] > 1:
            name += '_%d' % seen[name]
        w('')
        if d == 'Zend/asm':
            w('# Context switch of fibers (assembly) for x86_64.')
        w('php_objects(%s' % name)
        w('  SOURCES')
        for s in sorted(sources):
            w('    ' + s)
        if [x for x in own if has_file(x)]:
            w('  INCLUDES ' + ' '.join(x for x in own if has_file(x)))
        if defs:
            w('  DEFINITIONS ' + ' '.join(defs))
        if opts:
            w('  OPTIONS ' + ' '.join(opts))
        w(')')
    w('')
    w('add_executable(php ${PHP_OBJECTS})')
    w('# Upstream links with -export-dynamic.')
    w('set_target_properties(php PROPERTIES ENABLE_EXPORTS ON LINKER_LANGUAGE C)')
    if link_opts:
        w('target_link_options(php PRIVATE')
        w('  %s)' % ' '.join(link_opts))
    w('target_link_libraries(php PRIVATE LibXml2::LibXml2 m)')
    w('')
    return '\n'.join(L)


# -------------------------------------------------------------------- checks

def tree(d):
    return sorted(os.path.relpath(os.path.join(p, f), d) for p, _, fs in os.walk(d) for f in fs)


def check_tree(made, out):
    a, b = tree(made), tree(out)
    bad = 0
    for rel in sorted(set(a) ^ set(b)):
        print('only in %s: %s' % ('the release' if rel in a else out, rel))
        bad += 1
    for rel in sorted(set(a) & set(b)):
        if not filecmp.cmp(os.path.join(made, rel), os.path.join(out, rel), shallow=False):
            print('differs: ' + rel)
            bad += 1
    return bad


def check_objects(build, cmake_build, out, units):
    out = os.path.realpath(out)
    with open(os.path.join(cmake_build, 'compile_commands.json')) as f:
        cm = {os.path.relpath(os.path.realpath(e['file']), out): e for e in json.load(f)}
    want = {u[0]: u for u in units}
    print('sources: upstream build %d, CMake build %d' % (len(want), len(cm)))
    for rel in sorted(set(want) ^ set(cm)):
        print('  only in the %s build: %s' % ('upstream' if rel in want else 'CMake', rel))
    src, _ = compiles(build)
    build = os.path.realpath(build)

    def digest(path, tmp):
        subprocess.run(['strip', '--strip-unneeded', '-o', tmp, path], check=True)
        with open(tmp, 'rb') as f:
            return hashlib.sha256(f.read()).hexdigest()

    env = dict(os.environ, SOURCE_DATE_EPOCH='0')

    def compare(rel):
        """'same', 'changed' (the same with the generated files of test_case/
        in place of those of the build and with a fixed __DATE__) or 'differs'."""
        e = cm[rel]
        cmd, i, a = [], 0, want[rel][4]
        while i < len(a):
            if a[i] in ('-o', '-MF', '-MT'):
                i += 2
                continue
            if a[i] not in ('-g', '-MMD'):
                cmd.append(a[i])
            i += 1
        cmd += ['-w', '-fmacro-prefix-map=%s/=' % src, '-fmacro-prefix-map=%s/=' % build]
        with tempfile.TemporaryDirectory() as tmp:
            t = os.path.join(tmp, 'strip.o')
            o = os.path.join(tmp, 'a.o')
            subprocess.run(cmd + ['-o', o], cwd=build, check=True)
            if digest(o, t) == digest(os.path.join(e['directory'], e['output']), t):
                return 'same'
            cmd2 = [re.sub(r'^(-I)?%s(?=/|$)' % re.escape(build), lambda m: (m.group(1) or '') + out,
                           x) for x in cmd]
            if rel in GENERATED:
                cmd2 = [rel if x.endswith(rel) else x for x in cmd2]
            subprocess.run(cmd2 + ['-fmacro-prefix-map=%s/=' % out, '-o', o], cwd=out, env=env,
                           check=True)
            mine = shlex.split(e['command'])
            mine[mine.index('-o') + 1] = os.path.join(tmp, 'b.o')
            subprocess.run(mine, cwd=e['directory'], env=env, check=True)
            return 'changed' if digest(o, t) == digest(os.path.join(tmp, 'b.o'), t) else 'differs'

    both = sorted(set(want) & set(cm))
    with ThreadPoolExecutor(JOBS) as ex:
        res = dict(zip(both, ex.map(compare, both)))
    for kind, text in (('same', 'identical objects'),
                       ('changed', 'identical with the changed generated files and one build date'),
                       ('differs', 'different')):
        names = [rel for rel in both if res[rel] == kind]
        print('%s: %d of %d' % (text, len(names), len(both)))
        if kind != 'same':
            print(''.join('  %s\n' % n for n in names), end='')
    return len(set(want) ^ set(cm)) + sum(r == 'differs' for r in res.values())


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--tarball', required=True, help='php-%s.tar.xz' % VERSION)
    ap.add_argument('--build', required=True, help='finished upstream build, with make.log')
    ap.add_argument('--out', default=TEST_CASE, help='default: test_case')
    ap.add_argument('--check', action='store_true')
    ap.add_argument('--check-objects', metavar='DIR')
    a = ap.parse_args()
    out = os.path.abspath(a.out)
    if a.check_objects:
        units = [u for u in compiles(a.build)[1] if not u[0].startswith(NOT_BUILT)]
        sys.exit(1 if check_objects(a.build, a.check_objects, out, units) else 0)
    with tempfile.TemporaryDirectory() as tmp:
        made = os.path.join(tmp, 'test_case')
        files, units = make_tree(a.tarball, a.build, made)
        changed = len(GENERATED) + len(JIT_FILES)
        print('%d files: %d upstream files unchanged, %d generated by the upstream build, '
              '%d reduced (PCRE2 JIT), CMakeLists.txt; %d compiled sources'
              % (len(files) + 1, len(files) - changed, len(GENERATED), len(JIT_FILES), len(units)))
        if a.check:
            bad = check_tree(made, out)
            print('%s: %s' % (out if a.out != TEST_CASE else 'test_case/',
                              '%d differences' % bad if bad else 'equal'))
            sys.exit(1 if bad else 0)
        if os.path.lexists(out):
            shutil.rmtree(out)
        shutil.move(made, out)


if __name__ == '__main__':
    main()
