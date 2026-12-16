#include <stdint.h>
#include <stdlib.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { Stack=0x10000,State=0x20000,Temp=0x30000,Src=0x40000,Dst=0x500000,End=0xa00000 };
static uint32_t guest[End/4];
#define GPTR(a) ((void *)((uint8_t*)guest+(a)))
#define MEM32(a) guest[(a)/4]
static uint32_t g_ecx,g_eax,g_edx,g_esp,top;
static int void_vm_readable(uint32_t p,uint32_t n) { return p>=Stack && (uint64_t)p+n<=top; }
static int void_vm_writable(uint32_t p,uint32_t n) { return void_vm_readable(p,n); }
static uint32_t void_galloc(uint32_t n) { assert(n==65536); return Temp; }
static void void_gfree(uint32_t p) { assert(p==Temp); }
static void void_lift_trap(uint32_t p,const char *why) { abort(); }
#include "fastinflate.c"

static int delegated, replayed, tested;
void __real_sub_00AF31B0(void) {
    assert(g_esp==Stack);
    if (MEM32(g_ecx+12)==Temp) ++replayed; else ++delegated;
    g_esp+=4;
}
static uint32_t prepare(uint32_t delta,uint32_t size) {
    uint32_t s=Stack+delta;
    memset(GPTR(Stack),0,256);
    MEM32(s+28)=State; MEM32(s+32)=0xaf6b20; MEM32(s+36)=0xaf6b00;
    MEM32(State+8)=1; MEM32(State+36)=15;
    top=Dst+size;
    memset(GPTR(Dst),0xad,size+16);
    return s;
}
static void step(uint32_t s,uint32_t flush) {
    g_ecx=s; g_edx=flush; g_esp=Stack;
    MEM32(s+12)=Dst+MEM32(s+20);
    MEM32(s+16)=CHUNK;
    __wrap_sub_00AF31B0();
    assert(g_esp==Stack+4);
}
static void check(uint32_t packed,uint32_t size,uint32_t crc,uint32_t block,uint32_t delta) {
    uint32_t s=prepare(delta,size);
    for (unsigned pos=0;pos<packed;pos+=block) {
        unsigned left=packed-pos;
        MEM32(s)=Src+pos; MEM32(s+4)=left<block ? left : block;
        do {
            step(s,left<=block ? Z_FINISH : Z_NO_FLUSH);
            assert(!delegated && !replayed);
            assert(MEM32(s+20)<=size && MEM32(s+8)<=packed);
        } while (!MEM32(s+16));
    }
    assert(MEM32(s+20)==size && crc32(0,GPTR(Dst),size)==crc);
    for (unsigned i=0;i<16;i++) assert(((uint8_t*)GPTR(top))[i]==0xad);
    ++tested;
}
int main(void) {
    FILE *f=fopen("cases","rb"); assert(f);
    uint32_t h[3];
    while (fread(h,sizeof h,1,f)) {
        assert(fread(GPTR(Src),1,h[0],f)==h[0]);
        check(h[0],h[1],h[2],CHUNK,0x14);
        check(h[0],h[1],h[2],CHUNK/4+1,0x1c);
    }
    fclose(f);
    static unsigned char raw[CHUNK*4+1];
    for (unsigned i=0;i<sizeof raw;i++) raw[i]=(i*239u)^(i>>3);
    unsigned sizes[]={1,73,65535,65536,65537,131072,sizeof raw};
    uLongf n;
    for (unsigned i=0;i<sizeof sizes/sizeof *sizes;i++) {
        n=Dst-Src;
        assert(compress2(GPTR(Src),&n,raw,sizes[i],2)==Z_OK);
        check(n,sizes[i],crc32(0,raw,sizes[i]),CHUNK,0x14);
        check(n,sizes[i],crc32(0,raw,sizes[i]),173,0x1c);
    }
    uint32_t s=prepare(0x14,CHUNK);
    MEM32(s)=Src; MEM32(s+4)=n;
    step(s,Z_FINISH); step(s,Z_FINISH);
    assert(delegated==1 && replayed==1 && MEM32(s+12)==Dst+CHUNK);
    s=prepare(0x1c,32); MEM32(s)=Src; MEM32(s+4)=n; step(s,Z_SYNC_FLUSH);
    assert(delegated==2);
    s=prepare(0x10,32); MEM32(s)=Src; MEM32(s+4)=n; step(s,Z_FINISH);
    assert(delegated==3 && hr_inflate_fallbacks()==3);
    printf("Archive inflate checks: %d streams, %llu bytes, %llu calls, %d fallbacks\n",
        tested,(unsigned long long)hr_inflate_bytes(),(unsigned long long)hr_inflate_calls(),delegated);
}
