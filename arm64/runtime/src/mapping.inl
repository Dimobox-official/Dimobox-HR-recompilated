// Native mapped pointers are 64-bit addresses. The guest sees a temporary
// allocation in its own VA range until the matching Unmap.
// Match the Present log cadence. Avoid clock reads for unsampled draws.
static bool sample_maps=true;
static inline uint64_t map_ns() {
    if (!sample_maps) return 0;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return uint64_t(ts.tv_sec) * 1000000000ull + ts.tv_nsec;
}
#include "stream.inl"
struct MapStats {
    uint64_t noovBytes, noovSeeded, noovCommitted;
    uint32_t discard, nooverwrite, other;
    uint64_t bytes, ns_map, ns_unmap, ns_copy, ns_alloc;
};
static MapStats map_stats;


void finish_mapping(Child *resource, bool commit) {
    auto *map = resource->mapping;
    if (!map) return;
    if (commit && map->mode != D3D11_MAP_READ) {
        uint64_t t0 = map_ns();
        uint32_t written=map->size;
        if (map->mode==D3D11_MAP_WRITE_NO_OVERWRITE && resource->streamShadow) {
            written=stream_commit(map->native.pData,GPTR(map->guest),resource->streamShadow,map->size);
        } else {
            memcpy(map->native.pData,GPTR(map->guest),map->size);
            if (resource->streamShadow) memcpy(resource->streamShadow,GPTR(map->guest),map->size);
        }
        if (map->mode==D3D11_MAP_WRITE_NO_OVERWRITE) map_stats.noovCommitted+=written;
        map_stats.ns_copy += map_ns() - t0;
        map_stats.bytes += written;
    }
    uint64_t t1 = map_ns();
    map->ctx->Unmap(static_cast<ID3D11Resource *>(resource->native), map->sub);
    map_stats.ns_unmap += map_ns() - t1;
    map->ctx->Release();
    if (map->guest != resource->constantScratch) void_gfree(map->guest);
    // The mapping slot belongs to the resource and may be reused on the next Map.
    resource->mapping = nullptr;
}
COM_METHOD(Context, Map, 6) {
    ++frame_counters.maps;
    uint32_t out = ARG(5);
    if (!void_vm_writable(out, 12)) return E_POINTER;
    memset(GPTR(out), 0, 12);
    if (!ARG(1)) return E_INVALIDARG;
    auto *r = static_cast<Child *>(void_com_host(ARG(1)));
    auto *owner = context();
    if (r->device != owner->device || r->mapping) return E_INVALIDARG;
    const UINT sub=ARG(2);
    UINT size=0, rows=0;
    bool reuseScratch = false, cpuStream = false;
    if (r->base.cls == &buffer_class) {
        if (sub) return E_INVALIDARG;
        D3D11_BUFFER_DESC desc{};
        static_cast<ID3D11Buffer *>(r->native)->GetDesc(&desc);
        size=desc.ByteWidth;
        cpuStream = desc.Usage==D3D11_USAGE_DYNAMIC && desc.CPUAccessFlags==D3D11_CPU_ACCESS_WRITE &&
            (desc.BindFlags==D3D11_BIND_VERTEX_BUFFER || desc.BindFlags==D3D11_BIND_INDEX_BUFFER) &&
            !desc.MiscFlags && size>=65536;
        // A buffer has a fixed ByteWidth and only one live mapping.
        // Keep small, frequently discarded constants until the buffer dies.
        reuseScratch = (desc.BindFlags & D3D11_BIND_CONSTANT_BUFFER)
            && size <= 4096 && ARG(3) == D3D11_MAP_WRITE_DISCARD;
    } else if (r->base.cls == &texture_class) {
        D3D11_TEXTURE2D_DESC desc{};
        static_cast<ID3D11Texture2D *>(r->native)->GetDesc(&desc);
        if (!desc.MipLevels || sub>=desc.MipLevels*desc.ArraySize) return E_INVALIDARG;
        rows=std::max(1u,desc.Height>>(sub%desc.MipLevels));
        UINT f=desc.Format;
        if ((f>=70 && f<=84) || (f>=94 && f<=99)) rows=(rows+3)/4;
    } else return E_INVALIDARG;
    auto mode = D3D11_MAP(ARG(3));
    if (mode < D3D11_MAP_READ || mode > D3D11_MAP_WRITE_NO_OVERWRITE) return E_INVALIDARG;
    if (mode == D3D11_MAP_WRITE_DISCARD) ++map_stats.discard;
    else if (mode == D3D11_MAP_WRITE_NO_OVERWRITE) ++map_stats.nooverwrite;
    else ++map_stats.other;
    auto *ctx = owner->native;
    auto *resource=static_cast<ID3D11Resource *>(r->native);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    uint64_t tm0 = map_ns();
    HRESULT hr = ctx->Map(resource, sub, mode, ARG(4), &mapped);
    map_stats.ns_map += map_ns() - tm0;
    if (FAILED(hr)) return hr;
    if(rows){
        uint64_t bytes=uint64_t(rows)*mapped.RowPitch;
        if(!bytes || bytes>UINT32_MAX || (mapped.DepthPitch && bytes>mapped.DepthPitch)){
            ctx->Unmap(resource,sub);
            return E_INVALIDARG;
        }
        size=uint32_t(bytes);
        static uint32_t logged;
        if(logged++<12)void_log("[texture-map] rows %u pitch %u bytes %u mode %u",rows,mapped.RowPitch,size,(unsigned)mode);
    }
    uint32_t guest = reuseScratch ? r->constantScratch : 0;
    if (!guest) {
        uint64_t ta = map_ns();
        // Every non-discard range is fully initialized below before it
        // becomes visible to guest code. Avoid zeroing it a second time.
        guest = mode==D3D11_MAP_WRITE_DISCARD ? void_galloc(size)
                                               : void_heap_alloc(void_process_heap(),size,0);
        map_stats.ns_alloc += map_ns() - ta;
        if (reuseScratch) r->constantScratch = guest;
    }
    if (!guest) {
        ctx->Unmap(resource,sub);
        return E_OUTOFMEMORY;
    }
    if (mode != D3D11_MAP_WRITE_DISCARD) {
        uint64_t tc = map_ns();
        const void *initial=mapped.pData;
        if (mode==D3D11_MAP_WRITE_NO_OVERWRITE) {
            map_stats.noovBytes+=size;
            if (cpuStream && stream_prepare(r,size,mapped.pData)) {
                initial=r->streamShadow;
                map_stats.noovSeeded+=size;
            }
        }
        memcpy(GPTR(guest),initial,size);
        map_stats.ns_copy += map_ns() - tc;
    }
    ctx->AddRef();
    r->mapSlot = {ctx, mapped, guest, size, sub, mode};
    r->mapping = &r->mapSlot;
    MEM32(out) = guest;
    MEM32(out+4) = mapped.RowPitch;
    MEM32(out+8) = mapped.DepthPitch;
    return hr;
}
COM_METHOD(Context, Unmap, 3) {
    if (!ARG(1)) return 0;
    auto *r = static_cast<Child *>(void_com_host(ARG(1)));
    if (!r->mapping || ARG(2)!=r->mapping->sub || r->mapping->ctx != context()->native) {
        void_lift_trap(g_cur_func, "unmatched Unmap");
        return 0;
    }
    finish_mapping(r, true);
    return 0;
}
COM_METHOD(Context, CopyResource, 3) {
    ++frame_counters.copies;
    static unsigned copy_logs;
    if (copy_logs++ < 12) void_log("[copy] dst %08x src %08x",ARG(1),ARG(2));
    if (!ARG(1) || !ARG(2)) return 0;
    auto *dst = static_cast<Child *>(void_com_host(ARG(1)));
    auto *src = static_cast<Child *>(void_com_host(ARG(2)));
    if ((dst->base.cls != &buffer_class && dst->base.cls != &texture_class)
        || dst->base.cls != src->base.cls || dst->device != context()->device
        || src->device != context()->device || dst == src || dst->mapping || src->mapping) {
        void_lift_trap(g_cur_func, "incompatible CopyResource arguments");
        return 0;
    }
    stream_forget(dst);
    context()->native->CopyResource(static_cast<ID3D11Resource *>(dst->native),
                                    static_cast<ID3D11Resource *>(src->native));
    return 0;
}
COM_METHOD(Context, UpdateSubresource, 7) {
    ++frame_counters.uploads;
    if (!ARG(1) || !ARG(4)) return 0;
    auto *r = static_cast<Child *>(void_com_host(ARG(1)));
    if ((r->base.cls != &buffer_class && r->base.cls != &texture_class) || r->device != context()->device) {
        void_lift_trap(g_cur_func, "invalid UpdateSubresource argument");
        return 0;
    }
    uint32_t sub = ARG(2), box = ARG(3), src = ARG(4);
    D3D11_BOX region{};
    static_assert(sizeof region == 24);
    if (box) {
        if (!void_vm_readable(box, 24)) return 0;
        memcpy(&region, GPTR(box), 24);
        if (region.left >= region.right || region.top >= region.bottom || region.front >= region.back) return 0;
    }
    if (r->base.cls == &buffer_class) {
        D3D11_BUFFER_DESC d{};
        static_cast<ID3D11Buffer *>(r->native)->GetDesc(&d);
        if (sub || (box && region.right > d.ByteWidth) ||
            !void_vm_readable(src, box ? region.right-region.left : d.ByteWidth)) return 0;
    } else {
        D3D11_TEXTURE2D_DESC d{};
        static_cast<ID3D11Texture2D *>(r->native)->GetDesc(&d);
        if (!d.MipLevels || sub >= d.MipLevels * d.ArraySize) return 0;
        uint32_t mip = sub % d.MipLevels;
        d.Width = std::max(1u, d.Width >> mip);
        d.Height = std::max(1u, d.Height >> mip);
        if (box) {
            if (region.right > d.Width || region.bottom > d.Height || region.back > 1) return 0;
            d.Width = region.right - region.left;
            d.Height = region.bottom - region.top;
        }
        if (FAILED(texture_span(d, d.Width, d.Height, src, ARG(5)))) return 0;
    }
    stream_forget(r);
    context()->native->UpdateSubresource(static_cast<ID3D11Resource *>(r->native),
        sub, box ? &region : nullptr, GPTR(src), ARG(5), ARG(6));
    return 0;
}
