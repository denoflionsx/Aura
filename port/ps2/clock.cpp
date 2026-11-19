// See clock.h.
#include "ps2/clock.h"

#include <atomic>
#include <cstdlib>

namespace ps2 {

namespace {
const auto g_start = std::chrono::steady_clock::now();
std::atomic<long long> g_fields { 0 };
constexpr long long kFieldNs = 1000000000LL * 1001 / 60000; // NTSC field
} // namespace

bool deterministic()
{
    static const bool on = [] {
        const char* e = std::getenv("IMOQ_DETERMINISTIC");
        return e && *e && *e != '0';
    }();
    return on;
}

std::chrono::steady_clock::time_point clock_now()
{
    if (!deterministic()) {
        return std::chrono::steady_clock::now();
    }
    return g_start + std::chrono::nanoseconds(g_fields.load(std::memory_order_acquire) * kFieldNs);
}

void clock_advance_field()
{
    g_fields.fetch_add(1, std::memory_order_acq_rel);
}

} // namespace ps2
