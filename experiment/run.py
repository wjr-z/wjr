from pathlib import Path as P
import difflib,re,subprocess as sp,sys,concurrent.futures as cf
root=P('..').resolve()
h='include/wjr/biginteger/detail/sub.hpp'
src=root/'src'
old=(root/h).read_text()
import tempfile
with tempfile.TemporaryDirectory() as temp:
 tmp=P(temp)
 (tmp/h).parent.mkdir(parents=True)
 (tmp/h).write_bytes(old.encode())
 sp.check_call(['git','apply',str(P(sys.argv[3]+'.patch').resolve())],cwd=tmp)
 head=P('override')/h.removeprefix('include/')
 head.parent.mkdir(exist_ok=True,parents=True)
 head.write_bytes((tmp/h).read_bytes())
 t=(src/'biginteger/detail/mul.cpp').read_text()
baseline=t+'\nextern "C" long long old_abs(uint64_t*d,const uint64_t*a,const uint64_t*b,size_t n){return wjr::abs_subc_n(d,a,b,n); }\n'
P('base.cpp').write_bytes(baseline.encode())
names=['abs_subc_n' ,'abs_subc_s','abs_subc_s1','_mul_s_impl','_mul_n_impl','_sqr_impl','toom22_mul_s','toom2_sqr','toom32_mul_s']
t=''.join('#define '+x+' trial'+x+'\n' for x in names)+t
t+="""
#if !WJR_HAS_BUILTIN(ASM_BASECASE_SQR) || !WJR_HAS_BUILTIN(ASM_ADDC_N) || !WJR_HAS_BUILTIN(ASM_SUBC_N)
#error wrong backend
#endif
extern "C" long long trial_abs(uint64_t*d,const uint64_t*a,const uint64_t*b,size_t n){return wjr::trialabs_subc_n(d,a,b,n);}
"""
if not P('trial.cpp').exists() or P('trial.cpp').read_text()!=t:P('trial.cpp').write_bytes(t.encode())
cc=sys.argv[1]
from pathlib import Path
out=Path(cc+'rect4')
out.mkdir(exist_ok=True)
opts=[sys.argv[2],'-std=c++20','-march=native','-O3','-DNDEBUG','-DWJR_DEBUG_LEVEL=0',f'-I{root}/include',f'-Icpu/include',f'-I{root}/third-party/fmt/include',f'-I{src}/biginteger/detail','-ffunction-sections','-fdata-sections']
files=[src/'biginteger/detail'/f'{s}.cpp' for s in 'div fft mod_34lsub1 mulmod_bknp1 mulmod_bnm1 nussbaumer_mul sqrmod_bnm1'.split()]+list((src/'arch/x86/math').glob('*.cpp'))+[src/'arch/x86/cpuinfo.cpp',src/'memory/stack_allocator.cpp',src/'utility/assert.cpp',src/'arch/x86/biginteger/detail/mul.cpp']
def obj(v,p):return str(out/(v+'_'+('arch_' if 'arch' in p.parts else 'core_')+p.stem+'.obj'))
def compile(task):
 v,p=task
 o=obj(v,p)
 if p.name!="trial.cpp" and Path(o).exists() and Path(o).stat().st_mtime>p.stat().st_mtime:return
 args=opts[:]
 if p.name=="trial.cpp":args.insert(1,"-Ioverride")
 
 with open(o+'.log','w') as log:
    if sp.call(args+['-c',str(p),'-o',o],stdout=log,stderr=log):
        print(o,Path(o+'.log').read_text(errors='replace')[:550]);raise SystemExit(1)

files+=[P('base.cpp'),src/'biginteger/detail/high-toom.cpp',P('trial.cpp')]
with cf.ThreadPoolExecutor(6) as pool:list(pool.map(compile,[('common',p) for p in files]))
lib='cpubuild/libcpu_features.a'
folder=P(sys.argv[3])
folder.mkdir(exist_ok=True)
for i,fs in enumerate([files,files[::-1]]):
 exe=cc+str(i)
 sp.check_call(opts+['bench.cpp']+[obj('common',p) for p in fs]+[lib,'-Wl,--gc-sections','-o',exe])
 with (folder/(exe+'.csv')).open('w') as f:sp.check_call(['./'+exe,'31'],stdout=f)
