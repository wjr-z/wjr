from pathlib import Path as P
import concurrent.futures as cf,subprocess as sp,re,sys,os
root=P('..').resolve()
src=root/'src'
win=os.name=='nt'
cc=sys.argv[1]
out=P(sys.argv[2]);out.mkdir(exist_ok=True)
ms=win and 'clang' in cc
cpu='D:/repos/wjr/build_asan/_deps/cpu_features-src/include' if win else 'cpu/include'
lib=('../../../sqr-leaf/'+('clang++/cpu/cpu_features.lib' if ms else 'g++/cpu/libcpu_features.a')) if win else 'cpubuild/libcpu_features.a'
opts=[cc,'-std=c++20','-march=native','-O3','-DNDEBUG','-DWJR_DEBUG_LEVEL=0',f'-I{root}/include',f'-I{cpu}',f'-I{root}/third-party/fmt/include',f'-I{src}/biginteger/detail','-ffunction-sections','-fdata-sections']
files=[src/'biginteger/detail'/f'{s}.cpp' for s in 'div fft mod_34lsub1 mulmod_bknp1 mulmod_bnm1 nussbaumer_mul sqrmod_bnm1'.split()]+list((src/'arch/x86/math').glob('*.cpp'))+[src/'arch/x86/cpuinfo.cpp',src/'memory/stack_allocator.cpp',src/'utility/assert.cpp',src/'arch/x86/biginteger/detail/mul.cpp']
h=P('src/biginteger/detail/high-toom.cpp')
base=(root/h).read_text()
mul=(src/'biginteger/detail/mul.cpp').read_text()
names=set(re.findall(r'^void (toom\w+|_mul_n_impl|_mul_s_impl|_sqr_impl)\(',base+mul,re.M))
names.update(['mul_n','mul_s','sqr','_mul_n','_mul_s','_sqr'])
wrap="""
#include <vector>
extern "C" void NAME(uint64_t*d,const uint64_t*a,size_t n,const uint64_t*b,size_t m,int mode){
 if(mode==3){std::vector<uint64_t> scratch(4*std::max((n+2)/3,(m+1)/2)+2,17);wjr::toom32_mul_s(d,a,n,b,m,scratch.data()+1);if(scratch.front()!=17||scratch.back()!=17)std::abort();return;}
 if(mode==2)wjr::sqr(d,a,n);
 else if(mode==0)wjr::mul_n(d,a,b,n);
 else wjr::mul_s(d,a,n,b,m);
}
"""

v=mul[:mul.index('        cf2 -= subc_n(w2p, w2p, w0p, l * 2);',mul.index('void toom32_mul_s('))].rstrip()+'\n'+P('fold.inc').read_text()+mul[mul.rindex('    WJR_ASSERT(cf == 0);'):]
v=v.replace('    const size_t maxr = std::max(rn, rm);','')
v=v.replace('W2 = (W1 + W2) - W0 : (non-negative) r2','W2 = W1 + f(-1) = r0 + r2').replace('    const size_t rm = m - l;\n\n\n','    const size_t rm = m - l;\n\n')
for variant,code,top in [('orig',mul,base),('fold',v,base)]:
 prefix='' if variant=='orig' else ''.join(f'#define {x} {variant}_{x}\n' for x in sorted(names))
 for label,body in [('mul',code+wrap.replace('NAME',variant)),('toom',top)]:
  path=out/(variant+label+'.cpp')
  text=prefix+body
  if not path.exists() or path.read_text()!=text:path.write_text(text)
  files.append(path)
def obj(p):return str(out/(('arch_' if 'arch' in p.parts else 'core_')+p.stem+'.obj'))
def compile(p):
 o=P(obj(p))
 if not o.exists() or o.stat().st_mtime<p.stat().st_mtime:
  sp.check_call(opts+['-c',str(p),'-o',str(o)])
with cf.ThreadPoolExecutor(5 if win else 3) as pool:list(pool.map(compile,files))
for i,fl in enumerate([files,files[::-1]]):
 exe=out/f'test{i}.exe'
 sp.check_call(opts+['fold.cpp']+[obj(p) for p in fl]+[lib,'-Wl,/OPT:REF' if ms else '-Wl,--gc-sections','-o',str(exe)])
 with (out/f'ab{i}.csv').open('w') as f:sp.check_call([str(exe.resolve())],stdout=f)

