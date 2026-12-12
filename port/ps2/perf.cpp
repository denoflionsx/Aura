#include "ps2/perf.h"

#include <chrono>
#include <thread>

namespace ps2::perf {

Counters& counters()
{
    static Counters c;
    return c;
}

std::atomic<bool> g_count_pixels { false };

double tsc_ns()
{
#if defined(__x86_64__)
    static const double value = [] {
        auto t0 = std::chrono::steady_clock::now();
        uint64_t c0 = ps2::perf::cpu_ticks();
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        uint64_t c1 = ps2::perf::cpu_ticks();
        double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count();
        return c1 > c0 ? ns / static_cast<double>(c1 - c0) : 0.0;
    }();
    return value;
#else
    return 1.0;
#endif
}

} // namespace ps2::perf
