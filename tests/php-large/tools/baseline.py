#!/usr/bin/env python3
"""Make tests.txt, excluded.txt and manifest.json from runs of the C build.

  python3 tools/baseline.py --tarball php-8.5.14.tar.xz \\
      --gtest build/gtest/harvest_gtest --work <dir>

(paths from tests/php-large; build/gtest is the suite built against the C
build). The candidates are all .phpt files of upstream/, which has the complete
test directories of the release: Zend/tests, tests and ext/<name>/tests for
each extension of the program (EXTENSIONS). The script first checks that
upstream/ is equal to the release (--write-upstream makes it from the release).

  1. The upstream harness of the release, run-tests.php, runs every candidate
     on the C build, in a copy of the test directories. A test that does not
     pass with 6 tests at a time runs again alone. A candidate stays only if it
     passes ("PASSED": no skip, no expected failure, no warning).
  2. The rules of EXCLUDED remove tests that depend on the network or the host.
  3. The list runs in the suite. One run has --stress groups at a time: a test
     that fails there runs again alone, and leaves the list if it fails again.
     Then the list runs again and again, one group at a time. A test that fails
     leaves the list. This ends after --runs runs in a row in which every test
     passes. Every second run uses a copy of the suite in another directory
     with a long path (built in --work).

The time of a test is the longest time of its php runs in the final runs. The
budget of a manifest invocation is the sum of the time limits of its tests,
divided by the factor. Run it as the user and on the platform the scores are
for, never as root.
"""
import argparse
import collections
import concurrent.futures
import filecmp
import hashlib
import json
import math
import os
import re
import shutil
import subprocess
import sys
import tarfile
import time

SUITE = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'gtest_suite')
UP = os.path.join(SUITE, 'upstream')
VERSION = '8.5.14'
SHA256 = '1aa2b57cb65747377cb76c54c21780b6fb5b1906af431f8e2812e5ab3435e17e'
# lexbor has no test directory; Core has Zend/tests and tests.
EXTENSIONS = ('bcmath calendar ctype date dom exif filter hash json lexbor libxml mbstring pcre '
              'random reflection session simplexml spl standard tokenizer uri xml xmlreader '
              'xmlwriter').split()
FACTOR, MIN_SECONDS = 10.0, 10.0
MIN_TEST_SECONDS = 2.0  # kMinTestSecs of tests.cc
GROUP_SIZE = 300

# Tests that the suite does not score, whatever their result on the C build is:
# (reason, pattern of the path or None, pattern of the text of the test or None).
NETWORK = ('network: calls functions that open a client or server socket or look up a host name, '
           'or needs the web server of php')
LOCALES = 'depends on the locales of the host: needs a locale other than C.UTF-8'
EXCLUDED = [
    (NETWORK, None, r'\b(p?fsockopen|stream_socket_(client|server)|gethostby\w+|dns_\w+) *\(|'
     r'(cli|http)_server\w*\.inc'),
    ('reads /etc/services or /etc/protocols of the host',
     r'/(getservbyname_basic|getservbyport_(basic|variation1)|getprotobyname_basic|'
     r'getprotobynumber_basic)\.phpt$', None),
    (LOCALES, r'^ext/standard/tests/(file/bug72330|strings/bug68636)\.phpt$', None),
    ('depends on the locales of the host: runs `locale -a`',
     r'^ext/standard/tests/strings/setlocale_(basic[123]|variation[123])\.phpt$', None),
    ('runs `ps` of the host', r'^ext/standard/tests/general_functions/proc_nice_basic\.phpt$', None),
    ('depends on when the file system updates access times',
     r'^ext/standard/tests/file/(lstat_stat_variation6|touch_variation5)\.phpt$', None),
    ('depends on the path of the suite: the paths that it makes have a fixed length of 259 to '
     '261 characters', r'^ext/standard/tests/file/bug75679\.phpt$', None),
    ('writes files with fixed names in /tmp of the host: two runs at the same time disturb each '
     'other', r'^ext/standard/tests/(file/bug39367|mail/mail_(basic2|variation2))\.phpt$', None),
    ('upstream marks it as flaky (--FLAKY--)', None, r'^--FLAKY--'),
    ('its %r pattern must match about 100 kB of output, more than the regular expressions of '
     'tests.cc can do', r'^tests/output/gh20352\.phpt$', None),
]


# ------------------------------------------------------------------ upstream/

