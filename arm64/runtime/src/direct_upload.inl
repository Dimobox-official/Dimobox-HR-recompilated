// The two 1.1.3.0 upload helpers expose the exact byte count, unlike a bare
// Map/Unmap pair. Leave unknown resources and partial constants to the guest.
static uint32_t direct_cb, direct_ring;
static uint64_t ring_capacity, ring_written;
extern "C" void __real_sub_00A08260(void);
extern "C" void __real_sub_00A0E820(void);

// Inlined DISCARD calls publish exactly this prefix and can leave the
// remainder of the small constants untouched. Reuse the normal scratch and
// copy its full contents, including the tail, exactly as finish_mapping does.
extern "C" int hr_inline_discard(uint32_t owner,uint32_t handle,uint32_t src,uint32_t bytes) {
    if (!bytes || bytes>4096 || owner!=MEM32(0x196793C) || !owner || !handle ||
        !void_vm_readable(handle,16) || !void_vm_readable(owner,16) ||
        MEM32(handle)!=buffer_class.vtable || MEM32(owner)!=context_class.vtable)
        return 0;
    auto *r=static_cast<Child *>(void_com_host(handle));
    auto *c=static_cast<Context *>(void_com_host(owner));
    if(r->base.cls!=&buffer_class || c->base.cls!=&context_class ||
       r->device!=c->device || r->mapping || !r->constantScratch ||
       !src || bytes-1>UINT32_MAX-src || !void_vm_readable(src,bytes)) return 0;
    auto *buffer=static_cast<ID3D11Buffer *>(r->native);
    D3D11_BUFFER_DESC desc{};
    buffer->GetDesc(&desc);
    if(desc.Usage!=D3D11_USAGE_DYNAMIC || desc.CPUAccessFlags!=D3D11_CPU_ACCESS_WRITE ||
       desc.BindFlags!=D3D11_BIND_CONSTANT_BUFFER || desc.MiscFlags ||
       bytes>desc.ByteWidth || desc.ByteWidth>4096) return 0;
    ++frame_counters.maps;
    ++map_stats.discard;
    D3D11_MAPPED_SUBRESOURCE mapped{};
    uint64_t t=map_ns();
    HRESULT hr=c->native->Map(buffer,0,D3D11_MAP_WRITE_DISCARD,0,&mapped);
    map_stats.ns_map+=map_ns()-t;
    if(hr==0) {
        t=map_ns();
        void *scratch=GPTR(r->constantScratch);
        memmove(scratch,GPTR(src),bytes);
        memcpy(mapped.pData,scratch,desc.ByteWidth);
        ++direct_cb;
        map_stats.bytes+=desc.ByteWidth;
        map_stats.ns_copy+=map_ns()-t;
        t=map_ns();
        c->native->Unmap(buffer,0);
        map_stats.ns_unmap+=map_ns()-t;
    }
    return 1; // source branches to the same continuation if Map fails
}

