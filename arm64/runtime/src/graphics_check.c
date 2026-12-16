#include "host.h"
#include "check_shaders.h"

static uint32_t guest_method(uint32_t object, uint32_t index, int count, const uint32_t *args)
{
    uint32_t table = MEM32(object);
    return void_call_guest(MEM32(table + 4u * index), count, args, 1);
}

static void release(uint32_t object)
{
    if (object) guest_method(object, 2, 1, &object);
}

/* Runs after SDL initialized its window, in the graphics activity's process. */
__attribute__((visibility("default"))) uint32_t hr_test_d3d11_bridge(void *window, int (*next_frame)(void))
{
    extern void hr_set_window(void *, void (*)(void));
    hr_set_window(window, NULL);
    static int started;
    if (started || !void_guest_reserve()) return 0x8007000Eu;
    started = 1;
    const void_shim *factory_shim = void_shim_find("dxgi.dll", "CreateDXGIFactory1", 0);
    const void_shim *device_shim = void_shim_find("d3d11.dll", "D3D11CreateDevice", 0);
    if (!factory_shim || !device_shim) return 0x80004001u;

    void_threads_init();
    void_dispatch_init();
    void_machine_enter();
    uint32_t result = 0x8007000Eu;
    const char *stage = "guest allocation";
    uint32_t factory = 0, adapter = 0, device = 0, context = 0, texture = 0, view = 0, buffer = 0;
    uint32_t dynamic = 0, staging = 0, vs = 0, ps = 0, swap = 0, back = 0, target = 0;
    uint32_t memory = void_galloc(704 + sizeof check_vs + sizeof check_ps);
    if (!memory) goto done;

    /* IID_IDXGIFactory1 as it appears in a 32-bit Windows address space. */
    const uint8_t iid[16] = {0x78, 0xAE, 0x0A, 0x77, 0x6F, 0xF2, 0xBA, 0x4D,
                             0xA8, 0x29, 0x25, 0x3C, 0x83, 0xD1, 0xB3, 0x87};
    memcpy(GPTR(memory), iid, sizeof iid);
    memset(GPTR(memory + 16), 0, 480);
    uint32_t factory_args[] = {memory, memory + 16};
    stage = "CreateDXGIFactory1";
    result = void_call_guest(void_thunk(factory_shim->fn, factory_shim->name), 2, factory_args, 1);
    if ((int32_t)result < 0) goto done;
    factory = MEM32(memory + 16);
    if (!factory) { result = 0x80004005u; goto done; }
    uint32_t enum_args[] = {factory, 0, memory + 20};
    stage = "EnumAdapters1";
    result = guest_method(factory, 12, 3, enum_args);
    if ((int32_t)result < 0) goto done;
    adapter = MEM32(memory + 20);
    if (!adapter) { result = 0x80004005u; goto done; }
    uint32_t desc_args[] = {adapter, memory + 40};
    stage = "GetDesc1";
    result = guest_method(adapter, 10, 2, desc_args);
    if ((int32_t)result < 0) goto done;
    void_log("[d3d11 check] adapter vendor=%04X, device=%04X",
             MEM32(memory + 40 + 256), MEM32(memory + 40 + 260));

    uint32_t device_args[] = {adapter, 0, 0, 0, 0, 0, 7, memory + 24, memory + 28, memory + 32};
    stage = "D3D11CreateDevice";
    result = void_call_guest(void_thunk(device_shim->fn, device_shim->name), 10, device_args, 1);
    if ((int32_t)result < 0) goto done;
    device = MEM32(memory + 24);
    context = MEM32(memory + 32);
    if (!device || !context || guest_method(device, 37, 1, &device) != MEM32(memory + 28)) {
        result = 0x80004005u;
        goto done;
    }
    void_log("[d3d11 check] guest D3D11 device and context ready, feature level=%04X", MEM32(memory + 28));

    /* RGBA8, 16x16, one layer and mip, usable as a render target. */
    const uint32_t texture_desc[] = {16, 16, 1, 1, 28, 1, 0, 0, 0x20, 0, 0};
    memcpy(GPTR(memory + 340), texture_desc, sizeof texture_desc);
    uint32_t texture_args[] = {device, memory + 340, 0, memory + 384};
    stage = "CreateTexture2D";
    result = guest_method(device, 5, 4, texture_args);
    if ((int32_t)result < 0) goto done;
    texture = MEM32(memory + 384);
    if (!texture) { result = 0x80004005u; goto done; }
    uint32_t view_args[] = {device, texture, 0, memory + 388};
    stage = "CreateRenderTargetView";
    result = guest_method(device, 9, 4, view_args);
    if ((int32_t)result < 0) goto done;
    view = MEM32(memory + 388);
    if (!view) { result = 0x80004005u; goto done; }
    const float color[] = {0.0f, 0.3f, 0.65f, 1.0f};
    memcpy(GPTR(memory + 392), color, sizeof color);
    uint32_t clear_args[] = {context, view, memory + 392};
    guest_method(context, 50, 3, clear_args);

    /* Supply one position through a 32-bit D3D11_SUBRESOURCE_DATA record. */
    const uint32_t buffer_desc[] = {12, 0, 1, 0, 0, 0};
    const uint32_t initial_data[] = {memory + 452, 0, 0};
    memcpy(GPTR(memory + 416), buffer_desc, sizeof buffer_desc);
    memcpy(GPTR(memory + 440), initial_data, sizeof initial_data);
    uint32_t buffer_args[] = {device, memory + 416, memory + 440, memory + 464};
    stage = "CreateBuffer";
    result = guest_method(device, 3, 4, buffer_args);
    if ((int32_t)result < 0) goto done;
    buffer = MEM32(memory + 464);
    if (!buffer) { result = 0x80004005u; goto done; }
    MEM32(memory + 468) = 12;
    uint32_t bind_args[] = {context, 0, 1, memory + 464, memory + 468, memory + 472};
    guest_method(context, 18, 6, bind_args);
    guest_method(context, 110, 1, &context);
    guest_method(context, 111, 1, &context);
    /* Map a dynamic buffer, copy it through the GPU and read it back from staging. */
    const uint32_t dynamic_desc[] = {16, 2, 1, 0x10000, 0, 0};
    const uint32_t readback_desc[] = {16, 3, 0, 0x20000, 0, 0};
    memcpy(GPTR(memory + 416), dynamic_desc, sizeof dynamic_desc);
    uint32_t alloc[] = {device, memory+416, 0, memory+476};
    stage = "CreateBuffer(dynamic)";
    result = guest_method(device, 3, 4, alloc);
    if ((int32_t)result < 0) goto done;
    dynamic = MEM32(memory+476);
    memcpy(GPTR(memory + 416), readback_desc, sizeof readback_desc);
    stage = "CreateBuffer(staging)";
    result = guest_method(device, 3, 4, alloc);
    if ((int32_t)result < 0) goto done;
    staging = MEM32(memory+476);
    uint32_t map[] = {context, dynamic, 0, 4, 0, memory+480};
    stage = "Map(WRITE_DISCARD)";
    result = guest_method(context, 14, 6, map);
    if ((int32_t)result < 0) goto done;
    for (unsigned i=0; i<4; ++i) MEM32(MEM32(memory+480) + 4*i) = 0x1234abc0u + i;
    guest_method(context, 15, 3, map);
    uint32_t copy[] = {context, staging, dynamic};
    guest_method(context, 47, 3, copy);
    map[1] = staging; map[3] = 1;
    stage = "Map(READ)";
    result = guest_method(context, 14, 6, map);
    if ((int32_t)result < 0) goto done;
    stage = "GPU buffer roundtrip";
    for (unsigned i=0; i<4; ++i)
        if (MEM32(MEM32(memory+480) + 4*i) != 0x1234abc0u + i) result = 0x80004005u;
    guest_method(context, 15, 3, map);
    if ((int32_t)result < 0) goto done;
    void_log("[d3d11 check] GPU buffer roundtrip PASS");
    const uint32_t swap_desc[] = {0,0,0,0,28,0,0,1,0,32,2,1,1,0,0};
    memcpy(GPTR(memory + 496), swap_desc, sizeof swap_desc);
    uint32_t swap_args[] = {factory, device, memory + 496, memory + 556};
    stage = "CreateSwapChain";
    result = guest_method(factory, 10, 4, swap_args);
    if ((int32_t)result < 0) goto done;
    swap = MEM32(memory + 556);
    uint32_t get_desc[] = {swap, memory + 560};
    stage = "SwapChain.GetDesc";
    result = guest_method(swap, 12, 2, get_desc);
    if ((int32_t)result < 0) goto done;
    if (MEM32(memory + 604) != 1) { result = 0x80004005u; goto done; }
    const uint32_t tex_iid[] = {0x6f15aaf2,0x4e89d208,0x9548b49a,0x9c4fd335};
    memcpy(GPTR(memory), tex_iid, sizeof tex_iid);
    uint32_t get_args[] = {swap, 0, memory, memory + 620};
    stage = "SwapChain.GetBuffer";
    result = guest_method(swap, 9, 4, get_args);
    if ((int32_t)result < 0) goto done;
    back = MEM32(memory + 620);
    uint32_t rtv_args[] = {device, back, 0, memory + 624};
    stage = "CreateRenderTargetView(back buffer)";
    result = guest_method(device, 9, 4, rtv_args);
    if ((int32_t)result < 0) goto done;
    target = MEM32(memory + 624);
    clear_args[1] = target;
    uint32_t present[] = {swap, 1, 0};
    const uint32_t vs_code = memory + 704, ps_code = vs_code + sizeof check_vs;
    memcpy(GPTR(vs_code), check_vs, sizeof check_vs);
    memcpy(GPTR(ps_code), check_ps, sizeof check_ps);
    uint32_t vs_args[] = {device, vs_code, sizeof check_vs, 0, memory + 628};
    uint32_t ps_args[] = {device, ps_code, sizeof check_ps, 0, memory + 632};
    stage = "CreateVertexShader";
    result = guest_method(device, 12, 5, vs_args);
    if ((int32_t)result < 0) goto done;
    vs = MEM32(memory + 628);
    stage = "CreatePixelShader";
    result = guest_method(device, 15, 5, ps_args);
    if ((int32_t)result < 0) goto done;
    ps = MEM32(memory + 632);
    const float viewport[] = {0, 0, (float)MEM32(memory+560), (float)MEM32(memory+564), 0, 1};
    memcpy(GPTR(memory+640), viewport, sizeof viewport);
    uint32_t vs_set[] = {context, vs, 0, 0}, ps_set[] = {context, ps, 0, 0};
    uint32_t targets[] = {context, 1, memory+624, 0}, ports[] = {context, 1, memory+640};
    uint32_t topology[] = {context, 4}, draw[] = {context, 3, 0};
    guest_method(context, 11, 4, vs_set);
    guest_method(context, 9, 4, ps_set);
    guest_method(context, 33, 4, targets);
    guest_method(context, 44, 3, ports);
    guest_method(context, 24, 2, topology);
    stage = "Present";
    void_log("[d3d11 check] shaders and buffers ready");
    unsigned frames = 0;
    do {
        guest_method(context, 50, 3, clear_args);
        if (frames>=1) guest_method(context, 13, 3, draw);
        if (frames<2) void_log("[d3d11 check] Present begin %u", frames);
        result = guest_method(swap, 8, 3, present);
        if ((int32_t)result < 0) goto done;
        if (++frames == 2) void_log("[d3d11 check] guest Present returned %08X", result);
    } while (next_frame && next_frame());
    stage = "GetDeviceRemovedReason";
    result = guest_method(device, 39, 1, &device);
    if ((int32_t)result < 0) goto done;
    void_log("[d3d11 check] cleared a render target and bound a vertex buffer through the guest COM vtable");
    result = 0;

done:
    if ((int32_t)result < 0) void_log("[d3d11 check] %s failed: %08X", stage, result);
    if (context) guest_method(context, 110, 1, &context);
    release(staging);
    release(dynamic);
    release(vs);
    release(ps);
    release(target);
    release(back);
    release(swap);
    release(buffer);
    release(view);
    release(texture);
    release(context);
    release(device);
    release(adapter);
    release(factory);
    if (memory) void_gfree(memory);
    void_machine_leave();
    return result;
}
