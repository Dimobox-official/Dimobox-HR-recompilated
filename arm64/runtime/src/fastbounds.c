/* The three direct calls in unit 247 classify a box against a BSP plane.
 * The original builds two sets of four identical pairwise sums by spilling
 * every shuffle to its stack. Compute each pair only once. Keep the operand
 * order, all four lanes (including extent.w), and -ffp-contract=off. */
#ifndef HR_BOUNDS_TEST
#include "host.h"
#endif

extern void sub_00A5C240(void);

/* Clang vector operations compile to NEON on ARM64. The same code runs
 * under the desktop differential test, including the MAXPS tie rule. */
typedef float hr_vec4 __attribute__((vector_size(16)));
typedef uint32_t hr_mask4 __attribute__((vector_size(16)));
typedef union { xmm_t x; hr_vec4 f; hr_mask4 u; } hr_bounds_reg;

void hr_fast_bounds(void)
{
    const hr_bounds_reg plane = {.x = g_xmm[0]}, extent = {.x = g_xmm[2]};
    hr_bounds_reg center = {.x = g_xmm[1]};
    const hr_bounds_reg one = {.u = {MEM32(0xBE2C60),0,0,0}};
    center.u[3] = one.u[0];
    const hr_vec4 c = center.f * plane.f;
    const hr_bounds_reg scaled = {.f = plane.f * extent.f};
    const hr_vec4 opposite = (hr_vec4){0} - scaled.f;
    const hr_mask4 take = (hr_mask4)(opposite > scaled.f);
    const hr_vec4 m = (hr_vec4)((take & (hr_mask4)opposite) | (~take & scaled.u));
    /* Two four-lane reductions. Add Y+X and W+Z, then WZ+YX. */
    const hr_vec4 pairs = __builtin_shufflevector(c,m,1,3,5,7)
                        + __builtin_shufflevector(c,m,0,2,4,6);
    const hr_bounds_reg distance = {.f = {pairs[1] + pairs[0],0,0,0}};
    const hr_bounds_reg radius = {.f = {pairs[3] + pairs[2],0,0,0}};
    const xmm_t d = distance.x, r = radius.x;
    /* Leave even the NaN payload from exceptional geometry to the lift. */
    if (__builtin_expect(__builtin_isnan(d.f32[0]) || __builtin_isnan(r.f32[0]), 0)) {
        sub_00A5C240();
        return;
    }
    xmm_t negative = xmm_ld(0xB9A870);
    negative.u32[0] ^= r.u32[0];

    /* Reproduce the final bytes of the dynamically aligned x86 frame.
     * The saved registers themselves are unchanged on return. */
    const uint32_t sp = g_esp, frame = (sp - 12u) & ~15u;
    MEM32(sp - 4u) = g_ebx;
    MEM32(frame) = g_ebp;
    MEM32(frame + 4u) = MEM32(sp);
    xmm_t sums;
    for (unsigned i = 0; i < 4; ++i) sums.u32[i] = r.u32[0];
    xmm_st(frame - 32u, sums);
    MEM32(frame - 8u) = d.u32[0];
    MEM32(frame - 4u) = r.u32[0];
    g_xmm[0] = negative;
    g_xmm[1] = r;
    g_xmm[2] = d;
    g_xmm[3] = one.x;
    g_xmm[4] = extent.x;
    g_xmm[5] = scaled.x;
    uint32_t flags = SSE_COMI(negative.f32[0], d.f32[0]);
    uint32_t result = 2;
    if (flags & 0x41u) {
        flags = SSE_COMI(d.f32[0], r.f32[0]);
        result = (flags & 0x41u) ? 3u : 1u;
    }
    g_flag_k = FK_EFLAGS;
    g_flag_a = flags;
    g_flag_b = 0;
    g_flag_cf = flags & 1u;
    g_eax = result;
    g_esp = sp + 4u;
}
