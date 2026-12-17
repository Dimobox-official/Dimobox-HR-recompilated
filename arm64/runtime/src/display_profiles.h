/* Only byte-for-byte copies written by GameFiles.displayConfig are ours.
 * Unknown commands, trailing data and user configs retain the game defaults. */
#ifndef HR_DISPLAY_PROFILES_H
#define HR_DISPLAY_PROFILES_H
#include <string.h>
#define HR_STABLE_FX "r_ssao_temporal_enabled 0\r\npp_film_grain_enable 0\r\n" \
    "pp_ca_enable 0\r\npp_color_grading_enable 0\r\nr_animatix_text_partial_clear 0\r\n"
#define HR_FAST_FX "r_ssao 0\r\npp_dof_enable 0\r\npp_sun_shafts_enable 0\r\n" \
    "r_shadows_point 0\r\nr_shadows_spot 0\r\npp_radial_blur_enable 0\r\n"
#define HR_SMOOTH_FX "r_texture_quality 1\r\n"
#define HR_LAMP_BIND "bind +f \"flashlight_toggle\"\r\n"
static const char *hr_display_profile(const char *data,size_t size)
{
    size_t suffix=sizeof(HR_LAMP_BIND)-1;
    if (size>=suffix && !memcmp(data+size-suffix,HR_LAMP_BIND,suffix)) size-=suffix;
    if (!size) return "stock";
    if (size==sizeof(HR_STABLE_FX HR_FAST_FX HR_SMOOTH_FX)-1 &&
        !memcmp(data,HR_STABLE_FX HR_FAST_FX HR_SMOOTH_FX,size)) return "smooth60";
    if (size==sizeof(HR_STABLE_FX)-1 && !memcmp(data,HR_STABLE_FX,size)) return "stable";
    if (size==sizeof(HR_STABLE_FX HR_FAST_FX)-1 && !memcmp(data,HR_STABLE_FX HR_FAST_FX,size)) return "fast";
    return NULL;
}
#endif
