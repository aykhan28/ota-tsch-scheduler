"""v10 ablation table. usage: ablation_table.py TAG RXR > out.md
Per arm over seeds: runs, 49/49, median/mean/p90 ALL DONE (s), median radio (rx+tx per node until own IMAGE OK, s),
paired median ratio of ALL DONE to v8 and radio change vs v8 (seeds where both finished), switches, HAVE counts."""
import sys, os, re, gzip, statistics as st
TAG, RXR = sys.argv[1], sys.argv[2]
ROOT = '/mnt/project-files/ota-tsch-v10/runs/' + TAG
ARMS = ['base', 'v8', 'm0', 'full', 'full-have', 'full-rxw', 'full-switch', 'full-extra']
LAB = {'base': 'Orchestra, yedek kapalı', 'v8': 'v8 (v10 mod 1)', 'm0': 'v10 mod 0 (yalnız ek ortak hücre)',
       'full': 'v10 tam (mod 2 + RX penceresi + Trickle)', 'full-have': 'tam, Trickle duyurusu kapalı',
       'full-rxw': 'tam, RX penceresi kapalı', 'full-switch': 'tam, geçiş kapalı',
       'full-extra': 'tam, ek ortak hücre kapalı'}
def parse(path):
    ok = 0; alldone = None; radio = {}; sw = 0; have_s = have_u = 0
    with gzip.open(path, 'rt', errors='replace') as fh:
        for line in fh:
            p = line.split('\t')
            if len(p) < 3: continue
            m = p[2]
            if 'ALL DONE' in m:
                r = re.search(r'in (\d+) ms', m); alldone = int(r.group(1)) / 1000
            elif 'IMAGE OK' in m: ok += 1
            elif 'ENERGY until-image-ok' in m:
                r = re.search(r'tx_ms=(\d+) rx_ms=(\d+)', m)
                if r: radio[p[1]] = (int(r.group(1)) + int(r.group(2))) / 1000
            elif 'now dedicated' in m: sw += 1
            elif 'HAVE v=' in m:
                r = re.search(r'sent=(\d+) used=(\d+)', m)
                if r: have_s += int(r.group(1)); have_u += int(r.group(2))
    return dict(ok=ok, alldone=alldone if ok >= 49 else None, radio=st.mean(radio.values()) if radio else None,
                sw=sw, have_s=have_s, have_u=have_u)
# lossless: base, v8 and m0 come from the Dec 27 runs (same setup; v10 mode 1 and mode 0
# reproduce v8 and addc11 exactly, see PARALLEL_LOSSLESS.md)
S = '/mnt/project-files/ota-tsch-seeds'
OLD = {'base': S + '/baseline-no-fallback-default/runs/base_nofbdef_s{s}',
       'v8': S + '/runs/ota_s{s}',
       'm0': S + '/interventions/addc11/base_nofbdef_s{s}'}
res = {a: {} for a in ARMS}
for a in ARMS:
    for s in range(1, 21):
        d = f'{ROOT}/{a}_s{s}_rx{RXR}'
        if TAG == 'll' and a in OLD:
            d = OLD[a].format(s=s)
        if os.path.exists(d + '/run_meta.txt') and os.path.exists(d + '/COOJA.testlog.gz'):
            res[a][s] = parse(d + '/COOJA.testlog.gz')
def q(v, f): 
    v = sorted(v); return v[min(len(v) - 1, int(f * len(v)))] if v else None
fmt = lambda x: '-' if x is None else f'{x:.0f}'
print(f'# v10 ablasyonu, kayıplı kanal success_ratio_rx {RXR} ({TAG})\n')
print('Kurulum: Cooja, 50 düğüm, 180 KB, RPL classic varsayılan, UDGM 50/100 m, alım olasılığı 1-(d/50)^2*(1-oran). Süre = BR ALL DONE (firmware başlangıcından). Radyo = düğüm başına kendi imajı bitene kadar rx+tx ortalaması, yalnız 49/49 biten koşularda. Oranlar yalnız v8 ile ikisinin de bittiği seed\'lerde, seed seed eşlenerek.\n')
print('| kol | koşu | 49/49 | medyan süre | ortalama | %90 | medyan radyo | süre / v8 (medyan) | radyo / v8 (medyan değişim) | geçen bağlantı (ort.) | HAVE gönderilen / kullanılan (ort.) |')
print('|---|---|---|---|---|---|---|---|---|---|---|')
for a in ARMS:
    R = res[a]; fin = {s: r for s, r in R.items() if r['alldone'] is not None}
    t = [r['alldone'] for r in fin.values()]; rad = [r['radio'] for r in fin.values() if r['radio'] is not None]
    ratios = [fin[s]['alldone'] / res['v8'][s]['alldone'] for s in fin if s in res['v8'] and res['v8'][s]['alldone']]
    rr = [fin[s]['radio'] / res['v8'][s]['radio'] - 1 for s in fin if s in res['v8'] and res['v8'][s]['alldone'] and fin[s]['radio']]
    sw = st.mean([r['sw'] for r in R.values()]) if R else None
    hv = (st.mean([r['have_s'] for r in R.values()]), st.mean([r['have_u'] for r in R.values()])) if R else (0, 0)
    print(f"| {LAB[a]} | {len(R)} | {len(fin)} | {fmt(st.median(t) if t else None)} s | {fmt(st.mean(t) if t else None)} s | {fmt(q(t, 0.9))} s | {fmt(st.median(rad) if rad else None)} s | "
          f"{'-' if a == 'v8' or not ratios else f'{st.median(ratios):.2f}'} | {'-' if a == 'v8' or not rr else f'{st.median(rr)*100:+.0f} %'} | "
          f"{'-' if sw is None else f'{sw:.1f}'} | {'-' if not hv[0] else f'{hv[0]:.0f} / {hv[1]:.0f}'} |")
print('\nSeed başına ALL DONE (s; "-" = 49/49 bitmedi, boş = koşulmadı):\n')
print('| seed | ' + ' | '.join(ARMS) + ' |'); print('|---' * (len(ARMS) + 1) + '|')
for s in range(1, 21):
    if not any(s in res[a] for a in ARMS): continue
    cells = []
    for a in ARMS:
        r = res[a].get(s)
        cells.append('' if r is None else (fmt(r['alldone']) if r['alldone'] else f"- ({r['ok']}/49)"))
    print(f'| {s} | ' + ' | '.join(cells) + ' |')
