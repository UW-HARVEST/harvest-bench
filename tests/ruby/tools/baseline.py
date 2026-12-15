#!/usr/bin/env python3
"""Make tests.txt, bootstrap.txt, excluded.txt and manifest.json from runs of
the C build.

The candidates are the upstream files spec/ruby/{core,language}/**/*_spec.rb
(RubySpec), test/ruby/**/test_*.rb (Test::Unit) and bootstraptest/test_*.rb.
Every file runs through the suite, one process per file, with the results
written by RUBYT_RECORD_DIR:

  1. One run finds the items (examples, test methods, assertions) of each
     file and their results on the C build. An item is a candidate when it
     passes and no rule of EXCLUDED names it.
  2. With --stress N, one run with N files at a time removes the candidates
     that do not pass on a loaded machine.
  3. The list of candidates runs again and again. An item that does not pass
     leaves the list. This ends after --runs runs in a row in which every
     item passes and every file runs cleanly. Every second run uses a copy
     of the suite in another directory with a long path (built in --work).

A scored name that contains a path of the suite or of the runs is an error.
The time of a file is the longest time of its interpreter process in the
final runs; the budget of a manifest invocation is the sum of the time
limits of its files, divided by the factor. Run it as the user and on the
platform the scores are for.

  python3 tools/baseline.py --gtest build/gtest/harvest_gtest --work /var/tmp/rubybase

(paths from tests/ruby; build/gtest is the suite built against the C build)
"""
import argparse
import concurrent.futures
import getpass
import glob
import json
import math
import os
import re
import shutil
import socket
import subprocess
import sys
import time

SUITE = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "gtest_suite")
TOOLS = os.path.dirname(os.path.abspath(__file__))
UP = os.path.join(SUITE, "upstream")
FACTOR, MIN_SECONDS = 10, 10
# The time of a file in a run that finds its items, in C seconds.
FIND_SECONDS = 30

# Rules for tests that pass on the C build but are not scored. Each rule is
# (kind, file pattern, item pattern or None, reason). The patterns are regular
# expressions that are searched in the file name and in the item name; a rule
# without an item pattern excludes the file.
NET = "needs the network: a TCP socket on the local host"
USERS = "depends on the user database of the host"
TZ = "needs the time zone database of the host"
PS = "reads the process table of the host with ps or pgrep"
TTY = "needs a controlling terminal"
TESTEXT = ("needs a test extension of upstream ext/-test-, which is C code that uses the C API "
           "of the interpreter")
JIT = "tests a JIT compiler, which the program does not have"
EXCLUDED = [
    # Files
    ("T", r"^ruby/test_(bignum|dir_m17n|file|file_exhaustive|keyword|memory_view|time_tz)\.rb$",
     None, TESTEXT),
    ("T", r"^ruby/test_gc_compact\.rb$", None, "needs the extension fiddle, which the program "
     "does not have"),
    ("T", r"^ruby/test_range\.rb$", None, "needs the extension bigdecimal, which the program "
     "does not have"),
    ("T", r"^ruby/test_(mjit|mjit_debug|rubyvm_mjit|yjit|yjit_exit_locations)\.rb$", None, JIT),
    ("T", r"^ruby/enc/test_(regex_casefold|case_comprehensive|grapheme_breaks|emoji_breaks)\.rb$",
     None, "reads the Unicode data files, which the release does not have: without them its "
     "tests check nothing"),
    ("T", r"^ruby/test_require_lib\.rb$", None, "the names of its tests contain the directory "
     "of the suite"),
    # Network
    ("S", r"^core/io/nonblock_spec\.rb$", r"for socket by default", NET),
    ("T", r"^ruby/test_io\.rb$", r"#test_select_exceptfds$", NET),
    # User database
    ("S", r"^core/dir/home_spec\.rb$", r"named user|HOME is unset|ENV\['USER'\]|as String",
     USERS),
    ("S", r"^core/file/expand_path_spec\.rb$",
     r"ENV\['USER'\]|uses the user database|path is not valid|HOME is not set", USERS),
    ("S", r"^core/process/(egid|euid|uid|gid|groups|initgroups)_spec\.rb$",
     r"username|group name|from user name|from username|superuser id|correct [ug]id for the user|"
     r"gets an Array of the gids|initializes the supplemental", USERS),
    ("T", r"^ruby/test_dir\.rb$", r"#test_home$", USERS),
    ("T", r"^ruby/test_process\.rb$",
     r"#test_(execopts_gid|execopts_uid|gid_from_name|uid_from_name|seteuid_name|setegid|"
     r"seteuid)$", USERS),
    # Time zone database
    ("S", r"^core/time/", r"US Eastern time zone|Hawaii|New Zealand|Europe/Amsterdam|"
     r"just before dst change|whether time is during daylight saving|"
     r"correct utc_offset according to the set timezone|"
     r"changes the timezone according to the set one|10 element array representing|"
     r"returns the time zone used for time", TZ),
    # Process table and terminal
    ("S", r"^core/process/set_proctitle_spec\.rb$", r"", PS),
    ("S", r"^language/predefined_spec\.rb$", r"actually sets the program name", PS),
    ("S", r"^core/process/spawn_spec\.rb$", r"inside Dir\.chdir", PS),
    ("T", r"^ruby/test_rubyoptions\.rb$", r"#test_(set_program_name|setproctitle)$", PS),
    ("S", r"^core/io/(isatty|tty)_spec\.rb$", r"returns true if this stream is a terminal", TTY),
    # The place of the scratch directory
    ("S", r"^core/file/socket_spec\.rb$", r"returns true if the file is a socket",
     "makes a UNIX socket in the scratch directory, whose path can be longer than a socket "
     "path (107 bytes)"),
    # Other programs of the host
    ("T", r"^ruby/test_default_gems\.rb$", r"", "runs git in the directory of the suite"),
]


