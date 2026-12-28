"""v8: how much of the RX window is idle. Per node, time-weighted number of rx_parent cells (17-slot OTA slotframe)
from 'schedule:' lines between enter update mode and ENERGY until-image-ok; RX cell opportunities = cells/17 * 100 slots/s * T.
Useful cells ~ chunks received (STATS rx + dup + stale), plus NOTREADY replies are not counted (upper bound on idle).
Expected idle listen duty if every cell were idle = cells/17 * RxWait(2.2 ms)/10 ms.
usage: rxwin.py testlog [...]"""
import sys, re, statistics as st
out = []
for f in sys.argv[1:]:
    cur = {}; acc = {}; okt = {}; stats = {}
    for line in open(f, errors='replace'):
        p = line.split('\t')
        if len(p) < 3: continue
        t = int(p[0]) / 1e6; n = p[1]; m = p[2]
        if 'schedule:' in m and 'rx_parent=' in m and n not in okt:
            cells = m.split('rx_parent=')[1]
            k = len(re.findall(r'\d+', cells.split('[', 1)[1].split(']')[0])) if '[' in cells else 0
            if n in cur:
                t0, k0 = cur[n]; acc[n] = acc.get(n, 0) + k0 * (t - t0)
            cur[n] = (t, k)
        elif 'ENERGY until-image-ok' in m and n not in okt:
            okt[n] = t
            if n in cur:
                t0, k0 = cur[n]; acc[n] = acc.get(n, 0) + k0 * (t - t0)
        elif ' STATS ' in m:
            r = re.search(r' rx=(\d+) dup=(\d+) stale=(\d+)', m)
            if r: stats[n] = sum(map(int, r.groups()))
    for n in okt:
        if n not in acc or n == 'ID:1': continue
        opp = acc[n] / 17 * 100
        T = okt[n] - min(t for t, _ in [cur[n]])  # not used
        useful = stats.get(n, 0)
        out.append((acc[n], opp, useful))
cellsec = [a for a, _, _ in out]
print(f"nodes={len(out)}")
tot_opp = sum(o for _, o, _ in out); tot_use = sum(u for _, _, u in out)
print(f"RX cell opportunities {tot_opp:.0f}, chunks received {tot_use}, idle share >= {100*(1-tot_use/tot_opp):.1f} %")
