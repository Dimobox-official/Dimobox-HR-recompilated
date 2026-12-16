/* Isolated Windows test of two arithmetic slices, up to D3D11 calls. */
#include <stdint.h>
static unsigned char guest[0x1968000];
#define VOID_GUEST_BASE ((uintptr_t)guest)
#define RECOMP_GENERATED_CODE
#include "recomp_types.h"
uint32_t g_eax, g_ecx, g_edx, g_esp, g_ebx, g_esi, g_edi, g_ebp;
xmm_t g_xmm[8];

/* Boundaries of the generated snippets are defined in audit.py. */
static int rect(unsigned w, unsigned h, unsigned partial, const float uv[4]) {
    uint32_t _cf=0, _flag_k=FK_NONE, _flag_a=0, _flag_b=0;
    ebp=0x5000; esp=0x4f00; ebx=0x2000;
    MEM32(ebx+8)=0x3000;
    memcpy(guest+0x3008,uv,16);
    MEM32(0xCB013C)=partial;
    edx=w; ecx=h;
    MEM32(ebp-0xc)=h;
#include "rectangle.inc"
    return 1;
L_008AB24D:
    return 0;
#include "whole.inc"
    return 2;
}

static void viewport(float dst[6]) {
    uint32_t _cf=0, _flag_k=FK_NONE, _flag_a=0, _flag_b=0;
    esi=MEM32(esp); edx=MEM32(esi);
    ebp=0x6000;
#include "viewport.inc"
    memcpy(dst, guest+MEM32(esp+8),24);
}

int main(void) {
    unsigned w,h,partial,total=0;
    float uv[4],actual[6];
    if (fread(guest+0xBE2D08,4,1,stdin)!=1 || fread(guest+0xBE3220,16,1,stdin)!=1) return 2;
    while (scanf("%u%u%u%f%f%f%f",&w,&h,&partial,uv,uv+1,uv+2,uv+3)==7) {
        int x0=0, y0=0, x1=(int)w, y1=(int)h, expected=2;
        if (partial) {
            x0=(int)fmaxf(0, fminf(uv[0],uv[2])*w);
            y0=(int)fmaxf(0, fminf(uv[1],uv[3])*h);
            x1=(int)fminf(w, fmaxf(uv[0],uv[2])*w+1.5f);
            y1=(int)fminf(h, fmaxf(uv[1],uv[3])*h+1.5f);
            expected=x1>x0 && y1>y0;
        }
        int kind=rect(w,h,partial,uv);
        if (kind!=expected) { fprintf(stderr,"Clear path mismatch at %u\n",total);return 3; }
        if (kind) {
            float ref[6]={(float)x0,(float)y0,(float)(x1-x0),(float)(y1-y0),0,1};
            viewport(actual);
            for (int j=0;j<6;++j) if (actual[j]!=ref[j]) {
                fprintf(stderr,"Case %u component %d: %g expected %g\n",total,j,actual[j],ref[j]);return 4;
            }
        }
        ++total;
    }
    printf("%u\n",total);
    return 0;
}