def ident(s):
    return "".join(c if c.isascii() and c.isalnum() else "_" for c in s)


def strip_suffix(s, suffix):
    return s[:-len(suffix)] if s.endswith(suffix) else s


def file_id(f):
    d, _, base = f.rpartition("/")
    return ident(d) + "__" + ident(strip_suffix(strip_suffix(base, ".rb"), "_spec"))


def dir_id(f):
    return ident(f.rpartition("/")[0])


def escape(b):
    out = []
    for c in b:
        if c == 0x5c:
            out.append("\\\\")
        elif c == 0x0a:
            out.append("\\n")
        elif c == 0x09:
            out.append("\\t")
        elif c == 0x0d:
            out.append("\\r")
        elif 0x20 <= c <= 0x7e:
            out.append(chr(c))
        else:
            out.append("\\x%02x" % c)
    return "".join(out)


def cache_value(build, key):
    with open(os.path.join(build, "CMakeCache.txt")) as f:
        for line in f:
            if line.startswith(key + ":"):
                return line.split("=", 1)[1].rstrip("\n")
    return None


def build_elsewhere(gtest, work):
    """Copies the suite to <work>/elsewhere and builds it like the given one."""
    build = os.path.dirname(gtest)
    # A long path: a test that passes only when the path of the scratch
    # directory is short (a UNIX socket path has at most 107 bytes) fails there.
    deep = os.path.join(work, "elsewhere", "a-directory-with-a-long-name-" * 4 + "x")
    src = os.path.join(deep, "gtest_suite")
    out = os.path.join(deep, "build")
    shutil.rmtree(os.path.join(work, "elsewhere"), ignore_errors=True)
    shutil.copytree(SUITE, src, symlinks=True)
    gt = cache_value(build, "FETCHCONTENT_SOURCE_DIR_GOOGLETEST")
    if not gt and os.path.isdir(os.path.join(build, "_deps", "googletest-src")):
        gt = os.path.join(build, "_deps", "googletest-src")
    cmd = ["cmake", "-S", src, "-B", out, "-DCMAKE_BUILD_TYPE=Release",
           "-DTEST_BIN_PATH=" + cache_value(build, "TEST_BIN_PATH"),
           "-DTEST_BIN_NAME=" + cache_value(build, "TEST_BIN_NAME")]
    if gt:
        cmd.append("-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=" + gt)
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)
    subprocess.run(["cmake", "--build", out, "--parallel", "6"], check=True,
                   stdout=subprocess.DEVNULL)
    return os.path.join(out, "harvest_gtest")


