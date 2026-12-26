import csv, sys, statistics as s
from pathlib import Path
from collections import defaultdict
data = defaultdict(list)
for i in range(2):
    for r in list(csv.reader(open(Path(sys.argv[1])/f'ab{i}.csv')))[1:]:
        data[tuple(map(int,r[:4]))].append(list(map(float,r[5:])))
assert len(data)==2020 and all(len(a)==26 for a in data.values())
for j in (1,2):
    for m in range(4):
        def value(a):
            return 100*(s.median(x[j]/x[0] for x in a)-1)
        def med(lo,hi):
            return round(s.median(value(a) for (n,k,g,o),a in data.items() if k==m and lo<=n<=hi),1)
        long=[a for (n,k,g,o),a in data.items() if k==m and n>=257]
        print('SHIFT',j,m,med(6,16),med(17,256),med(257,8192),med(-5,-1),round(max(map(value,long)),1),sum(min(value(a[:13]),value(a[13:]))>3 for a in long))
