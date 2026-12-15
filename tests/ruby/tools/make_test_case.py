#!/usr/bin/env python3
"""Make test_case/ (the file set and the CMakeLists.txt) from an upstream build.

  python3 tools/make_test_case.py --ref <reference> [--out test_case]

(paths from tests/ruby). <reference> is a directory with:
  src/       the upstream source tree, unchanged;
  build/     a finished out-of-tree build of it (configure in build/ with
             ../src/configure, static extensions, then make);
  make.log   the output of `make V=1` of that build.

The script reads the build, it does not change it:
  - the compile commands and the final link command come from make.log;
  - the link of `ruby` is run again with a map file (output in a temporary
    directory). A source is kept when the link uses its object. Archive members
    that the link does not pull and the sources of miniruby are left out;
  - a source whose object defines no symbol (nm) is left out;
  - each kept compile command is run again with -M. The files that it reads
    from src/ go to the same path in test_case/, those from build/ go to
    generated/ (to generated/<arch>/ when they depend on the CPU, see
    ARCH_DEPENDENT);
  - the generators and their inputs (GENERATOR_FILES), the script library
    (lib/ and the lib/ directory of each linked extension), rbconfig.rb and
    the license files are added;
  - CMakeLists.txt is written with one object library for each set of compile
    flags. Warning flags, debug flags and the run path are not copied.
    -ffp-contract=off and -fmacro-prefix-map are added.
The script stops if a file from build/ or the CMakeLists.txt contains a path of
the reference, the home directory or the host name.

--out is replaced as a whole. Every file in it is a copy, except CMakeLists.txt.

--check <cmake build dir> writes nothing. It compares each object of a CMake
build of test_case (configured with -DCMAKE_EXPORT_COMPILE_COMMANDS=ON) with
the object of the reference, after `strip --strip-unneeded`, and compares
`gcc -E -P` of the two commands for the objects that differ.

--info <file> writes the file list (with the class of each file) and the
translation units as JSON.

Needs the compiler of the reference build, nm and strip of GNU binutils.
"""
import argparse
import glob
import hashlib
import json
import os
import re
import shlex
import shutil
import socket
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
TEST_CASE = os.path.join(os.path.dirname(HERE), 'test_case')

WARN = re.compile(r'^-W(?!l,|a,|p,)')


def joined_lines(path):
    """Logical lines of make.log (backslash continuations joined)."""
    out, cur = [], ''
    for l in open(path, errors='replace').read().split('\n'):
        if l.endswith('\\'):
            cur += l[:-1] + ' '
        else:
            out.append(cur + l)
            cur = ''
    return out


