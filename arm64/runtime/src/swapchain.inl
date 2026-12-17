
#include <unistd.h>
namespace {
// The Android activity owns the SDL window. Guest HWNDs never cross the ABI.
void *sdl_window;
void (*pump_events)();
// Android can detach the Surface while the game is still rendering.
// Wait without the guest lock so the event thread can handle resume/quit.
static pthread_mutex_t present_lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t present_ready=PTHREAD_COND_INITIALIZER;
static bool paused_surface=false;
extern "C" void hr_suspend_surface(int paused) {
    pthread_mutex_lock(&present_lock);
    paused_surface=paused!=0;
    if (!paused_surface) pthread_cond_broadcast(&present_ready);
    pthread_mutex_unlock(&present_lock);
}
struct SwapDesc32 {
    DXGI_MODE_DESC mode;
    DXGI_SAMPLE_DESC samples;
    uint32_t usage, count, hwnd, windowed, effect, flags;
};
static_assert(sizeof(SwapDesc32) == 60 && offsetof(SwapDesc32, hwnd) == 44);
extern "C" int hr_level_controls(void);
extern "C" int hr_scene_warming(void);
extern "C" uint64_t hr_inflate_bytes(void);
#include "frame_clock.inl"
#include "work_hint.inl"
struct Swap {
    void_com_object base;
    IDXGISwapChain *native;
    void_com_object *parent;
    Device *owner;
    uint32_t hwnd;
    uint64_t deadline = 0;
    int menu_pointer_rect[4]{};
    FrameClock clock{};
    WorkHint hint{};
};
Swap *swap_object() { return static_cast<Swap *>(void_com_host(THIS_)); }

void destroy_swap(void_com_object *base) {
    auto *s = reinterpret_cast<Swap *>(base);
    s->native->Release();
    void_com_release(&s->owner->base);
    void_com_release(s->parent);
    delete s;
}

COM_METHOD(Swap, QueryInterface, 3) {
    if (!void_vm_writable(ARG(2), 4)) return E_POINTER;
    MEM32(ARG(2)) = 0;
    uint32_t iid = ARG(1);
    if (!void_vm_readable(iid, 16)) return E_POINTER;
    if (!matches_iid(iid, __uuidof(IUnknown)) && !matches_iid(iid, __uuidof(IDXGIObject))
        && !matches_iid(iid, __uuidof(IDXGIDeviceSubObject))
        && !matches_iid(iid, __uuidof(IDXGISwapChain))) return E_NOINTERFACE;
    void_com_addref(&swap_object()->base);
    MEM32(ARG(2)) = THIS_;
    return S_OK;
}
COM_METHOD(Swap, GetDevice, 3) {
    auto *s = swap_object();
    if (!void_vm_writable(ARG(2), 4)) return E_POINTER;
    MEM32(ARG(2)) = 0;
    if (!void_vm_readable(ARG(1), 16)) return E_POINTER;
    if (!matches_iid(ARG(1), __uuidof(ID3D11Device)) && !matches_iid(ARG(1), __uuidof(IUnknown))) return E_NOINTERFACE;
    void_com_addref(&s->owner->base);
    MEM32(ARG(2)) = s->owner->base.guest;
    return S_OK;
}
COM_METHOD(Swap, GetParent, 3) {
    return hr_dxgi_query(swap_object()->parent, ARG(1), ARG(2));
}
uint64_t now_ns() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return uint64_t(ts.tv_sec) * 1000000000ull + ts.tv_nsec;
}

// Android uses CLOCK_MONOTONIC. DXVK's Windows timer-based limiter stalls
// its submission thread on this backend. Pace only the presenting thread.
static void pace_window(uint64_t &deadline, unsigned fps) {
    if (!fps) return;
    const uint64_t period=1000000000ull/fps;
    const uint64_t now=now_ns();
    if (deadline<=now || deadline-now>period) {
        deadline=next_frame_deadline(deadline,now,period);
        return;
    }
    const timespec target{static_cast<time_t>(deadline/1000000000ull),
                          static_cast<long>(deadline%1000000000ull)};
    while(clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&target,nullptr)==EINTR) {}
    deadline+=period;
}

