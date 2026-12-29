import gzip, sys, re, os
R='/mnt/project-files/ota-tsch-v10/runs/abl08'
pat=re.compile(r'NET assoc=(\d) nbrs=\d+ routes=\d+ rank=(\d+)')
arms=sys.argv[1].split(',')
print('arm seed img noparent% desync% medrank(parented)')
for a in arms:
  for s in range(1,21):
    d=f'{R}/{a}_s{s}_rx0.8'
    img=re.search(r'image verified: (\d+)',open(d+'/summary.txt').read()).group(1)
    n=npar=nds=0; ranks=[]
    with gzip.open(d+'/COOJA.testlog.gz','rt',errors='replace') as f:
      for line in f:
        if 'NET assoc' not in line: continue
        t,idf,rest=line.split('\t',2)
        t=int(t)/1e6
        if t<600 or t>3600 or idf=='ID:1': continue
        m=pat.search(rest)
        if not m: continue
        n+=1; ass=int(m.group(1)); rk=int(m.group(2))
        if ass==0: nds+=1
        if rk==65535: npar+=1
        else: ranks.append(rk)
    ranks.sort()
    print(a,s,img,round(100*npar/n,1),round(100*nds/n,1),ranks[len(ranks)//2] if ranks else '-',flush=True)