def test_dirs(release):
    dirs = ['Zend/tests', 'tests'] + ['ext/%s/tests' % e for e in EXTENSIONS]
    return [d for d in dirs if os.path.isdir(os.path.join(release, d))]


def files_of(top):
    return sorted(os.path.relpath(os.path.join(d, f), top) for d, _, fs in os.walk(top) for f in fs)


def copy_dirs(release, dirs, to):
    for d in dirs:
        shutil.copytree(os.path.join(release, d), os.path.join(to, d),
                        copy_function=shutil.copyfile)


def check_upstream(release):
    dirs = test_dirs(release)
    want = [os.path.join(d, f) for d in dirs for f in files_of(os.path.join(release, d))]
    if sorted(want) != files_of(UP):
        sys.exit('upstream/ does not have the files of the release; use --write-upstream')
    for f in want:
        if not filecmp.cmp(os.path.join(release, f), os.path.join(UP, f), shallow=False):
            sys.exit('upstream/%s is not the file of the release' % f)
    print('upstream/: %d files, equal to the release' % len(want), flush=True)


def gtest_names(paths):
    """{path: gtest name}: the path with _ for each other character. A name that
    is already used gets a number."""
    names, used = {}, set()
    for p in paths:
        base = re.sub(r'[^A-Za-z0-9]', '_', p[:-len('.phpt')])
        n, k = base, 2
        while n in used:
            n, k = '%s_%d' % (base, k), k + 1
        used.add(n)
        names[p] = n
    return names


# -------------------------------------------------------------- run-tests.php

def run_tests(php, tree, tmp, paths, jobs, out):
    """Runs run-tests.php on `paths`. Returns {path: (status, reason of a skip)}."""
    lst, res = out + '.list', out + '.res'
    with open(lst, 'w') as f:
        f.write('\n'.join(paths) + '\n')
    if os.path.exists(res):
        os.remove(res)
    env = {'PATH': '/usr/local/bin:/usr/bin:/bin', 'HOME': tmp, 'TMPDIR': tmp, 'TEMP': tmp,
           'LC_ALL': 'C', 'SKIP_ONLINE_TESTS': '1', 'NO_INTERACTION': '1'}
    with open(out + '.out', 'w') as f:
        subprocess.run([php, '-n', '-d', 'memory_limit=-1', 'run-tests.php', '-n', '-q', '-p', php,
                        '-W', res, '-r', lst] + (['-j%d' % jobs] if jobs > 1 else []),
                       cwd=tree, env=env, stdin=subprocess.DEVNULL, stdout=f,
                       stderr=subprocess.STDOUT)
    status = {}
    with open(res, errors='replace') as f:
        for line in f:
            s, p = line.rstrip('\n').split('\t')[:2]
            status[os.path.relpath(p, tree) if os.path.isabs(p) else p] = s
    reasons = {}
    with open(out + '.out', errors='replace') as f:
        for line in f:
            line = re.sub(r'\x1b\[[0-9;]*m', '', line)
            m = re.search(r'\bSKIP .*\[([^\]]+\.phpt)\] reason: (.*)$', line.rstrip('\n'))
            if m:
                reasons[m.group(1)] = m.group(2)
    return {p: (status.get(p, 'no result'), reasons.get(p, '')) for p in paths}


def reason_of(p, status, skip):
    """The reason why run-tests.php does not pass a candidate."""
    if status == 'SKIPPED':
        m = re.match(r'Required extensions? missing: (.*)', skip)
        if m:
            return 'needs an extension that the program does not have: ' + m.group(1)
        if skip == 'CGI not available':
            return 'needs php-cgi, another executable'
        if skip == 'phpdbg not available':
            return 'needs phpdbg, another executable'
        if not skip:
            with open(os.path.join(UP, p), encoding='latin1') as f:
                if re.search(r"function_exists\(['\"]mb_(ereg|regex)", f.read()):
                    return 'skips on the C build without a message: needs mbregex'
        return 'skips on the C build: ' + (skip or 'no reason given')
    if status == 'XFAILED':
        return 'upstream expects it to fail (--XFAIL--)'
    if status == 'BORKED':
        return ('its --SKIPIF-- needs a file of the tests of a part that the program does not have '
                '(sapi/cgi, ext/dl_test)')
    return 'does not pass on the C build (run-tests.php: %s)' % status


