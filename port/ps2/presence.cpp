// See presence.h.
#include "ps2/presence.h"

#include "ps2/game_hooks.h"

#include <atomic>
#include <chrono>
#include <mutex>

namespace ps2 {

namespace {
std::atomic<bool> g_wanted { false };
std::mutex g_mutex;
imoq_presence g_latest; // (g_mutex)
bool g_have = false;    // (g_mutex)
} // namespace

void presence_poll()
{
    if (!g_wanted.load(std::memory_order_relaxed)) {
        return;
    }
    static std::chrono::steady_clock::time_point last {};
    const auto now = std::chrono::steady_clock::now();
    if (now - last < std::chrono::seconds(1)) {
        return;
    }
    last = now;
    imoq_presence p {};
    if (!imoq_fill_presence(&p)) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_latest = p;
    g_have = true;
}

bool presence_get(imoq_presence* out)
{
    g_wanted.store(true, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(g_mutex);
    *out = g_latest;
    return g_have;
}

} // namespace ps2
