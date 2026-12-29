import gzip, sys, re
R='/mnt/project-files/ota-tsch-v10/runs/abl08'
pat=re.compile(r'NET assoc=(\d) nbrs=\d+ routes=\d+ rank=(\d+)')
edges=[0,150,300,450,600,900,1200,1800,2400,3600]
for run in sys.argv[1:]:
  b=[[0,0] for _ in edges]
  with gzip.open(f'{R}/{run}/COOJA.testlog.gz','rt',errors='replace') as f:
    for line in f:
      if 'NET assoc' not in line: continue
      t,idf,rest=line.split('\t',2)
      if idf=='ID:1': continue
      t=int(t)/1e6
      m=pat.search(rest)
      if not m: continue
      i=max(k for k,e in enumerate(edges) if t>=e)
      b[i][0]+=1; b[i][1]+= (int(m.group(2))==65535)
  print(run, ' '.join(f'{edges[k]}:{round(100*x[1]/x[0]) if x[0] else "-"}' for k,x in enumerate(b)), flush=True)