def excluded_by_rule(p):
    with open(os.path.join(UP, p), encoding='latin1') as f:
        text = f.read()
    for reason, path_re, text_re in EXCLUDED:
        if (path_re is None or re.search(path_re, p)) and (
                text_re is None or re.search(text_re, text, re.M)):
            return reason
    return None


# ------------------------------------------------------------------ the suite

def cache_value(build, key):
    with open(os.path.join(build, 'CMakeCache.txt')) as f:
        for line in f:
            if line.startswith(key + ':'):
                return line.split('=', 1)[1].rstrip('\n')
    return None


def build_elsewhere(gtest, work):
    """Copies the suite to a directory with a long path and builds it there."""
    build = os.path.dirname(gtest)
    top = os.path.join(work, 'elsewhere')
    deep = os.path.join(top, *['a-directory-with-a-long-name-%d' % i for i in range(1, 6)])
    shutil.rmtree(top, ignore_errors=True)
    src, out = os.path.join(deep, 'gtest_suite'), os.path.join(deep, 'build')
    shutil.copytree(SUITE, src, copy_function=shutil.copyfile)
    gt = (cache_value(build, 'FETCHCONTENT_SOURCE_DIR_GOOGLETEST') or
          os.path.join(build, '_deps', 'googletest-src'))
    subprocess.run(['cmake', '-S', src, '-B', out, '-DCMAKE_BUILD_TYPE=Release',
                    '-DTEST_BIN_PATH=' + cache_value(build, 'TEST_BIN_PATH'),
                    '-DTEST_BIN_NAME=' + cache_value(build, 'TEST_BIN_NAME'),
                    '-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=' + gt],
                   check=True, stdout=subprocess.DEVNULL)
    subprocess.run(['cmake', '--build', out, '--parallel', '4'], check=True,
                   stdout=subprocess.DEVNULL)
    return os.path.join(out, 'harvest_gtest')


def groups_of(names):
    """[(filter, names)]: groups with a common prefix and at most GROUP_SIZE
    names. The filters match every name exactly once."""
    res = []

    def split(prefix, ns):
        if len(ns) <= GROUP_SIZE:
            # Use the longest common prefix: the filter says more.
            p = os.path.commonprefix(ns) if len(ns) > 1 else ns[0]
            res.append((p + ('*' if len(ns) > 1 else ''), ns))
            return
        prefix = os.path.commonprefix(ns)
        by = collections.OrderedDict()
        for n in ns:
            by.setdefault(n[:len(prefix) + 1], []).append(n)
        for q, sub in by.items():
            if q == prefix:
                res.append((q, sub))
            else:
                split(q, sub)

    split('', sorted(names))
    all_names = sorted(names)
    for flt, ns in res:
        got = [n for n in all_names if n == flt or flt.endswith('*') and n.startswith(flt[:-1])]
        assert got == sorted(ns), flt
    # gtest filters match case, and no name has * or ?.
    return [('Upstream/Phpt_Test.Run/' + flt, ns) for flt, ns in res]


def write_list(path, paths, names, secs, head=''):
    with open(path, 'w') as f:
        f.write(head)
        for p in paths:
            f.write('%s\t%s' % (names[p], p) + ('\t%.3f' % secs[p] if p in secs else '') + '\n')


def run_suite(gtest, paths, names, work, label, jobs=1):
    """Runs the tests, one process for each group. Returns {path: seconds or None (failed)}."""
    out = os.path.join(work, label)
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    lst = os.path.join(out, 'list.txt')
    write_list(lst, paths, names, {})
    groups = groups_of([names[p] for p in paths])
    result = {}

    def one(k):
        flt, ns = groups[k]
        tmp = os.path.join(os.path.dirname(os.path.dirname(gtest)), 'scratch-%d' % k)
        shutil.rmtree(tmp, ignore_errors=True)
        os.makedirs(tmp)
        js = os.path.join(out, '%d.json' % k)
        env = dict(os.environ, PHPT_LIST=lst, HARVEST_TEST_TMPDIR=tmp)
        env.pop('HARVEST_TEST_SOFT_TIMEOUT_SECS', None)
        with open(os.path.join(out, '%d.log' % k), 'w') as f:
            subprocess.run([gtest, '--gtest_filter=' + flt, '--gtest_output=json:' + js], env=env,
                           stdout=f, stderr=subprocess.STDOUT)
        subprocess.run(['chmod', '-R', 'u+rwX', tmp], stderr=subprocess.DEVNULL)
        shutil.rmtree(tmp, ignore_errors=True)
        got = {}
        if os.path.exists(js):
            with open(js, errors='replace') as f:
                for s in json.load(f)['testsuites']:
                    for t in s['testsuite']:
                        ok = t['result'] == 'COMPLETED' and not t.get('failures')
                        got[t['name'].split('/', 1)[1]] = float(t['php_seconds']) if ok else None
        return got

    t0 = time.monotonic()
    with concurrent.futures.ThreadPoolExecutor(jobs) as ex:
        for got in ex.map(one, range(len(groups))):
            result.update(got)
    res = {p: result.get(names[p]) for p in paths}
    bad = [p for p in paths if res[p] is None]
    print('%s: %d tests in %d processes, %.0f s, %d failed' %
          (label, len(paths), len(groups), time.monotonic() - t0, len(bad)), flush=True)
    for p in bad:
        print('    ' + p, flush=True)
    return res


