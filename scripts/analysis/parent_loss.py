"""Parent-loss analysis from OTA NET/STATUS lines (no RPL/TSCH logs in these runs).
usage: parent_loss.py COOJA.testlog nodes.csv"""
import re,sys,csv,collections
L=re.compile(r"^(\d+)\s+ID:(\d+)\s+.*\] (NET|STATUS) (.*)$")
net=collections.defaultdict(list); st=collections.defaultdict(list)
for raw in open(sys.argv[1],errors='replace'):
    m=L.match(raw.strip())
    if not m: continue
    t=int(m.group(1))/1e6; i=int(m.group(2)); kind=m.group(3); s=m.group(4)
    if kind=='NET':
        a=re.search(r'assoc=(\d)',s); p=re.search(r'parent=(\S+)',s); r=re.search(r'rank=(\d+)',s); nb=re.search(r'nbrs=(\d+)',s)
        if a and p and r: net[i].append((t,int(a.group(1)),'NULL' not in p.group(1),int(r.group(1)),int(nb.group(1)),p.group(1)))
    else:
        pg=re.search(r'pages=(\d+)/',s)
        if pg: st[i].append((t,int(pg.group(1))))
ver={int(r['id']):(r.get('t_image_ok_s') or '')!='' for r in csv.DictReader(open(sys.argv[2]))} if len(sys.argv)>2 else {}
def pid(a):
    try: return int(a.split(':')[-1],16)
    except: return 0
rows=[]
for i in sorted(net):
    if i==1: continue
    v=[x for x in net[i] if x[0]>=300]
    n=len(v) or 1
    noassoc=sum(1 for x in v if x[1]==0)/n*100
    nopar=sum(1 for x in v if x[1]==1 and not x[2])/n*100
    # parent-loss episodes: parented -> not parented
    eps=[];cause=collections.Counter()
    for a,b in zip(v,v[1:]):
        if a[2] and not b[2]:
            c='tsch_desync' if b[1]==0 else 'rpl_only'
            cause[c]+=1; eps.append((int(b[0]),c,a[3]))
    ranks=[x[3] for x in v if x[2]]
    maxr=max(ranks) if ranks else 0
    # first time progress stopped
    s=st[i]; last=s[-1][1] if s else 0; tl=s[0][0] if s else 0
    for a,b in zip(s,s[1:]):
        if b[1]>a[1]: tl=b[0]
    rows.append(dict(id=i,verified=ver.get(i,last>=180),pages=last,lastprog=int(tl),noassoc=noassoc,nopar=nopar,
        eps=len(eps),desync=cause['tsch_desync'],rplonly=cause['rpl_only'],maxrank=maxr,first_loss=eps[0] if eps else None))
for grp,flag in (('STALLED',False),('VERIFIED',True)):
    g=[r for r in rows if r['verified']==flag]
    if not g: continue
    f=lambda k:sum(r[k] for r in g)/len(g)
    E=sum(r['eps'] for r in g); D=sum(r['desync'] for r in g)
    print(f"{grp} n={len(g)}: time unassociated {f('noassoc'):.1f}% | associated w/o parent {f('nopar'):.1f}% | parent-loss episodes {E} (with TSCH desync {D}, RPL only {E-D}) | median max rank {sorted(r['maxrank'] for r in g)[len(g)//2]}")
print('stalled nodes:')
for r in rows:
    if not r['verified']:
        print(f"  {r['id']:2d} pages={r['pages']:3d} lastprog={r['lastprog']:5d}s unassoc={r['noassoc']:4.1f}% noparent={r['nopar']:4.1f}% losses={r['eps']} (desync {r['desync']}) maxrank={r['maxrank']} first_loss={r['first_loss']}")
