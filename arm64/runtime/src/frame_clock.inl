// The interval is measured immediately after native Present, before limiting
// the producer. Keep playback, loading, paused surfaces and menus separate.
struct FrameClock {
    static constexpr unsigned window=120;
    uint64_t previous=0, elapsed=0, work=0, native=0, paced=0, reacquire=0;
    unsigned count=0, over12=0, over20=0;
    uint32_t intervals[window]{};

    void reset() {
        previous=elapsed=work=native=paced=reacquire=0;
        count=over12=over20=0;
    }
    void add(bool game,uint64_t submitted,uint64_t cpuNs,uint64_t gpuWait,
             uint64_t sleepNs,uint64_t lockNs,unsigned fps) {
        if (!game) { reset(); return; }
        if (!previous || submitted<=previous) { previous=submitted; return; }
        const uint64_t dt=submitted-previous;
        previous=submitted;
        intervals[count++]=uint32_t(std::min<uint64_t>(dt/1000,UINT32_MAX));
        elapsed+=dt;
        work+=cpuNs;
        native+=gpuWait;
        paced+=sleepNs;
        reacquire+=lockNs;
        if (dt>12500000) ++over12;
        if (dt>20000000) ++over20;
        if (count!=window) return;
        std::sort(intervals,intervals+window);
        void_log("[frames] n=%u target=%u elapsed_us=%llu fps=%.2f median_us=%u p95_us=%u p99_us=%u max_us=%u over12_5=%u over20=%u cpu_us=%u native_us=%u pace_us=%u lock_us=%u",
            window,fps,(unsigned long long)(elapsed/1000),window*1.e9/double(elapsed),
            intervals[59],intervals[113],intervals[118],intervals[119],over12,over20,
            unsigned(work/(window*1000)),unsigned(native/(window*1000)),
            unsigned(paced/(window*1000)),unsigned(reacquire/(window*1000)));
        reset();
        previous=submitted;
    }
};

// A small scheduler overrun should not permanently shift the frame phase.
// Resynchronise on longer stalls and never try to repay multiple missed frames.
static uint64_t next_frame_deadline(uint64_t deadline,uint64_t now,uint64_t period) {
    if (!deadline || (now>deadline && now-deadline>period/5)
        || (deadline>now && deadline-now>period)) return now+period;
    return deadline+period;
}
