from pathlib import Path as P
import subprocess as sp,sys,os,concurrent.futures as cf,tempfile
root=P(sys.argv[1]).resolve()
cc=sys.argv[2];folder=P(sys.argv[3]).resolve();folder.mkdir(exist_ok=True,parents=True)
h='src/arch/x86/math/shift.cpp'
names=['base']+sys.argv[5:]
san=os.getenv('CHECK')=='1'
opts=[cc,'-std=c++20','-O3','-DNDEBUG','-DWJR_DEBUG_LEVEL=0','-I'+str(root/'include'),'-march='+sys.argv[4]]
if san:opts+=['-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all']
def compile_one(name):
 with tempfile.TemporaryDirectory() as temp:
  p=P(temp)/h;p.parent.mkdir(parents=True)
  p.write_bytes((root/h).read_bytes())
  if name!='base':sp.check_call(['git','apply',str(P(name+'.patch').resolve())],cwd=temp)
  prefix=''.join('#define '+u+' '+name+'_'+u+'\n' for u in ('large_builtin_lshift_n_impl','large_builtin_rshift_n_impl','builtin_lshift_n','builtin_rshift_n','builtin_lshift_n_impl','builtin_rshift_n_impl','lshift_n','rshift_n'))
  src=folder/(name+'.cpp')
  src.write_bytes((prefix+p.read_text()).encode())
  wrap=folder/(name+'wrap.cpp')
  wrap.write_bytes((prefix+'#include <wjr/math/shift.hpp>\n#if !WJR_HAS_BUILTIN(LSHIFT_N) || !WJR_HAS_BUILTIN(RSHIFT_N)\n#error no SIMD\n#endif\nusing U=uint64_t;\n'+''.join('extern "C" U '+name+tag+'(U*d,const U*s,size_t n,unsigned c,U carry){return wjr::'+tag[0]+'shift_n(d,s,n,'+('1' if tag[1]=='f' else 'c')+',carry);}\n' for tag in ['ld','rd','lf','rf'])).encode())
  obs=[]
  for f in [src,wrap]:
   obj=f.with_suffix('.obj');obs.append(str(obj))
   sp.check_call(opts+['-c',str(f),'-o',str(obj)])
  return obs
with cf.ThreadPoolExecutor(4) as pool:objs=list(pool.map(compile_one,names))
if True:
 defs=['-DNAMES='+','.join('ROW('+n+')' for n in names)]
 for i,arr in enumerate([objs] if san else [objs,objs[::-1]]):
  exe=folder/('ab'+str(i)+'.exe')
  sp.check_call(opts+defs+['bench.cpp']+sum(arr,[])+['-o',str(exe)])
  with (folder/('ab'+str(i)+'.csv')).open('w') as f:sp.check_call([str(exe),'0' if san else '13'],stdout=f)
