// Skills and items without a menu, the shared state: see actions.h.
#include "ps2/actions.h"

#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace {

std::mutex g_mutex;
bool g_active;
std::vector<imoq_action_entry> g_entries;
std::deque<std::pair<int, int>> g_uses;
std::string g_said;
int g_notice;

} // namespace

extern "C" void imoq_actions_publish(int active, const imoq_action_entry* entries, int n)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_active = active != 0;
    g_entries.assign(entries, entries + (n > 0 ? n : 0));
    if (!g_active) {
        g_uses.clear(); // a use asked for while Kite can't act is dropped, not kept for later
    }
    imoq_target_set_active(active); // (targeting works while actions do)
}

extern "C" void imoq_actions_menu_open(void)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_active) {
        g_active = false;
        g_uses.clear();
        imoq_target_set_active(0);
    }
}

extern "C" int imoq_actions_entries(imoq_action_entry* out, int max, int* active)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (active) {
        *active = g_active;
    }
    int n = 0;
    for (; n < max && n < (int)g_entries.size(); n++) {
        out[n] = g_entries[n];
    }
    return n;
}

extern "C" void imoq_action_use(int kind, int id)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_active && (kind == IMOQ_ACTION_SKILL || kind == IMOQ_ACTION_ITEM) && g_uses.size() < 4) {
        g_uses.emplace_back(kind, id);
    }
}

extern "C" int imoq_action_take(int* kind, int* id)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_uses.empty()) {
        return 0;
    }
    *kind = g_uses.front().first;
    *id = g_uses.front().second;
    g_uses.pop_front();
    return 1;
}

extern "C" void imoq_actions_say(const char* text, int kind)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_said = text ? text : "";
    g_notice = kind;
}

extern "C" int imoq_actions_said(char* text, int size)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (text && size > 0) {
        std::snprintf(text, size, "%s", g_said.c_str());
    }
    return std::exchange(g_notice, 0);
}
