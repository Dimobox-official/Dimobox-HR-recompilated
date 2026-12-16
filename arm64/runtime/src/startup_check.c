#include "host.h"
#include <string.h>

/* Exercise the actual x86 calling convention, the image resource tree and
 * the dispatch table before the game is started in a separate process. */
static uint32_t version_call(const char *name, int argc, const uint32_t *args) {
    const void_shim *shim = void_shim_find("version.dll", name, 0);
    if (!shim) return 0;
    return void_call_guest(void_thunk(shim->fn,shim->name),argc,args,1);
}
static int check_version(void) {
    uint32_t file = void_gstrdup(PORT_GAME_EXE), key = void_gstrdup("\\");
    uint32_t size_args[] = {file,0};
    uint32_t size = version_call("GetFileVersionInfoSizeA",2,size_args);
    uint32_t block = size && size < 131080 ? void_galloc(size+8) : 0;
    int ok = 0;
    if (block) {
        uint32_t get_args[] = {file,0,size,block};
        uint32_t query_args[] = {block,key,block+size,block+size+4};
        if (version_call("GetFileVersionInfoA",4,get_args) && version_call("VerQueryValueA",4,query_args)) {
            uint32_t info = MEM32(block+size);
            if (MEM32(block+size+4) >= 52 && void_vm_readable(info,52) && MEM32(info)==0xfeef04bdu) {
                uint32_t hi = MEM32(info+8), lo = MEM32(info+12);
                void_log("[startup] file version %u.%u.%u.%u",hi>>16,hi&65535,lo>>16,lo&65535);
                ok = hi == 0x10001 && lo == 0x30000;
            }
        }
        void_gfree(block);
    }
    void_gfree(key);
    void_gfree(file);
    return ok;
}
static uint32_t symbol_call(const char *name,int argc,const uint32_t *args) {
    const void_shim *shim=void_shim_find("dbghelp.dll",name,0);
    return shim ? void_call_guest(void_thunk(shim->fn,shim->name),argc,args,1) : 0;
}
static int check_symbols(void) {
    const uint32_t process=0xffffffffu;
    uint32_t b=void_galloc(128);
    if (!b || !void_vm_writable(b,128)) return 0;
    MEM32(b)=88; MEM32(b+80)=24;
    uint32_t init[]={process,0,1}, query[]={process,0x005B39F1,0,b+112,b};
    int ok=symbol_call("SymInitialize",3,init)
        && symbol_call("SymGetModuleBase64",3,query)==void_module_exe_base()
        && symbol_call("SymFromAddr",5,query)
        && MEM32(b+56)==0x005B39F0 && MEM32(b+112)==1 && MEM32(b+116)==0
        && MEM32(b+76)==12 && !memcmp(GPTR(b+84),"sub_005B39F0",13);
    query[2]=1;
    ok=ok && !symbol_call("SymFromAddr",5,query);
    query[2]=0; MEM32(b+80)=2;
    ok=ok && !symbol_call("SymFromAddr",5,query);
    ok=symbol_call("SymCleanup",1,init) && ok;
    void_gfree(b);
    void_log("[startup] symbol and bounds checks %s",ok?"PASS":"FAIL");
    return ok;
}
int hr_arm64_checks(void);
int hr_startup_check(void) {
    void_machine_enter();
    const uint32_t ranges[][2] = {{0xb52b60,0xb52b7c},{0xb4f528,0xb52b5c}};
    unsigned count=0, missing=0;
    for (unsigned r=0; r<2; ++r) {
        for (uint32_t slot=ranges[r][0]; slot<ranges[r][1]; slot+=4) {
            uint32_t addr=MEM32(slot);
            if (!addr) continue;
            ++count;
            if (!void_dispatch_find(addr)) {
                if (!missing) void_log("[startup] no dispatch for %08X from %08X",addr,slot);
                ++missing;
            }
        }
    }
    if (void_dispatch_find(0x580768)) ++count;
    else ++missing;
    int version = check_version();
    int ok = count==3475 && missing==0 && version;
    if (ok) ok=check_symbols() && hr_arm64_checks();
    void_log("[startup] CRT records=%u missing=%u version=%d %s", count,missing,version,ok?"PASS":"FAIL");
    void_machine_leave();
    return ok ? 0 : 71;
}
