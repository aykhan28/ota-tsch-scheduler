#!/usr/bin/env python3
"""Aggregate multi-seed ota-sim benchmark runs (standard library only).

Usage:
  summarize_multiseed.py [--csv out.csv] GROUP=RUN_DIR [GROUP=RUN_DIR ...]

Each RUN_DIR must contain:
  COOJA.testlog  the Cooja test log of one 50-node run (searched recursively),
  summary.txt    the output of ota-sim/analyze.py for that log.

Per run it extracts:
  - verified nodes and node count (analyze.py),
  - BR ALL DONE time after update start (analyze.py),
  - per-node OTA time median and max (analyze.py),
  - request timeouts and NOTREADY replies (analyze.py),
  - total radio-on time and radio duty cycle of the non-root nodes, summed
    over the Energest periods after the update start (300 s) until the end
    of the run (testlog),
  - parentless share of non-root STATUS lines in 1800-2400 s (testlog).
It prints one row per run and mean / std / min / max per group, and the
speedup of each group's mean ALL DONE time against the first group.
"""
import csv
import math
import os
import re
import statistics
import sys

UPDATE_START_S = 300.0
PARENTLESS_WINDOW_S = (1800.0, 2400.0)

FIELDS = [
    ('verified', 'Verified nodes'),
    ('all_done_s', 'BR ALL DONE [s]'),
    ('median_s', 'Per-node OTA median [s]'),
    ('max_s', 'Per-node OTA max [s]'),
    ('radio_on_s', 'Total radio-on [s]'),
    ('duty_pct', 'Radio duty [%]'),
    ('parentless_pct', 'Parentless 1800-2400 s [%]'),
    ('timeouts', 'Request timeouts'),
    ('notready', 'NOTREADY replies'),
]


def find_file(run_dir, name):
    for base, _dirs, files in os.walk(run_dir):
        if name in files:
            return os.path.join(base, name)
    raise FileNotFoundError('%s not found below %s' % (name, run_dir))


def parse_summary(path):
    text = open(path, errors='replace').read()

    def grab(pattern, cast=float, default=None):
        m = re.search(pattern, text)
        return cast(m.group(1)) if m else default

    r = {
        'nodes': grab(r'nodes:\s*(\d+)', int),
        'verified': grab(r'image verified:\s*(\d+)', int, 0),
        'all_done_s': grab(r'BR ALL DONE after:\s*([\d.]+)'),
        'median_s': grab(r'median\s*([\d.]+)'),
        'max_s': grab(r'/ max\s*([\d.]+)'),
        'timeouts': grab(r'total request timeouts\s*:\s*(\d+)', int),
        'notready': grab(r'total NOTREADY\s*:\s*(\d+)', int),
    }
    return r


def parse_testlog(path):
    rx = tx = total = 0
    st = stnull = 0
    energest = re.compile(r'Radio (Tx|Rx)\s*:\s*(\d+)/\s*(\d+)')
    with open(path, errors='replace') as f:
        for line in f:
            p = line.split('\t', 2)
            if len(p) < 3 or not p[1].startswith('ID:'):
                continue
            if p[1] == 'ID:1':
                continue
            t = int(p[0]) / 1e6
            msg = p[2]
            if 'Energest' in msg and t > UPDATE_START_S:
                m = energest.search(msg)
                if m:
                    if m.group(1) == 'Tx':
                        tx += int(m.group(2))
                    else:
                        rx += int(m.group(2))
                        total += int(m.group(3))
            elif '] STATUS ' in msg and PARENTLESS_WINDOW_S[0] <= t < PARENTLESS_WINDOW_S[1]:
                st += 1
                stnull += 'rplpar=(NULL' in msg
    return {
        'radio_on_s': (rx + tx) / 1e6,
        'duty_pct': 100.0 * (rx + tx) / total if total else None,
        'parentless_pct': 100.0 * stnull / st if st else None,
    }


def stats(values):
    v = [x for x in values if x is not None]
    if not v:
        return None
    return (statistics.mean(v), statistics.stdev(v) if len(v) > 1 else 0.0,
            min(v), max(v), len(v))


def fmt(x):
    if x is None:
        return '-'
    if isinstance(x, int) or float(x).is_integer() and abs(x) >= 100:
        return '%d' % x
    return '%.2f' % x if abs(x) < 100 else '%.1f' % x


def main(argv):
    csv_path = None
    if len(argv) >= 2 and argv[0] == '--csv':
        csv_path, argv = argv[1], argv[2:]
    if not argv:
        sys.exit(__doc__)
    runs = []
    for arg in argv:
        group, _, run_dir = arg.partition('=')
        if not run_dir:
            sys.exit('bad argument %r (expected GROUP=RUN_DIR)' % arg)
        r = {'group': group, 'run': os.path.basename(os.path.normpath(run_dir))}
        r.update(parse_summary(find_file(run_dir, 'summary.txt')))
        r.update(parse_testlog(find_file(run_dir, 'COOJA.testlog')))
        if r['verified'] != r['nodes']:
            r['all_done_s'] = None  # the border router never reported ALL DONE
        runs.append(r)

    cols = ['group', 'run', 'nodes'] + [k for k, _ in FIELDS]
    print('| ' + ' | '.join(cols) + ' |')
    print('|' + '---|' * len(cols))
    for r in runs:
        print('| ' + ' | '.join(fmt(r[c]) if c not in ('group', 'run') else r[c] for c in cols) + ' |')
    if csv_path:
        with open(csv_path, 'w', newline='') as f:
            w = csv.DictWriter(f, fieldnames=cols)
            w.writeheader()
            for r in runs:
                w.writerow({c: r[c] for c in cols})

    groups = []
    for r in runs:
        if r['group'] not in groups:
            groups.append(r['group'])
    print()
    print('| Metric | ' + ' | '.join('%s mean ± std [min, max] (n)' % g for g in groups) + ' |')
    print('|---|' + '---|' * len(groups))
    agg = {}
    for key, label in FIELDS:
        cells = []
        for g in groups:
            s = stats([r[key] for r in runs if r['group'] == g])
            agg[(g, key)] = s
            if s is None:
                cells.append('-')
            else:
                cells.append('%s ± %s [%s, %s] (%d)' % (fmt(s[0]), fmt(s[1]), fmt(s[2]), fmt(s[3]), s[4]))
        print('| %s | %s |' % (label, ' | '.join(cells)))

    ref = agg.get((groups[0], 'all_done_s'))
    if ref and len(groups) > 1:
        print()
        for g in groups[1:]:
            s = agg.get((g, 'all_done_s'))
            if s:
                print('speedup of mean ALL DONE, %s / %s: %.2fx' % (groups[0], g, ref[0] / s[0]))
        # per-seed speedups when runs are paired by name suffix (e.g. _s3)
        seed = lambda r: re.search(r'(s\d+)$', r['run'])
        base = {seed(r).group(1): r for r in runs if r['group'] == groups[0] and seed(r)}
        for g in groups[1:]:
            sp = []
            for r in runs:
                if r['group'] == g and seed(r) and seed(r).group(1) in base:
                    b = base[seed(r).group(1)]
                    if b['all_done_s'] and r['all_done_s']:
                        sp.append(b['all_done_s'] / r['all_done_s'])
            s = stats(sp)
            if s:
                print('per-seed speedup %s / %s: mean %.2fx, std %.2f, min %.2fx, max %.2fx (n=%d)'
                      % (groups[0], g, s[0], s[1], s[2], s[3], s[4]))


if __name__ == '__main__':
    main(sys.argv[1:])
