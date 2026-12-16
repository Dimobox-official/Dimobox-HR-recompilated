#include "host.h"

#define KERNEL32 "kernel32.dll"
#define ERROR_INVALID_HANDLE 6u
#define ERROR_NOACCESS 998u
#define CURRENT_PROCESS 0xFFFFFFFFu

WINAPI_EXPORT(KERNEL32, VirtualQueryEx, 4)
{
    if (ARG(0) != CURRENT_PROCESS) {
        void_set_last_error(ERROR_INVALID_HANDLE);
        return 0;
    }
    if (ARG(3) < 28) {
        void_set_last_error(122); /* ERROR_INSUFFICIENT_BUFFER */
        return 0;
    }
    if (!void_vm_writable(ARG(2), 28)) {
        void_set_last_error(ERROR_NOACCESS);
        return 0;
    }
    return void_vm_query(ARG(1), ARG(2));
}

RAW_EXPORT(KERNEL32, InterlockedCompareExchange64)
{
    uint32_t target = ARG(0);
    uint64_t replacement = (uint64_t)ARG(1) | ((uint64_t)ARG(2) << 32);
    uint64_t previous = (uint64_t)ARG(3) | ((uint64_t)ARG(4) << 32);
    if ((target & 7) || !void_vm_writable(target, 8)) {
        void_lift_trap(g_cur_func, "invalid target of InterlockedCompareExchange64");
        return;
    }
    __atomic_compare_exchange_n((uint64_t *)GPTR(target), &previous, replacement, 0,
                                __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    g_eax = (uint32_t)previous;
    g_edx = (uint32_t)(previous >> 32);
    g_esp += 24u;
}

#include <sys/resource.h>
#include <unistd.h>

/* Called under the guest machine lock. Cache one thunk per call site. */
static uint32_t forward(uint32_t *slot, const char *dll, const char *name, int n, const uint32_t *args)
{
    if (!*slot) {
        const void_shim *shim = void_shim_find(dll, name, 0);
        if (!shim) void_fatal("missing host dependency %s!%s", dll, name);
        *slot = void_thunk(shim->fn, shim->name);
    }
    return void_call_guest(*slot, n, args, 1);
}

WINAPI_EXPORT(KERNEL32, CreateSemaphoreExA, 6)
{
    if (ARG(4)) { void_set_last_error(87); return 0; }
    static uint32_t semaphore;
    uint32_t args[] = {ARG(0), ARG(1), ARG(2), ARG(3)};
    return forward(&semaphore, KERNEL32, "CreateSemaphoreA", 4, args);
}

WINAPI_EXPORT("shell32.dll", SHGetSpecialFolderPathA, 4)
{
    static uint32_t folder;
    if (!void_vm_writable(ARG(1), 260)) { void_set_last_error(ERROR_NOACCESS); return 0; }
    uint32_t args[] = {ARG(0), ARG(2) | (ARG(3) ? 0x8000 : 0), 0, 0, ARG(1)};
    return forward(&folder, "shell32.dll", "SHGetFolderPathA", 5, args) == 0;
}

extern uint32_t void_guest_cpu_count(void);
extern uint32_t void_guest_cpu_system_mask(void);

WINAPI_EXPORT(KERNEL32, GetLogicalProcessorInformation, 2)
{
    uint32_t out = ARG(0), length = ARG(1), count = void_guest_cpu_count();
    // x86 SYSTEM_LOGICAL_PROCESSOR_INFORMATION, one core per guest CPU, one package.
    uint32_t size = (count + 1) * 24;
    if (!void_vm_writable(length, 4)) { void_set_last_error(ERROR_NOACCESS); return 0; }
    uint32_t available = MEM32(length);
    MEM32(length) = size;
    if (!out || available < size) { void_set_last_error(122); return 0; }
    if (!void_vm_writable(out, size)) { void_set_last_error(ERROR_NOACCESS); return 0; }
    memset(GPTR(out), 0, size);
    for (uint32_t i=0; i<count; ++i) MEM32(out + i * 24) = 1u << i;
    MEM32(out + count * 24) = void_guest_cpu_system_mask();
    MEM32(out + count * 24 + 4) = 3;
    return 1;
}

WINAPI_EXPORT(KERNEL32, GetModuleHandleExW, 3)
{
    const uint32_t flags = ARG(0), src = ARG(1), out = ARG(2);
    if (!void_vm_writable(out, 4)) { void_set_last_error(ERROR_NOACCESS); return 0; }
    MEM32(out) = 0;
    if ((flags & ~7u) || (flags & 3u) == 3u) { void_set_last_error(87); return 0; }
    uint32_t handle = 0;
    if (flags & 4u) {
        uint32_t base = void_module_exe_base();
        uint32_t size = MEM32(base + MEM32(base + 60) + 80);
        if (src >= base && src - base < size) handle = base;
        else if (src >= 4096 && void_module_path(src & ~4095u)) handle = src & ~4095u;
    } else {
        char *name = src ? void_wstr_utf8(src) : NULL;
        handle = void_module_handle(name);
        free(name);
    }
    if (!handle) { void_set_last_error(126); return 0; }
    // The executable and system pseudo-modules reside for the process lifetime.
    MEM32(out) = handle;
    return 1;
}

WINAPI_EXPORT(KERNEL32, ExpandEnvironmentStringsW, 3)
{
    static uint32_t lookup;
    uint32_t in = ARG(0), out = ARG(1), cap = ARG(2);
    if (!in) { void_set_last_error(87); return 0; }
    uint32_t buf = void_galloc(3 * 65536);
    if (!buf) { void_set_last_error(8); return 0; }
    uint32_t name = buf + 65536, value = name + 65536, n = 0;
    uint32_t i = 0, error = 0;
    while (i < 32768) {
        if (!void_vm_readable(in + i*2, 2)) { error = ERROR_NOACCESS; break; }
        uint16_t ch = MEM16(in + i*2);
        if (!ch) break;
        if (ch == '%') {
            uint32_t j = i + 1;
            while (j < 32768 && void_vm_readable(in + j*2, 2) &&
                   MEM16(in + j*2) && MEM16(in + j*2) != '%') ++j;
            if (j < 32768 && j > i + 1 && void_vm_readable(in + j*2, 2) && MEM16(in + j*2) == '%') {
                uint32_t bytes = (j-i-1)*2;
                memcpy(GPTR(name), GPTR(in + i*2 + 2), bytes);
                MEM16(name + bytes) = 0;
                uint32_t args[] = {name, value, 32768};
                uint32_t got = forward(&lookup, KERNEL32, "GetEnvironmentVariableW", 3, args);
                if (got) {
                    if (got > 32767 - n) { error = 206; break; }
                    memcpy(GPTR(buf + n*2), GPTR(value), got*2);
                    n += got;
                    i = j + 1;
                    continue;
                }
            }
        }
        if (n >= 32767) { error = 206; break; }
        MEM16(buf + n*2) = ch;
        ++i; ++n;
    }
    MEM16(buf + n*2) = 0;
    if (!error && out && cap > n) {
        if (void_vm_writable(out, (n+1)*2)) memcpy(GPTR(out), GPTR(buf), (n+1)*2);
        else error = ERROR_NOACCESS;
    }
    void_gfree(buf);
    if (error) { void_set_last_error(error); return 0; }
    return n + 1;
}

/* FMOD Ex. The engine's audio init (FUN_008d8510) treats any FMOD failure as
 * "no sound" and keeps running, so the port reports no audio drivers until a
 * real FMOD backend exists. FMOD_Memory_Initialize accepts the engine's own
 * alloc/realloc/free callbacks; with no pool and no FMOD allocations it is a
 * successful no-op. */
#define FMOD_OK 0u
#define FMOD_ERR_OUTPUT_NODRIVERS 52u

WINAPI_EXPORT("fmodex.dll", FMOD_Memory_Initialize, 6)
{
    return FMOD_OK;
}

WINAPI_EXPORT("fmod_event.dll", FMOD_EventSystem_Create, 1)
{
    if (ARG(0) && void_vm_writable(ARG(0), 4)) MEM32(ARG(0)) = 0;
    return FMOD_ERR_OUTPUT_NODRIVERS;
}

/* A few engine paths call FMOD even with a null EventSystem (mute toggle
 * FUN_008d6300, per-frame FUN_008d54b0). Action methods succeed silently;
 * object getters fail with FMOD_ERR_INVALID_HANDLE and a null output, which
 * every caller checks before use. */
#define FMOD_ERR_INVALID_HANDLE 30u

static uint32_t fmod_null_out(uint32_t out)
{
    if (out && void_vm_writable(out, 4)) MEM32(out) = 0;
    return FMOD_ERR_INVALID_HANDLE;
}

WINAPI_EXPORT_AS("fmod_event.dll", EventSystem_update,
    "?update@EventSystem@FMOD@@QAG?AW4FMOD_RESULT@@XZ", 0, 1)
{
    return FMOD_OK;
}

WINAPI_EXPORT_AS("fmod_event.dll", EventSystem_set3DListenerAttributes,
    "?set3DListenerAttributes@EventSystem@FMOD@@QAG?AW4FMOD_RESULT@@HPBUFMOD_VECTOR@@000@Z", 0, 6)
{
    return FMOD_OK;
}

WINAPI_EXPORT_AS("fmod_event.dll", EventSystem_getProject,
    "?getProject@EventSystem@FMOD@@QAG?AW4FMOD_RESULT@@PBDPAPAVEventProject@2@@Z", 0, 3)
{
    return fmod_null_out(ARG(2));
}

WINAPI_EXPORT_AS("fmod_event.dll", EventSystem_getCategory,
    "?getCategory@EventSystem@FMOD@@QAG?AW4FMOD_RESULT@@PBDPAPAVEventCategory@2@@Z", 0, 3)
{
    return fmod_null_out(ARG(2));
}

WINAPI_EXPORT_AS("fmod_event.dll", EventSystem_getCategoryByIndex,
    "?getCategoryByIndex@EventSystem@FMOD@@QAG?AW4FMOD_RESULT@@HPAPAVEventCategory@2@@Z", 0, 3)
{
    return fmod_null_out(ARG(2));
}

WINAPI_EXPORT_AS("fmod_event.dll", EventSystem_getEvent,
    "?getEvent@EventSystem@FMOD@@QAG?AW4FMOD_RESULT@@PBDIPAPAVEvent@2@@Z", 0, 4)
{
    return fmod_null_out(ARG(3));
}

WINAPI_EXPORT_AS("fmod_event.dll", EventSystem_load,
    "?load@EventSystem@FMOD@@QAG?AW4FMOD_RESULT@@PBDPAUFMOD_EVENT_LOADINFO@@PAPAVEventProject@2@@Z", 0, 4)
{
    return fmod_null_out(ARG(3));
}

WINAPI_EXPORT_AS("fmod_event.dll", EventSystem_getSystemObject,
    "?getSystemObject@EventSystem@FMOD@@QAG?AW4FMOD_RESULT@@PAPAVSystem@2@@Z", 0, 2)
{
    return fmod_null_out(ARG(1));
}

/* Media Foundation. The game's video init (FUN_00a1f8c0) enumerates decoder
 * MFTs and skips video playback when none are found. The category GUID is
 * passed by value (4 dwords), then flags and five pointers: 10 dwords total. */
WINAPI_EXPORT("mfplat.dll", MFTEnum, 10)
{
    if (ARG(8) && void_vm_writable(ARG(8), 4)) MEM32(ARG(8)) = 0;
    if (ARG(9) && void_vm_writable(ARG(9), 4)) MEM32(ARG(9)) = 0;
    return 0;
}

static uint32_t clipped_bytes(uint64_t bytes) { return bytes > UINT32_MAX ? UINT32_MAX : (uint32_t)bytes; }
WINAPI_EXPORT(KERNEL32, K32GetProcessMemoryInfo, 3)
{
    if (ARG(0) != CURRENT_PROCESS) { void_set_last_error(ERROR_INVALID_HANDLE); return 0; }
    uint32_t out = ARG(1), size = ARG(2) >= 44 ? 44 : 40;
    if (ARG(2) < size) { void_set_last_error(122); return 0; }
    if (!void_vm_writable(out, size)) { void_set_last_error(ERROR_NOACCESS); return 0; }
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage)) { void_set_last_error(1); return 0; }
    unsigned long pages = 0, resident = 0, shared = 0;
    FILE *f = fopen("/proc/self/statm", "r");
    int fields = f ? fscanf(f, "%lu %lu %lu", &pages, &resident, &shared) : 0;
    if (f) fclose(f);
    uint64_t page = (uint64_t)sysconf(_SC_PAGESIZE);
    memset(GPTR(out), 0, size);
    MEM32(out) = size;
    MEM32(out+4) = (uint32_t)(usage.ru_minflt + usage.ru_majflt);
    MEM32(out+8) = clipped_bytes((uint64_t)usage.ru_maxrss * 1024);
    MEM32(out+12) = fields >= 2 ? clipped_bytes(resident * page) : MEM32(out+8);
    if (size == 44 && fields == 3 && resident >= shared)
        MEM32(out+40) = clipped_bytes((resident-shared) * page);
    return 1;
}
