"""v10 single summary table across all experiments. usage: final_table2.py > FINAL_TABLE.md
Version 2 (Dec 31): tam v10 = Trickle kapalı (Aykhan'ın kararı); topolojilerde iki başlangıç.
Reads summary.txt (49/49 and ALL DONE) and, for radio, the gz test log (ENERGY until-image-ok lines)."""
import os, re, gzip, statistics as st, glob
V = '/mnt/project-files/ota-tsch-v10/runs'; N = '/mnt/project-files/ota-tsch-seeds'
def summ(d):
    try: x = open(d + '/summary.txt').read()
    except OSError: return None
    m = re.search(r'nodes: (\d+) \(\+BR\), image verified: (\d+)', x)
    t = re.search(r'ALL DONE after: ([\d.]+)', x)
    n, ok = (int(m.group(1)), int(m.group(2))) if m else (None, 0)
    return dict(n=n, ok=ok, t=float(t.group(1)) if t and m and ok == n else None, d=d)
def radio(d):
    f = d + '/COOJA.testlog.gz'
    if not os.path.exists(f): return None
    r = {}
    with gzip.open(f, 'rt', errors='replace') as fh:
        for line in fh:
            if 'ENERGY until-image-ok' in line:
                m = re.search(r'tx_ms=(\d+) rx_ms=(\d+)', line); p = line.split('\t')
                if m: r[p[1]] = (int(m.group(1)) + int(m.group(2))) / 1000
    return st.mean(r.values()) if r else None
def row(label, dirs):
    S = [s for s in (summ(d) for d in dirs) if s]
    if not S: return None
    fin = [s for s in S if s['t']]
    t = sorted(s['t'] for s in fin)
    rad = [x for x in (radio(s['d']) for s in fin) if x]
    q = lambda v, f: v[min(len(v) - 1, int(f * len(v)))]
    return f"| {label} | {len(fin)}/{len(S)} | " + (f"{st.median(t):.0f} | {st.mean(t):.0f} | {q(t, .9):.0f} | " if t else '- | - | - | ') + (f"{st.median(rad):.0f} |" if rad else '- |')
ARMS = [('base', 'Orchestra'), ('v8', 'v8 (mod 1)'), ('m0', 'v10 mod 0'), ('full-have', 'tam v10 (mod 2, Trickle kapalı)')]
ABL = [('full', 'Trickle açık tam v10 (eski)'), ('full-rxw', 'Trickle açık, RX penceresi kapalı'), ('full-switch', 'Trickle açık, geçiş kapalı'), ('full-extra', 'Trickle açık, ek ortak hücre kapalı')]
def ll_dirs(a):
    if a == 'base': return [f'{N}/baseline-no-fallback-default/runs/base_nofbdef_s{s}' for s in range(1, 21)]
    if a == 'v8': return [f'{N}/runs/ota_s{s}' for s in range(1, 21)]
    if a == 'm0': return [f'{N}/interventions/addc11/base_nofbdef_s{s}' for s in range(1, 21)]
    return [f'{V}/ll/{a}_s{s}_rx1.0' for s in range(1, 21)]
HDR = '| kol | hepsi bitti | medyan süre (s) | ortalama (s) | %90 (s) | medyan radyo (s) |\n|---|---|---|---|---|---|'
out = ['# v10 tek tablo (otomatik üretildi: scripts/final_table.py)\n',
       'Süre = BR ALL DONE, firmware dağıtımının başlangıcından. Radyo = düğüm başına kendi imajı bitene kadar rx+tx ortalaması, yalnız bütün düğümlerin bittiği koşularda. Kanal kayıpları UDGM ile: alım olasılığı 1-(d/50)^2*(1-oran). Eşik 1,5. Aksi yazılmadıkça dağıtım 300 s\'de başlıyor. Tam v10 artık Trickle sayfa duyurusu kapalı haliyle; parça kapatma satırları Trickle açık tam v10 üzerinde yapıldı.\n']
