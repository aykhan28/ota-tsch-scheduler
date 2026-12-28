"""Split each node's update radio time into before / after its own image is verified.
ENERGY until-image-ok (ANNOUNCE -> image ok) and ENERGY update-total (ANNOUNCE -> END), rx = listen, tx = transmit, ms.
usage: rx_split.py LABEL testlog [testlog ...]"""
import sys, re, statistics as st
lab = sys.argv[1]
rows = []
for f in sys.argv[2:]:
    ok = {}; tot = {}
    for line in open(f, errors='replace'):
        if 'ENERGY ' not in line: continue
        p = line.split('\t')
        if len(p) < 3: continue
        m = re.search(r'ENERGY (\S+) v=\d+ total_ms=(\d+) .* tx_ms=(\d+) rx_ms=(\d+)', p[2])
        if not m: continue
        node = p[1]; d = (int(m.group(2)), int(m.group(3)), int(m.group(4)))
        (ok if m.group(1) == 'until-image-ok' else tot)[node] = d
    both = [n for n in ok if n in tot]
    if not both: continue
    b_rx = [ok[n][2] / ok[n][0] for n in both]
    a = [n for n in both if tot[n][0] - ok[n][0] > 60000]
    a_rx = [(tot[n][2] - ok[n][2]) / (tot[n][0] - ok[n][0]) for n in a]
    share = sum(tot[n][2] - ok[n][2] for n in both) / sum(tot[n][2] for n in both)
    after_s = st.mean([(tot[n][0] - ok[n][0]) / 1000 for n in both])
    rows.append((f, len(both), 100 * st.mean(b_rx), 100 * st.mean(a_rx) if a_rx else float('nan'), 100 * share, after_s,
                 st.mean([tot[n][2] for n in both]) / 1000))
print(f"{lab}: runs={len(rows)}")
if rows:
    print(f"  listen duty before own image ok: mean {st.mean(r[2] for r in rows):.1f} %")
    print(f"  listen duty after own image ok (until END): mean {st.mean(r[3] for r in rows if r[3]==r[3]):.1f} %")
    print(f"  share of update listen time spent after own image ok: mean {st.mean(r[4] for r in rows):.1f} % (min {min(r[4] for r in rows):.1f}, max {max(r[4] for r in rows):.1f})")
    print(f"  time per node after own image ok: mean {st.mean(r[5] for r in rows):.0f} s; listen per node update-total: mean {st.mean(r[6] for r in rows):.0f} s")