class Ref:
    def __init__(self, ref):
        self.ref = os.path.realpath(ref)
        self.src = os.path.join(self.ref, 'src')
        self.build = os.path.join(self.ref, 'build')
        self.log = joined_lines(os.path.join(self.ref, 'make.log'))

    def tag(self, abspath):
        """Absolute path -> 'src:rel' / 'build:rel' / None (system file)."""
        p = os.path.normpath(abspath)
        for name, root in (('build', self.build), ('src', self.src)):
            if p == root:
                return name + ':.'
            if p.startswith(root + '/'):
                return name + ':' + os.path.relpath(p, root)
        return None

    def cwd_of_compile(self, srcarg):
        """Directory in which a logged compile command ran.

        Extensions compile in build/ext/<name> and name the source with one
        '../' per directory level plus one; everything else compiles in the
        build root.
        """
        parts = srcarg.split('/')
        ups = 0
        while ups < len(parts) and parts[ups] == '..':
            ups += 1
        rest = parts[ups:]
        if ups and rest and rest[0] == 'src':
            rel = os.path.dirname('/'.join(rest[1:]))
            depth = len(rel.split('/')) if rel else 0
            if ups == depth + 1 and rel.startswith('ext/'):
                return os.path.join(self.build, rel)
        return self.build

    def compiles(self):
        """All logged compile commands: list of dicts."""
        res = []
        for l in self.log:
            if not re.match(r'^(gcc|cc|clang)\s', l) or ' -c ' not in l:
                continue
            a = shlex.split(l)
            srcs = [x for x in a[1:] if re.search(r'\.[cS]$', x) and not x.startswith('-')]
            assert len(srcs) == 1, l
            srcarg = srcs[0]
            cwd = self.cwd_of_compile(srcarg)
            obj = a[a.index('-o') + 1]
            assert os.path.exists(os.path.join(cwd, srcarg)), (cwd, srcarg)
            assert os.path.exists(os.path.join(cwd, obj)), (cwd, obj)
            flags, incs, defs = [], [], []
            i = 1
            while i < len(a):
                x = a[i]
                if x == '-o':
                    i += 2
                    continue
                if x in ('-c', srcarg) or WARN.match(x):
                    i += 1
                    continue
                if x.startswith('-I'):
                    incs.append(self.tag(os.path.join(cwd, x[2:])))
                elif x.startswith('-D') or x.startswith('-U'):
                    defs.append(x)
                else:
                    flags.append(x)
                i += 1
            res.append(dict(
                line=l, argv=a, cwd=cwd,
                cwd_tag=self.tag(cwd),
                src=self.tag(os.path.join(cwd, srcarg)),
                srcarg=srcarg,
                obj=self.tag(os.path.join(cwd, obj)),
                flags=flags, incs=incs, defs=defs))
        return res

    def archives(self):
        """archive ('build:rel') -> {member basename: object 'build:rel'}."""
        res = {}
        for l in self.log:
            m = re.match(r'^\S*ar\s+rcD\s+(\S+)\s+(.*)$', l)
            if not m:
                continue
            name, objs = m.group(1), m.group(2).split()
            objs = [o for o in objs if o.endswith('.o')]
            # the directory of the archive: build root, or the one ext dir that has it
            cands = [self.build] if os.path.exists(os.path.join(self.build, name)) else []
            if not cands:
                for d, _, fs in os.walk(os.path.join(self.build, 'ext')):
                    if name in fs and all(os.path.exists(os.path.join(d, o)) for o in objs):
                        cands.append(d)
            assert len(cands) == 1, (name, cands)
            cwd = cands[0]
            mem = {}
            for o in objs:
                b = os.path.basename(o)
                assert b not in mem, (name, b)
                mem[b] = self.tag(os.path.join(cwd, o))
            res.setdefault(self.tag(os.path.join(cwd, name)), {}).update(mem)
        return res

    def link_command(self):
        cands = [l for l in self.log if re.match(r'^(gcc|cc|clang)\s', l) and re.search(r'\s-o ruby\s*$', l)]
        assert len(cands) == 1, cands
        return shlex.split(cands[0])

    def relink(self, work):
        """Run the final link again with a map file; outputs go to `work`."""
        a = self.link_command()
        i = a.index('-o')
        out = os.path.join(work, 'ruby.relink')
        mapf = os.path.join(work, 'ruby.map')
        cmd = a[:i] + ['-o', out, '-Wl,-Map=' + mapf]
        subprocess.run(cmd, cwd=self.build, check=True)
        return a, out, mapf

    def linked_objects(self, link_argv, mapf, archives):
        """Objects ('build:rel') that the final link uses."""
        used = set()
        for x in link_argv:
            if x.endswith('.o') and not x.startswith('-'):
                used.add(self.tag(os.path.join(self.build, x)))
        lib_by_base = {}
        for arc in archives:
            lib_by_base.setdefault(os.path.basename(arc), []).append(arc)
        # an archive member appears in the map only when the link pulls it
        pulled = set(re.findall(r'(\S+\.a)\(([^()\s]+\.o)\)', open(mapf).read()))
        for arc, mem in pulled:
            if arc.startswith('/usr/'):
                continue
            t = self.tag(os.path.join(self.build, arc))
            assert t in archives, arc
            used.add(archives[t][mem])
        return used

    def defined_symbols(self, obj_tag):
        p = os.path.join(self.build, obj_tag.split(':', 1)[1])
        r = subprocess.run(['nm', '--defined-only', p], capture_output=True, text=True, check=True)
        return [l.split()[-1] for l in r.stdout.splitlines() if l.strip()]

    def deps(self, c):
        """Include closure of one compile command (tags, system headers left out)."""
        b = [x for x in c['argv'] if x != '-c']
        i = b.index('-o')
        del b[i:i + 2]
        r = subprocess.run(b + ['-M', '-w'], cwd=c['cwd'], capture_output=True, text=True)
        assert r.returncode == 0, (c['line'], r.stderr)
        fs = r.stdout.replace('\\\n', ' ').split(':', 1)[1].split()
        res = set()
        for f in fs:
            t = self.tag(os.path.join(c['cwd'], f))
            if t:
                res.add(t)
        return sorted(res)

    def analyze(self, work):
        comp = self.compiles()
        by_obj = {}
        for c in comp:
            assert c['obj'] not in by_obj, c['obj']
            by_obj[c['obj']] = c
        arcs = self.archives()
        link_argv, relinked, mapf = self.relink(work)
        used = self.linked_objects(link_argv, mapf, arcs)
        assert used <= set(by_obj), used - set(by_obj)
        kept, empty, unlinked = [], [], []
        for c in comp:
            c['symbols'] = self.defined_symbols(c['obj'])
            if c['obj'] not in used:
                unlinked.append(c)
            elif not c['symbols']:
                empty.append(c)
            else:
                kept.append(c)
        # an object with no symbol is never an archive member that the link pulls;
        # list those too, they are the "empty" translation units
        for c in list(unlinked):
            if not c['symbols']:
                unlinked.remove(c)
                empty.append(c)
        with ThreadPoolExecutor(8) as ex:
            for c, d in zip(kept, ex.map(self.deps, kept)):
                c['deps'] = d
        return dict(compiles=comp, kept=kept, empty=empty, unlinked=unlinked,
                    archives=arcs, link_argv=link_argv, relinked=relinked, map=mapf)



