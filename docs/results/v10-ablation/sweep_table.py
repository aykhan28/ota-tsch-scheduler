"""Switch threshold sweep on the 0.8 channel. usage: sweep_table.py > THRESHOLD_SWEEP_RESULTS.md
Arms full (1.5), full-up130/200/250, with v8 and m0 as references (abl08, 20 seeds).
Switches are counted three ways: 'now dedicated' log lines, distinct parent->child links, distinct children."""
import os, re, gzip, statistics as st
ROOT = '/mnt/project-files/ota-tsch-v10/runs/abl08'
ARMS = [('full-up130', '1,3'), ('full', '1,5'), ('full-up200', '2,0'), ('full-up250', '2,5'), ('m0', 'mod 0 (geçiş yok)'), ('v8', 'v8')]
def parse(path):
    ok = 0; alldone = None; radio = {}; ev = 0; links = set(); kids = set()
    with gzip.open(path, 'rt', errors='replace') as fh:
        for line in fh:
            p = line.split('\t')
            if len(p) < 3: continue
            m = p[2]
            if 'ALL DONE' in m:
                alldone = int(re.search(r'in (\d+) ms', m).group(1)) / 1000
            elif 'IMAGE OK' in m: ok += 1
            elif 'ENERGY until-image-ok' in m:
                r = re.search(r'tx_ms=(\d+) rx_ms=(\d+)', m)
                if r: radio[p[1]] = (int(r.group(1)) + int(r.group(2))) / 1000
            elif 'now dedicated' in m:
                c = re.search(r'child (\d+)', m).group(1); ev += 1; links.add((p[1], c)); kids.add(c)
    return dict(ok=ok, t=alldone if ok >= 49 else None, radio=st.mean(radio.values()) if radio else None,
                ev=ev, links=len(links), kids=len(kids))
res = {a: {} for a, _ in ARMS}
for a, _ in ARMS:
    for s in range(1, 21):
        d = f'{ROOT}/{a}_s{s}_rx0.8'
        if os.path.exists(d + '/run_meta.txt'):
            res[a][s] = parse(d + '/COOJA.testlog.gz')
q = lambda v, f: sorted(v)[min(len(v) - 1, int(f * len(v)))]
def paired(a, b, key):
    return [(res[a][s][key], res[b][s][key]) for s in res[a] if s in res[b] and res[a][s]['t'] and res[b][s]['t']]
print('# Geçiş eşiği taraması, kayıplı 0,8 kanal, 20 seed\n')
print('Eşik: 32 OTA DATA çerçevelik pencerede çerçeve başına ortalama MAC gönderim sayısı bu değeri aşınca bağlantı özel hücreye geçer. Diğer her şey tam v10 (RX penceresi + Trickle duyurusu açık). 1,5 koşuları ablasyondaki "full" kolu; 1,3 / 2,0 / 2,5 dört paralel görevde koşuldu (run_arm2.sh). Süre = BR ALL DONE; radyo = düğüm başına kendi imajı bitene kadar rx+tx ortalaması. Geçiş: "satır" = günlükteki "now dedicated" satırı, "bağlantı" = farklı ebeveyn-çocuk çifti, "çocuk" = geçişi olan farklı düğüm.\n')
print('| eşik | 49/49 | medyan süre | ortalama | %90 | medyan radyo | geçiş satır / bağlantı / çocuk (ort.) | süre/v8 (medyan) | daha hızlı/yavaş (v8) | radyo/v8 (medyan) | süre/mod 0 (medyan) | daha hızlı/yavaş (mod 0) | radyo/mod 0 (medyan) |')
print('|---|---|---|---|---|---|---|---|---|---|---|---|---|')
for a, lab in ARMS:
    R = res[a]; fin = [r for r in R.values() if r['t']]
    t = [r['t'] for r in fin]; rad = [r['radio'] for r in fin if r['radio']]
    cells = [lab, f'{len(fin)}/{len(R)}', f'{st.median(t):.0f} s', f'{st.mean(t):.0f} s', f'{q(t, .9):.0f} s', f'{st.median(rad):.0f} s']
    cells.append('-' if a in ('m0', 'v8') else f"{st.mean([r['ev'] for r in R.values()]):.1f} / {st.mean([r['links'] for r in R.values()]):.1f} / {st.mean([r['kids'] for r in R.values()]):.1f}")
    for ref in ('v8', 'm0'):
        if a == ref or (a == 'v8' and ref == 'm0'):
            cells += ['-', '-', '-']; continue
        pt = paired(a, ref, 't'); pr = paired(a, ref, 'radio')
        cells += [f'{st.median([x/y for x, y in pt]):.2f}', f'{sum(x < y for x, y in pt)}/{sum(x > y for x, y in pt)}',
                  f'{(st.median([x/y for x, y in pr])-1)*100:+.0f} %']
    print('| ' + ' | '.join(cells) + ' |')
print('\nSeed başına ALL DONE (s) ve geçen bağlantı sayısı:\n')
print('| seed | ' + ' | '.join(l for _, l in ARMS) + ' |'); print('|---' * (len(ARMS) + 1) + '|')
for s in range(1, 21):
    c = []
    for a, _ in ARMS:
        r = res[a].get(s)
        if r is None: c.append(''); continue
        tt = f"{r['t']:.0f}" if r['t'] else f"- ({r['ok']}/49)"
        c.append(tt + ('' if a in ('m0', 'v8') else f" ({r['links']})"))
    print(f'| {s} | ' + ' | '.join(c) + ' |')