static void update_menu_pointer_rect(Swap *swap) {
    int rect[4];
    uint32_t guest_window = void_vm_readable(0xc91394, 4) ? MEM32(0xc91394) : 0;
    if (!hr_window_client_rect(guest_window ? guest_window : swap->hwnd, rect)
            || !memcmp(swap->menu_pointer_rect, rect, sizeof rect)) return;
    memcpy(swap->menu_pointer_rect, rect, sizeof rect);
    hr_set_menu_pointer_rect(rect[0], rect[1], rect[2], rect[3]);
}

COM_METHOD(Swap, Present, 3) {
    static uint64_t last_end;
    uint64_t t0 = now_ns();
    uint64_t gap = last_end ? t0 - last_end : 0;
    if (pump_events) pump_events();
    hr_scene_frame();
    uint64_t t1 = now_ns();
    // Only the owning guest thread can access ARG(), the COM table or registers.
    // Pin the native object while other guest threads run during GPU waits.
    static const unsigned limit = []() -> unsigned {
        const char *s = getenv("HR_FRAME_LIMIT");
        int fps = s ? atoi(s) : 0;
        return fps>=30 && fps<=120 ? fps : 0;
    }();
    Swap *swap = swap_object();
    update_menu_pointer_rect(swap);
    void_com_addref(&swap->base);
    uint64_t deadline=swap->deadline;
    IDXGISwapChain *chain = swap->native;
    const UINT interval = ARG(1), flags = ARG(2);

    const auto frame = frame_counters;
    frame_counters = {};
    const MapStats ms = map_stats;
    const auto cb=direct_cb, ring=direct_ring;
    const auto capacity=ring_capacity, written=ring_written;
    direct_cb=direct_ring=0;
    ring_capacity=ring_written=0;
    const int scene=hr_level_controls();
    const bool game=scene==33;
    // The loading worker and the progress screen share the guest machine.
    // Yield to the worker while it streams. The movie has a separate surface
    // and decoder clock. Resume full cadence for the scene warmup.
    const bool streaming=scene==20 && MEM32(0xcb7990)==12 && !MEM8(0xcb795c);
    // Give the archive and script worker more uninterrupted time. Only
    // the progress indicator uses this cadence, never gameplay or movies.
    const unsigned cap=streaming && (!limit || limit>24) ? 24u : limit;
    const bool warming=hr_scene_warming();
    if (!cap) deadline=0;
    map_stats = {};
    void_blocking_begin();
    pthread_mutex_lock(&present_lock);
    while (paused_surface) pthread_cond_wait(&present_ready,&present_lock);
    pthread_mutex_unlock(&present_lock);
    HRESULT hr = chain->Present(interval, flags);
    if (FAILED(hr)) {
        pthread_mutex_lock(&present_lock);
        bool interrupted=paused_surface;
        while (paused_surface) pthread_cond_wait(&present_ready,&present_lock);
        pthread_mutex_unlock(&present_lock);
        if (interrupted) hr=chain->Present(interval,flags);
    }
    uint64_t returned = now_ns();
    if (SUCCEEDED(hr) && !(flags & DXGI_PRESENT_TEST)) pace_window(deadline, cap);
    uint64_t paced=now_ns();
    void_blocking_end();
    swap->deadline=deadline;
    uint64_t t2 = now_ns();
    if (!(flags & DXGI_PRESENT_TEST))
        swap->clock.add(game && SUCCEEDED(hr),returned,t1-t0+gap,returned-t1,paced-returned,t2-paced,limit);
    swap->hint.add((game || warming) && SUCCEEDED(hr) && !(flags & DXGI_PRESENT_TEST),limit,t1-t0+gap);
    // Keep reporting genuine frame time from control activation. Report
    // post-entry streaming separately to identify cold resource stalls.
    static uint64_t readBase, inflateBase, pendingPeak, loadPeak;
    static unsigned playFrames;
    if (!game) {
        playFrames=0;
        pendingPeak=loadPeak=0;
        readBase=void_perf_calls(VOID_PERF_FILE_READ);
        inflateBase=hr_inflate_bytes();
    } else {
        const unsigned queued=MEM32(0x19634F4);
        if (queued>pendingPeak) pendingPeak=queued;
        const unsigned outstanding=MEM32(0x173A638);
        if (outstanding>loadPeak) loadPeak=outstanding;
        if (++playFrames<=10 || playFrames%120==0) {
            uint64_t reads=void_perf_calls(VOID_PERF_FILE_READ), bytes=hr_inflate_bytes();
            if (reads>readBase || bytes>inflateBase || pendingPeak || loadPeak || playFrames<=120)
                void_log("[stream] frame %u reads %llu inflate %.2f MiB peak textures %llu quality %d pending %llu resident %.1f MiB",
                    playFrames,(unsigned long long)(reads-readBase),(bytes-inflateBase)/1048576.,
                    (unsigned long long)pendingPeak,(int)MEM32(0xCA823C),
                    (unsigned long long)loadPeak,MEM32(0x173A654)/1048576.);
            readBase=reads; inflateBase=bytes; pendingPeak=loadPeak=0;
        }
    }
    void_com_release(&swap->base);
    last_end = t2;
    static uint32_t slow_dumps;
    if (t2 - t1 > 500000000ull && slow_dumps < 3) {
        struct BtState { void *frames[24]; int n; } state{};
        _Unwind_Backtrace([](_Unwind_Context *ctx, void *arg) -> _Unwind_Reason_Code {
            auto *s = static_cast<BtState *>(arg);
            if (s->n < 24) s->frames[s->n++] = reinterpret_cast<void *>(_Unwind_GetIP(ctx));
            return s->n < 24 ? _URC_NO_REASON : _URC_END_OF_STACK;
        }, &state);
        for (int i = 0; i < state.n; ++i) {
            Dl_info info{};
            dladdr(state.frames[i], &info);
            void_log("[present] stack %d: %s + %llx (%s)", i,
                info.dli_fname ? info.dli_fname : "?",
                (unsigned long long)((uintptr_t)state.frames[i] - (uintptr_t)info.dli_fbase),
                info.dli_sname ? info.dli_sname : "?");
        }
        ++slow_dumps;
    }
    static uint32_t presents;
    if (presents < 30 || presents%120==0 || FAILED(hr))
        void_log("[present] #%u result %08x gap %llu ms pump %llu ms native %llu ms pace %llu ms reacquire %llu ms sync %u flags %x draws %u uploads %u maps %u clears %u begin %u end %u flush %u getbuffers %u copies %u omsets %u vpsets %u",
            presents, (unsigned)hr, (unsigned long long)(gap / 1000000),
            (unsigned long long)((t1 - t0) / 1000000), (unsigned long long)((returned - t1) / 1000000),
            (unsigned long long)((paced-returned)/1000000), (unsigned long long)((t2 - paced) / 1000000), interval, flags,
            frame.draws, frame.uploads, frame.maps, frame.clears, frame.begins, frame.ends, frame.flushes,
            frame.getbuffers, frame.copies, frame.omsets, frame.vpsets);
    if (presents < 30 || presents%120==0)
        void_log("[mapstats] discard %u noov %u other %u bytes %llu map %llu unmap %llu copy %llu alloc %llu us",
            ms.discard, ms.nooverwrite, ms.other, (unsigned long long)ms.bytes,
            (unsigned long long)(ms.ns_map/1000), (unsigned long long)(ms.ns_unmap/1000),
            (unsigned long long)(ms.ns_copy/1000), (unsigned long long)(ms.ns_alloc/1000));
    if (presents%120==0 && (cb || ring))
        void_log("[direct] cb %u ring %u capacity %llu written %llu",cb,ring,
            (unsigned long long)capacity,(unsigned long long)written);
    if (presents%120==0 && ms.noovBytes)
        void_log("[vbstream] requested %llu shadow %llu written %llu resident %llu",
            (unsigned long long)ms.noovBytes,(unsigned long long)ms.noovSeeded,
            (unsigned long long)ms.noovCommitted,(unsigned long long)stream_resident);
    ++presents;
    sample_maps=presents<30 || presents%120==0;
    return hr;
}
COM_METHOD(Swap, GetBuffer, 4) {
    ++frame_counters.getbuffers;
    static uint32_t gb_logs;
    if (gb_logs < 4) void_log("[getbuffer] #%u index %u out %08x", gb_logs, ARG(1), ARG(3));
    ++gb_logs;
    auto *s = swap_object();
    if (!void_vm_writable(ARG(3), 4)) return E_POINTER;
    MEM32(ARG(3)) = 0;
    if (!void_vm_readable(ARG(2), 16)) return E_POINTER;
    if (!matches_iid(ARG(2), __uuidof(ID3D11Texture2D))
        && !matches_iid(ARG(2), __uuidof(ID3D11Resource))
        && !matches_iid(ARG(2), __uuidof(IUnknown))) return E_NOINTERFACE;
    ID3D11Texture2D *buffer = nullptr;
    HRESULT hr = s->native->GetBuffer(ARG(1), __uuidof(ID3D11Texture2D), reinterpret_cast<void **>(&buffer));
    if (SUCCEEDED(hr) && buffer) {
        MEM32(ARG(3)) = wrap_child(s->owner, buffer, texture_class);
        if (gb_logs <= 4) void_log("[backbuffer] texture %08x", MEM32(ARG(3)));
    }
    return hr;
}
COM_METHOD(Swap, GetDesc, 2) {
    if (!void_vm_writable(ARG(1), sizeof(SwapDesc32))) return E_POINTER;
    auto *s = swap_object();
    DXGI_SWAP_CHAIN_DESC d{};
    HRESULT hr = s->native->GetDesc(&d);
    if (FAILED(hr)) return hr;
    SwapDesc32 out{d.BufferDesc,d.SampleDesc,d.BufferUsage,d.BufferCount,s->hwnd,
                   uint32_t(d.Windowed),uint32_t(d.SwapEffect),d.Flags};
    memcpy(GPTR(ARG(1)), &out, sizeof out);
    return hr;
}
static void update_input_size(IDXGISwapChain *chain) {
    DXGI_SWAP_CHAIN_DESC desc{};
    if (SUCCEEDED(chain->GetDesc(&desc)) && desc.BufferDesc.Width && desc.BufferDesc.Height)
        void_input_set_screen_size(int(desc.BufferDesc.Width), int(desc.BufferDesc.Height));
}
COM_METHOD(Swap, ResizeBuffers, 6) {
    auto *chain = swap_object()->native;
    HRESULT hr = chain->ResizeBuffers(ARG(1), ARG(2), ARG(3), DXGI_FORMAT(ARG(4)), ARG(5));
    if (SUCCEEDED(hr)) update_input_size(chain);
    return hr;
}
COM_METHOD(Swap, ResizeTarget, 2) {
    if (!void_vm_readable(ARG(1), sizeof(DXGI_MODE_DESC))) return E_POINTER;
    DXGI_MODE_DESC mode{};
    memcpy(&mode, GPTR(ARG(1)), sizeof mode);
    auto *chain = swap_object()->native;
    HRESULT hr = chain->ResizeBuffers(0, mode.Width, mode.Height, DXGI_FORMAT_UNKNOWN, 0);
    if (SUCCEEDED(hr)) update_input_size(chain);
    return hr;
}
COM_METHOD(Swap, SetFullscreenState, 3) {
    return ARG(1) ? DXGI_ERROR_NOT_CURRENTLY_AVAILABLE : S_OK;
}
COM_METHOD(Swap, GetFullscreenState, 3) {
    if (!void_vm_writable(ARG(1), 4) || (ARG(2) && !void_vm_writable(ARG(2), 4))) return E_POINTER;
    MEM32(ARG(1)) = 0;
    if (ARG(2)) MEM32(ARG(2)) = 0;
    return S_OK;
}
COM_METHOD(Swap, GetContainingOutput, 2) {
    if (!void_vm_writable(ARG(1), 4)) return E_POINTER;
    MEM32(ARG(1)) = 0;
    return DXGI_ERROR_UNSUPPORTED;
}
COM_METHOD(Swap, GetFrameStatistics, 2) { return DXGI_ERROR_UNSUPPORTED; }
COM_METHOD(Swap, GetLastPresentCount, 2) {
    if (!void_vm_writable(ARG(1), 4)) return E_POINTER;
    UINT count = 0;
    HRESULT hr = swap_object()->native->GetLastPresentCount(&count);
    if (SUCCEEDED(hr)) MEM32(ARG(1)) = count;
    return hr;
}
COM_METHOD(Swap, SetPrivateData, 4) { return E_NOTIMPL; }
COM_METHOD(Swap, SetPrivateDataInterface, 3) { return E_NOTIMPL; }
COM_METHOD(Swap, GetPrivateData, 4) { return DXGI_ERROR_NOT_FOUND; }
const void_fn swap_methods[] = {
    Swap_QueryInterface, D3d11_AddRef, D3d11_Release,
    Swap_SetPrivateData, Swap_SetPrivateDataInterface, Swap_GetPrivateData,
    Swap_GetParent, Swap_GetDevice, Swap_Present, Swap_GetBuffer,
    Swap_SetFullscreenState, Swap_GetFullscreenState, Swap_GetDesc,
    Swap_ResizeBuffers, Swap_ResizeTarget, Swap_GetContainingOutput,
    Swap_GetFrameStatistics, Swap_GetLastPresentCount
};
void_com_class swap_class{"IDXGISwapChain", 18, swap_methods, 0};
}

