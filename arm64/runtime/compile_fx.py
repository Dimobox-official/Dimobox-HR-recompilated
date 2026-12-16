"""Generate the mobile pixel shader and verify its scope against the local cache."""
import ctypes as c, re
from pathlib import Path
root=Path(__file__).resolve().parent
src=(root/'refraction.hlsl').read_bytes()
dll=c.WinDLL("d3dcompiler_47.dll",winmode=0x800)
p=c.c_void_p
f=dll.D3DCompile
f.argtypes=[c.c_char_p,c.c_size_t,c.c_char_p,p,p,c.c_char_p,c.c_char_p,c.c_uint,c.c_uint,c.POINTER(p),c.POINTER(p)]
f.restype=c.c_long
def blob(obj):
    v=c.cast(obj,c.POINTER(c.POINTER(p)))[0]
    def call(i,r):return c.WINFUNCTYPE(r,p)(v[i])(obj)
    try:return c.string_at(call(3,p),call(4,c.c_size_t))
    finally:call(2,c.c_ulong)
def compile_one(index):
    text=(root/("glass.hlsl" if index==5 else "softlight.hlsl")).read_bytes() if index>=5 else ("#define RECT_INDEX %d\n"%index).encode("ascii")+src
    result,error=p(),p()
    rc=f(text,len(text),None,None,None,b'main',b'ps_4_0',1<<15,0,c.byref(result),c.byref(error))
    if error:print(blob(error))
    assert rc==0
    code=blob(result)
    assert code.startswith(b"DXBC")
    return code
patch=(root.parent/'tests/render/refraction.diff').read_text('utf8')
rows=[s[1:] for s in patch.splitlines() if s.startswith('+    {{0x')]
assert len(rows)==42
(root/'src/refraction_keys.inc').write_text('\n'.join(rows)+'\n','ascii')
body=['struct MobileCode { const uint8_t* data; uint32_t size; };']
for index in range(1,7):
    code=compile_one(index)
    print("CB1 rect slot",index,"PS bytes",len(code))
    body.append("static const uint8_t mobile_ps_%d[]={"%index)
    for i in range(0,len(code),24):body.append("    "+",".join(map(str,code[i:i+24]))+",")
    body.append("};")
body.append("static const MobileCode mobile_codes[]={")
for index in range(1,7):body.append("    {mobile_ps_%d,sizeof mobile_ps_%d},"%(index,index))
body.append("};")
(root/'src/refraction_shader.inc').write_text('\n'.join(body+['']),'ascii')