template<bool ring>
static bool direct_upload() {
    const uint32_t obj=g_ecx, src=ARG(0), bytes=ARG(1);
    if (!obj || !bytes || !src || bytes-1 > UINT32_MAX-src ||
        !void_vm_readable(obj,ring ? 0x28 : 4) ||
        (ring && !void_vm_writable(obj+0x10,0x18))) return false;
    const uint32_t slot=ring ? (MEM32(obj+0x10)+1u)&3u : 0;
    const uint32_t handle=MEM32(obj+4*slot), owner=MEM32(0x196793C);
    if (!handle || !owner || !void_vm_readable(handle,16) || !void_vm_readable(owner,16) ||
        MEM32(handle)!=buffer_class.vtable || MEM32(owner)!=context_class.vtable) return false;
    auto *r=static_cast<Child *>(void_com_host(handle));
    auto *c=static_cast<Context *>(void_com_host(owner));
    if (r->base.cls!=&buffer_class || c->base.cls!=&context_class ||
        r->device!=c->device || r->mapping) return false;
    auto *buffer=static_cast<ID3D11Buffer *>(r->native);
    D3D11_BUFFER_DESC desc{};
    buffer->GetDesc(&desc);
    if (desc.Usage!=D3D11_USAGE_DYNAMIC || desc.CPUAccessFlags!=D3D11_CPU_ACCESS_WRITE ||
        desc.MiscFlags || bytes>desc.ByteWidth || !void_vm_readable(src,bytes)) return false;
    if (ring) {
        if ((desc.BindFlags!=D3D11_BIND_VERTEX_BUFFER && desc.BindFlags!=D3D11_BIND_INDEX_BUFFER) ||
            (r->streamShadow && r->streamBytes!=desc.ByteWidth)) return false;
    } else {
        if (desc.BindFlags!=D3D11_BIND_CONSTANT_BUFFER || bytes!=desc.ByteWidth) return false;
        // Let normal Map allocate the persistent scratch on first use. Mirror
        // later full writes so any partial fallback sees the same tail bytes.
        if (bytes<=4096 && !r->constantScratch) return false;
    }

    // Nothing below can retry the original call. Even a failed Map advances
    // the ring and stamps the frame in the translated helper.
    if (ring) {
        MEM32(obj+0x10)=slot;
        MEM32(obj+0x20)=MEM32(0x173A5C0);
        MEM32(obj+0x24)=MEM32(0x173A5C4);
    }
    ++frame_counters.maps;
    if (ring) ++map_stats.nooverwrite;
    else ++map_stats.discard;
    auto *ctx=c->native;
    D3D11_MAPPED_SUBRESOURCE mapped{};
    uint64_t t=map_ns();
    const HRESULT hr=ctx->Map(buffer,0,ring ? D3D11_MAP_WRITE_NO_OVERWRITE :
                                D3D11_MAP_WRITE_DISCARD,0,&mapped);
    map_stats.ns_map+=map_ns()-t;
    const uint32_t vt=MEM32(owner);
    if (hr==0) {
        t=map_ns();
        memcpy(mapped.pData,GPTR(src),bytes);
        if (ring) {
            if (r->streamShadow) memcpy(r->streamShadow,GPTR(src),bytes);
            ++direct_ring;
            ring_capacity+=desc.ByteWidth;
            ring_written+=bytes;
            map_stats.noovBytes+=desc.ByteWidth;
            map_stats.noovCommitted+=bytes;
        } else {
            if (r->constantScratch) memmove(GPTR(r->constantScratch),GPTR(src),bytes);
            ++direct_cb;
        }
        map_stats.bytes+=bytes;
        map_stats.ns_copy+=map_ns()-t;
        t=map_ns();
        ctx->Unmap(buffer,0);
        map_stats.ns_unmap+=map_ns()-t;
        // Final ADD ESP,12 before the Unmap COM thunk. The two prologues
        // save different numbers of registers. COM only updates EAX and ESP.
        g_ecx=ring ? owner : vt;
        g_edx=vt;
        g_flag_k=FK_ADD;
        g_flag_a=g_esp-(ring ? 36u : 32u);
        g_flag_b=12;
        g_flag_cf=(g_flag_a+12u<g_flag_a);
    } else {
        // The helper branches on TEST EAX,EAX, skipping copy and Unmap.
        g_ecx=ring ? vt : g_esp-16u;
        g_edx=ring ? slot : vt;
        g_flag_k=FK_TEST;
        g_flag_a=g_flag_b=uint32_t(hr);
        g_flag_cf=0;
    }
    g_eax=uint32_t(hr);
    g_esp+=12; // thiscall, RET 8
    return true;
}

extern "C" void __wrap_sub_00A08260(void) {
    if (!direct_upload<true>()) __real_sub_00A08260();
}
extern "C" void __wrap_sub_00A0E820(void) {
    if (!direct_upload<false>()) __real_sub_00A0E820();
}
