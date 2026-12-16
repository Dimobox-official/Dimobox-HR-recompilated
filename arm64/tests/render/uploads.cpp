// Real texture_data.inl with a bounded 32-bit test arena and minimal D3D types.
#include <cstdint>
#include <cstdio>
#include <vector>
#include <algorithm>
using HRESULT=int32_t;
constexpr HRESULT S_OK=0, E_NOTIMPL=-1, E_INVALIDARG=-2, E_POINTER=-3;
#define FAILED(v) ((v)<0)
struct D3D11_TEXTURE2D_DESC {
    uint32_t Width,Height,MipLevels,ArraySize,Format;
    struct {uint32_t Count,Quality;} SampleDesc;
};
struct D3D11_SUBRESOURCE_DATA { const void* pSysMem; uint32_t SysMemPitch, SysMemSlicePitch; };
static uint32_t arena[8*1024*1024], limit;
static bool void_vm_readable(uint32_t p, uint32_t n) {return p && p<=limit && n<=limit-p;}
#define GPTR(a) (reinterpret_cast<uint8_t*>(arena)+(a))
#define MEM32(a) (arena[(a)/4])
#include "texture_data.inl"
int main() {
    uint32_t w,h,mip,fmt,length,n=0;
    while (scanf("%u%u%u%u%u",&w,&h,&mip,&fmt,&length)==5) {
        if (mip>16 || length>sizeof(arena)-1024 || !length) return 1;
        D3D11_TEXTURE2D_DESC d{w,h,mip,1,fmt,{1,0}};
        uint32_t pos=1024;
        for (uint32_t j=0;j<mip;++j) {
            uint32_t pitch=(fmt==77) ? ((w+3)/4*16) : w;
            MEM32(4+12*j)=pos; MEM32(8+12*j)=pitch; MEM32(12+12*j)=0;
            pos+=pitch*((fmt==77) ? (h+3)/4 : h);
            w=std::max(1u,w/2); h=std::max(1u,h/2);
        }
        std::vector<D3D11_SUBRESOURCE_DATA> data;
        limit=1024+length;
        if (pos!=limit || texture_data(d,4,data)!=S_OK || data.size()!=mip) return 2;
        for (uint32_t j=0;j<mip;++j)
            if (data[j].pSysMem!=GPTR(MEM32(4+12*j)) || data[j].SysMemPitch!=MEM32(8+12*j)) return 3;
        --limit;
        if (texture_data(d,4,data)!=E_INVALIDARG) return 4;
        ++n;
    }
    printf("%u\n",n);
    return 0;
}
