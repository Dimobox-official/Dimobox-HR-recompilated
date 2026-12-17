/* Squirrel table lookup. Avoid publishing all registers inside the hash
 * chain. Retry through the lift if a call or scheduler handoff is possible. */
#ifndef HR_LOOKUP_TEST
#include "host.h"
#endif

extern void __real_sub_00563FD0(void);

void __wrap_sub_00563FD0(void)
{
#if defined(RECOMP_TRACE) || defined(RECOMP_CALL_DIAG) || \
    defined(RECOMP_THREADED) || defined(RECOMP_YIELD_ON_WAITERS)
    __real_sub_00563FD0();
#else
    const uint32_t sp = g_esp, table = g_ecx;
    /* These three stores repeat identically on fallback, even if the
     * arguments happen to point into the callee's saved registers. */
    MEM32(sp-4) = g_ebp;
    MEM32(sp-16) = g_esi;
    const uint32_t key = MEM32(sp+4);
    MEM32(sp-20) = g_edi;
    const uint32_t type = MEM32(key);
    if (__builtin_expect(type == 0x10000 || type == 0x50002, 0)) goto slow;
    const uint32_t data = MEM32(key+4);
    uint32_t hash;
    if (type == 0x80004) hash = MEM32(data+24);
    else if (type == 0x10003 || type == 0x50001) hash = data;
    else hash = (uint32_t)((int32_t)data >> 3);

    uint32_t node = MEM32(table+20) + 20u * ((MEM32(table+24)-1u) & hash);
    uint32_t edges = g_backedges;
    while (MEM32(node+12) != data || MEM32(node+8) != type) {
        node = MEM32(node+16);
        /* Count the terminal branch too. Let the original publish the
         * intermediate register state when the quantum expires. */
        if (__builtin_expect(++edges >= RECOMP_YIELD_EVERY, 0)) goto slow;
        if (!node) {
            g_eax = data & ~255u;
            g_ecx = 0;
            g_edx = type;
            g_flag_k = FK_NARROW(FK_TEST, 24);
            g_flag_a = g_flag_b = 0;
            goto done;
        }
    }

    if (MEM32(node) == 0x80010) node = MEM32(node+4) + 12u;
    const uint32_t dest = MEM32(sp+8);
    /* Cannot inspect the old tag early if it overlaps the two temporary
     * words at [sp-12,sp-4). Releases can run arbitrary guest code. */
    if (__builtin_expect(dest - (sp-15u) < 11u, 0)) goto slow;
    const uint32_t oldtype = MEM32(dest);
    if (oldtype & 0x80000) goto slow;
    const uint32_t tag = MEM32(node);
    MEM32(sp-12) = tag;
    const uint32_t value = MEM32(node+4);
    MEM32(sp-8) = value;
    const uint32_t oldvalue = MEM32(dest+4);
    MEM32(dest+4) = value;
    MEM32(dest) = tag;
    if (tag & 0x80000) ++MEM32(value+4);
    g_edi = MEM32(sp-20);
    g_esi = MEM32(sp-16);
    g_ebp = MEM32(sp-4);
    g_eax = (tag & ~255u) | 1;
    g_ecx = oldvalue;
    g_edx = dest;
    g_flag_k = FK_TEST;
    g_flag_a = oldtype;
    g_flag_b = 0x80000;
done:
    g_backedges = edges;
    g_flag_cf = 0;
    g_esp = sp+12;
    return;
slow:
    __real_sub_00563FD0();
#endif
}
