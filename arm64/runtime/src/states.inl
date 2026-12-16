// State records contain only 32-bit enums, BOOLs, floats and fixed arrays.
static_assert(sizeof(D3D11_SAMPLER_DESC) == 52);
static_assert(sizeof(D3D11_BLEND_DESC) == 264);
static_assert(sizeof(D3D11_DEPTH_STENCIL_DESC) == 52);
static_assert(sizeof(D3D11_RASTERIZER_DESC) == 40);

template<typename T, typename Desc, typename Fn>
uint32_t create_state(Fn method, void_com_class &cls) {
    uint32_t src = ARG(1), out = ARG(2);
    if (out && !void_vm_writable(out, 4)) return E_POINTER;
    if (out) MEM32(out) = 0;
    Desc desc{};
    if (!void_vm_readable(src, sizeof desc)) return E_POINTER;
    memcpy(&desc, GPTR(src), sizeof desc);
    T *state = nullptr;
    auto *d = device();
    HRESULT result = (d->native->*method)(&desc, out ? &state : nullptr);
    if (SUCCEEDED(result) && state) MEM32(out) = wrap_child(d, state, cls);
    return result;
}
template<typename T, typename Desc>
uint32_t read_state() {
    Desc desc{};
    if (void_vm_writable(ARG(1), sizeof desc)) {
        static_cast<T *>(child()->native)->GetDesc(&desc);
        memcpy(GPTR(ARG(1)), &desc, sizeof desc);
    }
    return 0;
}
COM_METHOD(State, GetDesc, 2) {
    auto *cls = child()->base.cls;
    if (cls == &sampler_class) return read_state<ID3D11SamplerState, D3D11_SAMPLER_DESC>();
    if (cls == &blend_class) return read_state<ID3D11BlendState, D3D11_BLEND_DESC>();
    if (cls == &depth_class) return read_state<ID3D11DepthStencilState, D3D11_DEPTH_STENCIL_DESC>();
    return read_state<ID3D11RasterizerState, D3D11_RASTERIZER_DESC>();
}
const void_fn state_methods[] = {
    D3d11_QueryInterface, D3d11_AddRef, D3d11_Release, Child_GetDevice,
    Child_GetPrivateData, Child_SetPrivateData, Child_SetPrivateDataInterface, State_GetDesc
};
void_com_class sampler_class{"ID3D11SamplerState",8,state_methods,0};
void_com_class blend_class{"ID3D11BlendState",8,state_methods,0};
void_com_class depth_class{"ID3D11DepthStencilState",8,state_methods,0};
void_com_class raster_class{"ID3D11RasterizerState",8,state_methods,0};
COM_METHOD(Device, CreateSamplerState, 3) {
    return create_state<ID3D11SamplerState,D3D11_SAMPLER_DESC>(&ID3D11Device::CreateSamplerState, sampler_class);
}
COM_METHOD(Device, CreateBlendState, 3) {
    return create_state<ID3D11BlendState,D3D11_BLEND_DESC>(&ID3D11Device::CreateBlendState, blend_class);
}
COM_METHOD(Device, CreateDepthStencilState, 3) {
    return create_state<ID3D11DepthStencilState,D3D11_DEPTH_STENCIL_DESC>(&ID3D11Device::CreateDepthStencilState, depth_class);
}
COM_METHOD(Device, CreateRasterizerState, 3) {
    return create_state<ID3D11RasterizerState,D3D11_RASTERIZER_DESC>(&ID3D11Device::CreateRasterizerState, raster_class);
}
COM_METHOD(Context, RSSetState, 2) {
    context()->native->RSSetState(binding<ID3D11RasterizerState>(ARG(1),raster_class));
    return 0;
}
COM_METHOD(Context, OMSetBlendState, 4) {
    float factors[4];
    if (ARG(2)) {
        if (!void_vm_readable(ARG(2), sizeof factors)) return 0;
        memcpy(factors, GPTR(ARG(2)), sizeof factors);
    }
    context()->native->OMSetBlendState(binding<ID3D11BlendState>(ARG(1),blend_class),
                                        ARG(2) ? factors : nullptr, ARG(3));
    return 0;
}
COM_METHOD(Context, OMSetDepthStencilState, 3) {
    context()->native->OMSetDepthStencilState(binding<ID3D11DepthStencilState>(ARG(1),depth_class), ARG(2));
    return 0;
}
uint32_t set_samplers(bool vertex) {
    ID3D11SamplerState *states[16]{};
    uint32_t start = ARG(1), count = ARG(2);
    if (start > 16 || count > 16 - start || (count && !void_vm_readable(ARG(3),count*4))) {
        void_lift_trap(g_cur_func, "invalid sampler array");
        return 0;
    }
    for (uint32_t i=0; i<count; ++i)
        states[i] = binding<ID3D11SamplerState>(MEM32(ARG(3) + i*4),sampler_class);
    if (vertex) context()->native->VSSetSamplers(start,count,states);
    else context()->native->PSSetSamplers(start,count,states);
    return 0;
}
COM_METHOD(Context, VSSetSamplers, 4) { return set_samplers(true); }
COM_METHOD(Context, PSSetSamplers, 4) { return set_samplers(false); }
COM_METHOD(Context, RSSetScissorRects, 3) {
    static_assert(sizeof(D3D11_RECT) == 16);
    D3D11_RECT rects[16]{};
    uint32_t n = ARG(1);
    if (n > 16 || (n && !void_vm_readable(ARG(2),n*16))) return 0;
    if (n) memcpy(rects,GPTR(ARG(2)),n*16);
    context()->native->RSSetScissorRects(n,rects);
    return 0;
}
COM_METHOD(Context, DrawIndexedInstanced, 6) {
    ++frame_counters.draws;
    context()->native->DrawIndexedInstanced(ARG(1),ARG(2),ARG(3),int32_t(ARG(4)),ARG(5));
    return 0;
}
COM_METHOD(Context, DrawInstanced, 5) {
    ++frame_counters.draws;
    context()->native->DrawInstanced(ARG(1),ARG(2),ARG(3),ARG(4));
    return 0;
}
