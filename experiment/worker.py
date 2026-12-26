import hashlib
import json
import os
import platform
import shutil
import subprocess as sp
import sys
from pathlib import Path as P


def run(root, out, cc, rounds):
    root = P(root).resolve()
    out = P(out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    script = P(__file__).resolve().parent

    def command(args, **kw):
        return sp.run(args, check=True, cwd=out, **kw)

    if sys.platform == "linux":
        cpu = sp.check_output(["lscpu"], text=True)
        allowed = os.sched_getaffinity(0)
        os.sched_setaffinity(0, {min(allowed)})
    else:
        cpu = sp.check_output(
            [
                "powershell.exe",
                "-NoProfile",
                "-Command",
                "(Get-CimInstance Win32_Processor).Name",
            ],
            text=True,
        )
        import ctypes

        k = ctypes.windll.kernel32
        h = ctypes.c_void_p(-1)
        pm, sm = ctypes.c_size_t(), ctypes.c_size_t()
        if not k.GetProcessAffinityMask(h, ctypes.byref(pm), ctypes.byref(sm)):
            raise RuntimeError("affinity")
        mask = 256 if pm.value & 256 else pm.value & -pm.value
        if not k.SetProcessAffinityMask(h, ctypes.c_size_t(mask)):
            raise RuntimeError("affinity")
    src = root / "include/wjr/biginteger/detail/mul.hpp"
    raw = src.read_text(encoding="utf8")
    opts = [
        "-O3",
        "-march=x86-64",
        "-std=c++20",
        "-DNDEBUG",
        "-DWJR_DEBUG_LEVEL=0",
        "-I" + str(root / "include"),
    ]
    meta = dict(
        cpu=cpu,
        os=platform.platform(),
        compiler=sp.check_output([cc, "--version"], text=True),
        flags=opts,
        source=hashlib.sha256(raw.encode()).hexdigest(),
        rounds=rounds,
        affinity=mask.bit_length() - 1 if sys.platform != "linux" else min(allowed),
    )
    (out / "machine.json").write_text(json.dumps(meta, indent=2))
    for name, s in [
        ("original", raw),
        ("trial", (script / "candidate.txt").read_text(encoding="utf8")),
    ]:
        unit = (root/'src/biginteger/detail/mul.cpp').read_text()
        inner = unit[unit.index('WJR_INTRINSIC_INLINE void _inline_sqr_impl'):].split('} // namespace')[0]
        karatsuba = unit[unit.index('void toom2_sqr('):unit.index('void toom32_mul_s(')]
        code = ('#define basecase_sqr '+name+'_sqr\n#define toom2_sqr '+name+'_karatsuba\n'+s+
                '\n#if WJR_HAS_BUILTIN(ASM_BASECASE_SQR)\n#error wrong backend\n#endif\n'
                'namespace wjr { namespace { constexpr size_t toom2_sqr_threshold=WJR_TOOM2_SQR_THRESHOLD;\n'
                +inner+'\n} \n'+karatsuba+'\n'
                'void '+name+'(uint64_t* p,const uint64_t* x,size_t n) noexcept {'
                'static thread_local uint64_t scratch[512]; _inline_sqr_impl(p,x,n,scratch); } }\n')
        (out / (name + ".cpp")).write_text(code)
        command([cc, *opts, "-c", name + ".cpp", "-o", name + ".obj"])
        dump = shutil.which("llvm-objdump") or shutil.which("objdump")
        with (out / (name + ".asm")).open("w") as f:
            command([dump, "-d", "-M", "intel", name + ".obj"], stdout=f)
    dep=P(os.environ["CPU_FEATURES"]).resolve()
    build=out/"cpu"
    command(["cmake","-S",str(dep),"-B",str(build),"-G","Ninja","-DCMAKE_POLICY_DEFAULT_CMP0091=NEW","-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded","-DBUILD_TESTING=OFF","-DCMAKE_BUILD_TYPE=Release","-DCMAKE_C_COMPILER="+("gcc" if cc=="g++" else "clang" if cc=="clang++" else "cc")])
    command(["cmake","--build",str(build),"--target","cpu_features"])
    lib=next(build.rglob("cpu_features.lib" if cc=="clang++" and sys.platform=="win32" else "libcpu_features.a"))
    for part in ["math/set","cpuinfo"]:
        command([cc,*opts,"-I"+str(dep/"include"),"-c",str(root/("src/arch/x86/"+part+".cpp")),"-o",P(part).name+".obj"])
    for order, objs in [
        ("ab", ["original.obj", "trial.obj"]),
        ("ba", ["trial.obj", "original.obj"]),
    ]:
        command([cc, *opts, str(script / "bench.cpp"), *objs, "set.obj","cpuinfo.obj",str(lib), "-o", "bench.exe"])
        with (out / (order + ".csv")).open("w") as f:
            command([str(out / "bench.exe"), str(rounds)], stdout=f, timeout=90)
    print("PASS", cc, out)


if __name__ == "__main__":
    run(*sys.argv[1:])
