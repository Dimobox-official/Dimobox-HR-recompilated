"""Compare the Squirrel fast path with the actual lifted function on the host."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
runtime = root / "runtime"

PRELUDE = r"""
#define HR_LOOKUP_TEST
#define RECOMP_GENERATED_CODE
#define RECOMP_LOCAL_REGS
#define RECOMP_PLAIN_MEMORY
#define RECOMP_PLAIN_STACK
static unsigned char sandbox[2048];
#define VOID_GUEST_BASE ((uintptr_t)sandbox)
"""

CHECK = r"""
uint32_t g_esp, g_eax, g_ebp, g_ebx, g_ecx, g_edx, g_esi, g_edi;
uint32_t g_flag_a, g_flag_b, g_flag_k, g_flag_cf, g_backedges;
enum { TABLE=32, KEY=96, DEST=128, STRING=160, PROXY=192, OLD=224,
       NEW=256, VTABLE=288, BUCKETS=320, CHAIN=1024, SP=1900 };
static unsigned yields, releases, fallback, trace;
static void on_yield(void) {
    ++yields;
    trace = trace*33u + g_esp + g_eax*19u + g_ebp*29u + g_edx*7u + g_ecx;
    /* A handoff can change the next node while the chain is suspended. */
    if (g_ecx) MEM32(g_ecx+12) ^= 4;
}
void (*recomp_yield_hook)(void) = on_yield;
static void release(void) {
    ++releases;
    trace = trace*17u + g_esp + g_ecx*53u;
    g_esp += 4;
    g_eax = 0x7affff50;
    g_flag_k = FK_TEST;
    g_flag_a = 0x22;
}
recomp_func_t void_resolve(uint32_t addr) {
    if (addr!=0xabcd) abort();
    return release;
}
void __real_sub_00563FD0(void) {
    ++fallback;
    sub_00563FD0();
}
static uint32_t seed=0x5bc0027d;
static uint32_t rnd(void) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    return seed ^= seed << 5;
}
typedef struct {
    uint32_t regs[16];
    unsigned char mem[sizeof sandbox];
} Result;