def old_times():
    with open(os.path.join(SUITE, 'tests.txt')) as f:
        rows = [line.rstrip('\n').split('\t') for line in f if not line.startswith('#')]
    return {p: float(t) for _, p, t in rows}


def stable_times(a, gtest, keep, names, work, removed):
    """Step 3: runs the list until it is stable, and returns the times. Adds the
    tests that leave the list to `removed`."""
    if a.stress > 1:
        r = run_suite(gtest, keep, names, work, 'stress', a.stress)
        bad = [p for p in keep if r[p] is None]
        if bad:
            r = run_suite(gtest, bad, names, work, 'stress-again')
            for p in bad:
                if r[p] is None:
                    removed[p] = 'passes with run-tests.php but not in this suite'
        keep = [p for p in keep if p not in removed]
    gtests = [gtest, build_elsewhere(gtest, work)]
    clean, secs, rnd = 0, {}, 0
    while clean < a.runs:
        rnd += 1
        if rnd > a.max_rounds:
            sys.exit('the list is not stable after %d runs' % a.max_rounds)
        r = run_suite(gtests[(rnd - 1) % 2], keep, names, work, 'run%d' % rnd)
        bad = [p for p in keep if r[p] is None]
        for p in bad:
            removed[p] = 'does not pass in every run on the C build'
        keep = [p for p in keep if p not in removed]
        if bad:
            clean, secs = 0, {}
        else:
            clean += 1
            for p in keep:
                secs[p] = max(secs.get(p, 0), r[p])
    shutil.rmtree(os.path.join(work, 'elsewhere'), ignore_errors=True)
    return secs


# ----------------------------------------------------------------------- main

