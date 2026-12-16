/* Cdecl CRT calls for the verified 1.1.3.0 image. Only the return address
 * is popped. The caller cleans three arguments. Keep the original routine
 * for ranges the guest VM cannot validate, including guarded pages. */
#include "host.h"
#include <string.h>

extern void __real_sub_0058C370(void);
extern void __real_sub_00589A60(void);

static int valid_span(uint32_t p, uint32_t n)
{
    return p && n-1u <= UINT32_MAX-p;
}

void __wrap_sub_0058C370(void)
{
    const uint32_t dst=MEM32(g_esp+4), src=MEM32(g_esp+8), n=MEM32(g_esp+12);
    if (n) {
        if (!valid_span(dst,n) || !valid_span(src,n) ||
            !void_vm_writable(dst,n) || !void_vm_readable(src,n)) {
            __real_sub_0058C370();
            return;
        }
        memmove(GPTR(dst),GPTR(src),n);
    }
    g_eax=dst;
    g_esp+=4;
}

void __wrap_sub_00589A60(void)
{
    const uint32_t dst=MEM32(g_esp+4), value=MEM32(g_esp+8), n=MEM32(g_esp+12);
    // Two sites observe ECX or EDX after this call (581A5A, A501C8).
    // Match the exact CRT path selected by its CPU capability words.
    uint32_t ecx=dst, edx=0;
    if (n) {
        if (n>INT32_MAX || !valid_span(dst,n) || !void_vm_writable(dst,n)) {
            __real_sub_00589A60();
            return;
        }
        if (MEM32(0xC32F44)&2u) { ecx=0; edx=n; }
        else if (n>=128 && (MEM32(0xC10C44)&2u)) ecx=dst+n;
        else if (n>=4) ecx=0;
        memset(GPTR(dst),(uint8_t)value,n);
    }
    g_ecx=ecx;
    g_edx=edx;
    g_eax=dst;
    g_esp+=4;
}
