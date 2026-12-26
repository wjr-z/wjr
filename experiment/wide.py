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

old="""    cf = addc_n(p2, p1, p2, l);
    cf2 = cf + addc_n(p1, p0, p2, l);"""
assert mul.count(old)==2
def fuse(u):
 def step(d):
  return [f"movq {d}(%[b],%%rcx,8), %%rax",f"adcxq {d}(%[c],%%rcx,8), %%rax",f"movq %%rax, {d}(%[c],%%rcx,8)",f"adoxq {d}(%[a],%%rcx,8), %%rax",f"movq %%rax, {d}(%[b],%%rcx,8)"]
 lines=[f"andl ${u-1}, %%edx"] 
 for i in range(1,u):
  lines += [f"cmpl ${i}, %%edx",f"je .Lentry{i}%="]
 lines+=["xorl %%eax, %%eax","1:"]
 for i in range(u):
  if i:lines += [f".Lstart{i}%=:"]
  lines+=step(i*8)
 lines+=[f"leaq {u}(%%rcx), %%rcx","jrcxz 2f","jmp 1b","2:","setc %[x]","seto %[y]","jmp 3f"]
 for i in range(1,u):
  lines += [f".Lentry{i}%=:",f"leaq -{i}(%%rcx), %%rcx","xorl %%eax, %%eax",f"jmp .Lstart{i}%="]
 lines+=["3:"]
 return """#if defined(__ADX__) && defined(WJR_ARCH_X86_64) && WJR_HAS_FEATURE(GCC_STYLE_INLINE_ASM)
    {
        size_t off = -l, rem=off;
        unsigned char x,y;
        asm("""+'\n'.join('            "' + a + r'\n\t"' for a in lines)+"""
            : "+c"(off),"+&d"(rem),[x]"=q"(x),[y]"=q"(y)
            : [a]"r"(p0+l),[b]"r"(p1+l),[c]"r"(p2+l)
            : "cc","rax","memory");
        cf=x;
        cf2=cf+y;
    }
#else
"""+old+"""
#endif"""
for variant,code in [('orig',mul),('hand',mul.replace(old,fuse(4))),('automatic',mul.replace(old,fuse(8)))]:
 prefix='' if variant=='orig' else ''.join(f'#define {x} {variant}_{x}\n' for x in sorted(names))
 for label,body in [('mul',code+wrap.replace('NAME',variant)),('toom',base)]:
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
 sp.check_call(opts+['leaf.cpp']+[obj(p) for p in fl]+[lib,'-Wl,/OPT:REF' if ms else '-Wl,--gc-sections','-o',str(exe)])
 with (out/f'ab{i}.csv').open('w') as f:sp.check_call([str(exe.resolve())],stdout=f)

