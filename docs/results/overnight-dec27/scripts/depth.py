"""Tree depth (hops to the BR) from the OTA STATUS lines' parent= field (every 30 s).
For each run: max and mean depth over the download (median over 30 s snapshots between OTA start and ALL DONE).
usage: depth.py LABEL=testlog ... -> prints label, alldone, maxdepth(median of snapshots), meandepth"""
import sys, re, statistics as st
def nid(a):
    try: return int(a.rsplit(':',1)[1],16)
    except Exception: return None
for arg in sys.argv[1:]:
    lab, f = arg.split('=',1)
    par = {}; snaps = []; start = None; alldone = None; last = -1
    for line in open(f, errors='replace'):
        p = line.split('\t')
        if len(p) < 3: continue
        t = int(p[0])/1e6 if p[0].isdigit() else None
        if t is None: continue
        m = p[2]
        if 'ALL DONE' in m:
            alldone = float(re.search(r'in (\d+) ms', m).group(1))/1000; break
        if ' STATUS v=' in m and 'parent=' in m:
            if start is None: start = t
            r = re.search(r'parent=(\S+)', m)
            n = int(p[1][3:])
            par[n] = nid(r.group(1)) if r else None
            b = int(t//30)
            if b != last and len(par) >= 45:
                last = b
                d = {}
                def depth(x, seen=0):
                    if x == 1: return 0
                    if seen > 60: return None
                    q = par.get(x)
                    if q is None: return None
                    r2 = depth(q, seen+1)
                    return None if r2 is None else r2+1
                ds = [depth(x) for x in par if x != 1]
                ds = [x for x in ds if x is not None]
                brc = sum(1 for x in par if x != 1 and par.get(x) == 1)
                from collections import Counter
                fan = Counter(v for k2, v in par.items() if k2 != 1 and v is not None)
                if ds: snaps.append((max(ds), st.mean(ds), brc, max(fan.values())))
    if not snaps or alldone is None:
        print(f"{lab} alldone=None"); continue
    print(f"{lab} alldone={alldone:.0f} maxdepth={st.median(s[0] for s in snaps):.0f} meandepth={st.median(s[1] for s in snaps):.2f} brchildren={st.median(s[2] for s in snaps):.0f} maxfan={st.median(s[3] for s in snaps):.0f}")
