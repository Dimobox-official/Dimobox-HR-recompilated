extern "C" {
#define __rdtsc guest_test_rdtsc
#include "host.h"
void sub_00A08260(void);
void sub_00A0E820(void);
}
#include <assert.h>
#define ARG(i) MEM32(g_esp+4+4*(i))
uint32_t guest_words[1u<<23];
uint32_t g_eax,g_ecx,g_edx,g_esp,g_ebx,g_esi,g_edi,g_ebp;
uint32_t g_flag_k,g_flag_a,g_flag_b,g_flag_cf;
enum { Stack=0x10000, Obj=0x11000, Ctx=0x12000, Vt=0x13000, Handle=0x14000,
       Src=0x20001, Scratch=0x50000, Width=65536 };
enum { D3D11_BIND_VERTEX_BUFFER=1,D3D11_BIND_INDEX_BUFFER=2,D3D11_BIND_CONSTANT_BUFFER=4,
       D3D11_USAGE_DYNAMIC=2,D3D11_CPU_ACCESS_WRITE=65536,
       D3D11_MAP_WRITE_DISCARD=4,D3D11_MAP_WRITE_NO_OVERWRITE=5 };
using HRESULT=int32_t;
struct D3D11_BUFFER_DESC { uint32_t ByteWidth,Usage,BindFlags,CPUAccessFlags,MiscFlags; };
struct D3D11_MAPPED_SUBRESOURCE { void *pData; };
struct ID3D11Buffer {
    D3D11_BUFFER_DESC desc;
    void GetDesc(D3D11_BUFFER_DESC *out) { *out=desc; }
} buffer;
static uint8_t native[Width+1], shadow[Width+1], expected[Width+1];
static int maps,unmaps,fallback,tests;
static HRESULT status;
static uint32_t selected,mode;
struct MockContext {
    HRESULT Map(ID3D11Buffer *r,unsigned sub,unsigned type,unsigned flags,D3D11_MAPPED_SUBRESOURCE *out) {
        assert(r==&buffer && !sub && mode==type && !flags);
        ++maps;
        out->pData=native;
        return status;
    }
    void Unmap(ID3D11Buffer *r,unsigned sub) { assert(r==&buffer && !sub); ++unmaps; }
} mock;
struct Class { uint32_t vtable; } buffer_class{0x18000},context_class{Vt};
struct Base { Class *cls; };
struct Child {
    Base base; ID3D11Buffer *native; int device,mapping; uint32_t constantScratch;
    uint8_t *streamShadow; uint32_t streamBytes;
} resource;
struct Context { Base base; MockContext *native; int device; } ctx{{&context_class},&mock,1};
struct { uint32_t maps; } frame_counters;
struct { uint64_t nooverwrite,discard,ns_map,ns_unmap,ns_copy,bytes,noovBytes,noovCommitted; } map_stats;
static uint64_t map_ns() { return 0; }
int void_vm_readable(uint32_t p,uint32_t n) { return p>=Stack && uint64_t(p)+n<=sizeof guest_words; }
int void_vm_writable(uint32_t p,uint32_t n) { return void_vm_readable(p,n); }
static void *void_com_host(uint32_t p) {
    if (p==Ctx) return &ctx;
    assert(p==selected);
    return &resource;
}
namespace {
#include "direct_upload.inl"
}
extern "C" void __real_sub_00A08260() { fallback=1; }
extern "C" void __real_sub_00A0E820() { fallback=2; }

