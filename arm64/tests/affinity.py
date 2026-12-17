"""Exercise the generated guest CPU policy against synthetic Android CPU masks."""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

core = Path(__file__).resolve().parents[1] / "core"
sys.path.insert(0, str(core))
from guest_schedule import adjust_scheduler

MOCKS = r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CPU_SETSIZE 16
#define CPU_ISSET(i,m) (*(m) & (1u << (i)))
#define CPU_SET(i,m) (*(m) |= 1u << (i))
#define CPU_ZERO(m) (*(m) = 0)
#define void_log(...) ((void)0)
#define getenv(name) (sample->disabled ? "0" : NULL)
#define pthread_once(key,fn) fn()

typedef struct {
    const char *name;
    long values[CPU_SETSIZE];
    unsigned allowed, expected;
    int freq_only, failed, disabled;
} Case;
static const Case *sample;
static unsigned big_cores, native_worker_original_mask, applied, calls;
static int big_cores_count, native_worker_original_valid;
static uint64_t ticks;
static uint64_t now_ns(void) { return ticks; }
static long cpu_value(int cpu, const char *name) {
    const char *file = sample->freq_only ? "cpufreq/cpuinfo_max_freq" : "cpu_capacity";
    return strcmp(name,file)==0 ? sample->values[cpu] : -1;
}
static int sched_getaffinity(int id, size_t size, unsigned *out) {
    if (sample->failed || id || size!=sizeof *out) return -1;
    *out=sample->allowed;
    return 0;
}
static int sched_setaffinity(int id, size_t size, const unsigned *in) {
    ++calls;
    applied=*in;
    return 0;
}
"""

CHECK = r"""
int main(void) {
    static const Case cases[] = {
        {"single prime", {400,400,400,760,760,760,760,1024}, 0xff,0xf8},
        {"two prime", {400,400,680,680,680,680,1024,1024}, 0xff,0xc0},
        {"restricted prime pair", {400,400,680,680,680,680,1024,1024}, 0x7f,0x40},
        {"prime unavailable", {400,400,400,760,760,760,760,1024}, 0x7f,0x78},
        {"restricted workers", {400,400,400,760,760,760,760,1024}, 0xa3,0xa0},
        {"only little allowed", {400,400,400,760,760,760,760,1024}, 0x07,0},
        {"two tiers only", {430,430,430,1024}, 0xf,0x08},
        {"unsorted tiers", {1024,450,700,400,700}, 0x1f,0x15},
        {"frequency fallback", {2000,2000,2700,2700,3400}, 0x1f,0x1c,1},
        {"homogeneous", {800,800,800,800}, 0xf,0},
        {"incomplete sysfs", {300,600,0,1000}, 0xf,0},
        {"unknown", {0}, 0xff,0},
        {"no allowed mask", {400,760,1024}, 0x7,0,0,1},
        {"opted out", {400,760,1024}, 0x7,0,0,0,1}
    };
    const unsigned count=sizeof cases/sizeof cases[0];
    for (unsigned i=0; i<count; ++i) {
        sample=cases+i;
        big_cores=big_cores_count=native_worker_original_valid=0;
        native_worker_original_mask=applied=calls=0;
        ticks+=2000000000ull;
        pin_guest_thread();
        pin_guest_thread();
        if (applied!=sample->expected || calls!=!!sample->expected ||
            big_cores_count!=__builtin_popcount(applied) ||
            (!sample->failed && native_worker_original_mask!=sample->allowed)) {
            printf("%s expected %x got %x (%u calls)\n",
                   sample->name,sample->expected,applied,calls);
            return 1;
        }
    }
    printf("%u synthetic CPU affinity cases passed\n",count);
    return 0;
}
"""

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="clang.exe")
    cc = parser.parse_args().cc
    source = adjust_scheduler((core/"deps/win32/host/threads.c").read_text("utf8"))
    start = source.index("static void big_cores_init(void)\n{")
    end = source.index("enum { NATIVE_AFFINITY_SCOPES", start)
    with tempfile.TemporaryDirectory() as tmp:
        file = Path(tmp)/"affinity.c"
        file.write_text("\n".join((MOCKS,source[start:end],CHECK)),encoding="utf8")
        exe = file.with_suffix(".exe")
        subprocess.run([cc,"--target=x86_64-w64-windows-gnu","-O2","-std=gnu11",
                        "-static",file,"-o",exe],check=True)
        subprocess.run([exe],check=True,timeout=10)

if __name__=="__main__":
    main()
