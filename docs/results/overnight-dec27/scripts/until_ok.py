"""Per run: nodes with IMAGE OK, ALL DONE (s), mean per-node radio (rx+tx) until own image ok, and until END (update-total, where present).
usage: until_ok.py LABEL=testlog ..."""
import sys, re, statistics as st
for a in sys.argv[1:]:
    lab, f = a.split('=', 1)
    ok = {}; tot = {}; alldone = None; n_ok = 0
    try:
        fh = open(f, errors='replace')
    except OSError:
        print(f"{lab}: missing"); continue
    for line in fh:
        p = line.split('\t')
        if len(p) < 3: continue
        m = p[2]
        if 'ALL DONE' in m:
            r = re.search(r'in (\d+) ms', m); alldone = int(r.group(1)) / 1000
        elif 'IMAGE OK' in m:
            n_ok += 1
        elif 'ENERGY ' in m:
            r = re.search(r'ENERGY (\S+) v=\d+ total_ms=(\d+) .* tx_ms=(\d+) rx_ms=(\d+)', m)
            if r:
                (ok if r.group(1) == 'until-image-ok' else tot)[p[1]] = (int(r.group(3)) + int(r.group(4))) / 1000
    u = st.mean(ok.values()) if ok else float('nan'); t = st.mean(tot.values()) if tot else float('nan')
    print(f"{lab}: ok={n_ok} alldone={'-' if alldone is None else round(alldone)} radio_until_ok={u:.0f} s radio_until_END={t:.0f} s (n={len(tot)})")
