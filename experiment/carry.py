from pathlib import Path
import sys,csv,statistics as st,collections
for p in sys.argv[1:]:
 d=collections.defaultdict(list)
 for sub,k,n,t,*r in list(csv.reader(open(p)))[1:]:
  d[int(sub),int(k),int(n)].append(list(map(float,r)))
 assert len(d)==24 and all(len(v)==15 for v in d.values())
 print(p)
 for sub in (1,0):
  for k in range(4):
   v=d[sub,k,4096]
   print('DATA',sub,k,*[round(st.median(x[i] for x in v),3) for i in range(4)],*[round(st.median(100*(x[2]/x[i]-1) for x in v),1) for i in (0,1)])