# --------------------------------------------------------------------------
# Files of the build directory whose content depends on the CPU. They go to
# generated/<arch>/, the other build-directory files go to generated/.
ARCH_DEPENDENT = [
    'builtin_binary.inc',               # bytecode image: word size, byte order, RUBY_PLATFORM string
    'rbconfig.rb',                      # arch, target_cpu, CPU-specific flags
    'ext/rbconfig/sizeof/extconf.h',    # HAVE_TYPE___FLOAT80, HAVE_TYPE___FLOAT128, ...
]
# .ext/include/<arch>/ruby/config.h is CPU dependent too; its place is generated/<arch>/ruby/config.h.

# --------------------------------------------------------------------------
# Generators and their inputs (kept although the build does not use them).
# Globs are relative to the upstream source root. '!' entries remove matches.
GENERATOR_FILES = [
    # VM instruction tables: insns.inc insns_info.inc optinsn.inc vm.inc vmtc.inc
    'insns.def', 'defs/opt_operand.def', 'defs/opt_insn_unif.def',
    'tool/insns2vm.rb', 'tool/ruby_vm/**',
    '!tool/ruby_vm/views/mjit_sp_inc.inc.erb', '!tool/ruby_vm/views/lib/**',
    # id.h id.c known_errors.inc vm_call_iseq_optimized.inc
    'defs/id.def', 'defs/known_errors.def',
    'tool/generic_erb.rb', 'tool/lib/vpath.rb', 'tool/lib/colorize.rb', 'tool/lib/output.rb',
    'template/id.h.tmpl', 'template/id.c.tmpl', 'template/known_errors.inc.tmpl',
    'template/call_iseq_optimized.inc.tmpl',
    # parse.c parse.h
    'parse.y', 'tool/id2token.rb', 'tool/ytab.sed',
    # lex.c
    'defs/keywords', 'defs/lex.c.src', 'lex.c.blt', 'tool/gperf.sed',
    # node_name.inc, probes.dmyh
    'tool/node_name.rb', 'probes.d', 'tool/gen_dummy_probes.rb',
    # *.rbinc and builtin_binary.inc
    'tool/mk_builtin_loader.rb', 'template/builtin_binary.inc.tmpl',
    # transcoders enc/trans/*.c, transdb.h
    'tool/transcode-tblgen.rb', 'enc/trans/*.trans', 'enc/trans/*-tbl.rb',
    'enc/trans/CP/*', 'enc/trans/EMOJI/*', 'enc/trans/GB/*', 'enc/trans/JIS/*', 'enc/trans/ucm/*',
    '!enc/trans/EMOJI/EMOJI_SHIFT_JIS-KDDI-UNDOC%UCS.src', '!enc/trans/ucm/glibc-BIG5HKSCS-2.3.3.ucm',  # no transcoder reads them
    'template/transdb.h.tmpl', 'tool/enc-emoji4unicode.rb',
    # encodings: encdb.h, enc/encinit.c, enc/jis/props.h, Unicode tables
    'template/encdb.h.tmpl', 'enc/encinit.c.erb', 'enc/make_encmake.rb', 'enc/depend', 'enc/Makefile.in',
    'enc/jis/props.kwd', 'enc/jis/props.src', 'enc/jis/props.h.blt',
    'tool/enc-unicode.rb', 'tool/enc-case-folding.rb', 'template/unicode_norm_gen.tmpl',
    # configuration: verconf.h, rbconfig.rb, ext/extinit.c
    'template/verconf.h.tmpl', 'tool/mkconfig.rb', 'template/extinit.c.tmpl',
]
# Generators of the sources of one extension; kept when the extension is linked.
EXT_GENERATOR_FILES = {
    'ext/socket': ['ext/socket/mkconstants.rb'],                       # constdefs.c constdefs.h
    'ext/etc': ['ext/etc/mkconstants.rb'],                             # constdefs.h
    'ext/rbconfig/sizeof': ['template/sizes.c.tmpl', 'template/limits.c.tmpl',     # sizes.c limits.c
                            'configure.ac', 'ext/rbconfig/sizeof/extconf.rb'],
}
# template/encdb.h.tmpl also reads these headers, which no source includes.
# They are not kept: cloc would count them as C headers. Without them the
# generator gives an encdb.h without the dummy encodings and the emoji variants.
ENCDB_ONLY_HEADERS = ['enc/ebcdic.h', 'enc/iso_2022_jp.h', 'enc/utf_7.h', 'enc/utf_16_32.h', 'enc/x_emoji.h']
KEEP_ENCDB_ONLY_HEADERS = False

