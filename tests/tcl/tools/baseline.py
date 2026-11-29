#!/usr/bin/env python3
"""Make tests.txt, excluded.txt and manifest.json from runs of the C build.

Runs every file of gtest_suite/tests.candidates.txt through the suite (one
process per file, as the runner does), --runs times in a row, with the records
written by TCLT_RECORD_DIR. Every second run uses a copy of the suite in
another directory (built in --work), so that names that depend on the location
of the suite or of the run show up. Then:
  - a sub-test is scored when it passes in every run, under the same name;
    a scored name that still contains a path of the suite or of the runs is
    an error;
  - a file with more than --whole sub-tests that pass is scored as a whole;
  - a file with no scored sub-test is not run;
  - the budget of a file is the longest time of its process, in seconds.
Run it as the user and on the platform the scores are for.

  python3 tools/baseline.py --gtest build/gtest/harvest_gtest --work /tmp/tclbase

(paths from tests/tcl; build/gtest is the suite built against the C build)
"""
import argparse
import getpass
import json
import math
import os
import shutil
import socket
import subprocess
import sys
import time
from collections import Counter

SUITE = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "gtest_suite")
FACTOR, MIN_SECONDS = 10, 10

# Files that are not run although some of their sub-tests pass on the C build.
EXCLUDED = {
    "icu.test": "needs the ICU library of the system, which Tcl loads at run time",
    "socket.test": "local TCP sockets: results depend on the network setup and on other "
                   "processes on the machine",
}


def ident(s):
    return "".join(c if c.isalnum() else "_" for c in s)


def file_id(f):
    return ident(f[:-5] if f.endswith(".test") else f)


