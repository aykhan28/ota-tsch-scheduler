"""Single summary table over all arms (default RPL unless noted), seeds 1-20.
Per arm: runs found, 49/49 runs, median / mean / P90 ALL DONE (s, among complete runs), median per-node radio until own
image ok (rx+tx, s, complete runs), median END spread (ALL DONE -> last END, s; complete runs), and vs v8 on seeds both complete:
median time ratio and median radio reduction. Writes markdown to stdout."""
import os, re, statistics as st
W='/home/claude/work'
ARMS=[
 ('v8 (repo, varsayılan RPL)', 'runs/ota_s{s}'),
 ('Orchestra, OTA yedek kaynak açık (repo baseline)', 'runs/base_s{s}'),
 ('Orchestra, yedek kapalı', 'nofbdef/base_nofbdef_s{s}'),
 ('Orchestra, yedek kapalı, ortak hücre 11 sürekli', 'iv/cs11/base_nofbdef_s{s}'),
 ('Orchestra, yedek kapalı, DIO tavanı ~65 s', 'iv/dio4/base_nofbdef_s{s}'),
 ('v8, DIO tavanı ~65 s', 'iv/dio4/ota_s{s}'),
 ('v9a (RX penceresi yalnız istek açıkken)', 'iv/v9a/ota_s{s}'),
 ('v9b (v9a + TX hücreleri sabit)', 'iv/v9b/ota_s{s}'),
 ('Ek ortak hücre 11, güncelleme sırasında (31 kalıyor)', 'iv/addc11/base_nofbdef_s{s}'),
 ('Ortak hücre 31→11, düğüm başına geçiş', 'iv/dyn11/base_nofbdef_s{s}'),
 ('Ortak hücre 31→11, eşzamanlı geçiş (kehanet)', 'iv/dyn11sync/base_nofbdef_s{s}'),
 ('Önce duyur, sonra geç, 60 s pay', 'iv/dyn11ann/base_nofbdef_s{s}'),
 ('Önce duyur, sonra geç, 300 s pay', 'iv/dyn11ann300/base_nofbdef_s{s}'),
 ('Kira (geçiş ve dönüş zamanı önceden, 300 s pay, 5200 s + uzatma)', 'iv/dyn11lease/base_nofbdef_s{s}'),
]
def parse(f):
    alldone=None; ok=0; e_ok={}; a_us=None; last_end=None
    for line in open(f, errors='replace'):
        p=line.split('\t')
        if len(p)<3: continue
        m=p[2]
        if 'ALL DONE' in m:
            alldone=int(re.search(r'in (\d+) ms',m).group(1))/1000; a_us=int(p[0])
        elif 'IMAGE OK' in m: ok+=1
        elif 'END v=' in m and a_us is not None: last_end=int(p[0])
        elif 'ENERGY until-image-ok' in m:
            r=re.search(r'tx_ms=(\d+) rx_ms=(\d+)',m)
            if r: e_ok[p[1]]=(int(r.group(1))+int(r.group(2)))/1000
    radio=st.mean(e_ok.values()) if e_ok else None
    spread=(last_end-a_us)/1e6 if (last_end and a_us) else None
    return dict(done=alldone, ok=ok, radio=radio, spread=spread)
res={}
for name,pat in ARMS:
    for s in range(1,21):
        f=os.path.join(W,pat.format(s=s),'out','COOJA.testlog')
        if os.path.exists(f) and os.path.exists(os.path.join(W,pat.format(s=s),'run_meta.txt')):
            res[(name,s)]=parse(f)
v8=ARMS[0][0]
print('| Kol | koşu | 49/49 | medyan süre | ortalama | %90 | medyan radyo | medyan END yayılması | süre oranı / v8 (medyan) | radyo düşüşü / v8 (medyan) |')
print('|---|---|---|---|---|---|---|---|---|---|')
for name,_ in ARMS:
    runs=[s for s in range(1,21) if (name,s) in res]
    comp=[s for s in runs if res[(name,s)]['done']]
    if not runs: continue
    T=[res[(name,s)]['done'] for s in comp]; R=[res[(name,s)]['radio'] for s in comp if res[(name,s)]['radio']]
    S=[res[(name,s)]['spread'] for s in comp if res[(name,s)]['spread'] is not None]
    both=[s for s in comp if (v8,s) in res and res[(v8,s)]['done']]
    tr=[res[(name,s)]['done']/res[(v8,s)]['done'] for s in both]
    rr=[(res[(v8,s)]['radio']-res[(name,s)]['radio'])/res[(v8,s)]['radio']*100 for s in both if res[(name,s)]['radio'] and res[(v8,s)]['radio']]
    f=lambda x: f"{x:.0f}" if x is not None else '-'
    p90=sorted(T)[max(0,int(0.9*len(T))-1)] if T else None
    print(f"| {name} | {len(runs)} | {len(comp)} | {f(st.median(T)) if T else '-'} s | {f(st.mean(T)) if T else '-'} s | {f(p90)} s | {f(st.median(R)) if R else '-'} s | {f(st.median(S)) if S else '-'} s | {('%.2f' % st.median(tr)) if tr and name!=v8 else '-'} | {('%.0f %%' % st.median(rr)) if rr and name!=v8 else '-'} |")
