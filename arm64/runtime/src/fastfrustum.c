/* Inline the plane tests during the depth-first box walk of 00A5C0B0.
 * The generated code still builds/probes its frame, computes xmm6/7,
 * checks the cookie and executes both exits. This runs between those
 * parts with the register lock held and no guest calls inside the walk. */
#ifndef HR_FRUSTUM_TEST
#include "host.h"
#endif

extern void hr_fast_bounds(void);
typedef float bsp_f4 __attribute__((vector_size(16)));
typedef uint32_t bsp_u4 __attribute__((vector_size(16)));
typedef union { xmm_t x; bsp_f4 f; bsp_u4 u; } bsp_reg;

/* Only the comparison result is needed between nodes. Pairwise adds keep
 * the original grouping. Reversing pairs and taking abs instead of MAXPS
 * can change a zero sign or NaN payload, neither of which affects COMISS.
 * The last call below reproduces even those bits for the caller. */
static inline uint32_t bsp_sides(bsp_f4 plane, bsp_f4 center, bsp_f4 extent)
{
    const bsp_f4 c = center * plane;
    const bsp_f4 q = plane * extent;
    const float32x4_t p = vpaddq_f32(c, vabsq_f32(q));
    const float32x2_t totals = vpadd_f32(vget_low_f32(p), vget_high_f32(p));
    const float d = totals[0], r = totals[1];
    return -r > d ? 2u : d > r ? 1u : 3u;
}

int hr_fast_frustum(void)
{
    const uint32_t frame = g_ebp, nodes = g_esi;
    const uint32_t path = frame - 0x1008u, sides = frame - 0x808u;
    const bsp_reg extent = {.x = g_xmm[6]};
    bsp_reg center = {.x = g_xmm[7]}, plane = {.x = g_xmm[0]};
    center.u[3] = MEM32(0xBE2C60);
    uint32_t depth = 1, index = 0, backedges = g_backedges;
    if (__builtin_expect(MEM32(0xB9A870) != 0x80000000u, 0)) {
        PUSH32(g_esp, RECOMP_RETADDR);
        hr_fast_bounds();
        MEM32(sides) = g_eax;
        g_edx = 1;
        return -1;
    }
    uint32_t mask = bsp_sides(plane.f, center.f, extent.f);
    MEM32(sides) = mask;
    int result = -1;
    for (;;) {
        /* Stop *before* an iteration which can yield the guest machine.
         * Keep the original bounds on both arrays; for unusually deep
         * input resume the generated traversal at L_00A5C130 as well. */
        if (__builtin_expect(depth >= 512 || backedges >= RECOMP_YIELD_EVERY - 2u, 0))
            break;
        const uint32_t node = nodes + (index << 5);
        const uint32_t bit = (mask & 1u) ? 1u : 2u;
        const uint32_t child = mask ? MEM32(node + (bit == 1 ? 16u : 20u)) : 0;
        if (child) {
            /* The negative branch has an extra backedge at 00A5C18E. */
            backedges += bit == 2 ? 2u : 1u;
            MEM32(path + depth*4u) = child;
            plane.x = xmm_ld(nodes + (child << 5));
            MEM32(sides + (depth-1u)*4u) = mask & ~bit;
            mask = bsp_sides(plane.f, center.f, extent.f);
            MEM32(sides + depth*4u) = mask;
            ++depth;
            index = child;
        } else if (mask & 1u) {
            result = 1;
            break;
        } else {
            ++backedges;
            if (!--depth) {
                result = 0;
                break;
            }
            index = MEM32(path + (depth-1u)*4u);
            mask = MEM32(sides + (depth-1u)*4u);
        }
    }

    /* Each classification overwrites the same guest scratch and XMM0..5.
     * Only the last call's side effects survive. Reuse its exact register
     * and stack implementation, including its original NaN fallback. */
    g_backedges = backedges;
    g_xmm[0] = plane.x;
    g_xmm[1] = g_xmm[7];
    g_xmm[2] = g_xmm[6];
    PUSH32(g_esp, RECOMP_RETADDR);
    hr_fast_bounds();
    g_edx = depth;
    return result;
}
