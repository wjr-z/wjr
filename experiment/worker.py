import os,sys,platform,subprocess as sp,shutil,json,hashlib
from pathlib import Path as P

def run(root,out,cc,rounds):
    root=P(root).resolve()
    out=P(out).resolve()
    out.mkdir(parents=True,exist_ok=True)
    script=P(__file__).resolve().parent
    def command(args,**kw):
        return sp.run(args,check=True,cwd=out,**kw)
    if sys.platform=='linux':
        cpu=sp.check_output(['lscpu'],text=True)
        allowed=os.sched_getaffinity(0)
        os.sched_setaffinity(0,{min(allowed)})
        features=P('/proc/cpuinfo').read_text().split('flags')[1].splitlines()[0].split()
        if not {'adx','bmi2'}<=set(features): raise RuntimeError('unsupported CPU, no ADX/BMI2')
    else:
        cpu=sp.check_output(['powershell.exe','-NoProfile','-Command','(Get-CimInstance Win32_Processor).Name'],text=True)
        import ctypes
        k=ctypes.windll.kernel32
        h=ctypes.c_void_p(-1)
        pm,sm=ctypes.c_size_t(),ctypes.c_size_t()
        if not k.GetProcessAffinityMask(h,ctypes.byref(pm),ctypes.byref(sm)):raise RuntimeError('affinity')
        mask=256 if pm.value&256 else pm.value&-pm.value
        if not k.SetProcessAffinityMask(h,ctypes.c_size_t(mask)):raise RuntimeError('affinity')
    src=root/'src/arch/x86/biginteger/detail/mul.cpp'
    raw=src.read_text(encoding='utf8')
    opts=['-O3','-march=native','-std=c++20','-DNDEBUG','-DWJR_DEBUG_LEVEL=0','-I'+str(root/'include')]
    meta=dict(cpu=cpu,os=platform.platform(),compiler=sp.check_output([cc,'--version'],text=True),flags=opts,source=hashlib.sha256(raw.encode()).hexdigest(),rounds=rounds,affinity=mask.bit_length()-1 if sys.platform!='linux' else min(allowed))
    (out/'machine.json').write_text(json.dumps(meta,indent=2))
    for name,s in [('original',raw),('trial',(script/'candidate.txt').read_text(encoding='utf8'))]:
        part=s[s.index('void __wjr_asm_basecase_mul_s_impl('):].split('#endif // WJR_HAS_BUILTIN(ASM_BASECASE_MUL_S)')[0]
        code='#include <wjr/arch/x86/biginteger/detail/mul.hpp>\n#if WJR_HAS_BUILTIN(ASM_BASECASE_MUL_S) != 1\n#error missing native backend\n#endif\nnamespace wjr {\n'+part.replace('__wjr_asm_basecase_mul_s_impl',name)+'\n}\n'
        (out/(name+'.cpp')).write_text(code)
        command([cc,*opts,'-c',name+'.cpp','-o',name+'.obj'])
        dump=shutil.which('llvm-objdump') or shutil.which('objdump')
        with (out/(name+'.asm')).open('w') as f:command([dump,'-d','-M','intel',name+'.obj'],stdout=f)
    for order,objs in [('ab',['original.obj','trial.obj']),('ba',['trial.obj','original.obj'])]:
        command([cc,*opts,str(script/'bench.cpp'),*objs,'-o','bench.exe'])
        with (out/(order+'.csv')).open('w') as f:command([str(out/'bench.exe'),str(rounds)],stdout=f,timeout=90)
    print('PASS',cc,out)
if __name__=='__main__':run(*sys.argv[1:])

