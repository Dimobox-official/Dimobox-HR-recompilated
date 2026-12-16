"""Compare the C replacement with the actual generated x86 function on PC."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / "runtime/src/fastbounds.c"
unit = root.parent / "lift/build/generated/unit_0247.c"
model = root / "runtime/deps/win32/runtime/recomp_types.h"

PRELUDE = r"""
#define HR_BOUNDS_TEST
#define RECOMP_GENERATED_CODE
#define RECOMP_PLAIN_STACK
static unsigned char sandbox[0xc00000];
#define VOID_GUEST_BASE ((uintptr_t)sandbox)
"""
CHECK = r"""
xmm_t g_xmm[8];
uint32_t g_esp, g_eax, g_ebp, g_ebx, g_ecx, g_edx, g_esi, g_edi;
uint32_t g_flag_a, g_flag_b, g_flag_k, g_flag_cf;
typedef struct {
    uint32_t regs[12];
    xmm_t x[8];
    unsigned char stack[128];
} Result;

static uint32_t seed=0x9e3779b9;
static uint32_t rnd(void) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    return seed ^= seed << 5;
}

static void run(void (*fn)(void), const xmm_t in[8], uint32_t sp, Result *r) {
    memset(sandbox+0x2000,0x6a,128);
    MEM32(sp)=0xdead0000;
    g_esp=sp; g_ebp=0x40277; g_ebx=33; g_ecx=44; g_edx=55;
    g_esi=66; g_edi=77; g_eax=88;
    g_flag_k=g_flag_a=g_flag_b=g_flag_cf=0;
    memcpy(g_xmm,in,sizeof g_xmm);
    fn();
    uint32_t regs[]={g_eax,g_ebx,g_ecx,g_edx,g_esp,g_ebp,g_esi,g_edi,
                     g_flag_k,g_flag_a,g_flag_b,g_flag_cf};
    memcpy(r->regs,regs,sizeof regs);
    memcpy(r->x,g_xmm,sizeof g_xmm);
    memcpy(r->stack,sandbox+0x2000,sizeof r->stack);
}
int main(void) {
    unsigned hits[4]={0};
    MEM32(0xbe2c60)=0x3f800000;
    for (unsigned j=0;j<4;j++) MEM32(0xb9a870+j*4)=0x80000000;
    for (unsigned i=0;i<500000;i++) {
        xmm_t in[8];
        for (unsigned k=0;k<8;k++) for (unsigned j=0;j<4;j++) {
            if (i%4==0) in[k].u32[j]=rnd();
            else in[k].f32[j]=(int32_t)rnd() / 65536.f;
        }
        if (i%4==1) {
            memset(in,0,3*sizeof(xmm_t));
            in[0].f32[0]=1.f;
            in[2].f32[0]=(float)(i%11);
            in[1].f32[0]=(i&4 ? -1.f : 1.f)*in[2].f32[0];
            in[1].u32[0]+=((i/8)%3)-1;
            in[2].u32[1]=(i&8) ? 0x80000000 : 0;
        }
        if (i%4==2) {
            in[1].u32[3]=0x7fc00000;
            in[2].u32[3]=0;
        }
        const uint32_t sp=0x2060-(i/4%4)*4;
        Result a,b;
        run(sub_00A5C240,in,sp,&a);
        run(hr_fast_bounds,in,sp,&b);
        if (memcmp(&a,&b,sizeof a)) {
            for (unsigned k=0;k<sizeof a;k++) {
                if (((unsigned char*)&a)[k]!=((unsigned char*)&b)[k]) {
                    printf("mismatch at case %u byte %u\n",i,k);
                    break;
                }
            }
            return 1;
        }
        if (a.regs[0]>3 || !a.regs[0]) return 2;
        hits[a.regs[0]]++;
    }
    printf("500000 matches: %u positive, %u negative, %u crossing\n",hits[1],hits[2],hits[3]);
    return !hits[1] || !hits[2] || !hits[3];
}
"""

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--cc", default="clang.exe")
    cc = ap.parse_args().cc
    header = model.read_text()
    # This fixture uses no ARM instructions. Keep the guest arithmetic, flag
    # and access macros, substituting a bounded byte array for Android's VA.
    header, n = re.subn(r'^#error "This header is the ARM64 runtime model;.*$',
                        '', header, flags=re.MULTILINE)
    if n != 1:
        raise RuntimeError("runtime guard changed")
    raw = unit.read_text()
    first = raw.index("void sub_00A5C240(void) {")
    body = raw[first:raw.index("\n}", first)+2]
    with tempfile.TemporaryDirectory() as tmp:
        file = Path(tmp)/"bounds.c"
        file.write_text("\n".join((PRELUDE,header,body,src.read_text(),CHECK)))
        exe = file.with_suffix(".exe")
        subprocess.run([cc,"--target=x86_64-w64-windows-gnu","-O2","-std=gnu11",
                        "-static","-fno-strict-aliasing","-fwrapv","-ffp-contract=off",
                        file,"-o",exe],check=True)
        subprocess.run([exe],check=True,timeout=30)

if __name__ == "__main__":
    main()
