#include <d3d11.h>
#include <array>
#include <algorithm>
#include <vector>
#include <dlfcn.h>
#include <time.h>
#include <cerrno>
#include <pthread.h>
#include <unwind.h>

#undef THIS_
extern "C" {
#include "com.h"
// Native driver and DXVK workers should inherit Android's original CPU
// selection, not the narrower affinity used to run translated game code.
void void_native_worker_affinity_begin(void);
void void_native_worker_affinity_end(void);
#include "input.h"
void hr_scene_frame(void);
int hr_use_soft_fill(void);
int hr_window_client_rect(uint32_t hwnd, int rect[4]);
void hr_set_menu_pointer_rect(int x, int y, int width, int height);
void *hr_dxgi_get_adapter(uint32_t address);
uint32_t hr_dxgi_wrap_adapter(void *native);
}

namespace {

struct Device;
struct Context {
    void_com_object base;
    ID3D11DeviceContext *native;
    Device *device;
    bool inspectGlass=false;
    bool innerSurface=false;
    ID3D11BlendState *glassBlend=nullptr, *innerBlend=nullptr;
};
struct Device {
    void_com_object base;
    ID3D11Device *native;
    Context *context;
};
struct BufferMap {
    ID3D11DeviceContext *ctx;
    D3D11_MAPPED_SUBRESOURCE native;
    uint32_t guest, size, sub;
    D3D11_MAP mode;
};
struct Child {
    void_com_object base;
    IUnknown *native;
    Device *device;
    Child *resource;
    BufferMap *mapping;
    BufferMap mapSlot{};
    uint32_t constantScratch = 0;
    uint8_t *streamShadow=nullptr;
    uint32_t streamBytes=0;
    ID3D11PixelShader *softFill=nullptr;
    bool glassSurface=false;
    bool innerSurface=false;
};

extern void_com_class sampler_class, blend_class, depth_class, raster_class;
extern void_com_class dsv_class, srv_class, layout_class, vs_class, ps_class, device_class, context_class, texture_class, buffer_class, view_class, query_class, dxgi_device_class;
pthread_once_t d3d11_once = PTHREAD_ONCE_INIT;
decltype(&D3D11CreateDevice) create_device;

void load_d3d11()
{
    void *library = dlopen("libdxvk_d3d11.so", RTLD_LOCAL | RTLD_NOW);
    if (library) create_device = reinterpret_cast<decltype(create_device)>(dlsym(library, "D3D11CreateDevice"));
    if (!create_device) {
        const char *error = dlerror();
        void_log("[d3d11] DXVK device unavailable: %s", error ? error : "symbol unavailable");
    }
}

Device *device()
{
    return static_cast<Device *>(void_com_host(THIS_));
}

Context *context()
{
    return static_cast<Context *>(void_com_host(THIS_));
}

Child *child()
{
    return static_cast<Child *>(void_com_host(THIS_));
}

void destroy_device(void_com_object *base)
{
    auto *object = reinterpret_cast<Device *>(base);
    object->native->Release();
    delete object;
}

void destroy_context(void_com_object *base)
{
    auto *object = reinterpret_cast<Context *>(base);
    Device *parent = object->device;
    parent->context = nullptr;
    if (object->glassBlend) object->glassBlend->Release();
    if (object->innerBlend) object->innerBlend->Release();
    object->native->Release();
    delete object;
    void_com_release(&parent->base);
}

uint32_t wrap_context(Device *parent, ID3D11DeviceContext *native)
{
    if (parent->context) {
        native->Release();
        void_com_addref(&parent->context->base);
        return parent->context->base.guest;
    }
    auto *object = new Context{{}, native, parent};
    object->base.destroy = destroy_context;
    uint32_t guest = void_com_wrap(&object->base, &context_class, 0);
    void_com_addref(&parent->base);
    parent->context = object;
    return guest;
}

void finish_mapping(Child *, bool);
static void stream_forget(Child *);
void destroy_child(void_com_object *base)
{
    auto *object = reinterpret_cast<Child *>(base);
    finish_mapping(object, false);
    stream_forget(object);
    if (object->softFill) object->softFill->Release();
    if (object->constantScratch) void_gfree(object->constantScratch);
    object->native->Release();
    if (object->resource) void_com_release(&object->resource->base);
    void_com_release(&object->device->base);
    delete object;
}

uint32_t wrap_child(Device *parent, IUnknown *native, void_com_class &cls, Child *resource = nullptr)
{
    auto *object = new Child{{}, native, parent, resource};
    object->base.destroy = destroy_child;
    void_com_addref(&parent->base);
    if (resource) void_com_addref(&resource->base);
    return void_com_wrap(&object->base, &cls, 0);
}

bool matches_iid(uint32_t address, const GUID &iid)
{
    static_assert(sizeof(GUID) == 16);
    return memcmp(GPTR(address), &iid, sizeof iid) == 0;
}

COM_METHOD(D3d11, QueryInterface, 3)
{
    const uint32_t iid = ARG(1), out = ARG(2);
    if (!void_vm_writable(out, 4)) return E_POINTER;
    MEM32(out) = 0;
    if (!void_vm_readable(iid, 16)) return E_POINTER;
    auto *object = static_cast<void_com_object *>(void_com_host(THIS_));
    bool supported = matches_iid(iid, __uuidof(IUnknown));
    if (object->cls == &device_class) {
        supported |= matches_iid(iid, __uuidof(ID3D11Device));
        if (matches_iid(iid, __uuidof(IDXGIDevice1)) || matches_iid(iid, __uuidof(IDXGIDevice))
            || matches_iid(iid, __uuidof(IDXGIObject))) {
            auto *parent = reinterpret_cast<Device *>(object);
            IUnknown *native = nullptr;
            HRESULT hr = parent->native->QueryInterface(__uuidof(IDXGIDevice1), reinterpret_cast<void **>(&native));
            if (FAILED(hr)) return hr;
            MEM32(out) = wrap_child(parent, native, dxgi_device_class);
            return S_OK;
        }
    } else {
        supported |= matches_iid(iid, __uuidof(ID3D11DeviceChild));
        if (object->cls == &context_class) {
            supported |= matches_iid(iid, __uuidof(ID3D11DeviceContext));
        } else if (object->cls == &sampler_class) {
            supported |= matches_iid(iid, __uuidof(ID3D11SamplerState));
        } else if (object->cls == &blend_class) {
            supported |= matches_iid(iid, __uuidof(ID3D11BlendState));
        } else if (object->cls == &depth_class) {
            supported |= matches_iid(iid, __uuidof(ID3D11DepthStencilState));
        } else if (object->cls == &raster_class) {
            supported |= matches_iid(iid, __uuidof(ID3D11RasterizerState));
        } else if (object->cls == &layout_class) {
            supported |= matches_iid(iid, __uuidof(ID3D11InputLayout));
        } else if (object->cls == &srv_class) {
            supported |= matches_iid(iid, __uuidof(ID3D11ShaderResourceView)) || matches_iid(iid, __uuidof(ID3D11View));
        } else if (object->cls == &dsv_class) {
            supported |= matches_iid(iid, __uuidof(ID3D11DepthStencilView)) || matches_iid(iid, __uuidof(ID3D11View));
        } else if (object->cls == &vs_class) {
            supported |= matches_iid(iid, __uuidof(ID3D11VertexShader));
        } else if (object->cls == &ps_class) {
            supported |= matches_iid(iid, __uuidof(ID3D11PixelShader));
        } else if (object->cls == &texture_class) {
            supported |= matches_iid(iid, __uuidof(ID3D11Resource))
                || matches_iid(iid, __uuidof(ID3D11Texture2D));
        } else if (object->cls == &buffer_class) {
            supported |= matches_iid(iid, __uuidof(ID3D11Resource))
                || matches_iid(iid, __uuidof(ID3D11Buffer));
        } else if (object->cls == &view_class) {
            supported |= matches_iid(iid, __uuidof(ID3D11View))
                || matches_iid(iid, __uuidof(ID3D11RenderTargetView));
        } else if (object->cls == &query_class) {
            supported |= matches_iid(iid, __uuidof(ID3D11Query))
                || matches_iid(iid, __uuidof(ID3D11Asynchronous));
        } else if (object->cls == &dxgi_device_class) {
            supported |= matches_iid(iid, __uuidof(IDXGIDevice1))
                || matches_iid(iid, __uuidof(IDXGIDevice))
                || matches_iid(iid, __uuidof(IDXGIObject));
        }
    }
    if (!supported) return E_NOINTERFACE;
    void_com_addref(object);
    MEM32(out) = object->guest;
    return S_OK;
}

COM_METHOD(D3d11, AddRef, 1)
{
    return void_com_addref(static_cast<void_com_object *>(void_com_host(THIS_)));
}

COM_METHOD(D3d11, Release, 1)
{
    return void_com_release(static_cast<void_com_object *>(void_com_host(THIS_)));
}

COM_METHOD(Device, CheckFormatSupport, 3)
{
    UINT support = 0;
    uint32_t out = ARG(2);
    if (!void_vm_writable(out, 4)) return E_POINTER;
    HRESULT result = device()->native->CheckFormatSupport(static_cast<DXGI_FORMAT>(ARG(1)), &support);
    if (SUCCEEDED(result)) MEM32(out) = support;
    return result;
}

COM_METHOD(Device, CheckMultisampleQualityLevels, 4)
{
    UINT quality = 0;
    uint32_t out = ARG(3);
    if (!void_vm_writable(out, 4)) return E_POINTER;
    HRESULT result = device()->native->CheckMultisampleQualityLevels(
        static_cast<DXGI_FORMAT>(ARG(1)), ARG(2), &quality);
    if (SUCCEEDED(result)) MEM32(out) = quality;
    return result;
}

COM_METHOD(Device, CheckFeatureSupport, 4)
{
    auto feature = static_cast<D3D11_FEATURE>(ARG(1));
    uint32_t data = ARG(2), size = ARG(3);
    // These records have only 32-bit scalar fields on both ABIs.
    switch (feature) {
        case D3D11_FEATURE_THREADING:
        case D3D11_FEATURE_DOUBLES:
        case D3D11_FEATURE_FORMAT_SUPPORT:
        case D3D11_FEATURE_FORMAT_SUPPORT2:
        case D3D11_FEATURE_D3D10_X_HARDWARE_OPTIONS:
        case D3D11_FEATURE_D3D11_OPTIONS:
        case D3D11_FEATURE_ARCHITECTURE_INFO:
            break;
        default:
            return E_INVALIDARG;
    }
    if (!size || !void_vm_writable(data, size) || !void_vm_readable(data, size)) return E_POINTER;
    return device()->native->CheckFeatureSupport(feature, GPTR(data), size);
}

COM_METHOD(Device, GetFeatureLevel, 1) { return device()->native->GetFeatureLevel(); }
COM_METHOD(Device, GetCreationFlags, 1) { return device()->native->GetCreationFlags(); }
COM_METHOD(Device, GetDeviceRemovedReason, 1) { return device()->native->GetDeviceRemovedReason(); }
COM_METHOD(Device, SetExceptionMode, 2) { return device()->native->SetExceptionMode(ARG(1)); }
COM_METHOD(Device, GetExceptionMode, 1) { return device()->native->GetExceptionMode(); }

COM_METHOD(Device, CreateBuffer, 4)
{
    static_assert(sizeof(D3D11_BUFFER_DESC) == 24);
    const uint32_t desc_address = ARG(1), data_address = ARG(2), out = ARG(3);
    if (out && !void_vm_writable(out, 4)) return E_POINTER;
    if (out) MEM32(out) = 0;
    if (!void_vm_readable(desc_address, sizeof(D3D11_BUFFER_DESC))) return E_POINTER;
    D3D11_BUFFER_DESC desc{};
    memcpy(&desc, GPTR(desc_address), sizeof desc);
    D3D11_SUBRESOURCE_DATA data{};
    if (data_address) {
        if (!void_vm_readable(data_address, 12)) return E_POINTER;
        uint32_t address = MEM32(data_address);
        if (!address || !desc.ByteWidth || !void_vm_readable(address, desc.ByteWidth)) return E_POINTER;
        data.pSysMem = GPTR(address);
        data.SysMemPitch = MEM32(data_address + 4);
        data.SysMemSlicePitch = MEM32(data_address + 8);
    }
    ID3D11Buffer *native = nullptr;
    Device *parent = device();
    HRESULT result = parent->native->CreateBuffer(&desc, data_address ? &data : nullptr, out ? &native : nullptr);
    if (SUCCEEDED(result) && native) MEM32(out) = wrap_child(parent, native, buffer_class);
    return result;
}

#include "texture_data.inl"
COM_METHOD(Device, CreateTexture2D, 4)
{
    static_assert(sizeof(D3D11_TEXTURE2D_DESC) == 44);
    const uint32_t desc_address = ARG(1), out = ARG(3);
    if (out && !void_vm_writable(out, 4)) return E_POINTER;
    if (out) MEM32(out) = 0;
    if (!void_vm_readable(desc_address, sizeof(D3D11_TEXTURE2D_DESC))) return E_POINTER;
    std::vector<D3D11_SUBRESOURCE_DATA> initial;
    D3D11_TEXTURE2D_DESC desc{};
    memcpy(&desc, GPTR(desc_address), sizeof desc);
    ID3D11Texture2D *native = nullptr;
    Device *parent = device();
    HRESULT result = texture_data(desc, ARG(2), initial);
    if (FAILED(result)) return result;
    result = parent->native->CreateTexture2D(&desc, initial.empty() ? nullptr : initial.data(), out ? &native : nullptr);
    if (SUCCEEDED(result) && native) MEM32(out) = wrap_child(parent, native, texture_class);
    return result;
}

COM_METHOD(Device, CreateRenderTargetView, 4)
{
    static_assert(sizeof(D3D11_RENDER_TARGET_VIEW_DESC) == 20);
    const uint32_t resource_address = ARG(1), desc_address = ARG(2), out = ARG(3);
    if (out && !void_vm_writable(out, 4)) return E_POINTER;
    if (out) MEM32(out) = 0;
    if (!resource_address) return E_INVALIDARG;
    auto *resource = static_cast<Child *>(void_com_host(resource_address));
    if (resource->base.cls != &texture_class) return E_INVALIDARG;
    D3D11_RENDER_TARGET_VIEW_DESC desc{};
    if (desc_address) {
        if (!void_vm_readable(desc_address, sizeof desc)) return E_POINTER;
        memcpy(&desc, GPTR(desc_address), sizeof desc);
    }
    ID3D11RenderTargetView *native = nullptr;
    Device *parent = device();
    if (resource->device != parent) return E_INVALIDARG;
    HRESULT result = parent->native->CreateRenderTargetView(
        static_cast<ID3D11Texture2D *>(resource->native),
        desc_address ? &desc : nullptr, out ? &native : nullptr);
    if (SUCCEEDED(result) && native) {
        MEM32(out) = wrap_child(parent, native, view_class, resource);
        static unsigned logs;
        if (logs++ < 36) void_log("[rtv] texture %08x view %08x",ARG(1),MEM32(out));
    }
    return result;
}

COM_METHOD(Device, GetImmediateContext, 2)
{
    uint32_t out = ARG(1);
    if (!void_vm_writable(out, 4)) return 0;
    Device *parent = device();
    ID3D11DeviceContext *native = nullptr;
    parent->native->GetImmediateContext(&native);
    MEM32(out) = native ? wrap_context(parent, native) : 0;
    return 0;
}

COM_METHOD(Context, GetDevice, 2)
{
    uint32_t out = ARG(1);
    if (!void_vm_writable(out, 4)) return 0;
    Device *parent = context()->device;
    void_com_addref(&parent->base);
    MEM32(out) = parent->base.guest;
    return 0;
}

struct FrameCounters { uint32_t draws, uploads, maps, clears, begins, ends, flushes, getbuffers, copies, omsets, vpsets; };
FrameCounters frame_counters;

// Keep the translucent shell from overwriting the inner pass. This affects
// only the verified mobile variant. Restore the exact previous OM state.
struct GlassBlend {
    Context *ctx;
    ID3D11BlendState *old=nullptr;
    FLOAT factor[4]={};
    UINT mask=0;
    bool active=false;
    GlassBlend(Context *c,UINT indices,UINT start):ctx(c) {
        static unsigned traces;
        // The opaque animated core emits RGB with zero alpha. Preserve its
        // depth and alpha, leaving the independent arc and glass draws alone.
        if (ctx->innerSurface && indices==1872 && start==77376) {
            ctx->native->OMGetBlendState(&old,factor,&mask);
            if (!ctx->innerBlend) {
                D3D11_BLEND_DESC d{};
                auto &t=d.RenderTarget[0];
                if (old) old->GetDesc(&d);
                else t.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
                if (t.BlendEnable && (t.SrcBlend!=D3D11_BLEND_ONE || t.DestBlend!=D3D11_BLEND_ZERO)) return;
                t.BlendEnable=TRUE; t.SrcBlend=D3D11_BLEND_BLEND_FACTOR;
                t.DestBlend=D3D11_BLEND_ZERO; t.BlendOp=D3D11_BLEND_OP_ADD;
                t.SrcBlendAlpha=D3D11_BLEND_ONE; t.DestBlendAlpha=D3D11_BLEND_ZERO;
                t.BlendOpAlpha=D3D11_BLEND_OP_ADD;
                if (FAILED(ctx->device->native->CreateBlendState(&d,&ctx->innerBlend))) return;
            }
            const FLOAT core[4]={.45f,.45f,.45f,1.f};
            ctx->native->OMSetBlendState(ctx->innerBlend,core,mask);
            if (traces<4) {
                void_log("[glass] inner mesh %u start %u gain %.2f",indices,start,core[0]);
                ++traces;
            }
            active=true;
            return;
        }
        if (!ctx->inspectGlass) return;
        if (!ctx->glassBlend) {
            D3D11_BLEND_DESC d{};
            auto &t=d.RenderTarget[0];
            t.BlendEnable=TRUE; t.SrcBlend=D3D11_BLEND_SRC_ALPHA;
            t.DestBlend=D3D11_BLEND_INV_SRC_ALPHA; t.BlendOp=D3D11_BLEND_OP_ADD;
            t.SrcBlendAlpha=D3D11_BLEND_ZERO; t.DestBlendAlpha=D3D11_BLEND_ONE;
            t.BlendOpAlpha=D3D11_BLEND_OP_ADD;
            t.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_RED|D3D11_COLOR_WRITE_ENABLE_GREEN|D3D11_COLOR_WRITE_ENABLE_BLUE;
            if(FAILED(ctx->device->native->CreateBlendState(&d,&ctx->glassBlend))) return;
        }
        ctx->native->OMGetBlendState(&old,factor,&mask);
        ctx->native->OMSetBlendState(ctx->glassBlend,factor,mask);
        active=true;
    }
    ~GlassBlend(){
        if(active) ctx->native->OMSetBlendState(old,factor,mask);
        if(old) old->Release();
    }
};
static void trace_glass(Context *ctx)
{
    static unsigned samples;
    if (!ctx->inspectGlass || samples>=4) return;
    ID3D11ShaderResourceView* views[5]={};
    ctx->native->PSGetShaderResources(11,5,views);
    unsigned formats[5]={};
    for (unsigned i=0;i<5;i++) if (views[i]) {
        D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
        views[i]->GetDesc(&desc);
        formats[i]=unsigned(desc.Format);
        views[i]->Release();
    }
    void_log("[glass] draw %u scene %u stencil %u depth %u",++samples,formats[0],formats[1],formats[4]);
}
COM_METHOD(Context, DrawIndexed, 4)
{
    ++frame_counters.draws;
    auto *ctx=context();
    GlassBlend blend(ctx,ARG(1),ARG(2));
    trace_glass(ctx);
    ctx->native->DrawIndexed(ARG(1), ARG(2), static_cast<INT>(ARG(3)));
    return 0;
}

COM_METHOD(Context, Draw, 3)
{
    ++frame_counters.draws;
    auto *ctx=context();
    GlassBlend blend(ctx,0,0);
    trace_glass(ctx);
    ctx->native->Draw(ARG(1), ARG(2));
    return 0;
}

COM_METHOD(Context, IASetPrimitiveTopology, 2)
{
    context()->native->IASetPrimitiveTopology(static_cast<D3D11_PRIMITIVE_TOPOLOGY>(ARG(1)));
    return 0;
}

ID3D11Buffer *native_buffer(Context *ctx, uint32_t address)
{
    if (!address) return nullptr;
    auto *object = static_cast<Child *>(void_com_host(address));
    if (object->base.cls != &buffer_class || object->device != ctx->device) {
        void_lift_trap(g_cur_func, "invalid D3D11 buffer");
        return nullptr;
    }
    return static_cast<ID3D11Buffer *>(object->native);
}

COM_METHOD(Context, IASetVertexBuffers, 6)
{
    const uint32_t start = ARG(1), count = ARG(2);
    const uint32_t buffers = ARG(3), strides = ARG(4), offsets = ARG(5);
    constexpr uint32_t slot_count = D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT;
    if (!count) return 0;
    if (start >= slot_count || count > slot_count - start
        || !void_vm_readable(buffers, 4 * count)
        || !void_vm_readable(strides, 4 * count)
        || !void_vm_readable(offsets, 4 * count)) {
        void_lift_trap(g_cur_func, "invalid D3D11 vertex buffer bindings");
        return 0;
    }
    Context *ctx = context();
    ID3D11Buffer *native[slot_count]{};
    UINT native_strides[slot_count]{}, native_offsets[slot_count]{};
    for (uint32_t slot = 0; slot < count; ++slot) {
        native[slot] = native_buffer(ctx, MEM32(buffers + 4 * slot));
        native_strides[slot] = MEM32(strides + 4 * slot);
        native_offsets[slot] = MEM32(offsets + 4 * slot);
    }
    ctx->native->IASetVertexBuffers(start, count, native, native_strides, native_offsets);
    return 0;
}

COM_METHOD(Context, IASetIndexBuffer, 4)
{
    Context *ctx = context();
    ctx->native->IASetIndexBuffer(native_buffer(ctx, ARG(1)), static_cast<DXGI_FORMAT>(ARG(2)), ARG(3));
    return 0;
}

COM_METHOD(Context, ClearRenderTargetView, 3)
{
    ++frame_counters.clears;
    uint32_t view_address = ARG(1), color_address = ARG(2);
    if (!view_address || !void_vm_readable(color_address, 16)) {
        void_lift_trap(g_cur_func, "invalid render target or clear color");
        return 0;
    }
    auto *view = static_cast<Child *>(void_com_host(view_address));
    Context *ctx = context();
    if (view->base.cls != &view_class || view->device != ctx->device) {
        void_lift_trap(g_cur_func, "invalid D3D11 render target");
        return 0;
    }
    float color[4];
    memcpy(color, GPTR(color_address), sizeof color);
    ctx->native->ClearRenderTargetView(static_cast<ID3D11RenderTargetView *>(view->native), color);
    return 0;
}

COM_METHOD(Child, GetDevice, 2)
{
    uint32_t out = ARG(1);
    if (void_vm_writable(out, 4)) {
        Device *parent = child()->device;
        void_com_addref(&parent->base);
        MEM32(out) = parent->base.guest;
    }
    return 0;
}

COM_METHOD(Texture, GetType, 2)
{
    if (void_vm_writable(ARG(1), 4)) MEM32(ARG(1)) = D3D11_RESOURCE_DIMENSION_TEXTURE2D;
    return 0;
}

COM_METHOD(Texture, SetEvictionPriority, 2)
{
    static_cast<ID3D11Texture2D *>(child()->native)->SetEvictionPriority(ARG(1));
    return 0;
}

COM_METHOD(Texture, GetEvictionPriority, 1)
{
    return static_cast<ID3D11Texture2D *>(child()->native)->GetEvictionPriority();
}

COM_METHOD(Texture, GetDesc, 2)
{
    D3D11_TEXTURE2D_DESC desc{};
    if (void_vm_writable(ARG(1), sizeof desc)) {
        static_cast<ID3D11Texture2D *>(child()->native)->GetDesc(&desc);
        memcpy(GPTR(ARG(1)), &desc, sizeof desc);
    }
    return 0;
}

COM_METHOD(Buffer, GetType, 2)
{
    if (void_vm_writable(ARG(1), 4)) MEM32(ARG(1)) = D3D11_RESOURCE_DIMENSION_BUFFER;
    return 0;
}

COM_METHOD(Buffer, SetEvictionPriority, 2)
{
    static_cast<ID3D11Buffer *>(child()->native)->SetEvictionPriority(ARG(1));
    return 0;
}

COM_METHOD(Buffer, GetEvictionPriority, 1)
{
    return static_cast<ID3D11Buffer *>(child()->native)->GetEvictionPriority();
}

COM_METHOD(Buffer, GetDesc, 2)
{
    D3D11_BUFFER_DESC desc{};
    if (void_vm_writable(ARG(1), sizeof desc)) {
        static_cast<ID3D11Buffer *>(child()->native)->GetDesc(&desc);
        memcpy(GPTR(ARG(1)), &desc, sizeof desc);
    }
    return 0;
}

COM_METHOD(View, GetResource, 2)
{
    if (void_vm_writable(ARG(1), 4)) {
        Child *resource = child()->resource;
        void_com_addref(&resource->base);
        MEM32(ARG(1)) = resource->base.guest;
    }
    return 0;
}

COM_METHOD(View, GetDesc, 2)
{
    D3D11_RENDER_TARGET_VIEW_DESC desc{};
    if (void_vm_writable(ARG(1), sizeof desc)) {
        static_cast<ID3D11RenderTargetView *>(child()->native)->GetDesc(&desc);
        memcpy(GPTR(ARG(1)), &desc, sizeof desc);
    }
    return 0;
}

COM_METHOD(Context, ClearState, 1) { context()->inspectGlass=false; context()->innerSurface=false; context()->native->ClearState(); return 0; }
COM_METHOD(Context, Flush, 1) { ++frame_counters.flushes; context()->native->Flush(); return 0; }
COM_METHOD(Context, GetType, 1) { return context()->native->GetType(); }
COM_METHOD(Context, GetContextFlags, 1) { return context()->native->GetContextFlags(); }

COM_METHOD(Query, GetDataSize, 1)
{
    return static_cast<ID3D11Asynchronous *>(child()->native)->GetDataSize();
}

COM_METHOD(Query, GetDesc, 2)
{
    D3D11_QUERY_DESC desc{};
    static_assert(sizeof desc == 8);
    if (void_vm_writable(ARG(1), sizeof desc)) {
        static_cast<ID3D11Query *>(child()->native)->GetDesc(&desc);
        memcpy(GPTR(ARG(1)), &desc, sizeof desc);
    }
    return 0;
}

COM_METHOD(Device, CreateQuery, 3)
{
    static_assert(sizeof(D3D11_QUERY_DESC) == 8);
    const uint32_t desc_address = ARG(1), out = ARG(2);
    if (out && !void_vm_writable(out, 4)) return E_POINTER;
    if (out) MEM32(out) = 0;
    if (!void_vm_readable(desc_address, sizeof(D3D11_QUERY_DESC))) return E_POINTER;
    D3D11_QUERY_DESC desc{};
    memcpy(&desc, GPTR(desc_address), sizeof desc);
    ID3D11Query *native = nullptr;
    Device *parent = device();
    HRESULT result = parent->native->CreateQuery(&desc, out ? &native : nullptr);
    if (SUCCEEDED(result) && native) MEM32(out) = wrap_child(parent, native, query_class);
    return result;
}

ID3D11Asynchronous *async_argument(uint32_t address)
{
    if (!address) return nullptr;
    auto *object = static_cast<Child *>(void_com_host(address));
    if (object->base.cls != &query_class) return nullptr;
    return static_cast<ID3D11Asynchronous *>(object->native);
}

COM_METHOD(Context, Begin, 2)
{
    ++frame_counters.begins;
    if (auto *async = async_argument(ARG(1))) context()->native->Begin(async);
    return 0;
}

COM_METHOD(Context, End, 2)
{
    ++frame_counters.ends;
    if (auto *async = async_argument(ARG(1))) context()->native->End(async);
    return 0;
}

COM_METHOD(Context, GetData, 5)
{
    auto *async = async_argument(ARG(1));
    if (!async) return E_INVALIDARG;
    const uint32_t data = ARG(2), size = ARG(3);
    if (data && !void_vm_writable(data, size)) return E_POINTER;
    HRESULT hr = context()->native->GetData(async, data ? GPTR(data) : nullptr, size, ARG(4));
    static uint32_t n;
    if (n < 40) void_log("[getdata] #%u flags %u result %08x from %08X", n, ARG(4), (unsigned)hr, g_cur_func);
    ++n;
    return hr;
}

COM_METHOD(DxgiDevice, GetAdapter, 2)
{
    if (!void_vm_writable(ARG(1), 4)) return E_POINTER;
    IDXGIAdapter *adapter = nullptr;
    HRESULT result = static_cast<IDXGIDevice1 *>(child()->native)->GetAdapter(&adapter);
    if (SUCCEEDED(result)) MEM32(ARG(1)) = hr_dxgi_wrap_adapter(adapter);
    return result;
}

COM_METHOD(DxgiDevice, SetMaximumFrameLatency, 2)
{
    return static_cast<IDXGIDevice1 *>(child()->native)->SetMaximumFrameLatency(ARG(1));
}

COM_METHOD(DxgiDevice, GetMaximumFrameLatency, 2)
{
    if (!void_vm_writable(ARG(1), 4)) return E_POINTER;
    UINT latency = 0;
    HRESULT result = static_cast<IDXGIDevice1 *>(child()->native)->GetMaximumFrameLatency(&latency);
    if (SUCCEEDED(result)) MEM32(ARG(1)) = latency;
    return result;
}

COM_TODO(Device, method)
COM_TODO(Context, method)
COM_TODO(DxgiDevice, method)
COM_METHOD(Child, GetPrivateData, 4) { return DXGI_ERROR_NOT_FOUND; }
COM_METHOD(Child, SetPrivateData, 4) { return E_NOTIMPL; }
COM_METHOD(Child, SetPrivateDataInterface, 3) { return E_NOTIMPL; }

#include "pipeline.inl"
#include "views.inl"
#include "mapping.inl"
#include "direct_upload.inl"
#include "states.inl"

const auto device_methods = [] {
    std::array<void_fn, 43> slots;
    slots.fill(Device_method);
    slots[0] = D3d11_QueryInterface; slots[1] = D3d11_AddRef; slots[2] = D3d11_Release;
    slots[3] = Device_CreateBuffer; slots[5] = Device_CreateTexture2D; slots[9] = Device_CreateRenderTargetView;
    slots[7] = Device_CreateShaderResourceView; slots[10] = Device_CreateDepthStencilView;
    slots[11] = Device_CreateInputLayout;
    slots[12] = Device_CreateVertexShader; slots[15] = Device_CreatePixelShader;
    slots[20] = Device_CreateBlendState; slots[21] = Device_CreateDepthStencilState;
    slots[22] = Device_CreateRasterizerState; slots[23] = Device_CreateSamplerState;
    slots[24] = Device_CreateQuery;
    slots[29] = Device_CheckFormatSupport; slots[30] = Device_CheckMultisampleQualityLevels;
    slots[33] = Device_CheckFeatureSupport;
    slots[37] = Device_GetFeatureLevel; slots[38] = Device_GetCreationFlags;
    slots[39] = Device_GetDeviceRemovedReason; slots[40] = Device_GetImmediateContext;
    slots[41] = Device_SetExceptionMode; slots[42] = Device_GetExceptionMode;
    return slots;
}();

const auto context_methods = [] {
    std::array<void_fn, 115> slots;
    slots.fill(Context_method);
    slots[0] = D3d11_QueryInterface; slots[1] = D3d11_AddRef; slots[2] = D3d11_Release;
    slots[3] = Context_GetDevice; slots[12] = Context_DrawIndexed; slots[13] = Context_Draw;
    slots[8] = Context_PSSetShaderResources; slots[25] = Context_VSSetShaderResources;
    slots[14] = Context_Map; slots[15] = Context_Unmap;
    slots[47] = Context_CopyResource; slots[48] = Context_UpdateSubresource;
    slots[10] = Context_PSSetSamplers; slots[26] = Context_VSSetSamplers;
    slots[20] = Context_DrawIndexedInstanced; slots[21] = Context_DrawInstanced;
    slots[35] = Context_OMSetBlendState; slots[36] = Context_OMSetDepthStencilState;
    slots[43] = Context_RSSetState; slots[45] = Context_RSSetScissorRects;
    slots[17] = Context_IASetInputLayout; slots[53] = Context_ClearDepthStencilView;
    slots[7] = Context_VSSetConstantBuffers; slots[16] = Context_PSSetConstantBuffers;
    slots[9] = Context_PSSetShader; slots[11] = Context_VSSetShader;
    slots[33] = Context_OMSetRenderTargets; slots[44] = Context_RSSetViewports;
    slots[18] = Context_IASetVertexBuffers; slots[19] = Context_IASetIndexBuffer;
    slots[24] = Context_IASetPrimitiveTopology;
    slots[27] = Context_Begin; slots[28] = Context_End; slots[29] = Context_GetData;
    slots[50] = Context_ClearRenderTargetView;
    slots[110] = Context_ClearState; slots[111] = Context_Flush;
    slots[112] = Context_GetType; slots[113] = Context_GetContextFlags;
    return slots;
}();

void_com_class device_class{"ID3D11Device", device_methods.size(), device_methods.data(), 0};
void_com_class context_class{"ID3D11DeviceContext", context_methods.size(), context_methods.data(), 0};
const void_fn texture_methods[] = {
    D3d11_QueryInterface, D3d11_AddRef, D3d11_Release, Child_GetDevice,
    Child_GetPrivateData, Child_SetPrivateData, Child_SetPrivateDataInterface,
    Texture_GetType, Texture_SetEvictionPriority, Texture_GetEvictionPriority, Texture_GetDesc,
};
const void_fn view_methods[] = {
    D3d11_QueryInterface, D3d11_AddRef, D3d11_Release, Child_GetDevice,
    Child_GetPrivateData, Child_SetPrivateData, Child_SetPrivateDataInterface, View_GetResource, View_GetDesc,
};
const void_fn buffer_methods[] = {
    D3d11_QueryInterface, D3d11_AddRef, D3d11_Release, Child_GetDevice,
    Child_GetPrivateData, Child_SetPrivateData, Child_SetPrivateDataInterface,
    Buffer_GetType, Buffer_SetEvictionPriority, Buffer_GetEvictionPriority, Buffer_GetDesc,
};
void_com_class texture_class{"ID3D11Texture2D", 11, texture_methods, 0};
void_com_class buffer_class{"ID3D11Buffer", 11, buffer_methods, 0};
void_com_class view_class{"ID3D11RenderTargetView", 9, view_methods, 0};
const void_fn query_methods[] = {
    D3d11_QueryInterface, D3d11_AddRef, D3d11_Release, Child_GetDevice,
    Child_GetPrivateData, Child_SetPrivateData, Child_SetPrivateDataInterface,
    Query_GetDataSize, Query_GetDesc,
};
void_com_class query_class{"ID3D11Query", 9, query_methods, 0};
const auto dxgi_device_methods = [] {
    std::array<void_fn, 14> slots;
    slots.fill(DxgiDevice_method);
    slots[0] = D3d11_QueryInterface; slots[1] = D3d11_AddRef; slots[2] = D3d11_Release;
    slots[7] = DxgiDevice_GetAdapter;
    slots[12] = DxgiDevice_SetMaximumFrameLatency;
    slots[13] = DxgiDevice_GetMaximumFrameLatency;
    return slots;
}();
void_com_class dxgi_device_class{"IDXGIDevice1", dxgi_device_methods.size(), dxgi_device_methods.data(), 0};

WINAPI_EXPORT("d3d11.dll", D3D11CreateDevice, 10)
{
    const uint32_t out_device = ARG(7), out_level = ARG(8), out_context = ARG(9);
    for (uint32_t output : {out_device, out_context, out_level}) {
        if (output && !void_vm_writable(output, 4)) return E_POINTER;
    }
    if (out_device) MEM32(out_device) = 0;
    if (out_context) MEM32(out_context) = 0;

    uint32_t levels = ARG(4), count = ARG(5);
    if (ARG(2) || count > 32 || (levels && !void_vm_readable(levels, count * 4))) {
        void_log("[display] D3D11CreateDevice invalid args: software %08x count %u levels %08x",
            ARG(2), count, levels);
        return E_INVALIDARG;
    }
    IDXGIAdapter *adapter = nullptr;
    if (uint32_t guest_adapter = ARG(0)) {
        adapter = static_cast<IDXGIAdapter *>(hr_dxgi_get_adapter(guest_adapter));
        if (!adapter) {
            void_log("[display] D3D11CreateDevice adapter %08x not unwrapped", guest_adapter);
            return E_INVALIDARG;
        }
    }
    pthread_once(&d3d11_once, load_d3d11);
    if (!create_device) return E_FAIL;

    ID3D11Device *native = nullptr;
    ID3D11DeviceContext *native_context = nullptr;
    D3D_FEATURE_LEVEL level{};
    void_native_worker_affinity_begin();
    HRESULT result = create_device(
        adapter, static_cast<D3D_DRIVER_TYPE>(ARG(1)), nullptr, ARG(3),
        levels ? static_cast<const D3D_FEATURE_LEVEL *>(GPTR(levels)) : nullptr, count,
        ARG(6), (out_device || out_context) ? &native : nullptr,
        out_level ? &level : nullptr, out_context ? &native_context : nullptr);
    void_native_worker_affinity_end();
    void_log("[display] D3D11 device result %08x level %04x adapter %08x driver %u levels %u first %04x",
        (unsigned)result,(unsigned)level,ARG(0),ARG(1),count,levels ? MEM32(levels) : 0);
    if (FAILED(result)) return result;
    if (out_level) MEM32(out_level) = level;
    if (native) {
        auto *object = new Device{{}, native, nullptr};
        object->base.destroy = destroy_device;
        uint32_t guest = void_com_wrap(&object->base, &device_class, 0);
        if (out_device) MEM32(out_device) = guest;
        if (out_context && native_context) MEM32(out_context) = wrap_context(object, native_context);
        if (!out_device) void_com_release(&object->base);
    }
    return result;
}

} // namespace

extern "C" HRESULT hr_dxgi_query(void_com_object *, uint32_t, uint32_t);
#include "swapchain.inl"

extern "C" IUnknown *hr_get_device(uint32_t address) {
    auto *d = static_cast<Device *>(void_com_host(address));
    return d->base.cls == &device_class ? d->native : nullptr;
}
