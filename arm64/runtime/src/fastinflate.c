/* Only the two 1.1.3.0 archive readers, 410E27 and 82D8A3. Both retain
 * their own input blocks, callbacks and interlocked progress reporting.
 * The third inflate caller (AF0E9C, Z_SYNC_FLUSH) always stays translated.
 * No native pointer is stored in the guest z_stream or its private state. */
#include "host.h"
#include <zlib.h>
#include <stdlib.h>
#include <string.h>

extern void __real_sub_00AF31B0(void);
enum { CHUNK=65536, STREAM_SIZE=56, MAX_STEPS=4096 };
typedef struct { uint32_t src, count, flush; } Step;
typedef struct {
    z_stream z;
    uint32_t stream, state, used;
    unsigned char initial[STREAM_SIZE];
    unsigned char out[CHUNK];
    Step history[MAX_STEPS];
} ArchiveInflater;

static pthread_once_t once=PTHREAD_ONCE_INIT;
static pthread_key_t key;
static int key_error;
static uint64_t bytes, calls, fallbacks;
uint64_t hr_inflate_bytes(void) { return __atomic_load_n(&bytes,__ATOMIC_RELAXED); }
uint64_t hr_inflate_calls(void) { return __atomic_load_n(&calls,__ATOMIC_RELAXED); }
uint64_t hr_inflate_fallbacks(void) { return __atomic_load_n(&fallbacks,__ATOMIC_RELAXED); }

static void release_inflater(void *opaque) {
    ArchiveInflater *a=opaque;
    inflateEnd(&a->z);
    free(a);
}
static void make_key(void) { key_error=pthread_key_create(&key,release_inflater); }

/* A native stream may already have consumed many chunks when a later
 * checksum, size or range fails. Rebuild the guest window from retained
 * input before delegating. Do not publish previously delivered output twice. */
static void replay(ArchiveInflater *a) {
    const uint32_t s=a->stream, sp=g_esp, flush=g_edx;
    unsigned char current[STREAM_SIZE];
    memcpy(current,GPTR(s),STREAM_SIZE);
    const uint32_t temp=void_galloc(CHUNK);
    if (!temp) { void_lift_trap(s,"inflate replay allocation failed"); return; }
    memcpy(GPTR(s),a->initial,STREAM_SIZE);
    for (uint32_t i=0;i<a->used;i++) {
        const Step *step=&a->history[i];
        MEM32(s)=step->src;
        MEM32(s+4)=step->count;
        MEM32(s+12)=temp;
        MEM32(s+16)=CHUNK;
        g_ecx=s; g_edx=step->flush; g_esp=sp;
        __real_sub_00AF31B0();
    }
    g_ecx=s; g_edx=flush; g_esp=sp;
    memcpy(GPTR(s),current,STREAM_SIZE);
    void_gfree(temp);
}

static int archive_inflate(void) {
    const uint32_t s=g_ecx, flush=g_edx;
    if ((flush!=Z_NO_FLUSH && flush!=Z_FINISH) ||
        (s-g_esp!=0x14 && s-g_esp!=0x1c) || !void_vm_writable(s,STREAM_SIZE)) return 0;
    const uint32_t state=MEM32(s+28);
    if (!state || !void_vm_readable(state,56) || MEM32(state)!=0 ||
        MEM32(state+8)!=1 || MEM32(state+36)!=15 || MEM32(state+52)!=0 ||
        MEM32(s+32)!=0xAF6B20 || MEM32(s+36)!=0xAF6B00) return 0;
    const uint32_t src=MEM32(s), n=MEM32(s+4), dst=MEM32(s+12);
    const uint32_t in=MEM32(s+8), out=MEM32(s+20);
    if (pthread_once(&once,make_key) || key_error) return 0;
    ArchiveInflater *a=pthread_getspecific(key);
    if (!a) {
        if (in || out || !n) return 0;
        a=malloc(sizeof *a);
        if (!a) return 0;
        memset(&a->z,0,sizeof a->z);
        if (inflateInit(&a->z)!=Z_OK) { free(a); return 0; }
        if (pthread_setspecific(key,a)) { release_inflater(a); return 0; }
        a->stream=0;
    }
    if (!a->stream) {
        if (in || out || !n || inflateReset(&a->z)!=Z_OK) return 0;
        a->stream=s;
        a->state=state;
        a->used=0;
        memcpy(a->initial,GPTR(s),STREAM_SIZE);
    } else if (a->stream!=s || a->state!=state) {
        return 0;
    }
    z_stream *z=&a->z;
    if (a->used==MAX_STEPS || MEM32(s+16)!=CHUNK || z->total_in!=in ||
        z->total_out!=out || !src || !dst || (n && !void_vm_readable(src,n))) goto fail;
    z->next_in=GPTR(src);
    z->avail_in=n;
    z->next_out=a->out;
    z->avail_out=CHUNK;
    const int rc=inflate(z,(int)flush);
    const uint32_t wrote=CHUNK-z->avail_out;
    if ((rc!=Z_OK && rc!=Z_STREAM_END && rc!=Z_BUF_ERROR) ||
        z->total_in>UINT32_MAX || z->total_out>UINT32_MAX ||
        (wrote && !void_vm_writable(dst,wrote))) goto fail;
    if (wrote) memcpy(GPTR(dst),a->out,wrote);
    a->history[a->used++]=(Step){src,n,flush};
    MEM32(s)=src+n-z->avail_in;
    MEM32(s+4)=z->avail_in;
    MEM32(s+8)=(uint32_t)z->total_in;
    MEM32(s+12)=dst+wrote;
    MEM32(s+16)=z->avail_out;
    MEM32(s+20)=(uint32_t)z->total_out;
    MEM32(s+44)=(uint32_t)z->data_type;
    MEM32(s+48)=(uint32_t)z->adler;
    // Both loops drain an exactly full last block with one extra call.
    if (flush==Z_FINISH && z->avail_out) a->stream=0;
    __atomic_fetch_add(&bytes,wrote,__ATOMIC_RELAXED);
    __atomic_fetch_add(&calls,1,__ATOMIC_RELAXED);
    // Both callers overwrite ECX/EDX and flags before use. Plain RET.
    g_eax=(uint32_t)rc;
    g_esp+=4;
    return 1;
fail:
    if (a->used) replay(a);
    a->stream=0;
    return 0;
}

void __wrap_sub_00AF31B0(void) {
    if (archive_inflate()) return;
    __atomic_fetch_add(&fallbacks,1,__ATOMIC_RELAXED);
    __real_sub_00AF31B0();
}
