"""Release-only measurement. Create all experimental WJR variants outside the checkout."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess as sp
import statistics as st
import sys, random, os, platform
root = Path(__file__).resolve().parents[1]
win = sys.platform == "win32"
cc = os.environ.get("CXX", "clang++")
def change(s, old, new):
    assert s.count(old)==1, old
    return s.replace(old,new)
variants = ['main','split48','vm_split48','flat48','flat64','vm_flat64','guard16','flat64_unchecked']
def build(d, v):
    inc=d/v
    h=Path('wjr/memory/stack_allocator.hpp')
    header=(root/'include'/h).read_text()
    source=(root/'src/memory/stack_allocator.cpp').read_text()
    size=64 if '64' in v else 48
    if ('flat' in v and 'unchecked' not in v) or v=='guard16':
        # Keep >=16KiB out even if room remains. Measure that policy independently.
        header=change(header,'WJR_BUILTIN_CONSTANT_P_TRUE(n >= stack_allocator_threshold)','n >= stack_allocator_threshold')
    if 'flat' in v:
        header=change(header,'bufsize = 3','bufsize = 2')
        source=change(source,'capacity = stack_allocator_cache_size;',f'capacity = {size} * 1024;')
        source=change(source,'2 * m_idx + 3','2 * (m_idx + 1) + 3')
    if 'split' in v:
        # Second logical slab never released separately on rewind to index zero.
        i=source.rindex('pool.allocate(capacity)')
        source=source[:i]+'m_idx == 1 ? m_first + 16384 : pool.allocate(capacity)'+source[i+len('pool.allocate(capacity)'):]
    if 'vm' in v:
        source='#include <cstddef>\nstd::byte *map_prefix(std::size_t);\n'+source
        source=source.replace('pool.allocate(capacity)',f'::map_prefix({size} * 1024)',1)
    elif 'split' in v:
        source=source.replace('pool.allocate(capacity)','pool.allocate(48 * 1024)',1)
    (inc/h).parent.mkdir(parents=True)
    (inc/h).write_text(header)
    src=inc/'stack.cpp'
    src.write_text(source)
    exe=inc/('probe.exe' if win else 'probe')
    args=[str(root/'benchmarks/stack_prefix.cpp'),str(src),str(root/'src/utility/assert.cpp')]
    flags=['-DNDEBUG',f'-DPREFIX_K={size}','-I'+str(inc),'-I'+str(root/'include')]
    if win:
        cmd=['clang-cl','/nologo','/EHsc','/std:c++20','/O2','/MD','/utf-8','/Fe:'+str(exe),*flags,*args,'psapi.lib']
    else:
        cmd=[cc,'-std=c++20','-O2',*flags,*args,'-o',str(exe)]
    sp.run(cmd,cwd=inc,check=True,stdout=sys.stderr)
    return exe
with TemporaryDirectory() as tmp:
    print(platform.platform(), "clang-cl" if win else cc,flush=True)
    exes={v:build(Path(tmp),v) for v in variants}
    rng=random.Random(123)
    data={}
    for i in range(7):
        for v in rng.sample(variants,len(variants)):
            for line in sp.check_output([str(exes[v])],text=True).splitlines():
                name,*xs=line.split()
                data.setdefault((v,name),[]).append(list(map(float,xs)))
    print('cold: alloc touch cleanup faults; warm: ns/round faults/30000; median, p25, p75')
    for v in variants:
        for (key,name),samples in data.items():
            if key==v:
                cols=list(zip(*samples))
                print(v,name,*[round(st.median(c),3) for c in cols], 'iqr', *[round(x,2) for x in st.quantiles(cols[0],n=4)[::2]])
