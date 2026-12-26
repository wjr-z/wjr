from pathlib import Path as P
import difflib,re,subprocess as sp,sys,concurrent.futures as cf
root=P('..').resolve()
h='src/biginteger/detail/mul.cpp'
src=root/'src'
t=(root/h).read_text()
P('baseline.cpp').write_bytes(sp.check_output(['git','show','3709ba7706339018a2d9b0fe05525f7c90893102:'+h],cwd=root))
names=['_mul_s_impl','_mul_n_impl','_sqr_impl','toom22_mul_s','toom2_sqr','toom32_mul_s']
t=''.join('#define '+x+' trial'+x+'\n' for x in names)+t
t+="""
#if !WJR_HAS_BUILTIN(ASM_BASECASE_SQR) || !WJR_HAS_BUILTIN(ASM_ADDC_N) || !WJR_HAS_BUILTIN(ASM_SUBC_N)
#error wrong backend
#endif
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
 if Path(o).exists() and Path(o).stat().st_mtime>p.stat().st_mtime:return
 args=opts[:]
 
 with open(o+'.log','w') as log:
    if sp.call(args+['-c',str(p),'-o',o],stdout=log,stderr=log):
        print(o,Path(o+'.log').read_text(errors='replace')[:550]);raise SystemExit(1)

files+=[P('baseline.cpp'),src/'biginteger/detail/high-toom.cpp',P('trial.cpp')]
with cf.ThreadPoolExecutor(6) as pool:list(pool.map(compile,[('common',p) for p in files]))
lib='cpubuild/libcpu_features.a'
for i,fs in enumerate([files,files[::-1]]):
 exe=cc+str(i)
 sp.check_call(opts+['bench.cpp']+[obj('common',p) for p in fs]+[lib,'-Wl,--gc-sections','-o',exe])
 with open(exe+'.csv','w') as f:sp.check_call(['./'+exe,'41'],stdout=f)
deps=[p for p in files if p.name not in ('baseline.cpp','trial.cpp')]
opts+=['-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all']
with cf.ThreadPoolExecutor(3) as pool:list(pool.map(compile,[('san',p) for p in deps]))
common=[obj('san',p) for p in deps]
sp.check_call(opts+['-O1','-g','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I../test','../test/biginteger/toom.cpp',str(root/h)]+common+[lib,'-lgtest_main','-lgtest','-pthread','-Wl,--gc-sections','-o','checked'])
sp.check_call(['./checked','--gtest_filter=biginteger.toom2_carry_cancellation:biginteger.karatsuba_balanced_scratch:biginteger.small_rectangular_scratch'])