LICENSE_FILES = ['COPYING', 'COPYING.ja', 'BSDL', 'GPL', 'LEGAL']

# Strings that must not be in any shipped file.
def forbidden_strings(ref):
    s = {ref.ref, ref.src, ref.build, os.path.realpath(ref.src), os.path.expanduser('~') + '/',
         socket.gethostname()}
    return sorted(x for x in s if len(x) > 3)


def expand(src, patterns):
    keep, drop = set(), set()
    for p in patterns:
        neg = p.startswith('!')
        hits = [os.path.relpath(f, src) for f in glob.glob(os.path.join(src, p.lstrip('!')), recursive=True)
                if os.path.isfile(f)]
        if not neg and not hits:
            raise SystemExit('generator file not found in the source tree: ' + p)
        (drop if neg else keep).update(hits)
    return keep - drop


# --------------------------------------------------------------------------
def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--ref', required=True, help='directory with src/, build/ and make.log')
    ap.add_argument('--out', default=TEST_CASE, help='directory to write (default: test_case)')
    ap.add_argument('--check', metavar='BUILD', help='compare the objects of this CMake build of --out; write nothing')
    ap.add_argument('--info', metavar='FILE', help='write the file list and the translation units as JSON')
    args = ap.parse_args()
    ref = Ref(args.ref)
    out = os.path.abspath(args.out)
    with tempfile.TemporaryDirectory() as work:
        a = ref.analyze(work)
    kept = a['kept']

    # ---- architecture names, from the reference configuration
    archdirs = os.listdir(os.path.join(ref.build, '.ext/include'))
    assert len(archdirs) == 1, archdirs
    arch = archdirs[0]                                    # x86_64-linux
    cfg_rel = '.ext/include/%s/ruby/config.h' % arch
    cfg = open(os.path.join(ref.build, cfg_rel)).read()
    coroutine = re.search(r'#define COROUTINE_H "coroutine/(\w+)/Context\.h"', cfg).group(1)
    assert re.search(r'#define USE_MJIT 0\b', cfg) and re.search(r'#define USE_YJIT 0\b', cfg)

    def dest(tag):
        """Path in test_case of a reference file."""
        kind, rel = tag.split(':', 1)
        if kind == 'src':
            return rel
        if rel == cfg_rel:
            return 'generated/%s/ruby/config.h' % arch
        if rel in ARCH_DEPENDENT:
            return 'generated/%s/%s' % (arch, rel)
        return 'generated/' + rel

    def origin(tag):
        kind, rel = tag.split(':', 1)
        return os.path.join(ref.src if kind == 'src' else ref.build, rel)

    # ---- file set
    files = {}        # dest path -> (absolute origin, class)

    def add(tag, cls):
        d = dest(tag)
        if d in files:
            assert files[d][0] == origin(tag), d
            return
        files[d] = (origin(tag), cls)

    closure = sorted({f for c in kept for f in c['deps']})
    for t in closure:
        add(t, 'closure')
    extdirs = sorted({c['cwd_tag'].split(':', 1)[1] for c in kept if c['cwd_tag'].startswith('build:ext/')})
    gens = expand(ref.src, GENERATOR_FILES)
    for d in extdirs:
        gens |= expand(ref.src, EXT_GENERATOR_FILES.get(d, []))
    if KEEP_ENCDB_ONLY_HEADERS:
        gens |= expand(ref.src, ENCDB_ONLY_HEADERS)
    # the Ruby sources of the builtin functions: inputs of the kept *.rbinc and
    # of builtin_binary.inc (its features are the *_bin arrays)
    bins = re.findall(r'^static const unsigned char (\w+)_bin\[\]',
                      open(os.path.join(ref.build, 'builtin_binary.inc')).read(), re.M)
    builtin_rb = {b + '.rb' for b in bins}
    builtin_rb |= {t.split(':', 1)[1][:-6] + '.rb' for t in closure if t.endswith('.rbinc')}
    for f in sorted(builtin_rb):
        assert os.path.isfile(os.path.join(ref.src, f)), f
        gens.add(f)
    for f in sorted(gens):
        add('src:' + f, 'generator')
    # generated files of the build directory that no compile reads
    add('build:rbconfig.rb', 'runtime')
    # the script library
    libdirs = ['lib'] + [d + '/lib' for d in extdirs if os.path.isdir(os.path.join(ref.src, d, 'lib'))]
    for ld in libdirs:
        for dp, _, fs in os.walk(os.path.join(ref.src, ld)):
            for f in fs:
                add('src:' + os.path.relpath(os.path.join(dp, f), ref.src), 'runtime')
    for f in LICENSE_FILES:
        add('src:' + f, 'license')

    info = dict(
        arch=arch, coroutine=coroutine, extensions=[d[4:] for d in extdirs],
        files={d: c for d, (o, c) in sorted(files.items())},
        units={dest(c['src']): dict(object=c['obj'].split(':', 1)[1], directory=c['cwd_tag'].split(':', 1)[1],
                                    command=c['line']) for c in kept},
        no_symbol=[c['src'].split(':', 1)[1] for c in a['empty']],
        not_linked=[c['src'].split(':', 1)[1] for c in a['unlinked']],
    )
    if args.info:
        with open(args.info, 'w') as f:
            json.dump(info, f, indent=1)
    if args.check:
        sys.exit(check_objects(ref, out, os.path.realpath(args.check), info['units']))

    # ---- write
    if os.path.lexists(out):
        shutil.rmtree(out)
    for d, (o, _) in sorted(files.items()):
        p = os.path.join(out, d)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        shutil.copyfile(o, p)
        os.chmod(p, 0o755 if os.access(o, os.X_OK) else 0o644)

    cm = cmake_text(ref, a, dest, arch, coroutine, extdirs)
    open(os.path.join(out, 'CMakeLists.txt'), 'w').write(cm)

    # ---- no host string in the files that are not upstream files (the files of
    # the build directory and the CMakeLists.txt)
    bad = []
    forb = [s.encode() for s in forbidden_strings(ref)]
    check = ['CMakeLists.txt'] + [d for d, (o, _) in files.items() if o.startswith(ref.build + '/')]
    for d in check:
        data = open(os.path.join(out, d), 'rb').read()
        bad += [(d, s.decode()) for s in forb if s in data]
    if bad:
        raise SystemExit('host strings in shipped files: %r' % bad[:20])

    n = {}
    for d, (o, c) in files.items():
        n[c] = n.get(c, 0) + 1
    print('test_case written: %d files %r, %d translation units' % (len(files), n, len(kept)))
    print('left out, no symbol:', ' '.join(info['no_symbol']))
    print('left out, not linked:', ' '.join(info['not_linked']))


