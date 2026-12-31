from pathlib import Path as P
import subprocess as sp,sys,os,concurrent.futures as cf
cc=sys.argv[1]
out=P(sys.argv[2]).resolve()
out.mkdir(exist_ok=True)
ms=cc=='cl'
win=os.name=='nt'
root=P('..').resolve()
h=P('wjr/memory/uninitialized.hpp')
s=(root/'include'/h).read_text()
a=s[:s.index('template <typename T>\nstruct _aligned_storage_t')]+s[s.index('template <typename T, bool Constructor, bool Destructor>\nstruct _uninitialized_base'):]
a=a.replace('_aligned_storage_t<T> m_storage;', 'std::byte m_dummy[sizeof(T)];')
e=a.replace('    union {\n        T m_value;', '    struct empty_t {};\n    union {\n        T m_value;').replace('std::byte m_dummy[sizeof(T)];','empty_t m_dummy;')
assert 'empty_t m_dummy' in e
opts=[cc]+(['/std:c++20','/O2','/nologo','/EHsc','/permissive-','/Zc:preprocessor','/utf-8'] if ms else ['-std=c++20','-O3'])
opts+=['-DNDEBUG','-DWJR_DEBUG_LEVEL=0']
def build(t):
 p=out/str(t);q=p/h;q.parent.mkdir(parents=True,exist_ok=True);q.write_text([s,a,e][t])
 cmd=opts+['-I'+str(p),'-I'+str(root/'include'),'-I'+str(root/'third-party/fmt/include'),'-I'+str(P('D:/repos/wjr/build_asan/_deps/cpu_features-src/include' if win else 'cpu/include').resolve())]
 sp.check_call(cmd+[str(P('probe.cpp').resolve())]+(['/Feprobe.exe'] if ms else ['-o','probe.exe']),cwd=p)
 with open(p/'traits.txt','w')as f:sp.check_call([str(p/'probe.exe')],cwd=p,stdout=f)
 for name in ['callee','caller']:
  obj=name+'.obj'
  sp.check_call(cmd+['-Dwjr=wjr'+str(t),'-DTAG='+str(t)]+(['-DCALLEE']if name=='callee'else [])+['-c',str(P('slot.cpp').resolve())]+(['/Fo'+obj]if ms else ['-o',obj]),cwd=p)
  with open(p/(name+'.asm'),'w')as f:sp.check_call(['llvm-objdump' if win else 'objdump','-drC','-Mintel',obj],cwd=p,stdout=f)
with cf.ThreadPoolExecutor(3) as pool:list(pool.map(build,range(3)))
assert len(set((out/str(i)/'traits.txt').read_bytes()for i in range(3)))==1
for i in [0,1]:
 objs=[str(out/str(t)/(name+'.obj'))for t in [0,1,2] for name in ['caller','callee']]
 exe=str(out/f'run{i}.exe')
 sp.check_call(opts+['main.cpp']+objs[::1-2*i]+(['/Fe'+exe,'/link','/OPT:NOICF'] if ms else ['-o',exe]))
 with open(out/f'ab{i}.csv','w')as f:sp.check_call([exe],stdout=f)
