/* Host-only test for config ownership. No guest executable or Android needed. */
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
static uint32_t guest[0x10000/4];
#define MEM32(a) guest[((a)-0xca0000u)/4]
#define void_log(...) ((void)0)
static int void_vm_readable(uint32_t a, uint32_t n) {
    return a>=0xca0000 && a<0xcb0000 && n<=0xcb0000-a;
}
#define void_vm_writable void_vm_readable
#include "../../runtime/src/level_lighting.h"
#include "../../runtime/src/display_profiles.h"
int main(void) {
    const char phone[]=HR_STABLE_FX HR_FAST_FX HR_SMOOTH_FX HR_LAMP_BIND;
    assert(!strcmp(hr_display_profile(phone,sizeof phone-1),"smooth60"));
    assert(!strcmp(hr_display_profile(phone,sizeof phone-sizeof(HR_LAMP_BIND)),"smooth60"));
    assert(!hr_display_profile(phone,sizeof phone));
    assert(!hr_display_profile(phone,sizeof phone-2));
    const uint32_t point=0xcaa2e4, spot=0xcaa28c, tube=0xcaa1dc, dir=0xcaa0d4;
    const uint32_t range=0xcac7d8;
    uint32_t initial[sizeof(guest)/sizeof(guest[0])];
    MEM32(point)=MEM32(spot)=MEM32(0xcaa234)=MEM32(0xcaa33c)=MEM32(tube)=MEM32(dir)=1;
    MEM32(0xcac1a4)=MEM32(0xcaa8bc)=MEM32(0xcab04c)=1;
    MEM32(0xcabb1c)=MEM32(0xcab964)=MEM32(0xcaba6c)=MEM32(0xcaa12c)=1;
    MEM32(range)=0x3f800000u;
    memcpy(initial,guest,sizeof guest);
    hr_select_lighting(2);
    // Enter warmup only after the resource gate opens. Script transitions
    // must not drop back to full effects while a level is still loading.
    assert(!hr_render_scene(0,1,1,0));
    assert(!hr_render_scene(0,1,0,0));
    assert(hr_render_scene(0,1,0,1));
    hr_lighting_frame(hr_render_scene(0,1,0,0),1);
    assert(hr_use_soft_fill() && !MEM32(spot));
    assert(hr_render_scene(0,1,0,0));
    assert(hr_render_scene(1,0,0,0));
    assert(!hr_render_scene(0,0,0,0));
    assert(hr_render_scene(0,1,0,1));
    assert(!hr_render_scene(0,1,1,0));
    assert(!hr_render_scene(0,1,0,0));
    hr_lighting_frame(0,1);
    assert(!memcmp(initial,guest,sizeof guest));
    hr_lighting_frame(1,1);
    assert(!MEM32(point) && !MEM32(spot) && !MEM32(tube) && !MEM32(0xcaa234) && !MEM32(0xcaa33c) && MEM32(dir));
    assert(hr_use_soft_fill() && MEM32(range)==0x3f800000u);
    for(unsigned key=0;key<512;++key)
        assert(hr_tone_index(key)==((key&1u)?(key&~2u):key));
    assert(hr_tone_index(515)==515);
    assert(!MEM32(0xcabb1c) && !MEM32(0xcab964) && !MEM32(0xcaba6c) && !MEM32(0xcaa12c));
    MEM32(0xcabb1c)=MEM32(point)=1;
    hr_lighting_frame(1,0);
    assert(!MEM32(0xcabb1c) && !MEM32(point));
    hr_select_lighting(1);
    hr_lighting_frame(1,0);
    assert(!hr_use_soft_fill() && MEM32(point) && MEM32(spot));
    for(unsigned key=0;key<512;++key) assert(hr_tone_index(key)==key);
    hr_select_lighting(0);
    hr_lighting_frame(1,0);
    assert(!memcmp(initial,guest,sizeof guest));
    hr_fast_geometry=1;
    hr_select_lighting(2);
    hr_lighting_frame(1,1);
    assert(MEM32(range)==0x40400000u && hr_use_soft_fill());
    hr_lighting_frame(0,1);
    assert(!memcmp(initial,guest,sizeof guest) && !hr_use_soft_fill());
    MEM32(range)=0x3fc00000u;
    MEM32(spot)=0;
    hr_lighting_frame(1,1);
    assert(MEM32(range)==0x3fc00000u);
    hr_lighting_frame(0,1);
    assert(!MEM32(spot) && MEM32(range)==0x3fc00000u);
    puts("Lighting presets, custom values and level exit restoration passed");
}
