// Target lock requests between the host and the game (targeting.h).
#include "ps2/targeting.h"

#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>

namespace {

std::mutex g_mutex;
std::atomic<bool> g_active { false };
std::atomic<bool> g_locked { false };
std::atomic<int> g_party { -1 };
std::deque<int> g_requests;
unsigned g_key;       // (input.target: one at a time)
unsigned g_hover_key; // (input.hover_target) and when it was last asked for
std::chrono::steady_clock::time_point g_hover_at;

} // namespace

extern "C" void imoq_target_set_active(int active)
{
    g_active.store(active != 0, std::memory_order_relaxed);
    if (!active) {
        imoq_target_publish(0, -1);
        std::lock_guard<std::mutex> lock(g_mutex);
        g_requests.clear();
        g_key = 0;
    }
}

extern "C" int imoq_target_active(void)
{
    return g_active.load(std::memory_order_relaxed) ? 1 : 0;
}

extern "C" void imoq_target_publish(int locked, int party_index)
{
    g_locked.store(locked || party_index >= 0, std::memory_order_relaxed);
    g_party.store(party_index, std::memory_order_relaxed);
}

extern "C" int imoq_target_locked(void)
{
    return g_locked.load(std::memory_order_relaxed);
}

extern "C" int imoq_target_party_index(void)
{
    return g_party.load(std::memory_order_relaxed);
}

extern "C" void imoq_target_request(int r)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_active.load(std::memory_order_relaxed) && g_requests.size() < 4) {
        g_requests.push_back(r);
    }
}

extern "C" int imoq_target_take(void)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_requests.empty()) {
        return 0;
    }
    int r = g_requests.front();
    g_requests.pop_front();
    return r;
}

extern "C" void imoq_target_key(unsigned key)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_active.load(std::memory_order_relaxed)) {
        g_key = key;
    }
}

extern "C" unsigned imoq_target_key_take(void)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    unsigned k = g_key;
    g_key = 0;
    return k;
}

extern "C" void imoq_target_hover(unsigned key)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_hover_key = key;
    g_hover_at = std::chrono::steady_clock::now();
}

extern "C" unsigned imoq_target_hover_get(void)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_hover_key || std::chrono::steady_clock::now() - g_hover_at > std::chrono::milliseconds(100)) {
        return 0;
    }
    return g_hover_key;
}
