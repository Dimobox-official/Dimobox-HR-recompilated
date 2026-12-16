// Only CPU-written, dynamic VB/IB data. A shadow is created on the first
// NO_OVERWRITE, never while a stream is only receiving WRITE_DISCARD.
static size_t stream_resident;
static void stream_forget(Child *c) {
    if (!c->streamShadow) return;
    stream_resident-=c->streamBytes;
    free(c->streamShadow);
    c->streamShadow=nullptr;
    c->streamBytes=0;
}
static bool stream_prepare(Child *c, uint32_t size, const void *initial) {
    if (c->streamShadow) return c->streamBytes==size;
    if (!size || size>16u*1024u*1024u || stream_resident+size>48u*1024u*1024u) return false;
    c->streamShadow=static_cast<uint8_t *>(malloc(size));
    if (!c->streamShadow) return false;
    memcpy(c->streamShadow,initial,size);
    c->streamBytes=size;
    stream_resident+=size;
    return true;
}
static uint32_t stream_commit(void *mapped, const void *guest, uint8_t *shadow, uint32_t size) {
    auto *dst=static_cast<uint8_t *>(mapped);
    auto *src=static_cast<const uint8_t *>(guest);
    uint32_t count=0;
    for (uint32_t pos=0;pos<size;) {
        uint32_t end=pos+std::min(512u,size-pos);
        if (memcmp(src+pos,shadow+pos,end-pos)==0) { pos=end; continue; }
        const uint32_t start=pos;
        while (pos<end) {
            if (src[pos]==shadow[pos]) { ++pos; continue; }
            const uint32_t first=pos++;
            while (pos<end && src[pos]!=shadow[pos]) ++pos;
            const uint32_t length=pos-first;
            memcpy(dst+first,src+first,length);
            count+=length;
        }
        memcpy(shadow+start,src+start,end-start);
    }
    return count;
}