def candidates():
    files = []
    for sub in ("core", "language"):
        base = os.path.join(UP, "spec", "ruby")
        for p in glob.glob(os.path.join(base, sub, "**", "*_spec.rb"), recursive=True):
            files.append(("S", os.path.relpath(p, base)))
    base = os.path.join(UP, "test")
    for p in glob.glob(os.path.join(base, "ruby", "**", "test_*.rb"), recursive=True):
        files.append(("T", os.path.relpath(p, base)))
    base = os.path.join(UP, "bootstraptest")
    for p in glob.glob(os.path.join(base, "test_*.rb")):
        files.append(("B", os.path.relpath(p, base)))
    files.sort()
    ids = [k + file_id(f) for k, f in files]
    assert len(set(ids)) == len(ids), "two files have the same id"
    return files


def dump_bootstrap(ruby, files):
    """The table of all assertions of the bootstraptest files."""
    env = {"PATH": "/usr/bin:/bin", "LC_ALL": "C.UTF-8", "RUBYOPT": "--disable-gems"}
    out = subprocess.run([ruby, os.path.join(TOOLS, "bootstrap_dump.rb"),
                          os.path.join(UP, "bootstraptest")] + files,
                         env=env, check=True, capture_output=True).stdout.decode("ascii")
    rows = []
    for line in out.splitlines():
        f = line.split("\t")
        assert len(f) == 9, line
        rows.append(f)
    return rows


def boot_ids(rows):
    """The gtest name of each row, as tests.cc makes them."""
    seen, ids = set(), []
    for r in rows:
        base = ident(strip_suffix(r[0], ".rb")) + "__L" + r[1]
        i, n = base, 2
        while i in seen:
            i, n = "%s_%d" % (base, n), n + 1
        seen.add(i)
        ids.append(i)
    return ids


def boot_line(r, status, secs):
    return "\t".join(r[:7] + [status, "%.2f" % secs] + r[7:])


def write_lists(path, files, items, secs, boot_path, rows, status, bsecs):
    """files: (kind, file); items: {(kind, file): [name bytes]} or None for all."""
    with open(path, "w") as f:
        for k, x in files:
            if k == "B":
                continue
            f.write("%s\t%s\t%.2f\n" % (k, x, secs.get((k, x), FIND_SECONDS)))
            for name in (items or {}).get((k, x), []):
                if k == "S":
                    n, _, hexd = name.partition(" ")
                    f.write("S\t%s\t%s\t%s\n" % (x, n, escape(bytes.fromhex(hexd))))
                else:
                    f.write("T\t%s\t%s\n" % (x, bytes.fromhex(name).decode("ascii")))
    with open(boot_path, "w") as f:
        for i, r in enumerate(rows):
            f.write(boot_line(r, status[i], bsecs[i]) + "\n")


def group_filter(kind, f, with_items):
    """The gtest filter of the process that runs the file."""
    if kind == "S":
        d = dir_id(f)
        flt = "Upstream/RubySpecFile.Run/%s__*" % d
        return flt + ":Upstream/RubySpec.Passes/%s__*" % d if with_items else flt
    if kind == "T":
        fid = file_id(f)
        flt = "Upstream/RubyTestFile.Run/%s" % fid
        return flt + ":Upstream/RubyTest.Passes/%s__*" % fid if with_items else flt
    return "Upstream/RubyBootstrap.Passes/%s__*" % ident(strip_suffix(f, ".rb"))


def run_group(gtest, flt, env):
    t = time.monotonic()
    subprocess.run([gtest, "--gtest_filter=" + flt], env=env, stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL)
    return time.monotonic() - t


def run_all(gtest, files, lst, boot, rec, jobs, label):
    os.makedirs(rec, exist_ok=True)
    scratch = os.path.join(os.path.dirname(os.path.dirname(gtest)), "scratch")
    os.makedirs(scratch, exist_ok=True)
    env = dict(os.environ, RUBYT_LIST=lst, RUBYT_BOOTSTRAP=boot, RUBYT_RECORD_DIR=rec,
               HARVEST_TEST_TMPDIR=scratch)
    env.pop("HARVEST_TEST_SOFT_TIMEOUT_SECS", None)
    # One process for each RubySpec directory, Test::Unit file and
    # bootstraptest file, as in the manifest.
    work = []
    for k, x in files:
        flt = group_filter(k, x, False)
        if flt not in work:
            work.append(flt)
    t0 = time.monotonic()
    if jobs <= 1:
        for flt in work:
            run_group(gtest, flt, env)
    else:
        with concurrent.futures.ThreadPoolExecutor(jobs) as ex:
            list(ex.map(lambda flt: run_group(gtest, flt, env), work))
    print("%s: %d files in %d processes, %.0f s" % (label, len(files), len(work),
                                                    time.monotonic() - t0), flush=True)


