"""Idle network duty cycle from Contiki Energest period summaries (60 s), window 1200-2400 s, nodes 2..50.
radio on = Radio Rx + Radio Tx (listen + transmit), as permil of each period.
usage: idle_duty.py LABEL=testlog ..."""
import sys, re, statistics as st
for a in sys.argv[1:]:
    lab, f = a.split('=', 1)
    cur = {}; vals = []
    for line in open(f, errors='replace'):
        p = line.split('\t')
        if len(p) < 3 or 'Energest' not in p[2]: continue
        t = int(p[0]) / 1e6; n = p[1]; m = p[2]
        if 'Period summary' in m:
            cur[n] = {'t': t}
        elif n in cur:
            r = re.search(r'Radio (Rx|Tx)\s*:\s*(\d+)/\s*(\d+)', m)
            if r:
                cur[n][r.group(1)] = int(r.group(2)) / int(r.group(3))
                if 'Rx' in cur[n] and 'Tx' in cur[n]:
                    if 1200 <= cur[n]['t'] <= 2400 and n != 'ID:1':
                        vals.append((cur[n]['Rx'] + cur[n]['Tx']) * 100)
                    del cur[n]
    print(f"{lab}: samples={len(vals)} radio duty mean {st.mean(vals):.2f} % median {st.median(vals):.2f} %" if vals else f"{lab}: no samples")
