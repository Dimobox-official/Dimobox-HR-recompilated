/* Invoke both lifted CRT bodies and the exact Android adapters against the
 * same guest bytes. A failing range must be delegated with the stack intact. */
#include "host.h"
#include <assert.h>
#include <setjmp.h>

uint32_t guest_words[1u<<22];
uint32_t g_eax,g_ecx,g_edx,g_esp,g_ebx,g_esi,g_edi,g_ebp;
uint32_t g_flag_k,g_flag_a,g_flag_b,g_flag_cf,g_backedges;
xmm_t g_xmm[8];
void (*recomp_yield_hook)(void);
void sub_0058C370(void);
void sub_00589A60(void);
void __wrap_sub_0058C370(void);
void __wrap_sub_00589A60(void);

enum { DATA=0x10000, STACK=0x20000, LEN=32768 };
static int fallback, cases, missing;
static jmp_buf unlifted;
static uint8_t seed[LEN], reference[LEN], expected[LEN];

recomp_func_t void_resolve(uint32_t address) {
    // The original backward-copy jump table has gaps in the lifted C.
    // Check these cases against the C library alone and count them separately.
    if (address<0x58C7F8 || address>0x58C828 || (address&7)) {
        fprintf(stderr,"unexpected CRT computed branch %08x\n",address);
        exit(2);
    }
    longjmp(unlifted,1);
}
int void_vm_writable(uint32_t p,uint32_t n) {
    return p>=DATA && p<=DATA+LEN && n<=DATA+LEN-p;
}
int void_vm_readable(uint32_t p,uint32_t n) {return void_vm_writable(p,n);}
void __real_sub_0058C370(void) {fallback=1;}
void __real_sub_00589A60(void) {fallback=2;}

static void prepare(uint32_t dst,uint32_t arg,uint32_t n) {
    g_esp=STACK; g_eax=1; g_ebx=2; g_ecx=3; g_edx=4;
    g_esi=5; g_edi=6; g_ebp=7;
    MEM32(STACK)=0xDEAD0000; MEM32(STACK+4)=dst;
    MEM32(STACK+8)=arg; MEM32(STACK+12)=n;
    MEM32(STACK+16)=0x76543210;
    memcpy(GPTR(DATA),seed,LEN);
}
static void check_abi(uint32_t dst,uint32_t arg,uint32_t n) {
    assert(g_esp==STACK+4 && g_eax==dst);
    assert(g_ebx==2 && g_esi==5 && g_edi==6 && g_ebp==7);
    assert(MEM32(STACK)==0xDEAD0000 && MEM32(STACK+4)==dst &&
            MEM32(STACK+8)==arg && MEM32(STACK+12)==n &&
            MEM32(STACK+16)==0x76543210);
}
static void compare(int fill,uint32_t dst,uint32_t arg,uint32_t n) {
    prepare(dst,arg,n);
    int unavailable=0;
    if (setjmp(unlifted)) { unavailable=1; ++missing; }
    else {
        if(fill)sub_00589A60(); else sub_0058C370();
        check_abi(dst,arg,n);
    }
    uint32_t ecx=g_ecx, edx=g_edx;
    memcpy(reference,GPTR(DATA),LEN);
    memcpy(expected,seed,LEN);
    if(n) {
        if(fill) memset(expected+(dst-DATA),(uint8_t)arg,n);
        else memmove(expected+(dst-DATA),expected+(arg-DATA),n);
    }
    prepare(dst,arg,n);
    if(fill)__wrap_sub_00589A60(); else __wrap_sub_0058C370();
    check_abi(dst,arg,n);
    if (fallback || (fill && (ecx!=g_ecx || edx!=g_edx)) ||
            (!unavailable && memcmp(reference,GPTR(DATA),LEN)) || memcmp(expected,GPTR(DATA),LEN)) {
        fprintf(stderr,"CRT comparison failed fill=%d dst=%x arg=%x n=%u ecx=%x/%x edx=%x/%x\n",
            fill,dst,arg,n,ecx,g_ecx,edx,g_edx);
        exit(2);
    }
    ++cases;
}
static void reject(int fill,uint32_t dst,uint32_t arg,uint32_t n) {
    prepare(dst,arg,n);
    fallback=0;
    if(fill)__wrap_sub_00589A60(); else __wrap_sub_0058C370();
    assert(fallback==1+fill && g_esp==STACK && g_eax==1 && g_ecx==3 && g_edx==4);
    assert(!memcmp(seed,GPTR(DATA),LEN));
    ++cases;
}
int main(void) {
    FILE *f=fopen("tables.bin","rb");
    assert(f && fread(GPTR(0x58C370),1,0x640,f)==0x640); fclose(f);
    for(unsigned i=0;i<LEN;i++) seed[i]=(uint8_t)((i*173)^(i>>3));
    const unsigned sizes[]={0,1,2,3,4,5,7,8,11,15,16,17,31,32,63,64,65,
                            95,127,128,129,130,255,256,257,511,1024,4093,8192};
    for(unsigned cpu=0;cpu<4;cpu++) {
        MEM32(0xC32F44)=cpu==3?0:cpu;
        MEM32(0xC10C44)=cpu==3?2:0;
        compare(0,0,0,0); compare(1,0,0xff,0);
        for(unsigned j=0;j<sizeof sizes/sizeof *sizes;j++) {
            unsigned n=sizes[j];
            for(unsigned k=0;k<16;k++) {
                unsigned d=DATA+8448+k;
                compare(1,d,0,n);compare(1,d,0xabcdef98,n);
                compare(0,d,d,n);compare(0,d,d+1,n);compare(0,d,d-3,n);
                compare(0,d,DATA+64,n);compare(0,d,DATA+64+k,n);
                compare(0,d,DATA+LEN-n,n);
            }
        }
        compare(0,DATA+LEN-1,DATA,1); compare(1,DATA+LEN-1,123,1);
    }
    reject(0,UINT32_MAX,DATA,2);reject(0,DATA,UINT32_MAX,2);
    reject(0,DATA+LEN,DATA,1);reject(0,DATA,DATA+LEN,1);
    reject(0,DATA,0,64);reject(1,UINT32_MAX,0,3);reject(1,0,0,1);
    printf("CRT memory checks passed: %d, including %d checked against libc only (lifted jump table gaps)\n",cases,missing);
    return 0;
}
