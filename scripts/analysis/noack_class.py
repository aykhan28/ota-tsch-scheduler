"""Classify unicast TX outcomes in a full-log run (TSCH INFO 'packet sent to', RPL INFO parent changes).
usage: noack_class.py COOJA.testlog nodes.csv [t_from t_to]"""
import re,sys,csv,bisect,collections
log=sys.argv[1]; t0=float(sys.argv[3]) if len(sys.argv)>3 else 300; t1=float(sys.argv[4]) if len(sys.argv)>4 else 1e9
L=re.compile(r"^(\d+)\s+ID:(\d+)\s+(.*)$")
par=collections.defaultdict(lambda:([0.0],[0]))  # node -> (times, parent ids)
tx=[]
for raw in open(log,errors='replace'):
    m=L.match(raw.rstrip('\n'))
    if not m: continue
    t=int(m.group(1))/1e6; i=int(m.group(2)); s=m.group(3)
    if 'rpl_set_preferred_parent' in s:
        a=s.split('rpl_set_preferred_parent ')[1].split()[0]
        p=0 if a=='NULL' else int(a.split(':')[-1],16)
        par[i][0].append(t); par[i][1].append(p)
    elif '] packet sent to ' in s:
        mm=re.search(r'packet sent to ([0-9a-f]{4})\.[0-9a-f.]+, seqno \d+, status (\d+), tx (\d+)',s)
        if mm:
            d=int(mm.group(1),16)
            if d in (0,0xffff): continue
            if t0<=t<t1: tx.append((t,i,d,int(mm.group(2)),int(mm.group(3))))
def parent_at(n,t):
    ts,ps=par[n]; k=bisect.bisect_right(ts,t)-1; return ps[k]
ver={}
for r in csv.DictReader(open(sys.argv[2])): ver[int(r['id'])]=bool(r.get('t_image_ok_s'))
C=collections.Counter(); N=collections.Counter()
for t,i,d,st,n in tx:
    if parent_at(i,t)==d: k='up (to own parent)'
    elif parent_at(d,t)==i: k='down (to a current child)'
    else:
        ts,ps=par[d]; k='to a former child' if any(pp==i and tt<t for tt,pp in zip(ts,ps)) else 'to a neighbour that was never its child (e.g. OTA fallback source/requester)'
    N[k]+=1
    if st!=0: C[k]+=1
tot=sum(N.values()); fail=sum(C.values())
print(f"window {t0:.0f}-{t1:.0f} s: {tot} unicast frames, {fail} failed ({fail/tot*100:.1f}%)")
for k in N: print(f"  {k}: {N[k]} frames, {C[k]} failed ({C[k]/N[k]*100:.1f}%), share of all failures {C[k]/max(1,fail)*100:.1f}%")
st=collections.Counter(x[3] for x in tx); print('  status codes:',dict(st))
A=sum(x[4] for x in tx); F=sum(x[4] for x in tx if x[3]!=0)
print(f"  transmissions (incl. retries): {A}, spent on frames that failed: {F} ({F/A*100:.1f}%)")
