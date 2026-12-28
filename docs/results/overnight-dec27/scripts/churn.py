"""Per run, during the download (OTA start .. ALL DONE or cap): RPL parent changes (STATUS parent= field changes),
TSCH not-associated NET samples, parentless STATUS samples, OTA timeouts and NOTREADY (from the last STATS per node),
and window toggles (schedule: lines). usage: churn.py LABEL=testlog ..."""
import sys, re, statistics as st
for a in sys.argv[1:]:
    lab, f = a.split('=', 1)
    par = {}; ch = 0; noassoc = 0; nets = 0; nopar = 0; stat = 0; tmo = {}; nr = {}; sched = 0; started = False
    for line in open(f, errors='replace'):
        p = line.split('\t')
        if len(p) < 3: continue
        m = p[2]
        if 'ALL DONE' in m: break
        if ' STATUS v=' in m:
            started = True; stat += 1
            r = re.search(r'parent=(\S+)', m)
            v = r.group(1) if r else None
            if v is None or v.startswith('(') or v == 'NULL': nopar += 1
            if p[1] in par and par[p[1]] != v: ch += 1
            par[p[1]] = v
        elif started and ' NET ' in m:
            nets += 1
            if 'assoc=0' in m: noassoc += 1
        elif ' STATS ' in m:
            r = re.search(r'timeouts=(\d+) notready=(\d+)', m)
            if r: tmo[p[1]] = int(r.group(1)); nr[p[1]] = int(r.group(2))
        elif 'schedule:' in m:
            sched += 1
    print(f"{lab}: parent_changes={ch} parentless={100*nopar/max(stat,1):.1f}% not_assoc={100*noassoc/max(nets,1):.1f}% timeouts={sum(tmo.values())} notready={sum(nr.values())} sched_lines={sched}")
