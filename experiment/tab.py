import sys,statistics as s,csv,collections
for path in sys.argv[1:]:
 d=collections.defaultdict(list)
 for a,b,c,t,x,y in list(csv.reader(open(path)))[1:]:
  d[int(a),min(int(b),5),int(c)].append(100*(float(y)/float(x)-1))
 print(path)
 for k in [16,32,64,256,2048,65536]:
  print(k,*[[round(s.median(d[k,g,w]),1) if d[k,g,w] else None for g in [0,4,5]] for w in range(3)])
