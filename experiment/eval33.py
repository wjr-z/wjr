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

def step(i):
 d=str(i*8)
 return [f'movq {d}(%[x],%%rcx,8), %%rax', f'movq {d}(%[y],%%rcx,8), %%rdx','movq %%rax, %%r8','adcxq %%rdx, %%rax','notq %%rdx','adoxq %%rdx, %%r8',f'movq %%rax, {d}(%[s],%%rcx,8)',f'movq %%r8, {d}(%[d],%%rcx,8)']
def kernel(u):
 seed=['movl $127, %%eax','addb $1, %%al']
 a=[]
 for i in range(1,u):
  a += [f'cmpq $' + str(i) + ', %[rem]', 'jne 8f']+seed+[f'jmp .Lpart{u-i}%=', '8:']
 a+=seed+['.Lloop%=:']
 for i in range(u):a += [f'.Lpart{i}%=:']+step(i)
 a += [f'leaq {u}(%%rcx), %%rcx','jrcxz 9f','jmp .Lloop%=','9:', 'setc %[sc]', 'setno %[db]']
 return '\n'.join('        "'+s+'\\n\\t"' for s in a)
def candidate(u):
 t="""
static bool fused_pair(uint64_t* s,uint64_t* d,const uint64_t* b,size_t n,
                       uint64_t& high,uint64_t& dh) noexcept {
    const bool neg = !high && reverse_compare_n(s,b,n)<0;
    const uint64_t* x = neg ? b : s;
    const uint64_t* y = neg ? s : b;
    unsigned char sc, db;
#if defined(__ADX__) && defined(__x86_64__) && WJR_HAS_FEATURE(GCC_STYLE_INLINE_ASM) && UNROLL
    // CF starts clear for the sum. OF starts set for x + ~y + 1.
    size_t idx = (size_t(0)-n)&~size_t(UNROLL-1);
    asm volatile(
KERNEL
        : "+&c"(idx), [sc]"=q"(sc), [db]"=q"(db)
        : [x]"r"(x+n),[y]"r"(y+n),[s]"r"(s+n),[d]"r"(d+n),[rem]"r"(n%(UNROLL?UNROLL:1))
        : "rax","rdx","r8","cc","memory");
#else
    sc=db=0;
    for(size_t i=0;i<n;++i){
        const auto a0=x[i],b0=y[i];
        s[i]=addc(a0,b0,sc,sc);
        d[i]=subc(a0,b0,db,db);
    }
#endif
    dh=high-db;
    high+=sc;
    return neg;
}
""".replace('UNROLL',str(u)).replace('KERNEL',kernel(u))
 start=base.index('void toom33_mul_s(')
 i=base.index('    // W3 = W0 - U1',start)
 j=base.index('    // W1 = W3 * W2',i)
 k=base.index('    // W3 = W0 - U1',j)
 l=base.index('    // W1 = W3 * W3',k)
 return base[:start]+t+base[start:i]+"""    neg3=fused_pair(w0p,w3p,u1p,l,cf0,cf3);
    neg2=fused_pair(w4p,w2p,v1p,l,cf4,cf2);
"""+base[j:k]+"""    (void)fused_pair(w0p,w3p,u1p,l,cf0,cf3);
"""+base[l:]
for variant,code,top in [('orig',mul,base),('reuse',mul,candidate(0)),('horner',mul,candidate(4))]:
 prefix='' if variant=='orig' else ''.join(f'#define {x} {variant}_{x}\n' for x in sorted(names))
 entry = """namespace wjr {
extern "C" uint64_t pair_NAME(uint64_t*s,uint64_t*d,const uint64_t*b,size_t n,uint64_t h){
 uint64_t dh;bool neg;
 BODY
 return h+4*dh+8*neg;
}
}
"""
 body = "neg=abs_subc_n(d,s,b,n,dh,h,0)<0;h+=addc_n(s,s,b,n);" if variant=="orig" else "neg=fused_pair(s,d,b,n,h,dh);"
 top+='\n'+entry.replace("NAME",variant).replace("BODY",body)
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
bench=P('eval33.cpp').read_text().replace("using U =", """using Pair=uint64_t(uint64_t*,uint64_t*,const uint64_t*,size_t,uint64_t);
extern "C" Pair pair_orig,pair_reuse,pair_horner;
using U =""").replace('    F *f[]',r"""
    Pair *pf[]={pair_orig,pair_reuse,pair_horner};
    FILE *out=fopen("pair.csv","w");
    if(!out)return 9;
    fprintf(out,"n,batch,orig,cpp,adx\n");
    std::mt19937_64 gen(79);
    for(int n=1;n<=256;n++){
      std::vector<U>a(n),b(n),v(n+2),d(n+2),x,y;
      U expected=0;
      for(int t=0;t<24;t++){
        for(int i=0;i<n;i++){
          a[i]=t<2?0:t<4?~U(0):gen();
          b[i]=t<2?~U(0):t<4?0:t<6?a[i]:gen();
        }
        if(t==6||t==7){b=a;b[0]^=1;}
        for(int j=0;j<3;j++){
          std::copy(a.begin(),a.end(),v.begin()+1);
          std::fill(d.begin(),d.end(),71);
          U c=pf[j](v.data()+1,d.data()+1,b.data(),n,t%2);
          if(!j){expected=c;x=v;y=d;}
          else if(c!=expected||x!=v||y!=d)return 10;
        }
      }
      if(n<28||(n>96&&n!=128&&n!=256))continue;
      for(int t=-2;t<17;t++){
        int order[]={0,1,2};std::shuffle(order,order+3,gen);
        double times[3];
        for(int j:order){
          std::copy(a.begin(),a.end(),v.begin()+1);
          auto fn=pf[j];
          auto start=std::chrono::steady_clock::now();
          for(int i=0;i<5000;i++)sink=fn(v.data()+1,d.data()+1,b.data(),n,i%2);
          times[j]=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/5000;
        }
        if(t>=0)fprintf(out,"%d,%d,%.5f,%.5f,%.5f\n",n,t,times[0],times[1],times[2]);
      }
    }
    fclose(out);
    F *f[]""")
(out/'bench.cpp').write_text(bench)
for i,fl in enumerate([files,files[::-1]]):
 exe=out/f'test{i}.exe'
 sp.check_call(opts+[str(out/'bench.cpp')]+[obj(p) for p in fl]+[lib,'-Wl,/OPT:REF' if ms else '-Wl,--gc-sections','-o',str(exe)])
 with (out/f'ab{i}.csv').open('w') as f:sp.check_call([str(exe.resolve())],stdout=f)
 (out/f'pair{i}.csv').write_bytes(P('pair.csv').read_bytes())
