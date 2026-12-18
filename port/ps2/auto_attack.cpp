// Auto-attack requests and state between the host and the game (auto_attack.h).
#include "ps2/auto_attack.h"

#include <atomic>
#include <deque>
#include <mutex>

namespace {

std::mutex g_mutex;
std::deque<int> g_requests;
std::atomic<int> g_scene { 0 };
std::atomic<int> g_on { 0 };
std::atomic<int> g_swinging { 0 };

} // namespace

extern "C" void imoq_auto_attack_request(int what)
{
    if (what < IMOQ_AUTO_ATTACK_OFF || what > IMOQ_AUTO_ATTACK_TOGGLE) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_requests.size() < 4) {
        g_requests.push_back(what);
    }
}

extern "C" int imoq_auto_attack_take(void)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_requests.empty()) {
        return -1;
    }
    int r = g_requests.front();
    g_requests.pop_front();
    return r;
}

extern "C" void imoq_auto_attack_publish(int scene, int on, int swinging)
{
    g_scene.store(scene ? 1 : 0, std::memory_order_relaxed);
    g_on.store(on ? 1 : 0, std::memory_order_relaxed);
    g_swinging.store(swinging ? 1 : 0, std::memory_order_relaxed);
}

extern "C" int imoq_auto_attack_scene(void)
{
    return g_scene.load(std::memory_order_relaxed);
}

extern "C" int imoq_auto_attack_on(void)
{
    return g_on.load(std::memory_order_relaxed);
}

extern "C" int imoq_auto_attack_swinging(void)
{
    return g_swinging.load(std::memory_order_relaxed);
}