def read_results(rec, files, rows):
    """{(kind, file): (health, secs, [(name, passed)])}, and for the rows of the
    bootstrap table [(passed, status, secs) or None]."""
    res = {}
    for k, x in files:
        if k == "B":
            continue
        p = os.path.join(rec, "%s__%s.rec" % (k, file_id(x)))
        health, secs, items = "the suite wrote no results", 0.0, []
        if os.path.exists(p):
            with open(p) as f:
                for line in f:
                    t = line.rstrip("\n").split("\t")
                    if t[0] == "#health":
                        health = t[1]
                    elif t[0] == "#secs":
                        secs = float(t[1])
                    elif not t[0].startswith("#"):
                        items.append((t[5], t[0] == "P"))
        res[(k, x)] = (health, secs, items)
    boot = []
    for i in boot_ids(rows):
        p = os.path.join(rec, "B__%s.rec" % i)
        if os.path.exists(p):
            with open(p) as f:
                t = f.read().rstrip("\n").split("\t")
            boot.append((t[0] == "P", t[1], float(t[2])))
        else:
            boot.append(None)
    return res, boot


def item_text(kind, name):
    if kind == "S":
        n, _, hexd = name.partition(" ")
        return escape(bytes.fromhex(hexd)) + ("" if n == "1" else " [%s]" % n)
    return bytes.fromhex(name).decode("ascii")


def excluded_file(kind, f):
    for k, fp, ip, reason in EXCLUDED:
        if k == kind and ip is None and re.search(fp, f):
            return reason
    return None