// The guest COM thunks change only EAX and ESP. The production memmove
// wrapper uses the same convention, with caller stack cleanup.
static void guest_map() {
    assert(ARG(0)==Ctx && ARG(1)==selected && !ARG(2) && ARG(3)==mode && !ARG(4));
    ++maps;
    MEM32(ARG(5))=Scratch;
    g_eax=status;
    g_esp+=28;
}
static void guest_unmap() {
    assert(ARG(0)==Ctx && ARG(1)==selected && !ARG(2));
    ++unmaps;
    memcpy(native,GPTR(Scratch),buffer.desc.ByteWidth);
    g_eax=0;
    g_esp+=16;
}
extern "C" void sub_0058C370() {
    memmove(GPTR(ARG(0)),GPTR(ARG(1)),ARG(2));
    g_eax=ARG(0);
    g_esp+=4;
}
recomp_func_t void_resolve(uint32_t va) {
    assert(va==1 || va==2);
    return va==1 ? guest_map : guest_unmap;
}
static void setup(unsigned kind,unsigned slot,unsigned n,HRESULT hr) {
    const bool ring=kind!=4;
    const uint32_t width=ring ? Width : n;
    status=hr; maps=unmaps=fallback=0;
    frame_counters={}; map_stats={}; direct_ring=direct_cb=0; ring_written=ring_capacity=0;
    buffer.desc={width,2,kind,65536,0};
    resource={{&buffer_class},&buffer,1,0,ring || n>4096 ? 0u : Scratch,ring ? shadow : nullptr,width};
    mode=ring ? 5 : 4;
    selected=Handle+(ring ? ((slot+1)&3)*16 : 0);
    g_eax=7; g_ebx=8; g_ecx=Obj; g_edx=9; g_ebp=10; g_esi=11; g_edi=12; g_esp=Stack;
    MEM32(Stack)=0xDEADBEEF; ARG(0)=Src; ARG(1)=n;
    MEM32(0x196793C)=Ctx; MEM32(Ctx)=Vt; MEM32(Vt+0x38)=1; MEM32(Vt+0x3c)=2;
    for (unsigned i=0;i<4;i++) MEM32(Obj+4*i)=Handle+16*i;
    MEM32(selected)=buffer_class.vtable;
    MEM32(Obj+16)=slot; MEM32(Obj+32)=3; MEM32(Obj+36)=4;
    MEM32(0x173A5C0)=0x1357; MEM32(0x173A5C4)=0x8642;
    memset(native,0xCC,sizeof native); memset(shadow,0xCC,sizeof shadow);
    memset(GPTR(Scratch),0xCC,sizeof native);
}
struct State { uint32_t v[15]; };
static State state() {
    return {{g_eax,g_ebx,g_ecx,g_edx,g_esi,g_edi,g_ebp,g_esp,g_flag_k,g_flag_a,g_flag_b,g_flag_cf,
             MEM32(Obj+16),MEM32(Obj+32),MEM32(Obj+36)}};
}
static void check(unsigned kind,unsigned slot,unsigned n,HRESULT hr) {
    bool ring=kind!=4;
    setup(kind,slot,n,hr);
    (ring ? sub_00A08260 : sub_00A0E820)();
    const State ref=state();
    memcpy(expected,native,sizeof native);
    setup(kind,slot,n,hr);
    (ring ? __wrap_sub_00A08260 : __wrap_sub_00A0E820)();
    const State actual=state();
    assert(!fallback && maps==1 && unmaps==!hr);
    assert(!memcmp(&actual,&ref,sizeof ref) && !memcmp(native,expected,sizeof native));
    if (ring) assert(!memcmp(shadow,expected,sizeof shadow));
    if (resource.constantScratch) assert(!memcmp(GPTR(Scratch),expected,sizeof native));
    assert(direct_ring==(ring && !hr) && direct_cb==(!ring && !hr));
    assert(ring_capacity==direct_ring*Width && ring_written==direct_ring*n);
    assert(map_stats.bytes==(hr ? 0 : n));
    ++tests;
}
static void reject(bool ring) {
    const State before=state();
    (ring ? __wrap_sub_00A08260 : __wrap_sub_00A0E820)();
    const State after=state();
    assert(!memcmp(&before,&after,sizeof before) && !maps && !unmaps && fallback==(ring ? 1 : 2));
    ++tests;
}
int main() {
    for (unsigned i=0;i<Width;i++) ((uint8_t*)GPTR(Src))[i]=uint8_t(i*123+i/97);
    const unsigned counts[]={1,16,63,64,256,512,1024,4096,8192,65535,65536};
    for (unsigned n:counts) for (unsigned i=0;i<5;i++) for (unsigned k=1;k<=4;k*=2) {
        check(k,i-1,n,0);
        check(k,i-1,n,int32_t(0x80004005));
    }
    setup(4,1,256,0); ARG(1)=64; reject(false);
    setup(4,1,256,0); resource.constantScratch=0; reject(false);
    setup(1,1,0,0); reject(true);
    setup(1,1,Width+1,0); reject(true);
    setup(1,1,10,0); ARG(0)=UINT32_MAX-2; reject(true);
    setup(1,1,10,0); resource.mapping=1; reject(true);
    setup(1,1,10,0); resource.device=2; reject(true);
    setup(1,1,10,0); resource.streamBytes=5; reject(true);
    setup(1,1,10,0); buffer.desc.BindFlags=4; reject(true);
    setup(1,1,10,0); buffer.desc.Usage=1; reject(true);
    setup(1,1,10,0); MEM32(Ctx)=123; reject(true);
    setup(1,1,10,0); resource.streamShadow=nullptr; __wrap_sub_00A08260();
    assert(direct_ring==1 && unmaps==1 && native[10]==0xCC && !memcmp(native,GPTR(Src),10));
    for(unsigned n:counts) {
        setup(4,0,4096,0);
        assert(hr_inline_discard(Ctx,Handle,Src,n)==(n<=4096));
        assert(maps==(n<=4096) && maps==unmaps);
        if(n<=4096) {
            assert(!memcmp(native,GPTR(Src),n) && native[n]==0xCC);
            assert(!memcmp(native,GPTR(Scratch),4096));
        }
        ++tests;
    }
    setup(4,0,128,-1);
    assert(hr_inline_discard(Ctx,Handle,Src,90) && maps==1 && !unmaps && !direct_cb);
    setup(4,0,128,0);
    assert(!hr_inline_discard(Ctx,Handle,Src,129) && !maps);
    resource.constantScratch=0;
    assert(!hr_inline_discard(Ctx,Handle,Src,12) && !maps);
    printf("Direct upload checks passed: %d\n",tests+4);
}