def fnv1a(names):
    h = 14695981039346656037
    for n in names:
        for c in n.encode("utf-8", "surrogateescape") + b"\n":
            h = ((h ^ c) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return "%016x" % h


def read_record(path):
    health, rows = None, []
    with open(path, encoding="utf-8", errors="surrogateescape") as f:
        for line in f:
            line = line.rstrip("\n")
            if line.startswith("#health\t"):
                health = line.split("\t", 1)[1]
                continue
            p, fl, s, stop, name, reason = line.split("\t", 5)
            rows.append((name, int(p), int(fl), int(s), stop == "1", reason))
    return health, rows


def cache_value(build, key):
    with open(os.path.join(build, "CMakeCache.txt")) as f:
        for line in f:
            if line.startswith(key + ":"):
                return line.split("=", 1)[1].rstrip("\n")
    return None


def build_elsewhere(gtest, work):
    """Copies the suite to <work>/elsewhere and builds it like the given one."""
    build = os.path.dirname(gtest)
    src = os.path.join(work, "elsewhere", "gtest_suite")
    out = os.path.join(work, "elsewhere", "build")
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
    return os.path.join(out, "harvest_gtest"), src


def run_all(gtests, files, work, runs):
    lst = os.path.join(work, "all.txt")
    with open(lst, "w") as f:
        f.write("".join(x + "\n" for x in files))
    times = {x: [] for x in files}
    for r in range(runs):
        gtest = gtests[r % len(gtests)]
        rec = os.path.join(work, "run%d" % (r + 1))
        os.makedirs(rec, exist_ok=True)
        scratch = os.path.join(os.path.dirname(os.path.dirname(gtest)), "scratch")
        os.makedirs(scratch, exist_ok=True)
        for x in files:
            env = dict(os.environ, TCLT_LIST=lst, TCLT_RECORD_DIR=rec, HARVEST_TEST_TMPDIR=scratch)
            env.pop("HARVEST_TEST_SOFT_TIMEOUT_SECS", None)
            t = time.monotonic()
            subprocess.run([gtest, "--gtest_filter=Upstream/TclFile.Run/" + file_id(x)],
                           env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            times[x].append(time.monotonic() - t)
            print("run %d %-28s %6.1f s" % (r + 1, x, times[x][-1]), flush=True)
    return times


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--gtest", required=True, help="harvest_gtest built against the C build")
    ap.add_argument("--work", required=True, help="directory for the records")
    ap.add_argument("--runs", type=int, default=3)
    ap.add_argument("--whole", type=int, default=10000)
    ap.add_argument("--reuse", action="store_true", help="use the records in --work")
    a = ap.parse_args()

    with open(os.path.join(SUITE, "tests.candidates.txt")) as f:
        files = [l.strip() for l in f if l.strip() and not l.startswith("#")]
    ids = [file_id(x) for x in files]
    assert len(set(ids)) == len(ids) and not any("__" in i for i in ids)
    os.makedirs(a.work, exist_ok=True)
    assert os.geteuid() != 0, "run it as a non-root user"
    tpath = os.path.join(a.work, "times.json")
    if a.reuse:
        with open(tpath) as f:
            times = json.load(f)
    else:
        gtest = os.path.abspath(a.gtest)
        times = run_all([gtest, build_elsewhere(gtest, a.work)[0]], files, a.work, a.runs)
        with open(tpath, "w") as f:
            json.dump(times, f, indent=1)

    tests, excl_files, excl_subs, invocations = [], [], [], []
    problems = []
    work = os.path.abspath(a.work)
    # Text that is the same on this machine but differs on others.
    markers = {SUITE, os.path.realpath(SUITE), work, os.path.realpath(work),
               os.path.expanduser("~"), "/tmp/", "/var/tmp/", socket.gethostname(),
               getpass.getuser()}
    for x in files:
        recs = [read_record(os.path.join(a.work, "run%d" % (r + 1), x + ".rec"))
                for r in range(a.runs)]
        order, per = [], {}
        for _, rows in recs:
            for name, p, fl, s, stop, reason in rows:
                if name not in per:
                    order.append(name)
                    per[name] = []
        for r, (_, rows) in enumerate(recs):
            for name, p, fl, s, stop, reason in rows:
                per[name].append((p, fl, s, stop, reason))
        scored = Counter()
        unscored = []
        for name in order:
            res = per[name]
            good = len(res) == a.runs and all(fl == 0 and not stop and p > 0
                                             for p, fl, s, stop, _ in res)
            if good:
                if any(p != 1 for p, *_ in res):
                    problems.append("%s: %s passes more than once in a run" % (x, name))
                scored[name] = 1
                continue
            npass = sum(1 for p, fl, s, stop, _ in res if p > 0 and fl == 0 and not stop)
            if len(res) < a.runs:
                why = "not reported in every run (the name changes between runs)"
            elif npass:
                why = "passes in %d of %d runs" % (npass, a.runs)
            elif len(res) == a.runs and all(s and not p and not fl for p, fl, s, stop, _ in res):
                why = "skipped: " + res[0][4].split("SKIPPED: ", 1)[-1]
            elif all(fl for p, fl, s, stop, _ in res):
                why = "fails on the C build"
            else:
                why = "does not pass on the C build"
            unscored.append((name, why))
        n = sum(scored.values())
        if x in EXCLUDED:
            excl_files.append((x, EXCLUDED[x]))
            continue
        if n == 0:
            if not order:
                excl_files.append((x, "reports no sub-tests"))
            else:
                kinds = Counter("skipped" if w.startswith("skipped") else
                                "failed" if w.startswith("fails") else "other"
                                for _, w in unscored)
                excl_files.append((x, "no sub-test passes on the C build (%s)" % ", ".join(
                    "%d %s" % (c, k) for k, c in sorted(kinds.items()))))
            continue
        for h, _ in recs:
            if h != "ok":
                problems.append("%s: the C run is not clean: %s" % (x, h))
        problems += ["%s: the scored name %r contains the path %s" % (x, name, m)
                     for name in scored for m in markers if m in name]
        excl_subs += [(x, name, why) for name, why in unscored]
        fid = file_id(x)
        tests.append(x)
        if n > a.whole:
            names = sorted(scored.elements(), key=lambda s: s.encode("utf-8", "surrogateescape"))
            tests.append("%s\t*\t%d\t%s" % (x, n, fnv1a(names)))
            tests += ["%s\t-\t%s" % (x, name) for name, _ in unscored]
            flt = "Upstream/TclFile.Run/" + fid
        else:
            tests += ["%s\t%s" % (x, name) for name in order if scored[name]]
            flt = "Upstream/TclFile.Run/%s:Upstream/TclSubTest.Passes/%s__*" % (fid, fid)
        budget = max(0.1, math.ceil(max(times[x]) * 10) / 10)
        invocations.append({"mode": "suite", "filter": flt, "budget": budget})

    if problems:
        sys.exit("\n".join(problems))
    with open(os.path.join(SUITE, "tests.txt"), "w", encoding="utf-8",
              errors="surrogateescape") as f:
        f.write("# Scored sub-tests, made by tests/tcl/tools/baseline.py from %d runs of the C\n"
                "# build.\n"
                "#   <file>                               a test file that the suite runs\n"
                "#   <file> TAB <sub-test>                a scored sub-test\n"
                "#   <file> TAB * TAB <count> TAB <digest>  the file is scored as a whole: the\n"
                "#       count and FNV-1a digest of the sorted names of its passing sub-tests\n"
                "#   <file> TAB - TAB <sub-test>          in such a file: a sub-test that is\n"
                "#       not scored\n" % a.runs)
        f.write("".join(l + "\n" for l in tests))
    with open(os.path.join(SUITE, "excluded.txt"), "w", encoding="utf-8",
              errors="surrogateescape") as f:
        f.write("# Upstream test files that the suite does not run, and the sub-tests of the\n"
                "# files it runs that it does not score, made by tests/tcl/tools/baseline.py\n"
                "# from %d runs of the C build. A sub-test is scored only if it passes in\n"
                "# every run.\n"
                "#   <file> TAB <reason>\n"
                "#   <file> TAB <sub-test> TAB <reason>\n" % a.runs)
        f.write("".join("%s\t%s\n" % r for r in excl_files))
        f.write("".join("%s\t%s\t%s\n" % r for r in excl_subs))
    mpath = os.path.join(SUITE, "manifest.json")
    with open(mpath) as f:
        old = json.load(f)
    manifest = {
        "default_factor": FACTOR,
        "min_seconds": MIN_SECONDS,
        "program": old["program"],
        "note": "one suite invocation per test file: one run of the file (budget: the longest "
                "of %d C runs), whose record all cases of the file read" % a.runs,
        "invocations": invocations,
    }
    with open(mpath, "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")
    subs = sum(1 for l in tests if l.count("\t") == 1)
    print("%d files run (%d scored as a whole), %d sub-test cases; %d files and %d sub-tests "
          "not scored" % (len(invocations), sum(1 for l in tests if "\t*\t" in l), subs,
                          len(excl_files), len(excl_subs)))


if __name__ == "__main__":
    main()
