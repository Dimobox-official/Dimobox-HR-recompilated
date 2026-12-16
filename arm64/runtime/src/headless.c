#include "host.h"

/* The loader check has no audio device. COM callers receive a real failure. */
uint32_t void_dsound_create(uint32_t outer, uint32_t out)
{
    (void)outer;
    if (out && void_vm_writable(out, 4)) MEM32(out) = 0;
    return 0x80040111u; /* CLASS_E_CLASSNOTAVAILABLE */
}

RAW_EXPORT("xinput9_1_0.dll", XInputGetState)
{
    static int online;
    uint32_t slot=ARG(0);
    void_shim_find("xinput1_3.dll", "XInputGetState", 0)->fn();
    if (!slot && online!=(g_eax==0)) {
        online=(g_eax==0);
        void_log("[pad] XInput slot 0 %s",online?"online":"offline");
    }
}

RAW_EXPORT("xinput9_1_0.dll", XInputSetState)
{
    void_shim_find("xinput1_3.dll", "XInputSetState", 0)->fn();
}
