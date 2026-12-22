// See infection_ap.h.
#include "ps2/infection_ap.h"

#include "host/config_file.h"
#include "ps2/game_hooks.h"
#include "ps2/pine_server.h"

#include <atomic>
#include <cstdlib>
#include <mutex>

namespace ps2 {

namespace {
std::atomic<bool> g_on { false };
std::mutex g_mutex;
std::vector<ApNotice> g_notices; // (g_mutex)
} // namespace

void infection_ap_start()
{
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
    if (!imoq_infection_there()) {
        return; // (the self test)
    }
    const std::string v = host::config::get("archipelago-infection");
    if (v.empty() || v == "false" || v == "off" || v == "no" || v == "0") {
        return;
    }
    const int port = std::atoi(v.c_str()); // (0: "true", PCSX2's own place)
    g_on = pine::start(port > 1 ? port : 0, "SLUS-20267", imoq_infection_memory);
#endif
}

bool infection_ap_on()
{
    return g_on.load(std::memory_order_relaxed);
}

void ap_notice(std::string text, uint32_t rgb)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_notices.size() >= 32) { // (no overlay taking them)
        g_notices.erase(g_notices.begin());
    }
    g_notices.push_back({ std::move(text), rgb });
}

std::vector<ApNotice> take_ap_notices()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    std::vector<ApNotice> out;
    out.swap(g_notices);
    return out;
}

} // namespace ps2
