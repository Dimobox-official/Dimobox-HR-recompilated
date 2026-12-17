#include "host.h"
#include <pthread.h>
#include <stdlib.h>
#include "display_profiles.h"
#include "level_lighting.h"

/* The CRT constructs callback objects before platform startup. Keep their
 * subscriptions local until an event provider exists. No simulated callbacks,
 * Steam session, account, ownership result or initialization is provided. */
typedef struct Subscription {
    uint32_t object, event;
    struct Subscription *next;
} Subscription;
static pthread_mutex_t registry_lock = PTHREAD_MUTEX_INITIALIZER;
static Subscription *subscriptions;

CDECL_EXPORT("steam_api.dll", SteamAPI_RegisterCallback)
{
    uint32_t obj=ARG(0), event=ARG(1);
    if (!obj || !void_vm_writable(obj,12)) {
        void_lift_trap(g_cur_func,"invalid callback object");
        return 0;
    }
    pthread_mutex_lock(&registry_lock);
    Subscription *cur=subscriptions;
    while (cur && cur->object!=obj) cur=cur->next;
    if (!cur) {
        cur=calloc(1,sizeof(*cur));
        if (!cur) {
            pthread_mutex_unlock(&registry_lock);
            void_lift_trap(g_cur_func,"callback allocation failed");
            return 0;
        }
        cur->next=subscriptions;
        subscriptions=cur;
        cur->object=obj;
    }
    cur->event=event;
    MEM32(obj+8)=event;
    MEM8(obj+4)|=1;
    pthread_mutex_unlock(&registry_lock);
    void_log("[startup] stored callback subscription %u",event);
    return 0;
}

CDECL_EXPORT("steam_api.dll", SteamAPI_UnregisterCallback)
{
    uint32_t obj=ARG(0);
    if (!obj || !void_vm_writable(obj,12)) return 0;
    pthread_mutex_lock(&registry_lock);
    Subscription **link=&subscriptions;
    while (*link && (*link)->object!=obj) link=&(*link)->next;
    if (*link) {
        Subscription *item=*link;
        *link=item->next;
        free(item);
        MEM8(obj+4)&=~1u;
    }
    pthread_mutex_unlock(&registry_lock);
    return 0;
}
/* Apply the launcher's own config during CVar registration, before autoexec.
 * Leave custom configs and the PC version's defaults alone. */
uint32_t hr_platform_default(void)
{
    char path[2048];
    const char *root=void_data_dir();
    const char setting[]="s_use_steam 0\r\n";
    char buf[sizeof setting + sizeof(HR_STABLE_FX HR_FAST_FX HR_SMOOTH_FX HR_LAMP_BIND)];
    if (!root || !*root) return 0x00BB0284u;
    int n=snprintf(path,sizeof path,"%s/Overlay/autoexec.cfg",root);
    if (n<0 || (size_t)n>=sizeof path) return 0x00BB0284u;
    FILE *f=fopen(path,"rb");
    if (!f) return 0x00BB0284u;
    size_t count=fread(buf,1,sizeof buf,f);
    size_t base=sizeof setting-1;
    const char *profile=NULL;
    if (!ferror(f) && feof(f) && count>=base && !memcmp(buf,setting,base))
        profile=hr_display_profile(buf+base,count-base);
    int offline=profile!=NULL;
    hr_fast_geometry=profile && (!strcmp(profile,"fast") || !strcmp(profile,"smooth60"));
    if (profile) void_log("[startup] launcher graphics profile %s",profile);
    fclose(f);
    void_log("[startup] s_use_steam default %d",!offline);
    return offline ? 0x00BB02D4u : 0x00BB0284u;
}

// Only these observers run under the guest register lock. UI reads a snapshot.
enum {
    HR_SCENE_LOADING = 16, HR_SCENE_LEVEL_READY = 32, HR_SCENE_LOADER_FINISHED = 64
};
static int hr_area, hr_visible, hr_previous=-1;
static uint64_t load_started_ns, load_reads, load_maps;

