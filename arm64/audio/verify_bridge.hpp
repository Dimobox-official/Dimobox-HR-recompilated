// Narrow in-memory guest boundary for the Windows test binary only.
// The bridge itself, the selected catalog and the entire decoder remain unchanged.
#include <cassert>
#include <initializer_list>
namespace host_test {
constexpr unsigned n=65536;
alignas(16) unsigned char page[n];
unsigned g_eax,g_esp;
void (*method)();
int void_vm_writable(unsigned p,unsigned count){return p && p<n && count<=n-p;}
int void_vm_readable(unsigned p,unsigned count){return void_vm_writable(p,count);}
unsigned void_vm_alloc(unsigned,unsigned bytes,unsigned,unsigned){assert(bytes<=8192);return 16384;}
unsigned void_thunk(void(*fn)(),const char*){method=fn;return 0x3000;}
#define GPTR(p) (page+(p))
#define MEM32(p) (*reinterpret_cast<uint32_t*>(GPTR(p)))
#define ARG(i) MEM32(g_esp+4u*(1u+(i)))
#define WINAPI_EXPORT_AS(dll,name,label,ordinal,argc) \
    static uint32_t name##_impl(void); \
    static void name(){g_eax=name##_impl();g_esp+=4u+4u*(argc);} \
    static uint32_t name##_impl(void)
#define __android_log_print(...) ((void)0)
extern "C" {
#include "objects/bridge_host.inc"
}
static uint32_t call(void(*fn)(),std::initializer_list<uint32_t> args){
    g_esp=256;
    int i=0;
    for(auto a:args){MEM32(g_esp+4u*(i+1))=a;++i;}
    fn();
    assert(g_esp==256+4*(args.size()+1));
    return g_eax;
}
void run(){
    assert(!call(hr_00b4f460,{1024}));
    auto system=MEM32(1024);
    assert(system);
    assert(!call(hr_00b4f464,{system,1028}));
    assert(!call(hr_00b4f45c,{system,1032}) && MEM32(1032)>=279601);
    assert(!call(hr_00b4f48c,{MEM32(1028),1036})&&MEM32(1036)==1);
    assert(!call(hr_00b4f458,{system,64,138,0,0}));
    std::strcpy(reinterpret_cast<char*>(GPTR(2048)),"gui/sfx/click");
    // Match the request and virtual category call at 008d72e3..008d7312.
    assert(!call(hr_00b4f3fc,{system,2048,4,1040}));
    auto probe=MEM32(1040);
    assert(!call(hr_00b4f444,{probe,1044}));
    auto obj=MEM32(1044);
    assert(MEM32(MEM32(obj))==0x3000&&method);
    assert(!call(method,{obj,0,1048}));
    assert(!std::strcmp(reinterpret_cast<char*>(GPTR(MEM32(1048))),"gui"));
    assert(!call(hr_00b4f3fc,{system,2048,0,1052}));
    auto event=MEM32(1052);
    assert(!call(hr_00b4f448,{event,14,1056,1}));
    assert((MEM32(1056)&0x18)==8);
    assert(!call(hr_00b4f44c,{event,0xdeadbeef}));
    assert(!call(hr_00b4f400,{event,1060}) && MEM32(1060)==0xdeadbeef);
    assert(!call(hr_00b4f424,{event,0x3f800000}));
    assert(!call(hr_00b4f420,{event}));
    assert(!call(hr_00b4f428,{event,1064})&&MEM32(1064)==25);
    assert(render(4096)>0);
    assert(!call(hr_00b4f434,{event,1}));
    assert(render(128)==0);
    assert(call(hr_00b4f3fc,{system,0xfffffff0,0,1068})&&MEM32(1068)==0);
    assert(!call(hr_00b4f3e0,{system}));
    std::puts("Win32 event request, category thunk, properties, start/render/stop verified");
}
#undef GPTR
#undef MEM32
#undef ARG
#undef WINAPI_EXPORT_AS
#undef __android_log_print
}
