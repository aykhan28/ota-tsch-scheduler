"""Per-seed comparison: default RPL vs RPL_CONF_MAX_RANKINC=0 (rank limit off).
Default seeds 1-5 from docs/FINAL_BENCHMARK_REPORT.md section 5 (Phase 10),
seeds 6-20 from docs/results/multiseed-seeds6-20/results.csv,
rank limit off from docs/results/rank-limit-off/results.csv.
Run from the repository root: python3 scripts/analysis/compare_rlo.py"""
import csv
B='docs/results/'
dflt={('Baseline',1):(49,5585.6,17540),('Baseline',2):(49,8684.7,24864),('Baseline',3):(49,8747.4,27709),
      ('Baseline',4):(39,None,87902),('Baseline',5):(13,None,263789),
      ('OTA-TSCH',1):(49,2786.9,17841),('OTA-TSCH',2):(49,4315.6,22612),('OTA-TSCH',3):(49,3518.3,18830),
      ('OTA-TSCH',4):(49,3149.7,21667),('OTA-TSCH',5):(49,7943.2,34480)}
def load(p):
    out={}
    for r in csv.DictReader(open(p)):
        s=int(r['run'].split('_s')[1]); out[(r['group'],s)]=(int(r['verified']),float(r['all_done_s']) if r['all_done_s'] else None,float(r['radio_on_s']))
    return out
dflt.update(load(B+'multiseed-seeds6-20/results.csv'))
rlo=load(B+'rank-limit-off/results.csv')
f=lambda v:'cap' if v is None else f'{v:.1f}'
print('| Seed | Orchestra default | Orchestra limit off | v8 default | v8 limit off |')
print('|---|---|---|---|---|')
for s in range(1,21):
    if ('Baseline',s) not in rlo and ('OTA-TSCH',s) not in rlo: continue
    c=[]
    for g in ('Baseline','OTA-TSCH'):
        for src in (dflt,rlo):
            v=src.get((g,s)); c.append('-' if v is None else f'{v[0]}/49, {f(v[1])}')
    print(f'| {s} | '+' | '.join(c)+' |')
for g in ('Baseline','OTA-TSCH'):
    seeds=[s for s in range(1,21) if (g,s) in rlo]
    a=sum(1 for s in seeds if dflt[(g,s)][0]==49); b=sum(1 for s in seeds if rlo[(g,s)][0]==49)
    print(f'{g}: on {len(seeds)} seeds with both, 49/49 default {a}, limit off {b}')
