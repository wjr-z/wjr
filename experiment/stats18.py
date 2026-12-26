import csv,statistics as s,collections,sys
from pathlib import Path as P
for dir in sys.argv[1:]:
 p=P(dir);a=collections.defaultdict(list)
 for j in range(2):
  for n,m,k,t,*v in list(csv.reader(open(p/f'ab{j}.csv')))[1:]:
   a[int(n),int(m),int(k)].append(list(map(float,v)))
 assert len(a)==142 and all(len(v)==34 for v in a.values())
 print(dir)
 with open(p/'stats.csv','w',newline='')as f:
  w=csv.writer(f);w.writerow('n m kind rotating target candidate base_ns test_ns delta p90 p95 order0 order1'.split())
  for i in [1,2]:
   for rot in (0,1):
    groups=collections.defaultdict(list)
    for (n,m,k),v in a.items():
     if k//3!=rot:continue
     kind=k%3
     target=(kind==0 and 84<=n<208 or kind==1 or kind==2 and 124<=n<288)
     def d(v):return 100*(s.median(x[i]/x[0]for x in v)-1)
     r=[d(v)]+[100*(sorted(x[i]for x in v)[q]/sorted(x[0]for x in v)[q]-1)for q in (30,32)]+[d(v[:17]),d(v[17:])]
     w.writerow([n,m,kind,rot,int(target),i,s.median(x[0]for x in v),s.median(x[i]for x in v),*r])
     if target:groups[kind].append(r)
    allr=sum(groups.values(),[])
    assert len(allr)==63
    print(i,rot,*[round(s.median(x[0]for x in groups[k]),2)for k in range(3)],'all',*[round(s.median(c),2)for c in zip(*allr)],sum(x[0]<0 for x in allr),round(max(x[0] for x in allr),2))
