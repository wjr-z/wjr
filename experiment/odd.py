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

def trial(reuse):
 v=base
 for kind in ['toom_eval_opposite_exp_args_k3','toom_eval_opposite_exp_args']:
  i=v.index('WJR_NODISCARD bool toom_eval_opposite_2_exp('+kind+' &')
  j=v.index('WJR_NODISCARD bool toom_eval_opposite_half_exp',i)
  t='template <unsigned int Exp>\n'+v[i:j].replace('rest, exp]', 'rest, exponent]').replace('k, exp]', 'k, exponent]').replace('    auto &[cf0, cf1]', '    constexpr auto exp = Exp;\n    WJR_ASSERT(exp == exponent);\n    auto &[cf0, cf1]')
  if kind.endswith('k3'):
   t=t.replace('    uint64_t cfstk = lshift_n(stk, wp + len, len, exp);',"""    // At +/-1, read the middle coefficient directly.
    const auto *odd = wp + len;
    uint64_t cfstk = 0;
    if constexpr (Exp != 0) {
        cfstk = lshift_n(stk, odd, len, exp);
        odd = stk;
    }""").replace('t1p, stk, len','t1p, odd, len')
  else:
   t=t.replace('    WJR_ASSERT(k >= 4);','    WJR_ASSERT(k == 5 || k == 6);')
   a=t.index('    uint64_t cfstk = lshift_n')
   b=t.index('    if (k & 1)',a)
   t=t[:a]+"""    // The five- and six-block evaluations both have full x and x^3 terms.
    uint64_t cfstk;
    if constexpr (Exp == 0) {
        cfstk = addc_n(stk, wp + len, wp + 3 * len, len);
    } else {
        cfstk = lshift_n(stk, wp + len, len, exp);
        cfstk += addlsh_n(stk, stk, wp + 3 * len, len, exp * 3);
    }

"""+t[b:]
  v=v[:i]+t+v[j:]
 for arg,count in [('args0',2),('args1',2),('args',1)]:
  old='toom_eval_opposite_2_exp('+arg+')'
  assert v.count(old)==2*count
  for _ in range(count):
   for exp in (0,1):v=v.replace(old,f'toom_eval_opposite_2_exp<{exp}>({arg})',1)
 if reuse:
  v=v.replace('    const uint64_t cfstk = lshift_n(stk, wp + len, len, exp);',"""    // The previous +/-2 evaluation left the low limbs of 2*V1 in stk.
    WJR_ASSERT(exp == 1);
    const uint64_t cfstk = wp[2 * len - 1] >> 63;""",1)
  v=v.replace('    neg = toom_eval_opposite_half_exp(args0);\n    neg ^= toom_eval_opposite_half_exp(args1);',"""    // Consume 2*V1 before the six-block evaluator overwrites the shared temporary.
    neg = toom_eval_opposite_half_exp(args1);
    neg ^= toom_eval_opposite_half_exp(args0);""",1)
 return v
for variant,code,top in [('orig',mul,base),('direct',mul,trial(False)),('reuse',mul,trial(True))]:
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
 sp.check_call(opts+['odd.cpp']+[obj(p) for p in fl]+[lib,'-Wl,/OPT:REF' if ms else '-Wl,--gc-sections','-o',str(exe)])
 with (out/f'ab{i}.csv').open('w') as f:sp.check_call([str(exe.resolve())],stdout=f)
