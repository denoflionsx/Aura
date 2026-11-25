// See ui_state_host.h.
#include "ps2/ui_state_host.h"

#include "ps2/game_hooks.h"

#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>

extern "C" int g_swap_count; // libgraph.cpp: the game's frames

namespace ps2 {

namespace {

using Clock = std::chrono::steady_clock;

std::atomic<long long> g_wanted { 0 }; // when the host last asked (steady clock, ms)
std::mutex g_mutex;
imoq_ui_state g_latest;  // (g_mutex)
bool g_have = false;      // (g_mutex)
imoq_ui_state g_filling; // the game thread's own
unsigned g_seq = 0;

long long now_ms()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

} // namespace

void ui_state_want()
{
    g_wanted.store(now_ms(), std::memory_order_relaxed);
}

void ui_state_poll()
{
    if (now_ms() - g_wanted.load(std::memory_order_relaxed) > 1000) {
        return; // (no UI mod drawing: nothing to fill)
    }
    std::memset(&g_filling, 0, sizeof g_filling);
    g_filling.area = -1;
    if (!imoq_fill_ui_state(&g_filling)) {
        return;
    }
    g_filling.seq = ++g_seq;
    g_filling.frames = static_cast<unsigned>(g_swap_count);
    std::lock_guard<std::mutex> lock(g_mutex);
    g_latest = g_filling;
    g_have = true;
}

namespace {
std::atomic<unsigned> g_hud_hidden { 0 };
} // namespace

void hud_set_hidden(unsigned mask)
{
    g_hud_hidden.store(mask, std::memory_order_relaxed);
}

bool ui_state_get(imoq_ui_state* out)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_have) {
        return false;
    }
    *out = g_latest;
    return true;
}

} // namespace ps2

extern "C" int imoq_hud_hidden(int part)
{
    return part >= 0 && part < 32 && (ps2::g_hud_hidden.load(std::memory_order_relaxed) >> part & 1u) ? 1 : 0;
}
