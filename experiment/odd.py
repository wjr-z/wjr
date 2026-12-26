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

def trial(only56):
 v=base
 for kind in ['toom_eval_opposite_exp_args_k3','toom_eval_opposite_exp_args']:
  i=v.index('WJR_NODISCARD bool toom_eval_opposite_2_exp('+kind+' &')
  j=v.index('WJR_NODISCARD bool toom_eval_opposite_half_exp',i)
  t=v[i:j]
  if only56 and kind.endswith('k3'):continue
  if kind.endswith('k3'):
   t=t.replace('    uint64_t cfstk = lshift_n(stk, wp + len, len, exp);',"""    // At +/-1, read the middle coefficient directly.
    const auto *odd = wp + len;
    uint64_t cfstk = 0;
    if (exp != 0) {
        cfstk = lshift_n(stk, odd, len, exp);
        odd = stk;
    }""").replace('t1p, stk, len','t1p, odd, len')
  else:
   t=t.replace('    WJR_ASSERT(k >= 4);','    WJR_ASSERT(k == 5 || k == 6);')
   a=t.index('    uint64_t cfstk = lshift_n')
   b=t.index('    if (k & 1)',a)
   t=t[:a]+"""    // The five- and six-block evaluations both have full x and x^3 terms.
    uint64_t cfstk;
    if (exp == 0) {
        cfstk = addc_n(stk, wp + len, wp + 3 * len, len);
    } else {
        cfstk = lshift_n(stk, wp + len, len, exp);
        cfstk += addlsh_n(stk, stk, wp + 3 * len, len, exp * 3);
    }

"""+t[b:]
  v=v[:i]+t+v[j:]
 return v

probe="""
namespace wjr {
extern "C" void NAME(uint64_t*d,uint64_t*t,const uint64_t*w,size_t l,size_t r,size_t k,unsigned e,uint64_t*c){
 if(k==3){
  toom_eval_opposite_exp_args_k3 a(d+7*l,t+9*l,d+l,w,l,r,e);
  c[2]=toom_eval_opposite_2_exp(a);c[0]=a.cf[0_zu];c[1]=a.cf[1_zu];
 }else{
  toom_eval_opposite_exp_args a(d,t+8*l,d+l,w,l,r,k,e);
  c[2]=toom_eval_opposite_2_exp(a);c[0]=a.cf[0_zu];c[1]=a.cf[1_zu];
 }
}
}
"""
bench=P("odd.cpp").read_text().split("    F *f[]")[0].replace("using F = void(U *, const U *, size_t, const U *, size_t, int);","using F = void(U*,U*,const U*,size_t,size_t,size_t,unsigned,U*);").replace("orig, direct, reuse","baseline_eval, dynamic_eval")+r"""
 F*f[]={baseline_eval,dynamic_eval};
 puts("l,r,k,e,batch,orig,dyn");
 for(int l:{52,64,86,128,167,209,256,320,512,800}){
  std::vector<U> d(8*l),t(10*l),w(6*l),ref;
  for(int r:{l,l*2/3}) for(int k:{3,5,6}){
   for(int pat=0;pat<10;pat++){
    for(auto&x:w)x=pat==0?0:pat==1?~U(0):rng();
    for(unsigned e:{0,1})for(int j:{0,1}){
     U c[3];std::fill(d.begin(),d.end(),71);std::fill(t.begin(),t.end(),71);
     f[j](d.data(),t.data(),w.data(),l,r,k,e,c);
     auto a=d.data()+(k==3?7:0)*l,b=t.data()+(k==3?9:8)*l;
     std::vector<U> v(a,a+l);v.insert(v.end(),b,b+l);v.insert(v.end(),c,c+3);
     if(!j)ref=v;else if(ref!=v)return 7;
    }
   }
   for(int e:{0,1,2}){
    int reps=240000/l;
    for(int batch=-2;batch<19;batch++){
     double tm[2];int first=rng()&1;
     for(int j:{first,1-first}){
      U c[3]; auto fn=f[j];auto st=std::chrono::steady_clock::now();
      for(int i=0;i<reps;++i)fn(d.data(),t.data(),w.data(),l,r,k,e==2?i%2:e,c);
      tm[j]=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-st).count()/reps;
      sink=c[0];
     }
     if(batch>=0)printf("%d,%d,%d,%d,%d,%.5f,%.5f\n",l,r,k,e,batch,tm[0],tm[1]);
    }
   }
  }
 }
}
"""
(out/'eval.cpp').write_text(bench)
for variant,code,top in [('orig',mul,base),('direct',mul,trial(False))]:
 top+=probe.replace('NAME','baseline_eval' if variant=='orig' else 'dynamic_eval')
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
 sp.check_call(opts+[str(out/'eval.cpp')]+[obj(p) for p in fl]+[lib,'-Wl,/OPT:REF' if ms else '-Wl,--gc-sections','-o',str(exe)])
 with (out/f'ab{i}.csv').open('w') as f:sp.check_call([str(exe.resolve())],stdout=f)