# --------------------------------------------------------------------------
def check_objects(ref, tc, bdir, units):
    """Compare the objects of a CMake build of test_case with the reference objects."""
    cm = {}
    for e in json.load(open(os.path.join(bdir, 'compile_commands.json'))):
        cm[os.path.relpath(os.path.realpath(e['file']), os.path.realpath(tc))] = e
    print('translation units: reference %d, CMake %d' % (len(units), len(cm)))
    for rel in sorted(set(units) ^ set(cm)):
        print('  only in %s: %s' % ('the reference' if rel in units else 'the CMake build', rel))

    def stripped(path):
        with tempfile.NamedTemporaryFile() as t:
            subprocess.run(['strip', '--strip-unneeded', '-o', t.name, path], check=True)
            return hashlib.sha256(open(t.name, 'rb').read()).hexdigest()

    def preprocessed(argv, cwd):
        argv = [x for x in argv if x != '-c']
        i = argv.index('-o')
        del argv[i:i + 2]
        return subprocess.run(argv + ['-E', '-P', '-w'], cwd=cwd, capture_output=True, check=True).stdout

    both = sorted(set(units) & set(cm))
    differ = []
    for rel in both:
        u, e = units[rel], cm[rel]
        if stripped(os.path.join(ref.build, u['object'])) != stripped(os.path.join(e['directory'], e['output'])):
            same = preprocessed(shlex.split(u['command']), os.path.join(ref.build, u['directory'])) == \
                preprocessed(shlex.split(e['command']), e['directory'])
            differ.append('  differs: %s (preprocessed text %s)' % (rel, 'identical' if same else 'differs'))
    print('objects identical after strip --strip-unneeded: %d of %d' % (len(both) - len(differ), len(both)))
    print('\n'.join(differ), end='\n' if differ else '')
    return 1 if differ or set(units) != set(cm) else 0