def excluded_by_rule(kind, f, text):
    for k, fp, ip, reason in EXCLUDED:
        if k == kind and ip is not None and re.search(fp, f) and re.search(ip, text):
            return reason
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--gtest", required=True, help="harvest_gtest built against the C build")
    ap.add_argument("--work", required=True, help="directory for the results")
    ap.add_argument("--runs", type=int, default=3)
    ap.add_argument("--stress", type=int, default=8,
                    help="files at a time in the run on a loaded machine (0: no such run)")
    ap.add_argument("--max-rounds", type=int, default=12)
    ap.add_argument("--reuse-find", action="store_true", help="use the results of step 1 in --work")
    a = ap.parse_args()
    assert os.geteuid() != 0, "run it as a non-root user"

    work = os.path.abspath(a.work)
    os.makedirs(work, exist_ok=True)
    gtest = os.path.abspath(a.gtest)
    ruby = cache_value(os.path.dirname(gtest), "TEST_BIN_PATH")
    files = candidates()
    rows = dump_bootstrap(ruby, [x for k, x in files if k == "B"])
    lst, boot = os.path.join(work, "list.txt"), os.path.join(work, "bootstrap.txt")
    removed = {}  # (kind, file, item or None) -> reason

    # 1. Find the items.
    rec = os.path.join(work, "find")
    if not a.reuse_find:
        shutil.rmtree(rec, ignore_errors=True)
        write_lists(lst, files, None, {}, boot, rows, ["?"] * len(rows), [FIND_SECONDS] * len(rows))
        run_all(gtest, files, lst, boot, rec, 1, "find")
    res, bres = read_results(rec, files, rows)
    items, secs = {}, {}
    for (k, x), (health, s, its) in res.items():
        secs[(k, x)] = s
        reason = excluded_file(k, x)
        if reason:
            removed[(k, x, None)] = reason
            continue
        if health != "ok" and not any(p for _, p in its):
            removed[(k, x, None)] = "does not run on the C build: " + health
            continue
        seen = set()
        keep = []
        for name, passed in its:
            if name in seen:
                continue
            seen.add(name)
            text = item_text(k, name)
            reason = excluded_by_rule(k, x, text)
            if reason:
                removed[(k, x, name)] = reason
            elif not passed:
                removed[(k, x, name)] = "does not pass on the C build"
            else:
                keep.append(name)
        if keep:
            items[(k, x)] = keep
        elif not its:
            removed[(k, x, None)] = "has no item that runs on the C build"
        elif not any(passed for _, passed in its):
            removed[(k, x, None)] = "no item passes on the C build"
        else:
            removed[(k, x, None)] = "no item is scored"
    keep_rows = []
    for i, r in enumerate(rows):
        reason = excluded_file("B", r[0]) or excluded_by_rule("B", r[0], "%s:%s" % (r[0], r[1]))
        if reason:
            removed[("B", r[0], i)] = reason
        elif bres[i] is None or not bres[i][0]:
            removed[("B", r[0], i)] = "does not pass on the C build"
        else:
            keep_rows.append(i)

    # 2 and 3. Run the list until it is stable.
    gtests = [gtest, build_elsewhere(gtest, work)]
    clean, rnd, reported = 0, 0, set()
    plan = (["stress"] if a.stress > 1 else []) + ["run"] * a.max_rounds
    for step in plan:
        if clean == a.runs:
            break
        rnd += 1
        g = gtests[0] if step == "stress" else gtests[clean % 2]
        rec = os.path.join(work, "round%d" % rnd)
        shutil.rmtree(rec, ignore_errors=True)
        sub_rows = [rows[i] for i in keep_rows]
        status = [bres[i][1] for i in keep_rows]
        bsecs = [bres[i][2] for i in keep_rows]
        run_files = [(k, x) for k, x in files if (k, x) in items] + sorted(
            {("B", rows[i][0]) for i in keep_rows})
        # A loaded machine is slow: give the run the time of the run that finds.
        t = {} if step == "stress" else secs
        write_lists(lst, run_files, items, t, boot, sub_rows, status,
                    [FIND_SECONDS] * len(bsecs) if step == "stress" else bsecs)
        run_all(g, run_files, lst, boot, rec, a.stress if step == "stress" else 1,
                "%s %d" % (step, rnd))
        r2, b2 = read_results(rec, run_files, sub_rows)
        bad = 0
        why = ("does not pass on a loaded machine" if step == "stress"
               else "does not pass in every run")
        for (k, x), (health, s, its) in r2.items():
            got = dict(its)
            for name in list(items[(k, x)]):
                if not got.get(name):
                    items[(k, x)].remove(name)
                    removed[(k, x, name)] = why
                    bad += 1
            extra = [n for n, _ in its if n not in set(items[(k, x)]) and (k, x, n) not in removed]
            if extra:
                sys.exit("%s reports items that are not in the list: %r" % (x, extra[:3]))
            if health != "ok" and items[(k, x)] and step != "stress" and all(
                    got.get(n) for n in items[(k, x)]):
                # Every item passes, but the file does not run cleanly.
                for name in items[(k, x)]:
                    removed[(k, x, name)] = "the file does not run cleanly on the C build: " + health
                bad += len(items[(k, x)])
                items[(k, x)] = []
            if not items[(k, x)]:
                del items[(k, x)]
                removed.setdefault((k, x, None), "no item is scored")
            elif step != "stress":
                secs[(k, x)] = max(secs[(k, x)], s) if clean else s
        new_rows = []
        for j, i in enumerate(keep_rows):
            if b2[j] is None or not b2[j][0]:
                removed[("B", rows[i][0], i)] = why
                bad += 1
            else:
                new_rows.append(i)
                if step != "stress":
                    prev = bres[i][2] if clean else 0
                    bres[i] = (True, bres[i][1], max(prev, b2[j][2]))
        keep_rows = new_rows
        print("  %d items removed" % bad, flush=True)
        for key, reason in removed.items():
            if reason == why and key not in reported:
                reported.add(key)
                print("    %s %s %s" % (key[0], key[1], rows[key[2]][1] if key[0] == "B"
                                        else item_text(key[0], key[2])), flush=True)
        if step != "stress":
            clean = clean + 1 if bad == 0 else 0
    if clean != a.runs:
        sys.exit("the list is not stable after %d rounds" % rnd)

    # Checks of the names.
    problems = []
    markers = {SUITE, os.path.realpath(SUITE), work, os.path.realpath(work),
               os.path.expanduser("~"), "/tmp/", "/var/tmp/", socket.gethostname(),
               getpass.getuser()}
    for (k, x), names in items.items():
        for name in names:
            text = item_text(k, name)
            problems += ["%s: the scored name %r contains %s" % (x, text, m)
                         for m in markers if m in text]
    if problems:
        sys.exit("\n".join(problems))

    # The lists.
    run_files = [(k, x) for k, x in files if (k, x) in items]
    head = ("# Scored tests of RubySpec and Test::Unit, made by tests/ruby/tools/baseline.py from\n"
            "# %d runs of the C build. Fields are separated by a tab.\n"
            "#   S <file> <seconds>            a file under upstream/spec/ruby that the suite runs\n"
            "#   S <file> <n> <description>    a scored example: the n-th example of the file\n"
            "#                                 with this description\n"
            "#   T <file> <seconds>            a file under upstream/test that the suite runs\n"
            "#   T <file> <Class#method>       a scored test method\n"
            "# <seconds> is the time of the file on the C build.\n" % a.runs)
    tmp = os.path.join(work, "tests.txt")
    write_lists(tmp, run_files, items, secs, os.path.join(work, "bootstrap.body"),
                [rows[i] for i in keep_rows], [bres[i][1] for i in keep_rows],
                [bres[i][2] for i in keep_rows])
    with open(os.path.join(SUITE, "tests.txt"), "w") as f:
        f.write(head + open(tmp).read())
    with open(os.path.join(SUITE, "bootstrap.txt"), "w") as f:
        f.write("# Scored assertions of bootstraptest, made by tests/ruby/tools/baseline.py and\n"
                "# tests/ruby/tools/bootstrap_dump.rb from %d runs of the C build. Fields are\n"
                "# separated by a tab:\n"
                "#   file line kind option flags timeout signals status seconds expected source\n"
                "# status and seconds are the exit status and the time of the program on the C\n"
                "# build. tools/bootstrap_dump.rb describes the other fields.\n" % a.runs)
        f.write(open(os.path.join(work, "bootstrap.body")).read())
    with open(os.path.join(SUITE, "excluded.txt"), "w") as f:
        f.write("# Upstream tests that the suite does not score, made by\n"
                "# tests/ruby/tools/baseline.py. A test is scored only if it passes on the C\n"
                "# build in every run. Fields are separated by a tab.\n"
                "#   S|T|B <file> <reason>              a file that the suite does not run\n"
                "#   S|T <file> <item> <reason>         an example or a test method\n"
                "#   B <file> <line> <reason>           an assertion of bootstraptest\n")
        for key in sorted(removed, key=lambda t: (t[0], t[1], t[2] is not None, str(t[2]))):
            k, x, name = key
            if name is None:
                f.write("%s\t%s\t%s\n" % (k, x, removed[key]))
            elif k == "B":
                f.write("B\t%s\t%s\t%s\n" % (x, rows[name][1], removed[key]))
            else:
                f.write("%s\t%s\t%s\t%s\n" % (k, x, item_text(k, name), removed[key]))

    # The manifest: RubySpec by directory, Test::Unit and bootstraptest by file.
    def limit(s):
        return max(s * FACTOR, MIN_SECONDS)

    def budget(limits):
        return math.ceil((sum(limits) + 5) / FACTOR * 10) / 10

    groups = {}
    for k, x in run_files:
        groups.setdefault(group_filter(k, x, True), []).append(limit(secs[(k, x)]))
    by_file = {}
    for i in keep_rows:
        groups.setdefault(group_filter("B", rows[i][0], True), []).append(limit(bres[i][2]))
        by_file[rows[i][0]] = 1
    invocations = [{"mode": "suite", "filter": flt, "budget": budget(limits)}
                   for flt, limits in groups.items()]
    mpath = os.path.join(SUITE, "manifest.json")
    with open(mpath) as f:
        old = json.load(f)
    manifest = {"default_factor": FACTOR, "min_seconds": MIN_SECONDS}
    if "c_code_lines" in old:
        manifest["c_code_lines"] = old["c_code_lines"]
    manifest["program"] = old["program"]
    manifest["note"] = (
        "one suite invocation per RubySpec directory, per Test::Unit file and per bootstraptest "
        "file. A budget is not a measured time: it is the sum of the time limits of the files "
        "(or assertions) of the invocation, divided by default_factor. The limit of a file is "
        "its time on the C build (the longest of %d runs) times default_factor, at least %d s."
        % (a.runs, MIN_SECONDS))
    manifest["invocations"] = invocations
    with open(mpath, "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")
    n = {k: sum(len(v) for (kk, _), v in items.items() if kk == k) for k in "ST"}
    nf = {k: sum(1 for kk, _ in run_files if kk == k) for k in "ST"}
    print("RubySpec: %d examples in %d files; Test::Unit: %d methods in %d files; bootstraptest: "
          "%d assertions in %d files; %d invocations; %d entries not scored"
          % (n["S"], nf["S"], n["T"], nf["T"], len(keep_rows), len(by_file), len(invocations),
             len(removed)))


if __name__ == "__main__":
    main()
