#include "host.h"

/* Exercise real translated leaf functions, not just their presence in the index.
 * Only reached through the separate loader diagnostic. No saves or world state.
 * Addresses are for the supported 1.1.3.0 Win32 image. */
static int test_function(uint32_t address, uint32_t input, uint32_t expected) {
    if (!void_dispatch_find(address)) return 0;
    uint32_t got=void_call_guest(address,1,&input,0);
    if (got==expected) return 1;
    void_log("[arm64] %08X arg=%08X got=%08X expected=%08X",address,input,got,expected);
    return 0;
}

int hr_arm64_checks(void) {
    unsigned total=0,passed=0;
    for (unsigned i=0;i<recomp_dispatch_count;i++) {
        const recomp_dispatch_entry_t* e=recomp_dispatch_table+i;
        if (!e->func || !void_dispatch_find(e->address) || (i && e[-1].address>=e->address)) {
            void_log("[arm64] invalid dispatch at index %u",i);
            return 0;
        }
    }
    for (uint32_t i=0;i<=65;++i) {
        uint32_t size=8;
        while (size<i*2) size*=2;
        passed+=test_function(0x005B39F0u,i,size*16);
        passed+=test_function(0x005E2C30u,i,(i>0 && i<=18) || i==30);
        total+=2;
    }
    uint32_t nodes=void_galloc(128);
    if (!nodes || !void_vm_writable(nodes,128)) return 0;
    for (uint32_t n=0;n<8;++n) {
        uint32_t p=nodes+n*16;
        MEM32(p)=n ? p-16:0;
        MEM32(p+12)=n+1;
        passed+=test_function(0x005B6680u,p,n+1);
        passed+=test_function(0x005B68A0u,p,(n+1)*(n+2)/2);
        total+=2;
    }
    void_gfree(nodes);
    void_log("[arm64] dispatch=%u math and list checks %u/%u",recomp_dispatch_count,passed,total);
    return total==passed;
}