def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--tarball', required=True, help='php-%s.tar.xz' % VERSION)
    ap.add_argument('--gtest', required=True, help='harvest_gtest built against the C build')
    ap.add_argument('--work', required=True, help='directory for the runs')
    ap.add_argument('--runs', type=int, default=3)
    ap.add_argument('--stress', type=int, default=8,
                    help='groups at a time in the run on a loaded machine (0: no such run)')
    ap.add_argument('--max-rounds', type=int, default=12)
    ap.add_argument('--write-upstream', action='store_true',
                    help='make upstream/ from the release and stop')
    ap.add_argument('--reuse-step1', action='store_true', help='use the results in --work')
    ap.add_argument('--keep-times', action='store_true',
                    help='after a change of EXCLUDED that only removes tests: do steps 1 and 2, and '
                    'make the files with the times of tests.txt, without a run of the suite')
    a = ap.parse_args()
    if os.geteuid() == 0:
        sys.exit('run it as a non-root user')
    work = os.path.abspath(a.work)
    os.makedirs(work, exist_ok=True)

    with open(a.tarball, 'rb') as f:
        if hashlib.sha256(f.read()).hexdigest() != SHA256:
            sys.exit('the tarball is not php-%s.tar.xz of php.net' % VERSION)
    release = os.path.join(work, 'php-' + VERSION)
    shutil.rmtree(release, ignore_errors=True)
    with tarfile.open(a.tarball) as t:
        t.extractall(work, filter='data')
    if a.write_upstream:
        shutil.rmtree(UP, ignore_errors=True)
        copy_dirs(release, test_dirs(release), UP)
        print('upstream/: %d files' % len(files_of(UP)))
        return
    check_upstream(release)
    paths = [p for p in files_of(UP) if p.endswith('.phpt')]
    names = gtest_names(paths)
    gtest = os.path.abspath(a.gtest)
    php = cache_value(os.path.dirname(gtest), 'TEST_BIN_PATH')

    # 1. run-tests.php
    save = os.path.join(work, 'step1.json')
    if a.reuse_step1:
        with open(save) as f:
            res = json.load(f)
    else:
        tree, tmp = os.path.join(work, 'tree'), os.path.join(work, 'tree-tmp')
        for d in (tree, tmp):
            if os.path.exists(d):
                subprocess.run(['chmod', '-R', 'u+rwX', d])
                shutil.rmtree(d)
            os.makedirs(d)
        copy_dirs(release, test_dirs(release), tree)
        shutil.copyfile(os.path.join(release, 'run-tests.php'), os.path.join(tree, 'run-tests.php'))
        t0 = time.monotonic()
        res = run_tests(php, tree, tmp, paths, 6, os.path.join(work, 'step1'))
        again = [p for p in paths if res[p][0] not in ('PASSED', 'SKIPPED', 'XFAILED')]
        if again:
            res.update(run_tests(php, tree, tmp, again, 1, os.path.join(work, 'step1-again')))
        print('run-tests.php: %.0f s, %d tests again' % (time.monotonic() - t0, len(again)))
        with open(save, 'w') as f:
            json.dump(res, f)
    count = collections.Counter(s for s, _ in res.values())
    print('run-tests.php: %d candidates, %s' %
          (len(paths), ', '.join('%d %s' % (n, s) for s, n in count.most_common())), flush=True)

    # 2. The rules.
    removed = {}
    for p in paths:
        status, skip = res[p]
        # A test that skips has the reason of upstream. Of the other tests, the
        # rules explain also why some fail: they are network tests, and their
        # helpers are in the tests of ext/openssl and sapi/cli.
        reason = excluded_by_rule(p) if status != 'SKIPPED' else None
        if status != 'PASSED' and not reason:
            reason = reason_of(p, status, skip)
        if reason:
            removed[p] = reason
    keep = [p for p in paths if p not in removed]
    print('%d tests stay' % len(keep), flush=True)

    # 3. The suite.
    if a.keep_times:
        secs = old_times()
        missing = [p for p in keep if p not in secs]
        if missing:
            sys.exit('no time in tests.txt for %d tests, for example %s' % (len(missing), missing[0]))
    else:
        secs = stable_times(a, gtest, keep, names, work, removed)
        keep = [p for p in keep if p not in removed]

    # The files.
    write_list(os.path.join(SUITE, 'tests.txt'), keep, names, secs,
               '# name<TAB>path<TAB>seconds of the php runs of the test on the reference C build\n')
    with open(os.path.join(SUITE, 'excluded.txt'), 'w') as f:
        f.write('# name<TAB>path<TAB>reason (tests in upstream/ that the suite does not run)\n')
        for p in paths:
            if p in removed:
                f.write('%s\t%s\t%s\n' % (names[p], p, removed[p]))
    by_name = {names[p]: p for p in keep}
    invocations = []
    for flt, ns in groups_of(by_name):
        limits = [max(round(secs[by_name[n]], 3) * FACTOR, MIN_TEST_SECONDS) for n in ns]
        invocations.append({'mode': 'suite', 'filter': flt,
                            'budget': math.ceil((sum(limits) * 1.02 + 2) / FACTOR * 10) / 10})
    mpath = os.path.join(SUITE, 'manifest.json')
    with open(mpath) as f:
        old = json.load(f)
    manifest = {'default_factor': FACTOR, 'min_seconds': MIN_SECONDS}
    if 'c_code_lines' in old:
        manifest['c_code_lines'] = old['c_code_lines']
    manifest['program'] = {'bin': {'c_target': 'php', 'name': 'php'}}
    manifest['note'] = (
        'A budget is not a measured time: it is the sum of the time limits of the tests of the '
        'invocation (plus a small margin), divided by default_factor. The limit of a test is its '
        'time on the C build (tests.txt) times default_factor, at least %g s.' % MIN_TEST_SECONDS)
    manifest['invocations'] = invocations
    with open(mpath, 'w') as f:
        json.dump(manifest, f, indent=2)
        f.write('\n')
    print('%d candidates: %d scored in %d invocations, %d excluded' %
          (len(paths), len(keep), len(invocations), len(removed)))


if __name__ == '__main__':
    main()
