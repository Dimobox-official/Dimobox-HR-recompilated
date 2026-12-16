"""Check stack cleanup of all 62 imports against the installed 32-bit FMOD DLLs."""
import collections
from pathlib import Path
import struct
import re
import capstone

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[3]
def dll_symbols(name):
    data=(ROOT/name).read_bytes()
    u=lambda o:struct.unpack_from('<I',data,o)[0]
    h=lambda o:struct.unpack_from('<H',data,o)[0]
    nt=u(60);opt=nt+24;sec=opt+h(nt+20)
    assert h(opt)==0x10b
    image=bytearray(u(opt+56))
    for j in range(h(nt+6)):
        p=sec+j*40
        va,sz,ptr=struct.unpack_from('<III',data,p+12)
        image[va:va+sz]=data[ptr:ptr+sz]
    table=u(opt+96)
    count,functions,names,ordinals=struct.unpack_from('<4I',image,table+24)
    exports={}
    for i in range(count):
        off=struct.unpack_from('<I',image,names+i*4)[0]
        ordinal=struct.unpack_from('<H',image,ordinals+i*2)[0]
        label=image[off:image.index(0,off)].decode('ascii')
        exports[label]=struct.unpack_from('<I',image,functions+4*ordinal)[0]
    return exports,image
def returns(data,rva):
    cs=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32)
    queue=[rva]
    seen=set()
    res=set()
    while queue and len(seen)<1500:
        q=queue.pop()
        for va,size,mn,operand in cs.disasm_lite(bytes(data[q:q+1024]),q):
            if va in seen:break
            seen.add(va)
            if mn=='ret':
                res.add(int(operand or '0',0))
                break
            if mn.startswith('j') and operand.startswith('0x'):
                queue.append(int(operand,0))
            if mn in ('jmp','int3','ud2'):break
            if va+size>=q+1000:
                queue.append(va+size)
                break
    return res
reports=[]
for dll in ['fmodex.dll','fmod_event.dll']:
    syms,data=dll_symbols(dll)
    for line in (HERE/'imports.inc').read_text(encoding='utf-8').splitlines():
        if not line.startswith(f'WINAPI_EXPORT_AS("{dll}",'):continue
        va,sym,argc=re.search(r'hr_([a-f0-9]+), "([^"]+)", 0, (\d+)',line).groups()
        expected=int(argc)*4
        ret=returns(data,syms[sym])
        if ret!={expected}:print('stack mismatch',va,sym,expected,ret)
        reports.append((va,dll,sym,expected,','.join(map(str,sorted(ret)))))
assert len(reports)==62
(HERE/'abi.tsv').write_text('iat\tdll\tsymbol\trequired_bytes\tobserved_ret_bytes\n'+
    ''.join('\t'.join(map(str,row))+'\n' for row in reports),encoding='utf-8')
assert all(str(r[3])==r[4]for r in reports)
print('62/62 FMOD entrypoints, stack adjustment verified from RET immediates')
