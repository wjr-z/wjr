import csv,statistics as s,collections,sys
from pathlib import Path as P
def group(n,m,k):
 if m<153 or (n,m) in [(799,799),(979,979),(304,152)] and (k==2 or n==799 or m==152):return 'extra'
 if k==2:return 'sqr'
 if 2*n>=5*m:return 'blocked'
 if 6*n>=11*m:return '63'
 return '55'
for path in sys.argv[1:]:
 p=P(path);a=collections.defaultdict(list)
 for j in range(2):
  for n,m,k,t,*v in list(csv.reader(open(p/f'ab{j}.csv')))[1:]:
   a[int(n),int(m),int(k)].append(list(map(float,v)))
 assert len(a)==274 and all(len(v)==34 for v in a.values()),(len(a),min(map(len,a.values())))
 print(path)
 with open(p/'stats.csv','w',newline='')as f:
  w=csv.writer(f);w.writerow('n m group rotating candidate base_ns trial_ns delta p90 p95 link0 link1'.split())
  for i in [1,2]:
   for rot in [0,1]:
    g=collections.defaultdict(list)
    for (n,m,k),v in a.items():
     if k//3!=rot:continue
     def d(v):return 100*(s.median(x[i]/x[0]for x in v)-1)
     r=[d(v)]+[100*(sorted(x[i]for x in v)[q]/sorted(x[0]for x in v)[q]-1)for q in (30,32)]+[d(v[:17]),d(v[17:])]
     z=group(n,m,k%3);g[z].append(r)
     w.writerow([n,m,z,rot,i,s.median(x[0] for x in v),s.median(x[i]for x in v),*r])
    for k in ['63','55','sqr','blocked']:
     print(i,rot,k,len(g[k]),*[round(s.median(c),2)for c in zip(*g[k])],sum(x[0]<0 for x in g[k]),round(max(x[0] for x in g[k]),2))
