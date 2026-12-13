#!/usr/bin/env python3
"""Measures the C time of every scenario of the two recorded monoliths and writes the time
limits that follow from it.

    tests/zstd/tools/scenario_times.py --gtest <harvest_gtest built against the C reference>
                                       --lib-dir <dir of the C libzstd.so> [--runs 3]

It runs the two recording batches --runs times (HARVEST_SCENARIO_TIMES, see
glue/scenario_record.cc), takes the longest time of each scenario and of the set-up, and writes
  - the c_seconds of every entry and kFuzzerSetupSeconds / kZstreamSetupSeconds in
    gtest_suite/glue/scenario_list.h, and
  - the budget of the two batch entries in gtest_suite/manifest.json: the sum of the time limits
    of the batch's scenarios and set-up, divided by default_factor. The runner multiplies the
    budget by default_factor again, so the invocation's timeout is the sum of the limits.
The limit of a scenario is max(kMinSeconds, kFactor * c_seconds), with the constants of
glue/scenarios.cc. Run it on an otherwise idle host if you can; it prints the measured runs.
"""
import argparse, collections, json, math, os, pathlib, re, subprocess, tempfile

SUITE = pathlib.Path(__file__).resolve().parent.parent / 'gtest_suite'
BATCHES = {'fuzzer_basic': ('FuzzerBasic', 'kFuzzerScenarios', 'kFuzzerSetupSeconds'),
           'zstream_basic': ('ZstreamBasic', 'kZstreamScenarios', 'kZstreamSetupSeconds')}


def constant(name):
    m = re.search(rf'constexpr double {name} = ([0-9.]+);', (SUITE / 'glue/scenarios.cc').read_text())
    return float(m.group(1))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--gtest', required=True)
    ap.add_argument('--lib-dir', required=True)
    ap.add_argument('--runs', type=int, default=3)
    a = ap.parse_args()
    factor, floor = constant('kFactor'), constant('kMinSeconds')
    manifest_path = SUITE / 'manifest.json'
    manifest = json.loads(manifest_path.read_text())
    if manifest['default_factor'] != factor:
        raise SystemExit('kFactor in glue/scenarios.cc differs from default_factor in manifest.json')
    longest = collections.defaultdict(float)
    with tempfile.TemporaryDirectory() as tmp:
        for run in range(a.runs):
            for tag, (suite, _, _) in BATCHES.items():
                times = pathlib.Path(tmp) / 'times.txt'
                times.unlink(missing_ok=True)
                env = dict(os.environ, LD_LIBRARY_PATH=a.lib_dir, HARVEST_SCENARIO_TIMES=str(times),
                           HARVEST_TEST_SOFT_TIMEOUT_SECS='600')
                p = subprocess.run([a.gtest, f'--gtest_filter=UpstreamUnitTestRecording.{suite}:Upstream*/{suite}.*'],
                                   env=env, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
                if p.returncode != 0:
                    raise SystemExit(f'run {run + 1}: {suite} does not pass on the C reference')
                total = 0.0
                for line in times.read_text().split('\n'):
                    if line:
                        t, i, s = line.split()
                        longest[(t, int(i))] = max(longest[(t, int(i))], float(s))
                        total += float(s)
                print(f'run {run + 1}: {suite} passes, {total:.2f} s of scenario time')
    header_path = SUITE / 'glue/scenario_list.h'
    header = header_path.read_text()
    for tag, (suite, table, setup) in BATCHES.items():
        start = header.index(table)
        stop = header.index('}};', start)
        body = re.sub(r'(\{(\d+), "(?:\\.|[^"\\])*", )[0-9.]+\}',
                      lambda m: f'{m.group(1)}{longest[(tag, int(m.group(2)))]:.4f}}}', header[start:stop])
        header = header[:start] + body + header[stop:]
        header = re.sub(rf'({setup} = )[0-9.]+;', lambda m: f'{m.group(1)}{longest[(tag, -1)]:.4f};', header)
        ids = [int(i) for i in re.findall(r'\{(\d+), "', body)]
        limits = [max(floor, factor * longest[(tag, i)]) for i in ids + [-1]]
        budget = math.ceil(sum(limits) / factor * 10) / 10
        for inv in manifest['invocations']:
            if inv['filter'].startswith(f'UpstreamUnitTestRecording.{suite}:'):
                inv['budget'] = budget
        print(f'{suite}: {len(ids)} scenarios, limits sum {sum(limits):.1f} s, budget {budget}')
    header_path.write_text(header)
    manifest_path.write_text(json.dumps(manifest, indent=2) + '\n')


if __name__ == '__main__':
    main()
