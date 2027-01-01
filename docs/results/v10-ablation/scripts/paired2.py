"""Seed-paired comparisons for the Trickle-off full v10 (full-have) against v8, mode 0 and Orchestra.
Counts only seeds where both arms finished 49/49 (99/99). usage: paired2.py > PAIRED_v2.md"""
import sys, importlib.util
spec = importlib.util.spec_from_file_location('ft', '/mnt/project-files/ota-tsch-v10/scripts/final_table2.py')
src = open('/mnt/project-files/ota-tsch-v10/scripts/final_table2.py').read().split("out = ['# v10")[0]
ns = {}; exec(src, ns)
summ, radio, ll_dirs, V = ns['summ'], ns['radio'], ns['ll_dirs'], ns['V']
def pair(da, db):
    f = s = rl = rm = n = 0; ra = []; rb = []
    for a, b in zip(da, db):
        A, B = summ(a), summ(b)
        if not (A and B and A['t'] and B['t']): continue
        n += 1; f += A['t'] < B['t']; s += A['t'] > B['t']
        x, y = radio(a), radio(b)
        if x and y: rl += x < y; rm += x > y; ra.append(x); rb.append(y)
    import statistics as st
    red = f"{100*(1-st.median(ra)/st.median(rb)):.0f} %" if ra else '-'
    return f"{n} | {f} / {s} | {rl} / {rm} | {red}"
sets = [('kayıpsız, 20 seed', lambda a: ll_dirs(a)),
        ('0,8, 20 seed', lambda a: [f'{V}/abl08/{a}_s{s}_rx0.8' for s in range(1, 21)]),
        ('0,6, 10 seed', lambda a: [f'{V}/abl06/{a}_s{s}_rx0.6' for s in (1, 2, 3, 4, 5, 6, 7, 8, 14, 19)])]
LATE = {'dense': 6000, 'sparse': 1500, 'large': 3000}
for t, nm in [('sparse', 'seyrek'), ('dense', 'sık'), ('large', 'büyük')]:
    sets.append((f'{nm}, 300 s', lambda a, t=t: [f'{V}/topo/{t}_{a}_s{s}_rx0.8' for s in range(1, 11)]))
    sets.append((f'{nm}, {LATE[t]} s', lambda a, t=t: [f'{V}/topolate/{t}_{a}_s{s}_rx0.8_st{LATE[t]}' for s in range(1, 11)]))
print('# Trickle kapalı tam v10, seed eşlemeli karşılaştırma (otomatik: scripts/paired2.py)\n')
print('Yalnız iki kolun da bütün düğümleri bitirdiği seed\'ler sayılır. "a / b" = tam v10\'un daha iyi / daha kötü olduğu seed sayısı. Radyo azalması = iki kolun medyan radyosu arasındaki fark, aynı seed\'lerde.\n')
for other, lbl in [('v8', 'v8'), ('m0', 'mod 0'), ('base', 'Orchestra'), ('full', 'Trickle açık tam v10')]:
    print(f'\n## tam v10 (Trickle kapalı) / {lbl}\n\n| küme | ortak biten seed | daha hızlı | daha az radyo | medyan radyo azalması |\n|---|---|---|---|---|')
    for name, d in sets:
        a, b = d('full-have'), d(other)
        if not any(__import__('os').path.exists(x) for x in b): continue
        print(f'| {name} | {pair(a, b)} |')