for title, dirs in [('Ana topoloji (49 düğüm, 200 m), kayıpsız, 20 seed', lambda a: ll_dirs(a)),
                    ('Ana topoloji, kayıplı 0,8, 20 seed', lambda a: [f'{V}/abl08/{a}_s{s}_rx0.8' for s in range(1, 21)]),
                    ('Ana topoloji, kayıplı 0,6, 10 seed', lambda a: [f'{V}/abl06/{a}_s{s}_rx0.6' for s in (1, 2, 3, 4, 5, 6, 7, 8, 14, 19)])]:
    out.append(f'\n## {title}\n'); out.append(HDR)
    for a, l in ARMS + ABL:
        r = row(l, dirs(a))
        if r: out.append(r)
out.append('\n## Ana topoloji, 0,8: dağıtım 1500 s\'de (ağ kurulduktan sonra) başlayınca, 300 s\'de takılan seed\'ler\n')
out.append(HDR)
for a, l in [('base-late', 'Orchestra'), ('v8-late', 'v8'), ('fx-late', 'tam, ek ortak hücre kapalı')]:
    r = row(l, sorted(glob.glob(f'{V}/ctrl/{a}_s*_rx0.8')))
    if r: out.append(r)
out.append('\n## Ana topoloji, 0,6: dağıtım 3000 s\'de (ağ kurulduktan sonra) başlayınca, 300 s\'de takılan seed\'ler; sınır 17100 s\n')
out.append(HDR)
for a, l in [('base-late06', 'Orchestra'), ('v8-late06', 'v8'), ('fx-late06', 'tam, ek ortak hücre kapalı')]:
    r = row(l, sorted(glob.glob(f'{V}/ctrl06/{a}_s*_rx0.6')))
    if r: out.append(r)
out.append('\n## Tam v10, ek ortak hücre kapalı, vazgeçme sonrası 4 pencere bekleme, 0,8\n')
out.append(HDR)
for a, l in [('fx-bo', '300 s başlangıç, 20 seed'), ('fx-bo-late', '1500 s başlangıç, beklemesizde takılan 3 seed')]:
    r = row(l, sorted(glob.glob(f'{V}/ctrlbo/{a}_s*_rx0.8')))
    if r: out.append(r)
out.append('\n## Geçiş eşiği, ana topoloji, 0,8, 20 seed (Trickle açık tam v10 üzerinde)\n'); out.append(HDR)
for a, l in [('full-up130', 'eşik 1,3'), ('full', 'eşik 1,5 (Trickle açık)'), ('full-up200', 'eşik 2,0'), ('full-up250', 'eşik 2,5')]:
    r = row(l, [f'{V}/abl08/{a}_s{s}_rx0.8' for s in range(1, 21)])
    if r: out.append(r)
LATE = {'dense': 6000, 'sparse': 1500, 'large': 3000}
for topo, desc in [('dense', 'sık: 49 düğüm, 140 m, ortalama 14 komşu, en çok 3 sekme'), ('sparse', 'seyrek: 49 düğüm, 280 m, ortalama 4 komşu, en çok 7 sekme'), ('large', 'büyük: 99 düğüm, 280 m, ortalama 8 komşu, en çok 8 sekme, sınır 21600 s')]:
    out.append(f'\n## Topoloji {desc}; 0,8, seed 1-10\n')
    st0 = LATE[topo]
    for when, dirs in [('dağıtım 300 s\'de', lambda a: [f'{V}/topo/{topo}_{a}_s{s}_rx0.8' for s in range(1, 11)]),
                       (f'dağıtım {st0} s\'de (ağ kurulduktan sonra; süre sınırı aynı oranda uzun)', lambda a: [f'{V}/topolate/{topo}_{a}_s{s}_rx0.8_st{st0}' for s in range(1, 11)])]:
        out.append(f'\n### {when}\n'); out.append(HDR)
        for a, l in ARMS + [('full', 'Trickle açık tam v10 (eski)')]:
            r = row(l, dirs(a))
            if r: out.append(r)
print('\n'.join(out))
