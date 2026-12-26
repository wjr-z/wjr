from pathlib import Path as P
import sys,csv,statistics as s,collections
for path in sys.argv[1:]:
 p=P(path);a=collections.defaultdict(list)
 for i in range(2):
  for n,m,k,t,x,y in list(csv.reader(open(p/f'ab{i}.csv')))[1:]:a[int(n),int(m),int(k)].append((float(x),float(y)))
 assert len(a)==164 and all(len(v)==34 for v in a.values())
 with open(p/'stats.csv','w',newline='')as f:
  w=csv.writer(f);w.writerow('n m rotating orig fold delta p90 p95 link0 link1 target'.split())
  for k in [1,4]:
   g=[]
   for (n,m,t),v in a.items():
    if t!=k:continue
    def d(v):return 100*(s.median(y/x for x,y in v)-1)
    z=[d(v)]+[100*(sorted(y for x,y in v)[q]/sorted(x for x,y in v)[q]-1)for q in(30,32)]+[d(v[:17]),d(v[17:])]
    flag=(4*n>=5*m and 4*n<7*m and m<84 or 84<=m<153 and 2*n>=3*m and 4*n<7*m)
    w.writerow([n,m,int(k==4),*map(s.median,zip(*v)),*z,int(flag)])
    if flag:g.append((z,n,m))
   print(p,k,len(g),*[round(s.median(x),2)for x in zip(*(r for r,n,m in g))],sum(r[0]<0 for r,n,m in g),max((round(r[0],2),n,m)for r,n,m in g))
