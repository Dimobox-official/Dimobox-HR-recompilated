/* CPU-only fixture for the translated HUD and the gamepad UI transition. */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
static uint8_t mem[0xd00000];
#define GPTR(a) (mem+(a))
#define MEM8(a) mem[(a)]
#define MEM32(a) (*(uint32_t*)GPTR(a))
#define void_log(...) ((void)0)
static int void_vm_readable(uint32_t a,uint32_t len) {return a<sizeof mem && len<=sizeof mem-a;}
#define void_vm_writable void_vm_readable
static unsigned void_galloc(unsigned n){assert(n<=4096); return 0x4000;}
static int void_window_thread(int id){return id;}
static int void_window_main(void){return 1;}
static int void_thread_id(void){return 1;}
static int hr_level_controls(void){return 8;}
static void void_call_guest(unsigned addr,int n,uint32_t *args,int pops){
    assert(addr==0x850C10 && n==1 && pops==1);
    MEM8(0xCA4242)=args[0];
}
static int pad_set(int plugged,uint32_t b,uint32_t lt,uint32_t rt,int x,int y,int rx,int ry) {
    return plugged;
}
#include "../runtime/src/controller.inc"
static void apply(int style){
    hr_gamepad_set(style,0,0,0,0,0,0,0);
    hr_pad_pump();
    assert(MEM8(0xCA4242)==(style>0));
}
int main(void){
    const unsigned table=0xC1F868, base=0xCA45F8;
    for(unsigned i=1;i<=26;i++){
        unsigned name=0x1000+i*48;
        MEM32(table+i*4)=name;
        sprintf((char*)GPTR(name),"hud_a_pad_test_%d",i);
        MEM32(base+32*i)=71;
        MEM8(base+32*i+28)=1;
    }
    assert(hr_pad_tint(base+11*32,0x15665544)==0x15665544);
    apply(1);
    assert(MEM8(0xCA425C)==1);
    assert(!MEM32(base+11*32));
    assert(!strcmp((char*)GPTR(MEM32(table+4*11)),"hud_a_pad_x1_test_11"));
    assert(hr_pad_tint(base+11*32,0x15809060)==0x1574E55C);
    assert(hr_pad_tint(base+14*32,0x99000000)==0x99FFD43F);
    for(unsigned i=0;i<27;i++) {
        uint32_t v=hr_pad_tint(base+32*i,0x80123456);
        assert((v!=0x80123456)==(i>=11 && i<=14));
        assert((v>>24)==128);
    }
    MEM8(base+32+28)=0;
    MEM32(base+32)=44;
    apply(2);
    assert(MEM32(base+32)==44);
    assert(!strcmp((char*)GPTR(MEM32(table+4*11)),"hud_a_pad_ps4_test_11"));
    assert(MEM32(table+8)==0x1000+2*48);
    assert(hr_pad_tint(base+13*32,0x15665544)==0x15FF95D0);
    apply(-2);
    apply(2);
    apply(0);
    puts("Controller prompt switching, tint, alpha and atlas ownership passed");
}
