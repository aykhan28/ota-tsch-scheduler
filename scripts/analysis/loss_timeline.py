import re,sys,collections
L=re.compile(r"^(\d+)\s+ID:(\d+)\s+.*\] (NET|STATUS) (.*)$")
par=collections.defaultdict(lambda:collections.defaultdict(list)); pg=collections.defaultdict(dict); to=collections.defaultdict(dict)
for raw in open(sys.argv[1],errors='replace'):
    m=L.match(raw.strip())
    if not m: continue
    t=int(m.group(1))/1e6; i=int(m.group(2)); b=int(t//600)*600
    if i==1: continue
    if m.group(3)=='NET':
        par[b][i].append('NULL' in m.group(4) or 'assoc=0' in m.group(4))
    else:
        p=re.search(r'pages=(\d+)/',m.group(4)); x=re.search(r'timeouts=(\d+)',m.group(4))
        if p: pg[b][i]=int(p.group(1))
        if x: to[b][i]=int(x.group(1))
prev=0;prevto=0
print('bin_s  parentless%  pages_done_in_bin  req_timeouts_in_bin')
for b in sorted(par):
    if b>9000: break
    pl=sum(sum(v)/len(v) for v in par[b].values())/len(par[b])*100
    tot=sum(pg[b].values()); tt=sum(to[b].values())
    print(f"{b:5d} {pl:6.1f} {tot-prev:6d} {tt-prevto:6d}"); prev=tot; prevto=tt
