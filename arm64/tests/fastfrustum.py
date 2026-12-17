"""Differential test for the native box/BSP walk, without an Android device."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
generated = root.parent / "lift/build/generated"
runtime = root / "runtime"

PRELUDE = r"""
#include <time.h>
#define HR_BOUNDS_TEST
#define HR_FRUSTUM_TEST
#define RECOMP_GENERATED_CODE
#define RECOMP_LOCAL_REGS
#define RECOMP_PLAIN_MEMORY
#define RECOMP_PLAIN_STACK
static unsigned char sandbox[0xc30000];
#define VOID_GUEST_BASE ((uintptr_t)sandbox)
// Scalar reference implementations of the five ARM intrinsics on x86.
typedef float float32x4_t __attribute__((vector_size(16)));
typedef float float32x2_t __attribute__((vector_size(8)));
static inline float32x4_t vabsq_f32(float32x4_t a) {
    for (unsigned j=0;j<4;j++) a[j]=__builtin_fabsf(a[j]);
    return a;
}
static inline float32x4_t vpaddq_f32(float32x4_t a, float32x4_t b) {
    return (float32x4_t){a[0]+a[1],a[2]+a[3],b[0]+b[1],b[2]+b[3]};
}
static inline float32x2_t vpadd_f32(float32x2_t a, float32x2_t b) {
    return (float32x2_t){a[0]+a[1],b[0]+b[1]};
}
static inline float32x2_t vget_low_f32(float32x4_t a) {
    return (float32x2_t){a[0],a[1]};
}
static inline float32x2_t vget_high_f32(float32x4_t a) {
    return (float32x2_t){a[2],a[3]};
}
"""
CHECK = r"""
xmm_t g_xmm[8];
uint32_t g_esp, g_eax, g_ebp, g_ebx, g_ecx, g_edx, g_esi, g_edi;
uint32_t g_flag_a, g_flag_b, g_flag_k, g_flag_cf, g_backedges;
enum { OBJ=0x10000, BOX=0x11000, NODES=0x20000, STACK=0x7ef00, STACK_SIZE=0x1180 };
typedef struct {
    uint32_t regs[15];
    xmm_t x[8];
    unsigned char stack[STACK_SIZE];
} Result;

static unsigned yields, yield_hash;
static void on_yield(void) {
    ++yields;
    yield_hash = yield_hash*33 + g_esp + g_eax*19 + g_ebp*29 + g_edx*7 + g_ecx;
}
void (*recomp_yield_hook)(void) = on_yield;
static uint32_t seed=0x72a04d51;
static uint32_t rnd(void) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    return seed ^= seed << 5;
}

