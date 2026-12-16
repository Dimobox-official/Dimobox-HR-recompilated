/* Guest DbgHelp subset. Only our PE and the linked translation table are visible.
 * SYMBOL_INFO uses the 32-bit Windows default packing. A DWORD64 argument
 * occupies two guest stack slots. No PDB information or native PCs are exposed. */
#include <stdio.h>
#include <string.h>
static uint32_t hr_sym_process, hr_sym_base, hr_sym_span, hr_sym_options;
static uint32_t hr_sym_fail(uint32_t error) {
    void_set_last_error(error);
    return 0;
}
static int hr_has_module(uint32_t process,uint32_t addr,uint32_t hi) {
    return hr_sym_process && hr_sym_process==process && !hi && addr>=hr_sym_base
        && addr-hr_sym_base<hr_sym_span;
}
WINAPI_EXPORT(DBG, SymInitialize, 3) {
    uint32_t process=ARG(0), base=void_module_exe_base();
    if (!process || !base || !recomp_dispatch_count || !void_vm_readable(base,64)) return hr_sym_fail(6);
    if (hr_sym_process && hr_sym_process!=process) return hr_sym_fail(6);
    uint32_t offset=MEM32(base+60);
    if (offset>65536 || base>UINT32_MAX-offset-84 || !void_vm_readable(base+offset,84)) return hr_sym_fail(193);
    uint32_t nt=base+offset;
    if (MEM32(nt)!=0x4550 || MEM16(nt+24)!=0x10b) return hr_sym_fail(193);
    uint32_t span=MEM32(nt+80);
    if (!span || span>UINT32_MAX-base) return hr_sym_fail(193);
    hr_sym_process=process;
    hr_sym_base=base;
    hr_sym_span=span;
    void_log("[symbols] image %08X size %08X, %u translated addresses",base,span,recomp_dispatch_count);
    return 1;
}
WINAPI_EXPORT(DBG, SymCleanup, 1) {
    if (!hr_sym_process || hr_sym_process!=ARG(0)) return hr_sym_fail(6);
    hr_sym_process=hr_sym_base=hr_sym_span=0;
    return 1;
}
WINAPI_EXPORT(DBG, SymGetOptions, 0) { return hr_sym_options; }
WINAPI_EXPORT(DBG, SymSetOptions, 1) { return hr_sym_options=ARG(0); }
WINAPI_EXPORT(DBG, SymGetModuleBase64, 3) {
    g_edx=0;
    return hr_has_module(ARG(0),ARG(1),ARG(2)) ? hr_sym_base : hr_sym_fail(126);
}
WINAPI_EXPORT(DBG, SymFromAddr, 5) {
    uint32_t addr=ARG(1),displacement=ARG(3),out=ARG(4);
    if (!hr_has_module(ARG(0),addr,ARG(2))) return hr_sym_fail(126);
    if (!out || out>UINT32_MAX-97 || !void_vm_readable(out,84) || MEM32(out)!=88 ||
        (displacement && (displacement>UINT32_MAX-8 || !void_vm_writable(displacement,8)))) return hr_sym_fail(87);
    uint32_t count=MEM32(out+80);
    if (count<13) return hr_sym_fail(122);
    if (!void_vm_writable(out,97)) return hr_sym_fail(87);
    uint32_t lo=0, hi=recomp_dispatch_count;
    while(lo<hi) {
        uint32_t mid=lo+(hi-lo)/2;
        if (recomp_dispatch_table[mid].address<=addr) lo=mid+1; else hi=mid;
    }
    if (!lo) return hr_sym_fail(487);
    uint32_t symbol=recomp_dispatch_table[lo-1].address;
    if (symbol<hr_sym_base) return hr_sym_fail(487);
    char name[13];
    snprintf(name,sizeof name,"sub_%08X",symbol);
    memset(GPTR(out+4),0,76);
    MEM32(out+24)=lo;
    MEM32(out+32)=hr_sym_base;
    MEM32(out+40)=0x800; /* SYMFLAG_FUNCTION */
    MEM32(out+56)=symbol;
    MEM32(out+72)=5; /* SymTagFunction */
    MEM32(out+76)=12;
    memcpy(GPTR(out+84),name,13);
    if (displacement) {
        MEM32(displacement)=addr-symbol;
        MEM32(displacement+4)=0;
    }
    return 1;
}
