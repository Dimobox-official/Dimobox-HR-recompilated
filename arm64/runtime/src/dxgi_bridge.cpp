#include <dxgi.h>
#include <dlfcn.h>
#include <unistd.h>

#undef THIS_
extern "C" {
#include "com.h"
// Native driver and DXVK workers should inherit Android's original CPU
// selection, not the narrower affinity used to run translated game code.
void void_native_worker_affinity_begin(void);
void void_native_worker_affinity_end(void);
IUnknown *hr_get_device(uint32_t);
}

namespace {

struct DxgiObject {
    void_com_object base;
    IUnknown *native;
    DxgiObject *parent;
    DxgiObject *first_adapter;
    DxgiObject *next_adapter;
    uint32_t associated_window;
};

struct AdapterDesc32 {
    uint16_t description[128];
    uint32_t vendor_id, device_id, subsystem_id, revision;
    uint32_t dedicated_video_memory, dedicated_system_memory, shared_system_memory;
    LUID luid;
    uint32_t flags;
};

static_assert(sizeof(WCHAR) == 4 && sizeof(GUID) == 16);
static_assert(sizeof(AdapterDesc32) == 296 && offsetof(AdapterDesc32, flags) == 292);

extern void_com_class factory_class, adapter_class, output_class;
using CreateFactory = decltype(&CreateDXGIFactory1);
pthread_once_t dxgi_once = PTHREAD_ONCE_INIT;
CreateFactory create_factory;

void load_dxgi()
{
    void *library = dlopen("libdxvk_dxgi.so", RTLD_LOCAL | RTLD_NOW);
    if (library) create_factory = reinterpret_cast<CreateFactory>(dlsym(library, "CreateDXGIFactory1"));
    if (!create_factory) {
        const char *error = dlerror();
        void_log("[dxgi] DXVK factory unavailable: %s", error ? error : "symbol unavailable");
    }
}

DxgiObject *this_object()
{
    return static_cast<DxgiObject *>(void_com_host(THIS_));
}

bool match(const GUID &a, const GUID &b)
{
    return memcmp(&a, &b, sizeof a) == 0;
}

bool supports_factory(const GUID &iid)
{
    return match(iid, __uuidof(IUnknown)) || match(iid, __uuidof(IDXGIObject))
        || match(iid, __uuidof(IDXGIFactory)) || match(iid, __uuidof(IDXGIFactory1));
}

bool supports_adapter(const GUID &iid)
{
    return match(iid, __uuidof(IUnknown)) || match(iid, __uuidof(IDXGIObject))
        || match(iid, __uuidof(IDXGIAdapter)) || match(iid, __uuidof(IDXGIAdapter1));
}

bool read_iid(uint32_t address, GUID &iid)
{
    if (!void_vm_readable(address, sizeof iid)) return false;
    memcpy(&iid, GPTR(address), sizeof iid);
    return true;
}

void destroy(void_com_object *base)
{
    auto *object = reinterpret_cast<DxgiObject *>(base);
    auto *parent = object->parent;
    if (parent) {
        DxgiObject **slot = &parent->first_adapter;
        while (*slot && *slot != object) slot = &(*slot)->next_adapter;
        if (*slot) *slot = object->next_adapter;
    }
    object->native->Release();
    delete object;
    if (parent) void_com_release(&parent->base);
}

DxgiObject *wrap(IUnknown *native, void_com_class &cls, DxgiObject *parent = nullptr)
{
    auto *object = new DxgiObject{};
    object->native = native;
    object->base.destroy = destroy;
    void_com_wrap(&object->base, &cls, 0);
    if (parent) {
        void_com_addref(&parent->base);
        object->parent = parent;
        object->next_adapter = parent->first_adapter;
        parent->first_adapter = object;
    }
    return object;
}

HRESULT query(DxgiObject *object, uint32_t iid_address, uint32_t out)
{
    if (!void_vm_writable(out, 4)) return E_POINTER;
    MEM32(out) = 0;
    GUID iid;
    if (!read_iid(iid_address, iid)) return E_POINTER;
    if (!object || !(object->base.cls == &factory_class ? supports_factory(iid) :
        object->base.cls == &adapter_class ? supports_adapter(iid) :
        match(iid, __uuidof(IUnknown)) || match(iid, __uuidof(IDXGIObject)) || match(iid, __uuidof(IDXGIOutput))))
        return E_NOINTERFACE;
    void_com_addref(&object->base);
    MEM32(out) = object->base.guest;
    return S_OK;
}

COM_METHOD(Dxgi, QueryInterface, 3) { return query(this_object(), ARG(1), ARG(2)); }
COM_METHOD(Dxgi, AddRef, 1) { return void_com_addref(&this_object()->base); }
COM_METHOD(Dxgi, Release, 1) { return void_com_release(&this_object()->base); }
COM_METHOD(Dxgi, GetParent, 3) { return query(this_object()->parent, ARG(1), ARG(2)); }

COM_METHOD(Factory, EnumAdapters, 3)
{
    const uint32_t out = ARG(2);
    if (!void_vm_writable(out, 4)) return E_POINTER;
    MEM32(out) = 0;
    DxgiObject *factory = this_object();
    IDXGIAdapter1 *native = nullptr;
    HRESULT result = static_cast<IDXGIFactory1 *>(factory->native)->EnumAdapters1(ARG(1), &native);
    if (FAILED(result)) return result;
    for (DxgiObject *adapter = factory->first_adapter; adapter; adapter = adapter->next_adapter) {
        if (adapter->native == native) {
            native->Release();
            void_com_addref(&adapter->base);
            MEM32(out) = adapter->base.guest;
            return result;
        }
    }
    MEM32(out) = wrap(native, adapter_class, factory)->base.guest;
    return result;
}

COM_METHOD(Factory, IsCurrent, 1)
{
    return static_cast<IDXGIFactory1 *>(this_object()->native)->IsCurrent();
}

HRESULT get_description(uint32_t out, bool extended)
{
    const size_t size = extended ? sizeof(AdapterDesc32) : offsetof(AdapterDesc32, flags);
    if (!void_vm_writable(out, size)) return E_POINTER;
    DXGI_ADAPTER_DESC1 desc{};
    HRESULT result = static_cast<IDXGIAdapter1 *>(this_object()->native)->GetDesc1(&desc);
    void_log("[display] GetDesc1 result %08x vendor %04x device %04x vram %llu sys %llu shared %llu",
        (unsigned)result, desc.VendorId, desc.DeviceId,
        (unsigned long long)desc.DedicatedVideoMemory,
        (unsigned long long)desc.DedicatedSystemMemory,
        (unsigned long long)desc.SharedSystemMemory);
    if (FAILED(result)) return result;
    AdapterDesc32 guest{};
    // DXVK Native uses Android wchar_t; the guest ABI uses UTF-16.
    size_t units = 0;
    for (size_t i = 0; i < 128 && desc.Description[i] && units < 127; ++i) {
        uint32_t cp = static_cast<uint32_t>(desc.Description[i]);
        if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
        if (cp <= 0xFFFF) {
            guest.description[units++] = static_cast<uint16_t>(cp);
        } else {
            if (units >= 126) break;
            cp -= 0x10000;
            guest.description[units++] = static_cast<uint16_t>(0xD800 | (cp >> 10));
            guest.description[units++] = static_cast<uint16_t>(0xDC00 | (cp & 0x3FF));
        }
    }
    guest.vendor_id = desc.VendorId;
    guest.device_id = desc.DeviceId;
    guest.subsystem_id = desc.SubSysId;
    guest.revision = desc.Revision;
    guest.dedicated_video_memory = desc.DedicatedVideoMemory > UINT32_MAX ? UINT32_MAX : desc.DedicatedVideoMemory;
    guest.dedicated_system_memory = desc.DedicatedSystemMemory > UINT32_MAX ? UINT32_MAX : desc.DedicatedSystemMemory;
    guest.shared_system_memory = desc.SharedSystemMemory > UINT32_MAX ? UINT32_MAX : desc.SharedSystemMemory;
    if (!guest.shared_system_memory) {
        // All Vulkan heaps on this device are DEVICE_LOCAL, so DXVK reports
        // zero shared memory. The engine's adapter auto-selection (FUN_008b1080)
        // returns -1 unless shared memory is non-zero, as it always is on Windows.
        uint64_t ram = uint64_t(sysconf(_SC_PHYS_PAGES)) * uint64_t(sysconf(_SC_PAGESIZE));
        uint64_t shared = ram / 2;
        guest.shared_system_memory = shared > UINT32_MAX ? UINT32_MAX : uint32_t(shared);
    }
    guest.luid = desc.AdapterLuid;
    guest.flags = desc.Flags;
    memcpy(GPTR(out), &guest, size);
    return result;
}

COM_METHOD(Adapter, GetDesc, 2) { return get_description(ARG(1), false); }
COM_METHOD(Adapter, GetDesc1, 2) { return get_description(ARG(1), true); }

COM_METHOD(Dxgi, SetPrivateData, 4) { return E_NOTIMPL; }
COM_METHOD(Dxgi, SetPrivateDataInterface, 3) { return E_NOTIMPL; }
COM_METHOD(Dxgi, GetPrivateData, 4) { return DXGI_ERROR_NOT_FOUND; }
COM_METHOD(Factory, MakeWindowAssociation, 3) {
    if (ARG(2) & ~7u) return DXGI_ERROR_INVALID_CALL;
    this_object()->associated_window = ARG(1);
    return S_OK;
}
COM_METHOD(Factory, GetWindowAssociation, 2) {
    if (!void_vm_writable(ARG(1), 4)) return E_POINTER;
    MEM32(ARG(1)) = this_object()->associated_window;
    return S_OK;
}
extern "C" HRESULT hr_create_swap(void_com_object *, IDXGIFactory1 *, uint32_t, uint32_t, uint32_t);
COM_METHOD(Factory, CreateSwapChain, 4) {
    auto *f = this_object();
    return hr_create_swap(&f->base, static_cast<IDXGIFactory1 *>(f->native), ARG(1), ARG(2), ARG(3));
}
COM_TODO(Factory, CreateSoftwareAdapter)
COM_METHOD(Adapter, EnumOutputs, 3) {
    if (!void_vm_writable(ARG(2), 4)) return E_POINTER;
    MEM32(ARG(2)) = 0;
    // The guest user32 backend exposes one primary Android display.
    if (ARG(1)) return DXGI_ERROR_NOT_FOUND;
    auto *adapter = this_object();
    auto *output = adapter->first_adapter;
    if (output) {
        void_com_addref(&output->base);
    } else {
        IDXGIOutput *native = nullptr;
        HRESULT hr = static_cast<IDXGIAdapter1 *>(adapter->native)->EnumOutputs(0, &native);
        void_log("[display] EnumOutputs(0) result %08x",(unsigned)hr);
        if (FAILED(hr)) return hr;
        output = wrap(native, output_class, adapter);
    }
    MEM32(ARG(2)) = output->base.guest;
    return S_OK;
}
COM_METHOD(Adapter, CheckInterfaceSupport, 3) {
    GUID iid{};
    LARGE_INTEGER version{};
    if (!read_iid(ARG(1), iid) || (ARG(2) && !void_vm_writable(ARG(2), 8))) return E_POINTER;
    HRESULT hr = static_cast<IDXGIAdapter1 *>(this_object()->native)->CheckInterfaceSupport(iid, &version);
    if (SUCCEEDED(hr) && ARG(2)) memcpy(GPTR(ARG(2)), &version, 8);
    return hr;
}
IDXGIOutput *screen() { return static_cast<IDXGIOutput *>(this_object()->native); }
COM_METHOD(Output, GetDesc, 2) {
    uint32_t out = ARG(1);
    if (!void_vm_writable(out, 92)) return E_POINTER;
    DXGI_OUTPUT_DESC d{};
    HRESULT hr = screen()->GetDesc(&d);
    if (FAILED(hr)) return hr;
    memset(GPTR(out), 0, 92);
    for (unsigned i = 0; i < 31 && d.DeviceName[i]; ++i)
        MEM16(out + i*2) = d.DeviceName[i] <= 0xffff ? d.DeviceName[i] : 0xfffd;
    static_assert(sizeof(RECT) == 16);
    memcpy(GPTR(out+64), &d.DesktopCoordinates, 16);
    MEM32(out+80) = d.AttachedToDesktop;
    MEM32(out+84) = d.Rotation;
    MEM32(out+88) = 0x00070001u;
    return hr;
}
COM_METHOD(Output, GetDisplayModeList, 5) {
    static_assert(sizeof(DXGI_MODE_DESC) == 28);
    uint32_t count = ARG(3), modes = ARG(4);
    if (!void_vm_writable(count, 4)) return E_POINTER;
    UINT n = modes ? MEM32(count) : 0;
    if (modes && (n > 65536 || (n && !void_vm_writable(modes, n*28)))) return E_INVALIDARG;
    // The Android swapchain is always windowed. Offer its logical render
    // sizes independently of SDL's physical resolution and unknown refresh.
    if (ARG(1)==DXGI_FORMAT_R8G8B8A8_UNORM && ARG(2)==0) {
        // The engine picks its internal render resolution from this list (largest
        // offered). Tie it to HR_RENDER_HEIGHT so a lower setting actually reduces
        // GPU load instead of only shrinking the final backbuffer.
        const char *rh = getenv("HR_RENDER_HEIGHT");
        int h = rh ? atoi(rh) : 0;
        const char *rw = getenv("HR_RENDER_WIDTH");
        int w = rw ? atoi(rw) : 0;
        bool appMode = w>=1024 && w<=8192 && h>=600 && h<=8192;
        // sub_00A0D680 filters out widths below 1024. The application's
        // lower presets use sub_008B4DE0's integer scene-scale CVar instead.
        // This runs during mode enumeration, before targets are constructed.
        // Leave the game's own resolution settings alone for all other modes.
        const char *scaleText=getenv("HR_SCENE_SCALE");
        int scale=scaleText ? atoi(scaleText) : 0;
        if (appMode && scale>=40 && scale<=100 &&
                void_vm_writable(0xCAB2B4u,4) && MEM32(0xCAB2B4u)>=40 && MEM32(0xCAB2B4u)<=200) {
            MEM32(0xCAB2B4u)=unsigned(scale);
        }
        DXGI_MODE_DESC list[2]{};
        unsigned modes_count;
        if (appMode) {
            list[0].Width = unsigned(w);
            list[0].Height = unsigned(h);
            modes_count = 1;
        } else {
            list[0].Width = 1280; list[0].Height = 720;
            list[1].Width = 1920; list[1].Height = 1080;
            modes_count = 2;
        }
        for (unsigned i=0;i<modes_count;++i) {
            list[i].RefreshRate.Numerator=60;
            list[i].RefreshRate.Denominator=1;
            list[i].Format=DXGI_FORMAT_R8G8B8A8_UNORM;
            list[i].ScanlineOrdering=DXGI_MODE_SCANLINE_ORDER_PROGRESSIVE;
        }
        MEM32(count)=modes_count;
        if (modes && n<modes_count) return DXGI_ERROR_MORE_DATA;
        if (modes) memcpy(GPTR(modes),list,modes_count*28);
        void_log("[display] windowed modes count %u %ux%u (render height %d)",
            modes_count, list[0].Width, list[0].Height, h);
        return S_OK;
    }
    HRESULT hr = screen()->GetDisplayModeList(DXGI_FORMAT(ARG(1)), ARG(2), &n,
        modes ? static_cast<DXGI_MODE_DESC *>(GPTR(modes)) : nullptr);
    void_log("[display] native mode list format %u flags %u result %08x count %u",
        ARG(1), ARG(2), (unsigned)hr, n);
    MEM32(count) = n;
    return hr;
}
COM_METHOD(Output, FindClosestMatchingMode, 4) {
    if (!void_vm_readable(ARG(1), 28) || !void_vm_writable(ARG(2), 28)) return E_POINTER;
    DXGI_MODE_DESC desired{}, result{};
    memcpy(&desired, GPTR(ARG(1)), 28);
    IUnknown *dev = ARG(3) ? hr_get_device(ARG(3)) : nullptr;
    if (ARG(3) && !dev) return E_INVALIDARG;
    HRESULT hr = screen()->FindClosestMatchingMode(&desired, &result, dev);
    if (SUCCEEDED(hr)) memcpy(GPTR(ARG(2)), &result, 28);
    return hr;
}
COM_METHOD(Output, WaitForVBlank, 1) {
    static uint32_t waits;
    if (waits < 20) void_log("[vblank] wait #%u", waits);
    ++waits;
    HRESULT hr = screen()->WaitForVBlank();
    if (waits <= 20) void_log("[vblank] result %08x", (unsigned)hr);
    return hr;
}
COM_METHOD(Output, TakeOwnership, 3) { return DXGI_ERROR_UNSUPPORTED; }
COM_METHOD(Output, ReleaseOwnership, 1) { return 0; }
COM_METHOD(Output, Unsupported, 2) { return DXGI_ERROR_UNSUPPORTED; }
const void_fn output_methods[] = {
    Dxgi_QueryInterface, Dxgi_AddRef, Dxgi_Release,
    Dxgi_SetPrivateData, Dxgi_SetPrivateDataInterface, Dxgi_GetPrivateData, Dxgi_GetParent,
    Output_GetDesc, Output_GetDisplayModeList, Output_FindClosestMatchingMode,
    Output_WaitForVBlank, Output_TakeOwnership, Output_ReleaseOwnership,
    Output_Unsupported, Output_Unsupported, Output_Unsupported, Output_Unsupported,
    Output_Unsupported, Output_Unsupported
};
void_com_class output_class{"IDXGIOutput", 19, output_methods, 0};

const void_fn factory_methods[] = {
    Dxgi_QueryInterface, Dxgi_AddRef, Dxgi_Release,
    Dxgi_SetPrivateData, Dxgi_SetPrivateDataInterface, Dxgi_GetPrivateData, Dxgi_GetParent,
    Factory_EnumAdapters, Factory_MakeWindowAssociation, Factory_GetWindowAssociation,
    Factory_CreateSwapChain, Factory_CreateSoftwareAdapter, Factory_EnumAdapters, Factory_IsCurrent,
};
const void_fn adapter_methods[] = {
    Dxgi_QueryInterface, Dxgi_AddRef, Dxgi_Release,
    Dxgi_SetPrivateData, Dxgi_SetPrivateDataInterface, Dxgi_GetPrivateData, Dxgi_GetParent,
    Adapter_EnumOutputs, Adapter_GetDesc, Adapter_CheckInterfaceSupport, Adapter_GetDesc1,
};
void_com_class factory_class{"IDXGIFactory1", 14, factory_methods, 0};
void_com_class adapter_class{"IDXGIAdapter1", 11, adapter_methods, 0};

WINAPI_EXPORT("dxgi.dll", CreateDXGIFactory1, 2)
{
    uint32_t out = ARG(1);
    if (!void_vm_writable(out, 4)) return E_POINTER;
    MEM32(out) = 0;
    GUID iid;
    if (!read_iid(ARG(0), iid)) return E_POINTER;
    if (!supports_factory(iid)) return E_NOINTERFACE;

    pthread_once(&dxgi_once, load_dxgi);
    if (!create_factory) return E_FAIL;
    void *factory = nullptr;
    void_native_worker_affinity_begin();
    HRESULT result = create_factory(__uuidof(IDXGIFactory1), &factory);
    void_native_worker_affinity_end();
    if (FAILED(result)) return result;
    MEM32(out) = wrap(static_cast<IDXGIFactory1 *>(factory), factory_class)->base.guest;
    return result;
}

} // namespace

extern "C" void *hr_dxgi_get_adapter(uint32_t address)
{
    auto *object = static_cast<DxgiObject *>(void_com_host(address));
    if (object->base.cls != &adapter_class) return nullptr;
    return static_cast<IDXGIAdapter *>(static_cast<IDXGIAdapter1 *>(object->native));
}

extern "C" HRESULT hr_dxgi_query(void_com_object *object, uint32_t iid, uint32_t out)
{
    return query(reinterpret_cast<DxgiObject *>(object), iid, out);
}

extern "C" uint32_t hr_dxgi_wrap_adapter(void *native)
{
    return wrap(static_cast<IDXGIAdapter1 *>(native), adapter_class)->base.guest;
}
