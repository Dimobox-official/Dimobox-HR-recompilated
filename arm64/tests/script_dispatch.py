"""Verify generated VM branch shortcuts against the actual PE section."""
from pathlib import Path
import re
import struct
import sys
root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root/'core'))
import core

pe = (core.ROOT/'hr.Win32.exe').read_bytes()
nt, = struct.unpack_from('<I',pe,0x3c)
count, = struct.unpack_from('<H',pe,nt+6)
opt, = struct.unpack_from('<H',pe,nt+20)
image, = struct.unpack_from('<I',pe,nt+24+28)
sections = [struct.unpack_from('<4I',pe,nt+24+opt+40*i+8) for i in range(count)]

def target(address):
    return next(struct.unpack_from('<I',pe,begin+address-image-va)[0]
                for _,va,size,begin in sections if 0<=address-image-va<=size-4)

original=(core.LIFT/'generated/unit_0074.c').read_text('utf8')
updated=core.adapt(74,original)
assert (root/'core/build/generated/unit_0074.c').read_text('utf8') == updated
n=0
for reg,base,body in re.findall(
        r'\{ _itail_tgt = \(uint32_t\)\(MEM32\((e\w+) \* 4 \+ 0x([A-F0-9]+)\)\);\n    switch \(\1\) \{\n(.*?)    \}\n    goto _ljump; \}',updated,re.S):
    assert f'{{ _itail_tgt = (uint32_t)(MEM32({reg} * 4 + 0x{base})); goto _ljump; }}' in original
    for i,line in enumerate(body.splitlines()):
        addr=target(int(base,16)+4*i)
        assert f'case 0x{addr:08X}u: goto L_{addr:08X};' in original
        assert line==f'    case {i}: if (_itail_tgt == 0x{addr:08X}u) goto L_{addr:08X}; break;'
        n+=1
assert n==105, n
print('Script dispatch checks passed:',n)
# Reject a stale Android core even if the old and new archives export
# exactly the same number of functions.
def check_literal(addr, data):
    off=next(begin+addr-image-va for _,va,size,begin in sections
             if 0<=addr-image-va<=size-len(data))
    assert pe[off:off+len(data)]==data
check_literal(0xbb312c,b"0\x00")
check_literal(0xbb3130,b"d_auto_start_menu\x00")
check_literal(0xbb0284,b"1\x00")
unit=core.adapt(293,(core.LIFT/'generated/unit_0293.c').read_text('utf8'))
assert unit==(root/'core/build/generated/unit_0293.c').read_text('utf8')
assert unit.count('0x00BB0284u); /* d_auto_start_menu default string 1 */')==1
threads=(root/'core/build/generated/threads.c').read_text('utf8')
assert 'fastest == 1 && second > worst' in threads
print('Android title default, PE strings and scheduling policy checked')