# --------------------------------------------------------------------------
def cmake_text(ref, a, dest, arch, coroutine, extdirs):
    kept = a['kept']
    # optimisation flags: the same on every C compile command
    cflags = None
    for c in kept:
        if c['src'].endswith('.S'):
            continue
        o = [f for f in c['flags'] if f.startswith('-O') or f in ('-fno-fast-math',)]
        assert cflags in (None, o), (cflags, o)
        cflags = o
    DROP = set(cflags) | {'-g0'} | {f for c in kept for f in c['flags'] if f.startswith('-std=')}

    def incdir(tag):
        kind, rel = tag.split(':', 1)
        if kind == 'src':
            return ['${RUBY_SRC}' if rel == '.' else '${RUBY_SRC}/' + rel]
        if rel == '.ext/include/' + arch:
            return ['${RUBY_GEN_ARCH}']
        if rel == '.':
            return ['${RUBY_GEN}', '${RUBY_GEN_ARCH}']
        res = []
        for base, var in (('generated/', '${RUBY_GEN}/'), ('generated/%s/' % arch, '${RUBY_GEN_ARCH}/')):
            if any(dest(t).startswith(base + rel + '/') and '/' not in dest(t)[len(base + rel) + 1:]
                   for c in kept for t in c['deps'] if t.startswith('build:')):
                res.append(var + rel)
        return res

    groups = {}
    for c in kept:
        incs = []
        for t in c['incs']:
            for d in incdir(t):
                if d not in incs:
                    incs.append(d)
        opts = [f for f in c['flags'] if f not in DROP]
        srcprefix = os.path.relpath(ref.src, c['cwd'])
        key = (c['cwd_tag'], tuple(incs), tuple(c['defs']), tuple(opts), srcprefix, c['src'].endswith('.S'))
        groups.setdefault(key, []).append(dest(c['src']))

    def name_of(key, srcs):
        cwd, incs, defs, opts, srcprefix, asm = key
        rel = cwd.split(':', 1)[1]
        if rel.startswith('ext/'):
            return 'ruby_' + rel.replace('/', '_')
        if asm:
            return 'ruby_coroutine'
        if any(d.startswith('-DONIG_ENC_REGISTER') for d in defs):
            return 'ruby_enc'
        if '-fvisibility=hidden' in opts:
            return 'ruby_core'
        return 'ruby_group'

    named, seen = [], {}
    for key, srcs in groups.items():
        n = name_of(key, srcs)
        seen[n] = seen.get(n, 0) + 1
        if seen[n] > 1:
            n += '_%d' % seen[n]
        named.append((n, key, sorted(srcs)))
    order = {'ruby_core': 0, 'ruby_coroutine': 1, 'ruby_enc': 2}
    named.sort(key=lambda g: (order.get(g[0], 3), g[0]))

    title = {
        'ruby_core': 'The interpreter: main.c and the objects of libruby-static.a that the link\n'
                     '# uses. The encodings ASCII, US-ASCII and UTF-8, the Unicode tables and the\n'
                     '# newline transcoder are part of it. extinit.c and encinit.c call the Init\n'
                     '# function of each linked extension, encoding and transcoder.',
        'ruby_coroutine': 'Context switch of fibers (assembly), by CPU.',
        'ruby_enc': 'The other encodings (enc/libenc.a) and the transcoders (enc/libtrans.a).',
    }

    def q(s):
        return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'

    L = []
    w = L.append
    exts = ', '.join(d[4:] for d in extdirs)
    # ---- the C standard of the reference compile commands: the -std flag, or
    # the default of the compiler
    core = next(c for c in kept if c['src'] == 'src:main.c')
    explicit = [f for f in core['flags'] if f.startswith('-std=')]
    r = subprocess.run([core['argv'][0]] + core['flags'] + ['-dM', '-E', '-x', 'c', '/dev/null'],
                       capture_output=True, text=True, check=True).stdout
    cstd = {'199901': '99', '201112': '11', '201710': '17', '202311': '23'}[
        re.search(r'#define __STDC_VERSION__ (\d+)L', r).group(1)]
    gnu = '__STRICT_ANSI__' not in r
    # CMake knows C17 from version 3.9 and C23 from version 3.21
    w('cmake_minimum_required(VERSION %s)' % ('3.21' if cstd == '23' else '3.14'))
    w('project(ruby C ASM)')
    w('')
    rbc = open(os.path.join(ref.build, 'rbconfig.rb')).read()
    version = '.'.join(re.search(r'CONFIG\["%s"\] = "(\d+)"' % k, rbc).group(1) for k in ('MAJOR', 'MINOR', 'TEENY'))
    archfiles = sorted({dest(t)[len('generated/%s/' % arch):] for c in kept for t in c['deps']
                        if dest(t).startswith('generated/%s/' % arch)} | {'rbconfig.rb'})
    w('# Ruby %s, the `ruby` executable of a static build: the interpreter, all' % version)
    w('# encodings and transcoders, and these extensions linked into the executable:')
    for line in wrap(exts, 74):
        w('#   ' + line)
    w('# No JIT (USE_MJIT 0, USE_YJIT 0), no GMP, no zlib, no libcrypt (missing/crypt.c).')
    w('#')
    w('# The source lists and the flags are those of the upstream build (configure,')
    w('# then `make V=1`): one object library for each set of compile flags. The')
    w('# build runs no Ruby. The files that upstream writes into its build directory')
    w('# are in generated/, unchanged; those that depend on the CPU are in')
    w('# generated/<arch>/:')
    for line in wrap(', '.join(archfiles) + '.', 74):
        w('#   ' + line)
    w('# The generated sources that upstream ships (parse.c, *.inc, *.rbinc,')
    w('# enc/trans/*.c, ...) are at their upstream paths.')
    w('#')
    w('# The C standard is the one of the upstream build (%s):' %
      ('CC="%s %s"' % (core['argv'][0], explicit[0]) if explicit else 'the default of its compiler'))
    w('# ruby/config.h has the results of configure for this standard.')
    w('# The other compiler defaults (for example PIE) stay as they are.')
    w('')
    w('set(CMAKE_C_STANDARD %s)' % cstd)
    w('set(CMAKE_C_STANDARD_REQUIRED ON)')
    w('set(CMAKE_C_EXTENSIONS %s)' % ('ON' if gnu else 'OFF'))
    w('')
    w('if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)')
    w('  set(CMAKE_BUILD_TYPE Release)')
    w('endif()')
    w('# The upstream optimisation flags. Do not use the Release default of CMake')
    w('# (-O3 -DNDEBUG): upstream does not define NDEBUG.')
    w('set(CMAKE_C_FLAGS_RELEASE "%s")' % ' '.join(cflags))
    w('set(CMAKE_ASM_FLAGS_RELEASE "")')
    w('')
    w('# The files in generated/ are the results of configure for Linux, GCC and one')
    w('# CPU. Stop on other systems.')
    w('# The configuration of the CPU: RUBY_ARCH names the directory generated/<arch>/,')
    w('# RUBY_COROUTINE the directory coroutine/<name>/ (COROUTINE_H in config.h).')
    w('# To add a CPU, add its generated/<arch>/ files and its coroutine directory.')
    w('if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")')
    w('  message(FATAL_ERROR "ruby: this build supports Linux only, not ${CMAKE_SYSTEM_NAME}")')
    w('endif()')
    w('if(NOT CMAKE_C_COMPILER_ID STREQUAL "GNU")')
    w('  message(FATAL_ERROR "ruby: this build needs GCC, not ${CMAKE_C_COMPILER_ID}. "')
    w('    "ext/rbconfig/sizeof/sizes.c uses the types that generated/ lists for GCC "')
    w('    "(__float80, _Decimal32, ...), and debug_counter.h includes itself with "')
    w('    "__FILE__, which other compilers change by -fmacro-prefix-map.")')
    w('endif()')
    w('if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")')
    w('  set(RUBY_ARCH %s)' % arch)
    w('  set(RUBY_COROUTINE %s)' % coroutine)
    w('else()')
    w('  message(FATAL_ERROR "ruby: no configuration for the CPU ${CMAKE_SYSTEM_PROCESSOR} (only x86_64)")')
    w('endif()')
    w('')
    w('set(RUBY_SRC "${CMAKE_CURRENT_SOURCE_DIR}")')
    w('set(RUBY_GEN "${RUBY_SRC}/generated")')
    w('set(RUBY_GEN_ARCH "${RUBY_GEN}/${RUBY_ARCH}")')
    w('')
    w('# -ffp-contract=off: do not merge a multiplication and an addition into one')
    w('# fused instruction, so that floating-point results do not depend on the CPU.')
    w('# x86_64 code does not change (its base instruction set has no fused')
    w('# multiply-add).')
    w('add_compile_options(-ffp-contract=off)')
    w('')
    w('# ruby_objects(<name> SRCDIR <dir> SOURCES ... INCLUDES ... DEFINITIONS ... OPTIONS ...)')
    w('# makes one object library. SRCDIR is the path by which the upstream build')
    w('# names the source directory in the compile commands of this group (it builds')
    w('# in a directory beside the source directory `src`, extensions in')
    w('# sub-directories). __FILE__ gets this path in place of the absolute path of')
    w('# this directory, so the executable has the same file names in its messages')
    w('# as the upstream one and no path of the host.')
    w('set(RUBY_OBJECTS)')
    w('function(ruby_objects name)')
    w('  cmake_parse_arguments(A "" "SRCDIR" "SOURCES;INCLUDES;DEFINITIONS;OPTIONS" ${ARGN})')
    w('  add_library(${name} OBJECT ${A_SOURCES})')
    w('  target_include_directories(${name} PRIVATE ${A_INCLUDES})')
    w('  target_compile_definitions(${name} PRIVATE ${A_DEFINITIONS})')
    w('  target_compile_options(${name} PRIVATE ${A_OPTIONS}')
    w('    "-fmacro-prefix-map=${RUBY_SRC}/=${A_SRCDIR}/")')
    w('  set(RUBY_OBJECTS ${RUBY_OBJECTS} $<TARGET_OBJECTS:${name}> PARENT_SCOPE)')
    w('endfunction()')
    for n, key, srcs in named:
        cwd, incs, defs, opts, srcprefix, asm = key
        w('')
        rel = cwd.split(':', 1)[1]
        if n in title:
            w('# ' + title[n])
        elif rel.startswith('ext/'):
            w('# Extension %s.' % rel[4:])
        w('ruby_objects(%s' % n)
        w('  SRCDIR %s' % srcprefix)
        w('  SOURCES')
        for s in srcs:
            s = s.replace('generated/%s/' % arch, '${RUBY_GEN_ARCH}/')
            if s.startswith('generated/'):
                s = '${RUBY_GEN}/' + s[len('generated/'):]
            if asm:
                s = s.replace('coroutine/%s/' % coroutine, 'coroutine/${RUBY_COROUTINE}/')
            w('    ' + s)
        w('  INCLUDES')
        for i in incs:
            w('    ' + q(i))
        dd = [d[2:] for d in defs if d.startswith('-D')]
        # -U<x> followed by -D<x>=<v> must keep its order: both go to the options
        raw = []
        for u in defs:
            if u.startswith('-D'):
                continue
            assert u.startswith('-U'), u
            raw.append(u)
            for d in [d for d in dd if d.split('=')[0] == u[2:]]:
                dd.remove(d)
                raw.append('-D' + d)
        if dd:
            w('  DEFINITIONS')
            for d in dd:
                w('    ' + q(d))
        if raw or opts:
            w('  OPTIONS')
            for o in raw + list(opts):
                w('    ' + o)
        w(')')
    # ---- link
    link = a['link_argv']
    lopts, libs = [], []
    for x in link[1:]:
        if x in ('-rdynamic', '-Wl,-export-dynamic') or x.startswith('-fstack-protector'):
            if x not in lopts:
                lopts.append(x)
        elif x.startswith('-l') and x != '-lruby-static':
            if x[2:] not in libs:
                libs.append(x[2:])
    w('')
    w('add_executable(ruby ${RUBY_OBJECTS})')
    w('set_target_properties(ruby PROPERTIES LINKER_LANGUAGE C)')
    w('# Upstream exports the symbols of the executable (extension libraries use')
    w('# them). The symbols are those with default visibility: the interpreter is')
    w('# compiled with -fvisibility=hidden and marks its public functions.')
    w('target_link_options(ruby PRIVATE %s)' % ' '.join(lopts))
    w('target_link_libraries(ruby PRIVATE %s)' % ' '.join(libs))
    w('')
    return '\n'.join(L)


def wrap(text, width):
    out, cur = [], ''
    for word in text.split(' '):
        if cur and len(cur) + 1 + len(word) > width:
            out.append(cur)
            cur = word
        else:
            cur = (cur + ' ' + word).strip()
    if cur:
        out.append(cur)
    return out


if __name__ == '__main__':
    main()
