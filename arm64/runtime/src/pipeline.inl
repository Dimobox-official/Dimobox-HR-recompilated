// Basic vertex/pixel pipeline. No dynamic class linkage in this subset.
const void_fn shader_methods[] = {
    D3d11_QueryInterface, D3d11_AddRef, D3d11_Release, Child_GetDevice,
    Child_GetPrivateData, Child_SetPrivateData, Child_SetPrivateDataInterface
};
void_com_class vs_class{"ID3D11VertexShader", 7, shader_methods, 0};
void_com_class ps_class{"ID3D11PixelShader", 7, shader_methods, 0};

#include "refraction_shader.inc"
static const uint32_t glassKey[]={0xe1abf757,0x83820056,0x10ff2c94,0xb4f91ecd};
static bool mobile_effects_enabled() {
    static const bool enabled=[](){
        const char* mode=getenv("HR_DISTORTION");
        return !mode || *mode!='0';
    }();
    return enabled;
}
static const MobileCode* mobile_refraction(const void* ptr,uint32_t length) {
    struct Key { uint32_t hash[4], length, info; };
    static const Key keys[]={
#include "refraction_keys.inc"
    };
    if (!mobile_effects_enabled() || length<32 || memcmp(ptr,"DXBC",4)) return nullptr;
    if (length==3828 && !memcmp((const uint8_t*)ptr+4,glassKey,sizeof glassKey)) return &mobile_codes[4];
    for (const auto& k : keys) {
        if (length==k.length && !memcmp((const uint8_t*)ptr+4,k.hash,16)) {
            const bool reduced=(k.info&0x80000000u)!=0;
            void_log("[refract] %08x %s",k.hash[0],reduced?"reduced":"mobile");
            if (reduced || k.info<16 || k.info>64 || k.info%16!=0) return nullptr;
            return &mobile_codes[k.info/16-1];
        }
    }
    return nullptr;
}

template<class T, class Method>
uint32_t make_shader(Method method, void_com_class &cls) {
    uint32_t code = ARG(1), length = ARG(2), out = ARG(4);
    if (out && !void_vm_writable(out, 4)) return E_POINTER;
    if (out) MEM32(out) = 0;
    if (ARG(3)) return E_NOTIMPL;
    if (!length || !void_vm_readable(code, length)) return E_INVALIDARG;
    T *native = nullptr;
    auto *d = device();
    HRESULT hr = E_FAIL;
    const auto* mobile = &cls==&ps_class ? mobile_refraction(GPTR(code),length) : nullptr;
    if (mobile) {
        hr=(d->native->*method)(mobile->data,mobile->size,nullptr,out ? &native : nullptr);
        if(FAILED(hr)) { void_log("[refract] mobile PS rejected %08x",unsigned(hr)); mobile=nullptr; }
    }
    if(FAILED(hr)) hr=(d->native->*method)(GPTR(code), length, nullptr, out ? &native : nullptr);
    if (SUCCEEDED(hr) && native) {
        MEM32(out) = wrap_child(d, native, cls);
        static const uint32_t sunKey[]={0xf681b944,0xe78d78ec,0x3f548320,0x1a6a5107};
        if (&cls==&ps_class && length==1504 && !memcmp(GPTR(code+4),sunKey,sizeof sunKey)) {
            auto *shader=static_cast<Child*>(void_com_host(MEM32(out)));
            const auto &fill=mobile_codes[5];
            HRESULT status=d->native->CreatePixelShader(fill.data,fill.size,nullptr,&shader->softFill);
            void_log("[light] fill shader status %08x",unsigned(status));
        }
        static const uint32_t innerKey[]={0x746a84ea,0x92b02c63,0xcffdcf7e,0xa42e9a8c};
        if (&cls==&ps_class && mobile_effects_enabled() && length==3616 && !memcmp(GPTR(code+4),innerKey,sizeof innerKey))
            static_cast<Child*>(void_com_host(MEM32(out)))->innerSurface=true;
        if (mobile && length==3828 && !memcmp(GPTR(code+4),glassKey,sizeof glassKey)) {
            static_cast<Child*>(void_com_host(MEM32(out)))->glassSurface=true;
            void_log("[glass] translucent shader ready mobile=%u",mobile!=nullptr);
        }
    }
    return hr;
}
COM_METHOD(Device, CreateVertexShader, 5) {
    return make_shader<ID3D11VertexShader>(&ID3D11Device::CreateVertexShader, vs_class);
}
COM_METHOD(Device, CreatePixelShader, 5) {
    return make_shader<ID3D11PixelShader>(&ID3D11Device::CreatePixelShader, ps_class);
}

