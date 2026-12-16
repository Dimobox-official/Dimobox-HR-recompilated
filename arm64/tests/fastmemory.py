"""Differential checks against the two original translated CRT routines."""
import argparse
import hashlib
from pathlib import Path
import re
import subprocess
import tempfile

here=Path(__file__).resolve().parent
lift=here.parents[1]/'lift'
parser=argparse.ArgumentParser()
parser.add_argument('--cc',required=True)
args=parser.parse_args()
raw=(here.parents[3]/'hr.Win32.exe').read_bytes()
if hashlib.sha256(raw).hexdigest()!='cffb6ec191d1bee8bcc68936f2559c9598b4be50e3eea3dc663a104a8d00250c':
    raise ValueError('Different game version')
header=(lift/'deps/host/runtime/recomp_types.h').read_text('utf8')
host=(here/'host.h').read_text('utf8').replace('guest_words[16384]','guest_words[1u<<22]')
host+='\nint void_vm_readable(uint32_t,uint32_t);\n'
guard='#error "This header is the ARM64 runtime model; x86 builds use native/recomp_types.h"'
if header.count(guard)!=1: raise ValueError('Review CRT test compatibility')
src=['#define RECOMP_GENERATED_CODE','#include "host.h"']
for unit,name in [(81,'00589A60'),(82,'0058C370')]:
    text=(lift/f'build/generated/unit_{unit:04d}.c').read_text('utf8')
    match,=re.findall(r'^void sub_'+name+r'\(void\) \{.*?^\}',text,re.M|re.S)
    src.append(match)
with tempfile.TemporaryDirectory(dir=here,prefix='crt_') as folder:
    tmp=Path(folder)
    (tmp/'host.h').write_text(host,'utf8')
    (tmp/'recomp_types.h').write_text(header.replace(guard,''),'utf8')
    (tmp/'original.c').write_text('\n'.join(src),'utf8')
    (tmp/'adapter.c').write_bytes((here.parent/'runtime/src/fastmemory.c').read_bytes())
    (tmp/'fixture.c').write_bytes((here/'fastmemory.c').read_bytes())
    # Jump tables inside the original .text section used by the lifted copy.
    offset=0x58C370-0x400000-0x1000+0x400
    (tmp/'tables.bin').write_bytes(raw[offset:offset+0x640])
    subprocess.run([args.cc,'--target=x86_64-w64-windows-gnu','-std=gnu11','-static',
                    '-O2','-fno-strict-aliasing','-fwrapv','-Wno-unknown-attributes',
                    'original.c','adapter.c','fixture.c','-o','test.exe'],cwd=tmp,check=True)
    subprocess.run([tmp/'test.exe'],cwd=tmp,timeout=30,check=True)
