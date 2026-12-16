/* Test-only register bank, bounded guest memory and Win32 cdecl single-argument call. */
#include "host.h"
#include <stdarg.h>
uint32_t guest_words[16384];
uint32_t g_eax, g_ecx, g_edx, g_esp, g_ebx, g_esi, g_edi, g_ebp;
uint32_t g_flag_k, g_flag_a, g_flag_b, g_flag_cf, g_backedges;
void (*recomp_yield_hook)(void);
static uint32_t used, calls;
static const uint32_t base = 0x1000, stack = 0xf000;
int hr_arm64_checks(void);

static void require(int ok, const char *why) {
    if (!ok) {
        fprintf(stderr,"PC test failed: %s\n",why);
        exit(2);
    }
}

void void_log(const char *format,...) {
    va_list ap;
    va_start(ap,format);
    vfprintf(stderr,format,ap);
    fputc('\n',stderr);
    va_end(ap);
}

uint32_t void_galloc(uint32_t size) {
    require(!used && size > 0 && size <= 4096,"unexpected guest allocation");
    used = size;
    memset(guest_words + base / 4,0,size);
    return base;
}

int void_vm_writable(uint32_t p, uint32_t size) {
    return used && p >= base && p <= base+used && size <= base+used-p;
}

void void_gfree(uint32_t p) {
    require(p == base && used,"invalid guest release");
    used = 0;
}

recomp_func_t void_dispatch_find(uint32_t address) {
    for (unsigned i=0; i<recomp_dispatch_count; ++i)
        if (recomp_dispatch_table[i].address == address)
            return recomp_dispatch_table[i].func;
    return NULL;
}

uint32_t void_call_guest(uint32_t address, int argc, const uint32_t *args, int stdcall) {
    recomp_func_t code=void_dispatch_find(address);
    require(code && argc==1 && args && !stdcall,"bad call");
    g_esp=stack;
    g_eax=0xdeadbeefu;
    g_ebx=0x55555555u;
    MEM32(stack-4)=0xABCD1234u;
    MEM32(stack)=0xC0FFEE00u;
    MEM32(stack+4)=args[0];
    MEM32(stack+8)=0x1234ABCDu;
    code();
    require(g_esp==stack+4 && g_ebx==0x55555555u,"callee changed stack or EBX");
    require(MEM32(stack-4)==0xABCD1234u && MEM32(stack)==0xC0FFEE00u &&
            MEM32(stack+4)==args[0] && MEM32(stack+8)==0x1234ABCDu,"test stack corrupted");
    ++calls;
    printf("%08X\t%u\t%u\n",address,args[0],g_eax);
    return g_eax;
}

int main(void) {
    require(hr_arm64_checks(),"native_check.c reported a mismatch");
    require(!used && calls==148 && recomp_dispatch_count==4,"unexpected test coverage");
    return 0;
}
