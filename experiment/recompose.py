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
extern "C" void NAME(uint64_t*d,const uint64_t*a,size_t n,const uint64_t*b,size_t m,int mode){
 if(mode==2)wjr::sqr(d,a,n);
 else if(mode==0)wjr::mul_n(d,a,b,n);
 else wjr::mul_s(d,a,n,b,m);
}
"""

a=base.index('    // W2 = W3 * x + W2;',base.index("void toom_interpolation_6p_s"))
b=base.index('    WJR_ASSERT(cf == 0);',a)
six=base[:a]+"""    // Keep high(W2) in dst. Borrow from W3 when low(W2) < low(W4).
    cf = subc_n(w2p, w2p, w4p, l);
    cf3 -= subc_s(w3p, w3p, l * 2, w5p, rn + rm, cf);
    // Add W1 and low(W3) as three adjacent blocks, then form block 4.
    cf2 += addc_1(w3p, w3p, l, cf1);
    cf = addc_n(dst + l, dst + l, w1p, l * 3);
    cf3 += addc_1(w3p + l, w3p + l, l, cf2, cf);
    cf = addc_n(dst + l * 4, w3p + l, w4p, l);
    cf = addc_1(dst + l * 5, dst + l * 5, rn + rm, cf3 + cf);
"""+base[b:]
a=base.index('    cf = addc_n(dst + l, dst + l, w1p, l * 2);',base.index('void toom_interpolation_7p_s'))
b=base.index('    WJR_ASSERT(cf == 0);',a)
seven=base[:a]+"""    // In radix B = 2^(64*l), cf1...cf5 have weights B^3...B^7
    // for full blocks. The last coefficient can have a shorter high half.
    // Propagate the extra words before adding the contiguous odd coefficients.
    cf2 += addc_1(dst + l * 3, dst + l * 3, l, cf1);
    cf3 += addc_1(dst + l * 4, dst + l * 4, l, cf2);
    cf4 += addc_1(dst + l * 5, dst + l * 5, l, cf3);
    cf5 += addc_1(dst + l * 6, dst + l * 6, maxr, cf4);
    cf = addc_n(dst + l, dst + l, w1p, 5 * l + maxr);
    cf = addc_1(dst + l * 6 + maxr, dst + l * 6 + maxr, rn + rm - maxr, cf5, cf);
"""+base[b:]
for variant,code,top in [('orig',mul,base),('six',mul,six),('seven',mul,seven)]:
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
 sp.check_call(opts+['recompose.cpp']+[obj(p) for p in fl]+[lib,'-Wl,/OPT:REF' if ms else '-Wl,--gc-sections','-o',str(exe)])
 with (out/f'ab{i}.csv').open('w') as f:sp.check_call([str(exe.resolve())],stdout=f)
