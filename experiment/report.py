import csv,sys,statistics as st,collections
for p in sys.argv[1:]:
 d=collections.defaultdict(list)
 for c,n,g,t,*v in list(csv.reader(open(p)))[1:]:
  d[int(c),int(n),int(g)].append(list(map(float,v)))
 assert len(d)==270 and all(len(v)==15 for v in d.values())
 print(p)
 for lo,hi in [(1,16),(17,128),(129,8192)]:
  for i in (1,2,3,4):
   a=[v for (c,n,g),v in d.items() if lo<=n<=hi]
   z=[100*(st.median(x[i]/x[0] for x in v)-1) for v in a]
   print('R10',lo,i,*[round(t,1) for t in [st.median(z),max(z),*[st.median(100*(sorted(x[i] for x in v)[q]/sorted(x[0] for x in v)[q]-1) for v in a) for q in (13,14)]]],sum(x>3 for x in z))
