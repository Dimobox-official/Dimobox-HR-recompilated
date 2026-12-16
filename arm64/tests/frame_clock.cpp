// Deterministic host check for the same frame accounting used by Present.
#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "frame_clock:%d failed: %s\n", __LINE__, #expr); \
    std::exit(1); \
} } while (false)

static unsigned reports;
static char last[512];
static void void_log(const char *format, ...) {
    va_list args;
    va_start(args, format);
    const int used = std::vsnprintf(last, sizeof last, format, args);
    va_end(args);
    CHECK(used > 0 && unsigned(used) < sizeof last);
    ++reports;
}

#include "../runtime/src/frame_clock.inl"

static void deadlines() {
    const uint64_t at = 987654321000ull;
    for (unsigned fps : {30u, 60u, 90u, 120u}) {
        const uint64_t p = 1000000000ull / fps, tolerance = p / 5;
        CHECK(next_frame_deadline(0, at, p) == at + p);
        CHECK(next_frame_deadline(at, at, p) == at + p);
        CHECK(next_frame_deadline(at, at + tolerance, p) == at + p);
        CHECK(next_frame_deadline(at, at + tolerance + 1, p) == at + tolerance + 1 + p);
        CHECK(next_frame_deadline(at, at + 7*p, p) == at + 8*p);
        CHECK(next_frame_deadline(at + p, at, p) == at + 2*p);
        CHECK(next_frame_deadline(at + p + 1, at, p) == at + p);
        // Repeated short overruns do not gradually shift the target phase.
        uint64_t target = at;
        for (unsigned i = 1; i <= 1000; ++i) {
            target = next_frame_deadline(target, target + tolerance, p);
            CHECK(target == at + i*p);
        }
    }
}

struct FakePresent {
    FrameClock clock;
    uint64_t now = 123456789000ull;
    void submit(uint64_t dt, bool playing = true) {
        now += dt;
        clock.add(playing, now, 4000000, 1000000, 2500000, 500000, 120);
    }
    void empty(uint64_t previous) const {
        CHECK(clock.previous == previous && clock.count == 0);
        CHECK(!clock.elapsed && !clock.over12 && !clock.over20);
        CHECK(!clock.work && !clock.native && !clock.paced && !clock.reacquire);
    }
};

static void measurements() {
    FakePresent p;
    p.submit(0);
    p.empty(p.now);
    // A permutation of 0.5, 1, ... 60 ms tests sorting and exact thresholds.
    for (unsigned i = 0; i < 120; ++i) {
        const unsigned n = (i * 37 + 63) % 120 + 1;
        p.now += n * 500000ull;
        p.clock.add(true, p.now, n*100000, 2000999, 3001000, 400999, 90);
        CHECK(reports == (i == 119 ? 1u : 0u));
    }
    CHECK(!std::strcmp(last,
        "[frames] n=120 target=90 elapsed_us=3630000 fps=33.06 median_us=30000 "
        "p95_us=57000 p99_us=59500 max_us=60000 over12_5=95 over20=80 "
        "cpu_us=6050 native_us=2000 pace_us=3001 lock_us=400"));
    // Retain the last submission as the first timestamp of the next window.
    p.empty(p.now);
    for (unsigned i = 0; i < 120; ++i) p.submit(8333333);
    CHECK(reports == 2);
    CHECK(!std::strcmp(last,
        "[frames] n=120 target=120 elapsed_us=999999 fps=120.00 median_us=8333 "
        "p95_us=8333 p99_us=8333 max_us=8333 over12_5=0 over20=0 "
        "cpu_us=4000 native_us=1000 pace_us=2500 lock_us=500"));
    p.empty(p.now);
}

static void resets() {
    FakePresent p;
    const unsigned before = reports;
    p.submit(0);
    for (unsigned i = 0; i < 119; ++i) p.submit(21000000);
    CHECK(p.clock.count == 119 && p.clock.over20 == 119);
    p.submit(4000000000ull, false);
    p.empty(0);
    p.submit(10000000000ull);
    p.empty(p.now);
    p.submit(12500000);
    p.submit(12500001);
    p.submit(20000000);
    p.submit(20000001);
    CHECK(p.clock.over12 == 3 && p.clock.over20 == 1);
    // A duplicated or backward timestamp re-anchors without a fake interval.
    p.submit(0);
    p.now -= 5000000;
    p.submit(0);
    CHECK(p.clock.previous == p.now && p.clock.count == 4);
    CHECK(p.clock.elapsed == 65000002);
    p.submit(1000000);
    CHECK(p.clock.elapsed == 66000002 && p.clock.intervals[4] == 1000);
    p.clock.reset();
    p.empty(0);
    p.submit(0);
    const uint64_t stall = (uint64_t(UINT32_MAX) + 1) * 1000;
    p.submit(stall);
    CHECK(p.clock.intervals[0] == UINT32_MAX && p.clock.elapsed == stall);
    CHECK(reports == before);
}

int main() {
    deadlines();
    measurements();
    resets();
    std::puts("Frame clock passed (deadlines, two 120-frame reports, resets and stalls)");
}