extern void hr_load_io(int);
extern uint64_t hr_inflate_bytes(void), hr_inflate_calls(void), hr_inflate_fallbacks(void);
static uint64_t start_bytes, start_calls, start_fallbacks, controls_start;
static unsigned last_phase, load_frames;
static int skip_loading;

void hr_skip_loading_movie(void) {
    // UI thread only posts the request. The translated thread owns the timer.
    if (__atomic_load_n(&hr_visible,__ATOMIC_ACQUIRE) & HR_SCENE_LOADING)
        __atomic_store_n(&skip_loading,1,__ATOMIC_RELEASE);
}
static void start_level_load(void)
{
    if (load_started_ns) return;
    load_started_ns = void_perf_now_ns();
    load_reads = void_perf_calls(VOID_PERF_FILE_READ);
    load_maps = void_perf_calls(VOID_PERF_FILE_MAP);
    last_phase = load_frames = 0;
    hr_warming_scene=0;
    __atomic_store_n(&skip_loading,0,__ATOMIC_RELEASE);
    controls_start = load_started_ns;
    start_bytes = hr_inflate_bytes();
    start_calls = hr_inflate_calls();
    start_fallbacks = hr_inflate_fallbacks();
    hr_load_io(1);
    void_log("[load] started");
}
static char hr_movie[96];
static pthread_mutex_t movie_lock=PTHREAD_MUTEX_INITIALIZER;
void hr_scene_event(unsigned type,unsigned arg)
{
    if(type==2){
        char path[96]={0};
        for(unsigned i=0;i<sizeof(path)-1 && arg && void_vm_readable(arg+i,1);++i){
            unsigned c=MEM8(arg+i);
            if(!c)break;
            if(c<32 || c>126){path[0]=0;break;}
            path[i]=(char)c;
        }
        start_level_load();
        __atomic_store_n(&hr_visible, HR_SCENE_LOADING, __ATOMIC_RELEASE);
        hr_previous = HR_SCENE_LOADING;
        void_log("[scene] loading video %s",path);
        pthread_mutex_lock(&movie_lock);
        memcpy(hr_movie,path,sizeof path);
        pthread_mutex_unlock(&movie_lock);
    }else{
        hr_area=type==3 || type==4;
        void_log("[scene] callback %u area %d",type,hr_area);
    }
}
int hr_take_movie(char *out){
    pthread_mutex_lock(&movie_lock);
    memcpy(out,hr_movie,96);
    hr_movie[0]=0;
    pthread_mutex_unlock(&movie_lock);
    return out[0]!=0;
}
void hr_scene_frame(void){
    // QMenu.SetInMainMenu, QSystem.IsPaused, QMenu.SetWaitingForAnyKeyDown.
    if(!void_vm_readable(0xcb7c90,1) || !void_vm_readable(0xc913e8,4))return;
    int menu=MEM8(0xcb7c90), paused=MEM32(0xc913e8)!=0, waiting=MEM8(0xcb7c60);
    if(menu)hr_area=0;
    int loading_screen = MEM32(0xcb798c) != 0;
    // Loading a save can leave the menu without requesting a campaign movie.
    if (!menu && hr_previous >= 0 &&
            (loading_screen || ((hr_previous & 8) && paused && !hr_area)))
        start_level_load();
    int level_ready = hr_area && !menu && !loading_screen;
    if (load_started_ns && loading_screen) {
        unsigned phase = MEM32(0xcb7990);
        if (++load_frames % 120 == 0 && void_vm_readable(0x173a630,12))
            void_log("[load] tick %u at %llu ms, queue %u %u %u, reads %llu, inflated %.1f MiB",
                load_frames, (unsigned long long)((void_perf_now_ns() - load_started_ns) / 1000000),
                MEM32(0x173a630),MEM32(0x173a634),MEM32(0x173a638),
                (unsigned long long)(void_perf_calls(VOID_PERF_FILE_READ) - load_reads),
                (hr_inflate_bytes()-start_bytes)/1048576.);
        if (phase != last_phase && phase > 0 && phase <= 12) {
            last_phase = phase;
            void_log("[load] phase %u at %llu ms, reads %llu, inflated %.1f MiB", phase,
                (unsigned long long)((void_perf_now_ns() - load_started_ns) / 1000000),
                (unsigned long long)(void_perf_calls(VOID_PERF_FILE_READ) - load_reads),
                (hr_inflate_bytes() - start_bytes) / 1048576.);
        }
    }
    if (load_started_ns && level_ready) {
        hr_load_io(0);
        void_log("[inflate] %.1f MiB, %llu calls, %llu delegated",
            (hr_inflate_bytes() - start_bytes) / 1048576.,
            (unsigned long long)(hr_inflate_calls() - start_calls),
            (unsigned long long)(hr_inflate_fallbacks() - start_fallbacks));
        void_log("[load] ready after %llu ms, file reads %llu, maps %llu",
            (unsigned long long)((void_perf_now_ns() - load_started_ns) / 1000000),
            (unsigned long long)(void_perf_calls(VOID_PERF_FILE_READ) - load_reads),
            (unsigned long long)(void_perf_calls(VOID_PERF_FILE_MAP) - load_maps));
        load_started_ns = 0;
    } else if (load_started_ns && menu && !loading_screen && hr_previous >= 0
            && !(hr_previous & 8)) {
        void_log("[load] returned to menu before level ready");
        load_started_ns = 0;
    }
    int visible = level_ready && !paused && !waiting;
    if (visible && controls_start) {
        void_log("[load] controls after %llu ms",
            (unsigned long long)((void_perf_now_ns() - controls_start) / 1000000));
        controls_start = 0;
    } else if (menu && !load_started_ns) controls_start = 0;
    // The loading worker reaches its final phase before the script enters the world.
    int loader_finished = load_started_ns && !menu && loading_screen
        && MEM32(0xcb7990) == 12 && MEM8(0xcb795c);
    unsigned load_type=loading_screen ? MEM32(0xcb798c) : 0;
    const int warmup = loader_finished && (load_type==1 || load_type==2 || load_type==5)
        && MEM32(0xcb7960)==3 && !MEM32(0x173a630);
    if (warmup && __atomic_load_n(&skip_loading,__ATOMIC_ACQUIRE)) {
        // Once the worker and queue finish, preserve warmup callbacks and
        // the original >1 to <=1 transition at 8898AA. Never force readiness.
        uint32_t timer=MEM32(0xcb7994);
        if (timer>0x3f933333u && timer<=0x40000000u) {
            MEM32(0xcb7994)=0x3f933333u; // 1.15 seconds
            void_log("[load] shortened skipped movie hold with empty resource queue");
        }
    }
    int snapshot = visible | (waiting << 1) | (paused << 2) | (menu << 3)
        | (load_started_ns ? HR_SCENE_LOADING : 0)
        | (level_ready ? HR_SCENE_LEVEL_READY : 0)
        | (loader_finished ? HR_SCENE_LOADER_FINISHED : 0);
    const int render_level = hr_render_scene(level_ready,load_started_ns!=0,menu,warmup);
    hr_lighting_frame(render_level,snapshot!=hr_previous);
    if(snapshot!=hr_previous){
        hr_previous=snapshot;
        if (void_vm_readable(0xcb7db0,16) && void_vm_readable(0xcab2b4,4))
            void_log("[scale] display %ux%u scale %u scene %ux%u",
                    MEM32(0xcb7db8),MEM32(0xcb7dbc),MEM32(0xcab2b4),MEM32(0xcb7db0),MEM32(0xcb7db4));
        if (menu && void_vm_readable(0xcb33c4,4))
            void_log("[menu] d_auto_start_menu=%u",MEM32(0xcb33c4));
        void_log("[scene] controls %d menu %d paused %d waiting %d",visible,menu,paused,waiting);
        __atomic_store_n(&hr_visible,snapshot,__ATOMIC_RELEASE);
    }
}
int hr_level_controls(void){return __atomic_load_n(&hr_visible,__ATOMIC_ACQUIRE);}
int hr_scene_warming(void){return hr_warming_scene;}
