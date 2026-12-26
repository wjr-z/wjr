import csv,sys,statistics as st,collections
for p in sys.argv[1:]:
 d=collections.defaultdict(list)
 for c,n,g,t,a,b in list(csv.reader(open(p)))[1:]:
  d[int(c),int(n),bool(int(g))].append(float(b)/float(a)*100-100)
 assert len(d)==180
 print(p)
 for c in [9,45,36]:
  for g in [0,1]:
   def group(lo,hi):
    a=[st.median(v) for (x,y,z),v in d.items() if x==c and z==g and lo<=y<=hi]
    return [round(f(a),1) for f in (min,st.median,max)]
   print(c,g,group(1,16),group(17,128),group(129,8192))
