#include "raw_packets.h"

/* Producer runs with input_lock held. Only the guest pump accesses window queues. */
typedef struct { HrPacket packet; uint32_t target, token; } HrRecord;
typedef struct { uint32_t target, flags; int active; } HrRegistration;
static HrRegistration hr_reg[2];
static HrRecord hr_pending[512], hr_posted[2048];
static unsigned hr_count, hr_serial;

static void hr_enqueue(HrPacket packet)
{
    HrRegistration device = hr_reg[packet.words[0]];
    if (!device.active) return;
    if (hr_count && !packet.words[0] && !packet.words[5]) {
        HrRecord *last = &hr_pending[hr_count-1];
        if (!last->packet.words[0] && !last->packet.words[5] && last->target==device.target) {
            last->packet.words[7] += packet.words[7];
            last->packet.words[8] += packet.words[8];
            return;
        }
    }
    if (hr_count == 512) {
        memmove(hr_pending,hr_pending+1,511*sizeof(HrRecord));
        --hr_count;
    }
    hr_pending[hr_count++] = (HrRecord){packet,device.target,0};
}

extern int hr_level_controls(void);
static unsigned hr_lamp_requested;
void hr_touch_lamp(void) {
    if (hr_level_controls()==33)
        __atomic_store_n(&hr_lamp_requested,1,__ATOMIC_RELEASE);
}
static void hr_dispatch_lamp(void)
{
    if (!__atomic_load_n(&hr_lamp_requested,__ATOMIC_ACQUIRE)) return;
    if (void_window_thread(void_window_main())!=void_thread_id()) return;
    if (!__atomic_exchange_n(&hr_lamp_requested,0,__ATOMIC_ACQ_REL) || hr_level_controls()!=33) return;
    // 1.1.3.0 gamepad callback 854C43 uses the existing flashlight_toggle
    // handle. Dispatch on the window thread before taking the input lock.
    if (!void_vm_readable(0xCA6CB4,4)) return;
    uint32_t name=MEM32(0xCA6CB4);
    if (!name || !void_vm_writable(name,8) || MEM32(name+4)>=0x7fffffffu) return;
    uint32_t args[]={1,0xBD6360,name};
    ++MEM32(name+4); // the callee consumes a copy of the string
    uint32_t ok=void_call_guest(0x85D710,3,args,1);
    void_log("[lamp] flashlight_toggle result %u",ok&255);
}
#include "controller.inc"
static void hr_pump_raw(void)
{
    hr_pad_pump();
    hr_dispatch_lamp();
    HrRecord events[512];
    pthread_mutex_lock(&input_lock);
    unsigned count=hr_count;
    memcpy(events,hr_pending,count*sizeof(HrRecord));
    hr_count=0;
    pthread_mutex_unlock(&input_lock);
    for (unsigned i=0;i<count;++i) {
        uint32_t tag=0x60000000u | ((++hr_serial)&0x0fffffffu);
        events[i].token=tag;
        hr_posted[tag & 2047u]=events[i];
        void_post_message(events[i].target,0xffu,0,tag);
    }
}

WINAPI_EXPORT("user32.dll", RegisterRawInputDevices, 3)
{
    uint32_t src=ARG(0), n=ARG(1);
    if (!n || n>128 || ARG(2)!=12 || !void_vm_readable(src,n*12)) {
        void_set_last_error(87); return 0;
    }
    HrRegistration next[2];
    pthread_mutex_lock(&input_lock);
    memcpy(next,hr_reg,sizeof next);
    for (unsigned i=0;i<n;++i,src+=12) {
        uint32_t page=MEM16(src), usage=MEM16(src+2), flags=MEM32(src+4), target=MEM32(src+8);
        if (page!=1 || (usage!=2 && usage!=6) || ((flags&1) && target) ||
                ((flags&0x100u) && !target) || (target && !void_window_thread(target))) {
            pthread_mutex_unlock(&input_lock);
            void_set_last_error(87); return 0;
        }
        next[usage==6]=(HrRegistration){target,flags,!(flags&1)};
    }
    memcpy(hr_reg,next,sizeof next);
    pthread_mutex_unlock(&input_lock);
    return 1;
}

WINAPI_EXPORT("user32.dll", GetRawInputData, 5)
{
    uint32_t tag=ARG(0), command=ARG(1), out=ARG(2), len=ARG(3);
    const HrRecord *record=&hr_posted[tag & 2047u];
    if (!tag || record->token!=tag) {void_set_last_error(6);return UINT32_MAX;}
    if (ARG(4)!=16 || (command!=0x10000003u && command!=0x10000005u) || !void_vm_writable(len,4)) {
        void_set_last_error(87);return UINT32_MAX;
    }
    uint32_t size=command==0x10000005u ? 16 : record->packet.words[1];
    if (!out) {MEM32(len)=size;return 0;}
    if (MEM32(len)<size) {MEM32(len)=size;void_set_last_error(122);return UINT32_MAX;}
    if (!void_vm_writable(out,size)) {void_set_last_error(998);return UINT32_MAX;}
    memcpy(GPTR(out),record->packet.words,size);
    return size;
}