template<class T>
T *binding(uint32_t address, void_com_class &cls) {
    if (!address) return nullptr;
    auto *obj = static_cast<Child *>(void_com_host(address));
    if (obj->base.cls != &cls || obj->device != context()->device) {
        void_lift_trap(g_cur_func, "invalid shader or render target binding");
        return nullptr;
    }
    return static_cast<T *>(obj->native);
}
COM_METHOD(Context, VSSetShader, 4) {
    if (ARG(3)) void_lift_trap(g_cur_func, "VS dynamic linkage");
    context()->native->VSSetShader(binding<ID3D11VertexShader>(ARG(1), vs_class), nullptr, 0);
    return 0;
}
COM_METHOD(Context, PSSetShader, 4) {
    if (ARG(3)) void_lift_trap(g_cur_func, "PS dynamic linkage");
    auto *ps=binding<ID3D11PixelShader>(ARG(1), ps_class);
    auto *shader=ps ? static_cast<Child*>(void_com_host(ARG(1))) : nullptr;
    context()->inspectGlass=shader && shader->glassSurface;
    context()->innerSurface=shader && shader->innerSurface;
    if (shader && shader->softFill && hr_use_soft_fill()) {
        static bool logged;
        if(!logged){ void_log("[light] soft directional fill active"); logged=true; }
        ps=shader->softFill;
    }
    context()->native->PSSetShader(ps, nullptr, 0);
    return 0;
}
COM_METHOD(Context, OMSetRenderTargets, 4) {
    ++frame_counters.omsets;
    static uint32_t om_logs;
    ID3D11RenderTargetView *targets[8]{};
    uint32_t n = ARG(1), addr = ARG(2);
    if (n > 8 || (n && !void_vm_readable(addr, n*4))) {
        void_lift_trap(g_cur_func, "invalid render target list");
        return 0;
    }
    if (om_logs < 32) void_log("[om] #%u n %u rt0 %08x dsv %08x", om_logs, ARG(1), n ? MEM32(addr) : 0, ARG(3));
    ++om_logs;
    for (uint32_t i = 0; i < n; ++i)
        targets[i] = binding<ID3D11RenderTargetView>(MEM32(addr + 4*i), view_class);
    context()->native->OMSetRenderTargets(n, targets, binding<ID3D11DepthStencilView>(ARG(3), dsv_class));
    return 0;
}
COM_METHOD(Context, RSSetViewports, 3) {
    ++frame_counters.vpsets;
    static uint32_t vp_logs;
    if (vp_logs < 8 && ARG(1) && void_vm_readable(ARG(2), 24)) {
        D3D11_VIEWPORT p{};
        memcpy(&p, GPTR(ARG(2)), sizeof p);
        void_log("[vp] #%u n %u %fx%f at %f,%f depth %f..%f", vp_logs, ARG(1),
            p.Width, p.Height, p.TopLeftX, p.TopLeftY, p.MinDepth, p.MaxDepth);
    }
    ++vp_logs;
    static_assert(sizeof(D3D11_VIEWPORT) == 24);
    D3D11_VIEWPORT ports[16]{};
    uint32_t n = ARG(1);
    if (n > 16 || (n && !void_vm_readable(ARG(2), n*24))) {
        void_lift_trap(g_cur_func, "invalid D3D11 viewport array");
        return 0;
    }
    if (n) memcpy(ports, GPTR(ARG(2)), n*24);
    context()->native->RSSetViewports(n, ports);
    return 0;
}
uint32_t set_constants(bool vertex) {
    ID3D11Buffer *buffers[14]{};
    uint32_t start = ARG(1), n = ARG(2);
    if (start > 14 || n > 14-start || (n && !void_vm_readable(ARG(3), n*4))) {
        void_lift_trap(g_cur_func, "invalid D3D11 constant buffers");
        return 0;
    }
    Context *ctx = context();
    for (uint32_t i = 0; i < n; ++i)
        buffers[i] = native_buffer(ctx, MEM32(ARG(3) + i*4));
    if (vertex) {
        ctx->native->VSSetConstantBuffers(start,n,buffers);
    }
    else ctx->native->PSSetConstantBuffers(start,n,buffers);
    return 0;
}
COM_METHOD(Context, VSSetConstantBuffers, 4) { return set_constants(true); }
COM_METHOD(Context, PSSetConstantBuffers, 4) { return set_constants(false); }
