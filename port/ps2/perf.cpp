#include "ps2/perf.h"

namespace ps2::perf {

Counters& counters()
{
    static Counters c;
    return c;
}

std::atomic<bool> g_count_pixels { false };

} // namespace ps2::perf

#include <chrono>
#include <thread>
#include <x86intrin.h>

namespace ps2::perf {

double tsc_ns()
{
    static const double value = [] {
        auto t0 = std::chrono::steady_clock::now();
        uint64_t c0 = __rdtsc();
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        uint64_t c1 = __rdtsc();
        double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count();
        return c1 > c0 ? ns / static_cast<double>(c1 - c0) : 0.0;
    }();
    return value;
}

} // namespace ps2::perf
