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
        code='#define basecase_sqr '+name+'_sqr\n'+s+'\n#if WJR_HAS_BUILTIN(ASM_BASECASE_SQR)\n#error wrong path\n#endif\nnamespace wjr { void '+name+'(uint64_t* p,const uint64_t* x,size_t n) noexcept { '+name+'_sqr(p,x,n); } }\n'
        (out / (name + ".cpp")).write_text(code)
        command([cc, *opts, "-c", name + ".cpp", "-o", name + ".obj"])
        dump = shutil.which("llvm-objdump") or shutil.which("objdump")
        with (out / (name + ".asm")).open("w") as f:
            command([dump, "-d", "-M", "intel", name + ".obj"], stdout=f)
    for order, objs in [
        ("ab", ["original.obj", "trial.obj"]),
        ("ba", ["trial.obj", "original.obj"]),
    ]:
        command([cc, *opts, str(script / "bench.cpp"), *objs, "-o", "bench.exe"])
        with (out / (order + ".csv")).open("w") as f:
            command([str(out / "bench.exe"), str(rounds)], stdout=f, timeout=90)
    print("PASS", cc, out)


if __name__ == "__main__":
    run(*sys.argv[1:])
