"""Fair comparison, default RPL: baseline with OTA fallback off vs OTA-TSCH (v8) vs baseline with fallback on.
v8 and baseline (fallback on): seeds 1-5 from docs/FINAL_BENCHMARK_REPORT.md section 5, seeds 6-20 from
docs/results/multiseed-seeds6-20/results.csv; fallback off from docs/results/baseline-no-fallback-default/results.csv.
Run from the repository root."""
import csv,statistics as st,sys
B=sys.argv[1] if len(sys.argv)>1 else 'docs/results/'
rep={('Baseline',1):('49',5585.6,17540),('Baseline',2):('49',8684.7,24864),('Baseline',3):('49',8747.4,27709),
     ('Baseline',4):('39',None,87902),('Baseline',5):('13',None,263789),
     ('OTA-TSCH',1):('49',2786.9,17841),('OTA-TSCH',2):('49',4315.6,22612),('OTA-TSCH',3):('49',3518.3,18830),
     ('OTA-TSCH',4):('49',3149.7,21667),('OTA-TSCH',5):('49',7943.2,34480)}
def load(p):
    o={}
    for r in csv.DictReader(open(p)):
        s=int(r['run'].rsplit('_s',1)[1]); o[(r['group'],s)]=(r['verified'],float(r['all_done_s']) if r['all_done_s'] else None,float(r['radio_on_s']))
    return o
d=dict(rep); d.update(load(B+'multiseed-seeds6-20/results.csv'))
nf={s:v for (g,s),v in load(B+'baseline-no-fallback-default/results.csv').items()}
f=lambda v:f"{v[0]}/49, "+(f"{v[1]:.1f} s" if v[1] else 'cap')
print('Default RPL configuration in all columns.\n')
print('| Seed | Orchestra, fallback on | Orchestra, fallback off | OTA-TSCH (v8) | v8 speedup (fallback-off time ÷ v8 time) | radio-on fallback off | radio-on v8 |')
print('|---|---|---|---|---|---|---|')
R=[];both=[]
for s in range(1,21):
    if s not in nf: continue
    a,b,c=d[('Baseline',s)],nf[s],d[('OTA-TSCH',s)]; r=''
    if b[1] and c[1]: x=b[1]/c[1]; R.append(x); both.append(s); r=f'{x:.2f}x'
    print(f'| {s} | {f(a)} | {f(b)} | {f(c)} | {r} | {b[2]:,.0f} s | {c[2]:,.0f} s |')
n=lambda g:sum(1 for s in nf if (nf[s] if g=='nf' else d[(g,s)])[0]=='49')
print(f"\nCompleted 49/49 (of {len(nf)}): fallback on {n('Baseline')}, fallback off {n('nf')}, v8 {n('OTA-TSCH')}")
if R:
    print(f"On the {len(R)} seeds both fallback-off and v8 complete: speedup mean {st.mean(R):.2f}, median {st.median(R):.2f}, min {min(R):.2f}, max {max(R):.2f}; v8 faster in {sum(1 for x in R if x>1.005)}, slower in {sum(1 for x in R if x<0.995)}, equal in {sum(1 for x in R if 0.995<=x<=1.005)}")
    print(f"  mean ALL DONE fallback off {st.mean(nf[s][1] for s in both):.0f} s, v8 {st.mean(d[('OTA-TSCH',s)][1] for s in both):.0f} s; median {st.median(nf[s][1] for s in both):.0f} s vs {st.median(d[('OTA-TSCH',s)][1] for s in both):.0f} s")
    print(f"  mean total radio-on fallback off {st.mean(nf[s][2] for s in both):,.0f} s, v8 {st.mean(d[('OTA-TSCH',s)][2] for s in both):,.0f} s")