static void run(void (*fn)(void), unsigned i, Result *r) {
    static const uint32_t tags[]={0x80004,0x50001,0x10003,0x10000,0x50002,
                                  0x80010,0x80004,0x80004,0x80004,0xfffc0000};
    memset(sandbox,0x31,sizeof sandbox);
    g_esp=SP-4*(i&3);
    g_eax=rnd(); g_ebx=rnd(); g_ecx=TABLE; g_edx=rnd();
    g_ebp=rnd(); g_esi=rnd(); g_edi=rnd();
    g_flag_k=FK_TEST; g_flag_a=rnd(); g_flag_b=rnd(); g_flag_cf=i&1;
    g_backedges=i%13==0 ? RECOMP_YIELD_EVERY-1-rnd()%4 : rnd()%10000;
    yields=releases=trace=0;
    const uint32_t type=tags[i%10], data=type==0x80004 ? STRING : rnd();
    MEM32(g_esp)=RECOMP_RETADDR;
    MEM32(g_esp+4)=KEY;
    MEM32(g_esp+8)=DEST;
    MEM32(KEY)=type; MEM32(KEY+4)=data;
    MEM32(STRING+24)=rnd();
    MEM32(TABLE+20)=BUCKETS;
    MEM32(TABLE+24)=1u<<(rnd()%6);
    MEM32(VTABLE+4)=0xabcd;
    MEM32(OLD)=MEM32(NEW)=VTABLE;
    MEM32(OLD+4)=rnd()%4;
    MEM32(NEW+4)=i%9==0 ? UINT32_MAX : rnd()%4;
    MEM32(DEST)=i%4==0 ? 0x80004 : 0x10000;
    MEM32(DEST+4)=i%7==0 ? NEW : OLD;
    const uint32_t tag=(i%3==0) ? 0x80004 : 0x50001;
    const uint32_t value=(tag&0x80000) ? NEW : rnd();
    MEM32(PROXY+12)=tag; MEM32(PROXY+16)=value;
    uint32_t hash;
    if(type==0x80004) hash=MEM32(STRING+24);
    else if(type==0x10003 || type==0x50001) hash=data;
    else if(type==0x50002) hash=(uint32_t)sse_cvt_i32((double)sse_f32(data),1);
    else hash=(uint32_t)((int32_t)data>>3);
    uint32_t node=BUCKETS+20u*(hash&(MEM32(TABLE+24)-1));
    const unsigned depth=rnd()%21;
    for(unsigned n=0;n<=depth;++n) {
        const unsigned miss=n!=depth || i%6==1;
        MEM32(node)=i%7==0 ? 0x80010 : tag;
        MEM32(node+4)=i%7==0 ? PROXY : value;
        MEM32(node+8)=type ^ (miss && n%2==0);
        MEM32(node+12)=data ^ (miss && n%2!=0);
        MEM32(node+16)=n==depth ? 0 : CHAIN+20*n;
        if(n!=depth) node=MEM32(node+16);
    }
    if(i%47==0) MEM32(g_esp+8)=g_esp-12;
    if(i%53==0 && type==0x80004) {
        MEM32(g_esp+8)=KEY;
        MEM32(STRING)=VTABLE;
        MEM32(STRING+4)=1;
    }
    if(i%71==0) {
        MEM32(g_esp+8)=g_esp-20;
        g_edi=0x10000;
    }
    fn();
    const uint32_t regs[]={g_eax,g_ebx,g_ecx,g_edx,g_esp,g_ebp,g_esi,g_edi,
        g_flag_k,g_flag_a,g_flag_b,g_flag_cf,g_backedges,yields,releases,trace};
    memcpy(r->regs,regs,sizeof regs);
    memcpy(r->mem,sandbox,sizeof sandbox);
}
int main(void) {
    unsigned fast_hit=0, fast_miss=0, switches=0, frees=0;
    for(unsigned i=0;i<50000;i++) {
        Result a,b;
        uint32_t state=seed, before=fallback;
        run(sub_00563FD0,i,&a);
        seed=state;
        run(__wrap_sub_00563FD0,i,&b);
        if(memcmp(&a,&b,sizeof a)) {
            for(unsigned j=0;j<sizeof a;j++) {
                unsigned x=((unsigned char*)&a)[j], y=((unsigned char*)&b)[j];
                if (x==y) continue;
                printf("Mismatch case %u byte %u expected %02x got %02x\n",i,j,x,y);
                break;
            }
            return 1;
        }
        switches+=yields; frees+=releases;
        if (before==fallback) {
            if(yields || releases) return 2;
            if(g_eax&255) ++fast_hit; else ++fast_miss;
        }
    }
    printf("50000 lookup matches, fast hits %u misses %u, delegated %u, yields %u releases %u\n",
           fast_hit,fast_miss,fallback,switches,frees);
    return !fast_hit || !fast_miss || !fallback || !switches || !frees;
}
"""

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="clang.exe")
    cc = parser.parse_args().cc
    header = (runtime/"deps/win32/runtime/recomp_types.h").read_text()
    header,n = re.subn(r'^#error "This header is the ARM64 runtime model;.*$',
                       '', header, flags=re.MULTILINE)
    if n != 1:
        raise RuntimeError("runtime guard changed")
    unit = (root.parent/"lift/build/generated/unit_0075.c").read_text()
    start = unit.index("void sub_00563FD0(void) {")
    original = unit[start:unit.index("\n}",start)+2]
    # Host modules use volatile guest memory. Only the lift uses plain accesses.
    fast = "#undef RECOMP_MEM_QUAL\n#define RECOMP_MEM_QUAL volatile\n"
    fast += (runtime/"src/fastlookup.c").read_text()
    with tempfile.TemporaryDirectory() as tmp:
        file = Path(tmp)/"lookup.c"
        file.write_text("\n".join((PRELUDE,header,original,fast,CHECK)))
        exe = file.with_suffix(".exe")
        subprocess.run([cc,"--target=x86_64-w64-windows-gnu","-O2","-std=gnu11",
                        "-static","-fno-strict-aliasing","-fwrapv","-ffp-contract=off",
                        file,"-o",exe],check=True)
        subprocess.run([exe],check=True,timeout=30)

if __name__=="__main__":
    main()