static uint32_t sample(unsigned i) {
    if (i%9==0) return rnd();
    if (i%9==1) return ((rnd() & 1u)<<31) | (rnd()%3);
    union { float f; uint32_t u; } v;
    v.f=(int32_t)rnd() / 8388608.0f;
    return v.u;
}
static void make_tree(unsigned i) {
    const unsigned mode = i%17;
    const uint32_t count = mode==0 ? 512 : 1 + rnd()%64;
    for (unsigned j=0; j<6; ++j) MEM32(BOX+j*4)=sample(i);
    if (mode<6) {
        memset(GPTR(BOX),0,24);
        MEM32(BOX)=0xbf800000; MEM32(BOX+12)=0x3f800000;
    }
    for (unsigned n=0; n<count; ++n) {
        const uint32_t node=NODES+32*n;
        uint32_t a=2*n+1, b=2*n+2;
        for (unsigned j=0;j<4;j++) MEM32(node+4*j)=sample(i);
        if (mode<6) {
            memset(GPTR(node),0,16);
            MEM32(node)=0x3f800000;
            // Degenerate, exact plane contact and either side of one ULP.
            if (mode==1) MEM32(node+12)=0xbf800001;
            if (mode==2) MEM32(node+12)=0x3f800001;
            if (mode==3) MEM32(node+12)=0xbf800000;
            if (mode==4) MEM32(node+12)=0x3f800000;
            if (mode==5) MEM32(node+12)=0x7fc00020;
            if (mode==0) {
                a=n+1; b=0;
                if (n+1==count && (i&1)) MEM32(node+12)=0xbf800001;
            }
        } else if (mode==6) {
            // A shared subtree and an absent negative child.
            a=n+1; b=0;
            if (n==0 && count>2) b=2;
        }
        MEM32(node+16)=a<count ? a : 0;
        MEM32(node+20)=b<count ? b : 0;
    }
}
static void run(void (*fn)(void), unsigned i, Result *r) {
    memset(GPTR(STACK),0x6a,STACK_SIZE);
    memset(g_xmm,0x45,sizeof g_xmm);
    g_esp=0x80000-(i%4)*4;
    MEM32(g_esp)=RECOMP_RETADDR;
    MEM32(g_esp+4)=0x13572468;
    MEM32(g_esp+8)=BOX;
    MEM32(g_esp+12)=0x1234;
    g_ebp=0x80800; g_ebx=33; g_ecx=OBJ; g_edx=55;
    g_esi=66; g_edi=77; g_eax=88;
    g_flag_k=g_flag_a=g_flag_b=g_flag_cf=0;
    g_backedges=(i%7==0) ? RECOMP_YIELD_EVERY-1-(i%30) : i%213;
    yields=yield_hash=0;
    fn();
    const uint32_t regs[]={g_eax,g_ebx,g_ecx,g_edx,g_esp,g_ebp,g_esi,g_edi,
                           g_flag_k,g_flag_a,g_flag_b,g_flag_cf,g_backedges,yields,yield_hash};
    memcpy(r->regs,regs,sizeof regs);
    memcpy(r->x,g_xmm,sizeof g_xmm);
    memcpy(r->stack,GPTR(STACK),STACK_SIZE);
}
int main(void) {
    MEM32(0xc10310)=0x1af68217;
    MEM32(OBJ+24)=NODES;
    MEM32(0xbe2c60)=0x3f800000;
    for (unsigned j=0;j<4;j++) {
        MEM32(0xb9a870+j*4)=0x80000000;
        MEM32(0xbbbad0+j*4)=0x3f000000;
    }
    unsigned hits[2]={0}, handoffs=0;
    for (unsigned i=0;i<50000;i++) {
        MEM32(0xb9a870)=(i%101==100) ? 0u : 0x80000000u;
        make_tree(i);
        Result a={0},b={0};
        run(sub_00A5C0B0,i,&a);
        run(replacement,i,&b);
        if (memcmp(&a,&b,sizeof a)) {
            for (unsigned j=0;j<sizeof a;j++) {
                const unsigned x=((unsigned char*)&a)[j], y=((unsigned char*)&b)[j];
                if (x==y) continue;
                printf("Mismatch case %u byte %u expected %02x got %02x\n",i,j,x,y);
                break;
            }
            return 1;
        }
        if (a.regs[0]>1) return 2;
        ++hits[a.regs[0]];
        handoffs+=a.regs[13];
    }
    printf("50000 BSP matches: %u accepted, %u rejected, %u scheduler handoffs\n",
           hits[1],hits[0],handoffs);
    return !hits[0] || !hits[1] || !handoffs;
}
"""

def extract(unit, name):
    source = (generated / f"unit_{unit:04d}.c").read_text()
    start = source.index(f"void sub_{name}(void) {{")
    return source[start:source.index("\n}",start)+2]

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="clang.exe")
    cc = parser.parse_args().cc
    header = (runtime/"deps/win32/runtime/recomp_types.h").read_text()
    header,n = re.subn(r'^#error "This header is the ARM64 runtime model;.*$',
                       '',header,flags=re.MULTILINE)
    if n != 1:
        raise RuntimeError("runtime guard changed")
    probe = extract(82,"0058D600")
    # Keep the check itself and turn its failure path into a test failure.
    cookie = extract(78,"0057A3FC").split("L_0057A406:")[0] + "L_0057A406: abort();\n}"
    plane = extract(247,"00A5C240")
    original = extract(247,"00A5C0B0")
    fast = original.replace("sub_00A5C0B0","replacement").replace(
        "RECOMP_CALL(sub_00A5C240);","RECOMP_CALL(hr_fast_bounds);")
    key = "RECOMP_CALL(hr_fast_bounds); /* 0x00A5C11D: call 0xa5c240 */"
    if fast.count(key) != 1:
        raise RuntimeError("guest classifier changed")
    fast = fast.replace(key,"""{
        RECOMP_REGS_OUT();
        int result=hr_fast_frustum();
        RECOMP_REGS_IN();
        if(result==1) goto L_00A5C1A9;
        if(result==0) goto L_00A5C195;
        goto L_00A5C130;
    }""")
    with tempfile.TemporaryDirectory() as tmp:
        file = Path(tmp)/"frustum.c"
        file.write_text("\n".join((PRELUDE,header,probe,cookie,plane,original,
            (runtime/"src/fastbounds.c").read_text(),(runtime/"src/fastfrustum.c").read_text(),
            fast,CHECK)))
        exe = file.with_suffix(".exe")
        subprocess.run([cc,"--target=x86_64-w64-windows-gnu","-O2","-std=gnu11",
                        "-static","-fno-strict-aliasing","-fwrapv","-ffp-contract=off",
                        file,"-o",exe],check=True)
        subprocess.run([exe],check=True,timeout=30)

if __name__=="__main__":
    main()
