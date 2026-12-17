/* CVar storage for the one verified 1.1.3.0 image. Only the guest thread
 * changes render options. Android publishes a requested profile atomically. */
#ifndef HR_LEVEL_LIGHTING_H
#define HR_LEVEL_LIGHTING_H
static int hr_light_request, hr_fast_geometry, hr_soft_fill;
static int hr_warming_scene;
// Keep the renderer's selected permutations across the worker -> script ->
// first playable frame transitions. This does not change control readiness.
static int hr_render_scene(int level_ready, int loading, int menu, int start_warmup) {
    if (level_ready || !loading || menu) hr_warming_scene=0;
    else if (start_warmup) hr_warming_scene=1;
    return !menu && (level_ready || hr_warming_scene);
}
int hr_use_soft_fill(void) { return hr_soft_fill; }

// The matching ppToneMapping permutation has the same inputs and controls
// for gamma, saturation and scene tint, with only VIGNETTE (bit 1) removed.
unsigned hr_tone_index(unsigned mask) {
    if (!hr_soft_fill || mask>511 || (mask&3u)!=3u) return mask;
    static int logged;
    if (!logged) {
        void_log("[light] tone mask %u -> %u",mask,mask&~2u);
        logged=1;
    }
    return mask & ~2u;
}
// Only adjust the game's stock small-object cutoff under the launcher
// speed profile. Keep the original values for lights, decals and shadows.
static void hr_geometry_frame(int level) {
    static int owned;
    const uint32_t addr=0xcac7d8; // r_dissolve_angle, float field
    const uint32_t stock=0x3f800000u, fast=0x40400000u; // 1.0 / 3.0
    if (!hr_fast_geometry || !void_vm_writable(addr,4)) return;
    if (level && MEM32(addr)==stock) {
        MEM32(addr)=fast;
        owned=1;
        void_log("[render] speed geometry threshold 3");
    } else if (!level && owned) {
        if (MEM32(addr)==fast) MEM32(addr)=stock;
        owned=0;
    }
}
void hr_select_lighting(int mode) {
    if (mode>=0 && mode<=2)
        __atomic_store_n(&hr_light_request,mode,__ATOMIC_RELEASE);
}
typedef struct { uint32_t addr, max, value, threshold, original; int owned; } HrLightOption;
static void hr_lighting_frame(int level,int changed) {
    static int applied=-1;
    static HrLightOption options[]={
        // Keep one camera/light intersection path across viewpoint changes.
        {0xCABFEC,2,2,1},  // r_lights_force_cam_inter
        {0xCAB04C,1,0,1},  // r_ssao_temporal_enabled
        {0xCAA8BC,1,0,1},  // r_draw_lens_flares
        {0xCAA864,1,0,2},  // r_draw_volumetric_flares
        {0xCAA80C,1,0,2},  // r_draw_flares
        {0xCAB1AC,1,0,2},  // r_lighting_multiplicative
        {0xCABB1C,1,0,2},  // pp_sun_shafts_enable
        {0xCAB964,1,0,2},  // pp_blur_enable
        {0xCABA6C,1,0,2},  // pp_screen_blur_enable
        {0xCAA12C,1,0,2},  // r_draw_lights_directional_projector
        {0xCAB8B4,1,0,2},  // pp_glow_enable
        {0xCAB90C,1,0,2},  // pp_glow_blur_enable
        {0xCAC1A4,1,0,2},  // r_shadows_directional (camera-relative cascades)
        {0xCAA1DC,1,0,2},  // r_draw_lights_tube
        {0xCAA234,1,0,2},  // r_draw_lights_angle_tube
        {0xCAA33C,1,0,2},  // r_draw_lights_particle
        {0xCAA2E4,1,0,2},  // r_draw_lights_point
        {0xCAA28C,1,0,2},  // r_draw_lights_spot
        {0xCA8F4C,1,0,2},  // r_blink_enabled
        {0xCAC254,1,0,2},  // r_shadows_point
        {0xCAC1FC,1,0,2},  // r_shadows_spot
    };
    int mode=level?__atomic_load_n(&hr_light_request,__ATOMIC_ACQUIRE):0;
    if (mode==applied && !changed) {
        if (!mode) return;
        // A zone or cutscene can reset CVars without a menu transition.
        unsigned i=0;
        for (;i<sizeof options/sizeof options[0];++i) {
            HrLightOption *opt=options+i;
            if (opt->owned && MEM32(opt->addr)!=opt->value) break;
        }
        if (i==sizeof options/sizeof options[0]) return;
    }
    hr_geometry_frame(level);
    for (unsigned i=0;i<sizeof options/sizeof options[0];++i) {
        HrLightOption *opt=options+i;
        if (!void_vm_writable(opt->addr,4)) continue;
        uint32_t current=MEM32(opt->addr);
        if (current>opt->max) {opt->owned=0; continue;}
        if (opt->owned && current!=opt->value) opt->owned=0;
        if ((unsigned)mode>=opt->threshold) {
            if (!opt->owned) opt->original=current;
            opt->owned=1;
            MEM32(opt->addr)=opt->value;
        } else if (opt->owned) {
            MEM32(opt->addr)=opt->original;
            opt->owned=0;
        }
    }
    hr_soft_fill=mode==2;
    applied=mode;
    if (void_vm_readable(0xCAAEEC,0xCAC258-0xCAAEEC) && void_vm_readable(0xCAA80C,180) && void_vm_readable(0xCA8F4C,4) && void_vm_readable(0xCAA1DC,0x164))
        void_log("[light] mode %d cam %u lens %u glow %u multiplicative %u ssao %u film %u ca %u grading %u dof %u shadows %u/%u directional %u blink %u point %u spot %u tube %u angle %u particle %u",
            mode,MEM32(0xCABFEC),MEM32(0xCAA8BC),MEM32(0xCAB8B4),MEM32(0xCAB1AC),MEM32(0xCAAEEC),
            MEM32(0xCAB9BC),MEM32(0xCABBCC),MEM32(0xCABB74),MEM32(0xCAB7AC),MEM32(0xCAC254),MEM32(0xCAC1FC),MEM32(0xCAC1A4),MEM32(0xCA8F4C),MEM32(0xCAA2E4),MEM32(0xCAA28C),MEM32(0xCAA1DC),MEM32(0xCAA234),MEM32(0xCAA33C));
}
#endif
