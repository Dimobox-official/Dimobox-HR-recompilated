static_assert(sizeof(D3D11_DEPTH_STENCIL_VIEW_DESC) == 24);
static_assert(sizeof(D3D11_SHADER_RESOURCE_VIEW_DESC) == 24);
template<class T, class Desc, class Method>
uint32_t create_view(Method method, void_com_class &cls) {
    uint32_t addr = ARG(1), desc = ARG(2), out = ARG(3);
    if (out && !void_vm_writable(out, 4)) return E_POINTER;
    if (out) MEM32(out) = 0;
    if (!addr) return E_INVALIDARG;
    Child *resource = static_cast<Child *>(void_com_host(addr));
    if (resource->device != device()) return E_INVALIDARG;
    if (resource->base.cls != &texture_class &&
        !(resource->base.cls == &buffer_class && &cls == &srv_class)) return E_INVALIDARG;
    Desc d{};
    if (desc) {
        if (!void_vm_readable(desc, sizeof d)) return E_POINTER;
        memcpy(&d, GPTR(desc), sizeof d);
    }
    T *view = nullptr;
    auto *texture = static_cast<ID3D11Resource *>(resource->native);
    HRESULT hr = (device()->native->*method)(texture, desc ? &d : nullptr, out ? &view : nullptr);
    if (SUCCEEDED(hr) && view) MEM32(out) = wrap_child(device(), view, cls, resource);
    return hr;
}
COM_METHOD(Device, CreateDepthStencilView, 4) {
    return create_view<ID3D11DepthStencilView, D3D11_DEPTH_STENCIL_VIEW_DESC>(
        &ID3D11Device::CreateDepthStencilView, dsv_class);
}
COM_METHOD(Device, CreateShaderResourceView, 4) {
    return create_view<ID3D11ShaderResourceView, D3D11_SHADER_RESOURCE_VIEW_DESC>(
        &ID3D11Device::CreateShaderResourceView, srv_class);
}
COM_METHOD(ExtraView, GetDesc, 2) {
    if (!void_vm_writable(ARG(1), 24)) return 0;
    if (child()->base.cls == &dsv_class) {
        D3D11_DEPTH_STENCIL_VIEW_DESC desc{};
        static_cast<ID3D11DepthStencilView *>(child()->native)->GetDesc(&desc);
        memcpy(GPTR(ARG(1)), &desc, sizeof desc);
    } else {
        D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
        static_cast<ID3D11ShaderResourceView *>(child()->native)->GetDesc(&desc);
        memcpy(GPTR(ARG(1)), &desc, sizeof desc);
    }
    return 0;
}
const void_fn extra_view_methods[] = {
    D3d11_QueryInterface, D3d11_AddRef, D3d11_Release, Child_GetDevice,
    Child_GetPrivateData, Child_SetPrivateData, Child_SetPrivateDataInterface, View_GetResource, ExtraView_GetDesc
};
void_com_class dsv_class{"ID3D11DepthStencilView", 9, extra_view_methods, 0};
void_com_class srv_class{"ID3D11ShaderResourceView", 9, extra_view_methods, 0};
COM_METHOD(Context, ClearDepthStencilView, 5) {
    ++frame_counters.clears;
    auto *view = binding<ID3D11DepthStencilView>(ARG(1), dsv_class);
    uint32_t bits = ARG(3);
    float depth;
    memcpy(&depth, &bits, sizeof depth);
    if (view) context()->native->ClearDepthStencilView(view, ARG(2), depth, UINT8(ARG(4)));
    return 0;
}
uint32_t set_resources(bool vertex) {
    uint32_t start = ARG(1), n = ARG(2);
    ID3D11ShaderResourceView *views[128];
    if (start > 128 || n > 128 - start || (n && !void_vm_readable(ARG(3), n*4))) {
        void_lift_trap(g_cur_func, "invalid shader resource array");
        return 0;
    }
    for (uint32_t i=0; i<n; ++i)
        views[i] = binding<ID3D11ShaderResourceView>(MEM32(ARG(3)+4*i), srv_class);
    if (vertex) {
        context()->native->VSSetShaderResources(start,n,views);
    }
    else context()->native->PSSetShaderResources(start,n,views);
    return 0;
}
COM_METHOD(Context, VSSetShaderResources, 4) { return set_resources(true); }
COM_METHOD(Context, PSSetShaderResources, 4) { return set_resources(false); }

void_com_class layout_class{"ID3D11InputLayout", 7, shader_methods, 0};
COM_METHOD(Device, CreateInputLayout, 6) {
    uint32_t src = ARG(1), n = ARG(2), code = ARG(3), length = ARG(4), out = ARG(5);
    if (out && !void_vm_writable(out, 4)) return E_POINTER;
    if (out) MEM32(out) = 0;
    if (n > 32 || (n && !void_vm_readable(src, n*28)) || !length || !void_vm_readable(code,length))
        return E_INVALIDARG;
    D3D11_INPUT_ELEMENT_DESC elements[32]{};
    for (uint32_t i=0; i<n; ++i, src+=28) {
        uint32_t name = MEM32(src), j = 0;
        if (!name) return E_POINTER;
        for (; j<256; ++j) {
            if (!void_vm_readable(name+j,1)) return E_POINTER;
            if (!MEM8(name+j)) break;
        }
        if (j==256) return E_INVALIDARG;
        elements[i] = {static_cast<const char *>(GPTR(name)), MEM32(src+4), DXGI_FORMAT(MEM32(src+8)),
            MEM32(src+12), MEM32(src+16), D3D11_INPUT_CLASSIFICATION(MEM32(src+20)), MEM32(src+24)};
    }
    bool skinned = false;
    for (uint32_t i=0; i<n; ++i)
        if (elements[i].SemanticName && strcmp(elements[i].SemanticName,"BLENDINDICES")==0) skinned=true;
    if (skinned) {
        static uint32_t skinned_logs;
        if (skinned_logs++ < 6) {
            for (uint32_t i=0; i<n; ++i)
                void_log("[skinned-layout] %s%u fmt %u slot %u off %u class %u step %u",
                    elements[i].SemanticName, elements[i].SemanticIndex, elements[i].Format,
                    elements[i].InputSlot, elements[i].AlignedByteOffset,
                    elements[i].InputSlotClass, elements[i].InstanceDataStepRate);
        }
    }
    ID3D11InputLayout *layout = nullptr;
    HRESULT hr = device()->native->CreateInputLayout(elements,n,GPTR(code),length,out ? &layout : nullptr);
    if (SUCCEEDED(hr) && layout) {
        uint32_t g = wrap_child(device(),layout,layout_class);
        MEM32(out) = g;
    }
    return hr;
}
COM_METHOD(Context, IASetInputLayout, 2) {
    uint32_t a = ARG(1);
    context()->native->IASetInputLayout(binding<ID3D11InputLayout>(a,layout_class));
    return 0;
}
