from pathlib import Path as P
import difflib,re,subprocess as sp,sys,concurrent.futures as cf
root=P('..').resolve()
src=root/'src'
h='src/biginteger/detail/high-toom.cpp'
old=(root/h).read_text()
sp.check_call(['git','apply','experiment/candidate.patch'],cwd=root)
s=(root/h).read_text()
sp.check_call(['git','apply','-R','experiment/candidate.patch'],cwd=root)
for name,t in [('A',old),('B',s)]:
 if name=='B': t=re.sub(r'^void (toom[0-9]\w+\()',r'void trial_\1',t,flags=re.M)
 t+="""
#if !WJR_HAS_BUILTIN(ASM_BASECASE_MUL_S) || !WJR_HAS_BUILTIN(ASM_ADDC_N) || !WJR_HAS_BUILTIN(ASM_BASECASE_SQR)
#error wrong backend
#endif
namespace wjr {
void evalNAME(uint64_t*d,const uint64_t*x,size_t l,size_t r,size_t k,unsigned e,uint64_t*stk){
auto run=[&](auto& arg){
d[2*l+2]=toom_eval_opposite_2_exp(arg);d[2*l]=arg.cf[0_zu];d[2*l+1]=arg.cf[1_zu];};
if(k==3){toom_eval_opposite_exp_args_k3 arg(d,d+l,stk,x,l,r,e);run(arg);}
else{toom_eval_opposite_exp_args arg(d,d+l,stk,x,l,r,k,e);run(arg);}
}
}
""".replace('NAME',name)
 if not P(name+'.cpp').exists() or P(name+'.cpp').read_text()!=t:P(name+'.cpp').write_bytes(t.encode())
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
 if Path(o).exists() and Path(o).stat().st_mtime>p.stat().st_mtime:return
 args=opts[:]
 
 with open(o+'.log','w') as log:
    if sp.call(args+['-c',str(p),'-o',o],stdout=log,stderr=log):
        print(o,Path(o+'.log').read_text(errors='replace')[:550]);raise SystemExit(1)

files+=[src/'biginteger/detail/mul.cpp',P('A.cpp'),P('B.cpp')]
with cf.ThreadPoolExecutor(6) as pool:list(pool.map(compile,[('common',p) for p in files]))
lib='cpubuild/libcpu_features.a'
for i,fs in enumerate([files,files[::-1]]):
    exe=cc+str(i)
    sp.check_call(opts+['bench.cpp']+[obj('common',p) for p in fs]+[lib,'-Wl,--gc-sections','-o',exe])
    with open(exe+'.csv','w') as f:sp.check_call(['./'+exe],stdout=f)
