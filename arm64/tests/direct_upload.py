"""Compare direct transfers against the original lifted functions on a mock D3D context."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

here=Path(__file__).resolve().parent
runtime=here.parent/'runtime'
parser=argparse.ArgumentParser()
parser.add_argument('--cc',default='clang.exe')
args=parser.parse_args()
header=(runtime/'deps/win32/runtime/recomp_types.h').read_text('utf8')
guard='#error "This header is the ARM64 runtime model; x86 builds use native/recomp_types.h"'
if header.count(guard)!=1: raise ValueError('Review guest runtime header')
host=(here/'host.h').read_text('utf8').replace('guest_words[16384]','guest_words[1u<<23]')
host+='\nint void_vm_readable(uint32_t,uint32_t);\n'
src=['#define RECOMP_GENERATED_CODE','#define RECOMP_LOCAL_REGS','#define RECOMP_PLAIN_STACK',
     '#include "host.h"','void sub_0058C370(void);']
for unit,name in [(237,'00A08260'),(238,'00A0E820')]:
    path=here.parents[1]/f'lift/build/generated/unit_{unit:04d}.c'
    body,=re.findall(r'^void sub_'+name+r'\(void\) \{.*?^\}',path.read_text('utf8'),re.M|re.S)
    src.append(body)
with tempfile.TemporaryDirectory(dir=here,prefix='upload_') as folder:
    tmp=Path(folder)
    (tmp/'host.h').write_text(host,'utf8')
    (tmp/'recomp_types.h').write_text(header.replace(guard,''),'utf8')
    (tmp/'original.c').write_text('\n'.join(src),'utf8')
    for path in [runtime/'src/direct_upload.inl',here/'direct_upload.cpp']:
        (tmp/path.name).write_bytes(path.read_bytes())
    cc=[args.cc,'--target=x86_64-w64-windows-gnu','-O2','-fno-strict-aliasing','-fwrapv',
        '-Wno-unknown-attributes']
    subprocess.run(cc+['-std=gnu11','-c','original.c'],cwd=tmp,check=True)
    subprocess.run(cc+['-std=c++17','-static','direct_upload.cpp','original.o','-o','test.exe'],
                   cwd=tmp,check=True)
    subprocess.run([tmp/'test.exe'],cwd=tmp,timeout=30,check=True)
