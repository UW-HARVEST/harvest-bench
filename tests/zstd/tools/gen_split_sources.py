#!/usr/bin/env python3
"""Writes the resumable copies of the two zstd unit-test monoliths.

    tests/zstd/tools/gen_split_sources.py           write the files
    tests/zstd/tools/gen_split_sources.py --check   exit 1 if a written file is out of date

Input: gtest_suite/upstream/fuzzer.c and gtest_suite/upstream/zstreamtest.c (pristine upstream).
Output: gtest_suite/glue/fuzzer_split.c, gtest_suite/glue/zstreamtest_split.c and
gtest_suite/glue/split_sources.cmake (SHA-256 of the inputs and outputs; the suite's
CMakeLists.txt stops the configure step when a hash does not match).

The only change to each upstream file is inside basicUnitTests(): every scenario banner
(the statement that prints `test%3i : ...` with `testNb++`) gets a resume point in front of it,
on the same line, so every upstream line keeps its line number:

    harvest_rp_K: if (sr_resume_point(K)) { testNb += N; goto <end of unit K>; } <banner>

Unit K runs from its banner to the next banner in the same block, or to the end of that block,
whichever comes first. A jump therefore only leaves blocks and never enters one, so no
declaration of a block that still runs is skipped. N is the number of banners of the unit that
advance testNb at display level 3 (a DISPLAYLEVEL(4, ...) banner does not run its testNb++), so
the scenarios after a skipped unit keep their upstream ids. A label `harvest_end_B: ;` goes in
front of the closing brace of each block that ends a unit, and `harvest_rp_end: ;` in front of
the `_end:` label. Banners inside `#ifdef ZSTD_MULTITHREAD` (compiled out) get no resume point.
See glue/scenario_record.h for what sr_resume_point() does.
"""
import hashlib, pathlib, re, sys

SUITE = pathlib.Path(__file__).resolve().parent.parent / 'gtest_suite'
FILES = [('fuzzer.c', 'fuzzer_split.c', 'FUZZER'), ('zstreamtest.c', 'zstreamtest_split.c', 'ZSTREAMTEST')]


def blank_comments_and_strings(text):
    def blank(m): return re.sub(r'[^\n]', ' ', m.group(0))
    text = re.sub(r'/\*.*?\*/', blank, text, flags=re.S)
    text = re.sub(r'//[^\n]*', blank, text)
    text = re.sub(r'"(\\.|[^"\\\n])*"', lambda m: '"' + ' ' * (len(m.group(0)) - 2) + '"', text)
    return re.sub(r"'(\\.|[^'\\\n])'", lambda m: "'" + ' ' * (len(m.group(0)) - 2) + "'", text)


def split(name, source):
    src = source.split('\n')
    lines = blank_comments_and_strings(source).split('\n')
    start = next(i for i, l in enumerate(src) if l.startswith('static int basicUnitTests('))
    first = next(i for i in range(start, len(src)) if 'testNb++' in lines[i])
    end = next(i for i in range(first, len(src)) if src[i].startswith('_end:'))
    # open blocks at the start of every line, and where every block closes
    stack_at, close_of, stack = [], {}, []
    for li, l in enumerate(lines):
        stack_at.append(tuple(stack))
        for col, ch in enumerate(l):
            if ch == '{':
                stack.append((li, col))
            elif ch == '}' and stack:
                close_of[stack.pop()] = (li, col)
    compiled_out = set()
    i = first
    while i < end:
        if re.match(r'\s*#\s*ifdef\s+ZSTD_MULTITHREAD\b', src[i]):
            j = i
            while not re.match(r'\s*#\s*endif\b', src[j]):
                j += 1
            compiled_out.update(range(i, j + 1))
            i = j
        i += 1
    banners = [i for i in range(first, end) if i not in compiled_out and 'testNb++' in lines[i]]
    for i in banners:
        if lines[i].count('testNb++') != 1 or not re.match(r'\w+\(', src[i].lstrip()):
            sys.exit(f'{name}:{i + 1}: a banner line must be one statement that starts the line')

    def advances(i):  # a DISPLAYLEVEL(n>=4) banner does not run testNb++ at display level 3
        return not re.match(r'\s*DISPLAYLEVEL\(\s*[4-9]', src[i])

    function_block = stack_at[end][-1]
    end_labels, inserts = {}, []
    for k, i in enumerate(banners):
        block = stack_at[i][-1]
        same = next((c for c in banners if c > i and stack_at[c] == stack_at[i]), None)
        if block == function_block:
            stop, target = (same, f'harvest_rp_{banners.index(same)}') if same else (end, 'harvest_rp_end')
        else:
            close = close_of[block]
            if same is not None and same < close[0]:
                stop, target = same, f'harvest_rp_{banners.index(same)}'
            else:
                if block not in end_labels:
                    end_labels[block] = f'harvest_end_{len(end_labels)}'
                    inserts.append((close, end_labels[block] + ': ; '))
                stop, target = close[0] + 1, end_labels[block]
        n = sum(1 for b in banners if i <= b < stop and advances(b))
        src[i] = f'harvest_rp_{k}: if (sr_resume_point({k})) {{ testNb += {n}; goto {target}; }} ' + src[i]
    for (li, col), text in sorted(inserts, key=lambda x: (x[0][0], -x[0][1])):
        col += len(src[li]) - len(lines[li])  # a resume point may already prefix this line
        src[li] = src[li][:col] + text + src[li][col:]
    src[end] = 'harvest_rp_end: ; ' + src[end]
    trailer = (f'/* Generated by tests/zstd/tools/gen_split_sources.py from upstream/{name}: the pristine '
               f'file plus {len(banners)} resume points in basicUnitTests(). Do not edit; run the generator. */')
    return '\n'.join(src).rstrip('\n') + '\n' + trailer + '\n', len(banners)


def outputs():
    out, cmake = {}, ['# Generated by tests/zstd/tools/gen_split_sources.py. CMakeLists.txt checks these hashes.']
    for upstream, generated, var in FILES:
        source = (SUITE / 'upstream' / upstream).read_text()
        text, n = split(upstream, source)
        out[SUITE / 'glue' / generated] = text
        cmake.append(f'set(HARVEST_{var}_SHA256 {hashlib.sha256(source.encode()).hexdigest()})')
        cmake.append(f'set(HARVEST_{var}_SPLIT_SHA256 {hashlib.sha256(text.encode()).hexdigest()})')
        print(f'{upstream}: {n} resume points -> glue/{generated}')
    out[SUITE / 'glue' / 'split_sources.cmake'] = '\n'.join(cmake) + '\n'
    return out


def main():
    check = sys.argv[1:] == ['--check']
    stale = []
    for path, text in outputs().items():
        if check:
            if not path.exists() or path.read_text() != text:
                stale.append(path.name)
        else:
            path.write_text(text)
    if stale:
        sys.exit('out of date: ' + ', '.join(stale) + ' (run tests/zstd/tools/gen_split_sources.py)')


if __name__ == '__main__':
    main()