extern "C" void hr_set_window(void *window, void (*pump)()) {
    sdl_window = window;
    pump_events = pump;
    const char* rw=getenv("HR_RENDER_WIDTH");
    const char* rh=getenv("HR_RENDER_HEIGHT");
    if (rw && rh && atoi(rw)>=1024 && atoi(rw)<=8192 && atoi(rh)>=600 && atoi(rh)<=8192)
        void_input_set_screen_size(atoi(rw),atoi(rh));
}
extern "C" HRESULT hr_create_swap(void_com_object *parent, IDXGIFactory1 *factory,
                                  uint32_t dev, uint32_t desc, uint32_t out) {
    if (!void_vm_writable(out, 4)) return E_POINTER;
    MEM32(out) = 0;
    if (!dev || !void_vm_readable(desc, sizeof(SwapDesc32))) return E_INVALIDARG;
    auto *owner = static_cast<Device *>(void_com_host(dev));
    if (owner->base.cls != &device_class || !sdl_window) return DXGI_ERROR_INVALID_CALL;
    SwapDesc32 g{};
    memcpy(&g, GPTR(desc), sizeof g);
    if (!g.hwnd) return DXGI_ERROR_INVALID_CALL;
    DXGI_SWAP_CHAIN_DESC d{};
    d.BufferDesc = g.mode;
    const char *height = getenv("HR_RENDER_HEIGHT");
    const char *width = getenv("HR_RENDER_WIDTH");
    if (height && width && atoi(width)>=1024 && atoi(width)<=8192 && atoi(height)>=600 && atoi(height)<=8192) {
        d.BufferDesc.Height = atoi(height);
        d.BufferDesc.Width = atoi(width);
    }
    void_log("[scale] swapchain %ux%u requested %ux%u",d.BufferDesc.Width,d.BufferDesc.Height,g.mode.Width,g.mode.Height);
    d.SampleDesc = g.samples;
    d.BufferUsage = g.usage;
    d.BufferCount = g.count;
    d.OutputWindow = reinterpret_cast<HWND>(sdl_window);
    d.Windowed = TRUE;
    d.SwapEffect = DXGI_SWAP_EFFECT(g.effect);
    d.Flags = g.flags & ~DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    IDXGISwapChain *native = nullptr;
    void_native_worker_affinity_begin();
    HRESULT hr = factory->CreateSwapChain(owner->native, &d, &native);
    void_native_worker_affinity_end();
    if (FAILED(hr)) return hr;
    update_input_size(native);
    auto *s = new Swap{{}, native, parent, owner, g.hwnd};
    s->base.destroy = destroy_swap;
    void_com_addref(parent);
    void_com_addref(&owner->base);
    MEM32(out) = void_com_wrap(&s->base, &swap_class, 0);
    return hr;
}
