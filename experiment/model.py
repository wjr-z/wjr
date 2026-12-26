from pathlib import Path as P
import re,subprocess as sp
s=P('eval33.py').read_text()
exec(s[s.index('def step'):s.index('def kernel')])
for u in (2,4,8):
 a=['loop:']+sum([step(i)for i in range(u)],[])+[f'leaq {u}(%%rcx), %%rcx','jrcxz end','jmp loop','end:']
 t='\n'.join(a).replace('%%','%').replace('%[x]','%rdi').replace('%[y]','%rsi').replace('%[s]','%rdi').replace('%[d]','%r9')+'\n'
 for cpu in ('skylake','alderlake','znver3','znver4'):
  v=sp.check_output(['llvm-mca','-mcpu='+cpu,'-iterations=200'],input=t,text=True)
  P(f'{cpu}{u}.txt').write_text(v)
  print(cpu,u,round(int(re.search(r'Total Cycles:\s+(\d+)',v)[1])/200/u,2))
