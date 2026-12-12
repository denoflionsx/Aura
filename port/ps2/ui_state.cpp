// See ui_state_host.h.
#include "include/pc_frames.h"
#include "ps2/ui_state_host.h"

#include "ps2/game_hooks.h"
#include "ps2/memory.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <vector>


namespace ps2 {

namespace {

using Clock = std::chrono::steady_clock;

std::atomic<long long> g_wanted { 0 }; // when the host last asked (steady clock, ms)
std::mutex g_mutex;
std::shared_ptr<const imoq_ui_state> g_latest; // (g_mutex) a new one each fill: the host holds it for its frame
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
    std::shared_ptr<imoq_ui_state> filling;
    {
        HostAllocScope host_alloc;
        filling = std::make_shared<imoq_ui_state>(); // (zeroed)
    }
    filling->area = -1;
    if (!imoq_fill_ui_state(filling.get())) {
        return;
    }
    filling->seq = ++g_seq;
    filling->frames = static_cast<unsigned>(gSwapCount.load());
    std::shared_ptr<const imoq_ui_state> old;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        old = std::move(g_latest);
        g_latest = std::move(filling);
    }
    HostAllocScope host_alloc;
    old.reset(); // (freed here when the host has let go of it)
}

namespace {
std::atomic<long long> g_quests_wanted { 0 };
std::shared_ptr<const imoq_ui_quests> g_quests; // (g_mutex)
} // namespace

extern "C" int imoq_ui_quests_wanted(void)
{
    return now_ms() - g_quests_wanted.load(std::memory_order_relaxed) <= 1000;
}

extern "C" void imoq_ui_quests_set(const imoq_ui_quests* q)
{
    HostAllocScope host_alloc;
    std::shared_ptr<const imoq_ui_quests> next = std::make_shared<imoq_ui_quests>(*q);
    std::lock_guard<std::mutex> lock(g_mutex);
    g_quests.swap(next); // (the old one freed after the lock)
}

extern "C" int imoq_ui_quests_get(imoq_ui_quests* out)
{
    g_quests_wanted.store(now_ms(), std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_quests || !g_quests->valid) {
        return 0;
    }
    *out = *g_quests;
    return 1;
}

namespace {
std::atomic<long long> g_traders_wanted { 0 };
std::shared_ptr<const imoq_ui_traders> g_traders; // (g_mutex)
} // namespace

extern "C" int imoq_ui_traders_wanted(void)
{
    return now_ms() - g_traders_wanted.load(std::memory_order_relaxed) <= 1000;
}

extern "C" void imoq_ui_traders_set(const imoq_ui_traders* t)
{
    HostAllocScope host_alloc;
    std::shared_ptr<const imoq_ui_traders> next = std::make_shared<imoq_ui_traders>(*t);
    std::lock_guard<std::mutex> lock(g_mutex);
    g_traders.swap(next); // (the old one freed after the lock)
}

extern "C" int imoq_ui_traders_get(imoq_ui_traders* out)
{
    g_traders_wanted.store(now_ms(), std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_traders || !g_traders->valid) {
        return 0;
    }
    *out = *g_traders;
    return 1;
}

namespace {
std::atomic<unsigned> g_hud_hidden { 0 };
std::atomic<unsigned long long> g_fx_hidden { 0 }, g_fx_hidden_party { 0 };
std::atomic<int> g_dialog_req { 0 };
std::atomic<int> g_trade_req { -1 };
std::atomic<long long> g_trade_req_ms { 0 };
std::deque<imoq_autosave> g_autosave; // (g_mutex)
int g_name_kind = 0; // (g_mutex) the registration screen's asked-for action
char g_name_text[32];
long long g_name_ms = 0;
std::atomic<long long> g_dialog_req_ms { 0 };
std::deque<imoq_ui_damage> g_damage; // (g_mutex)
std::deque<imoq_ui_pickup> g_pickup, g_pickup_toast; // (g_mutex)
} // namespace

int ui_state_damage_take(imoq_ui_damage* out, int max)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    int n = 0;
    while (n < max && !g_damage.empty()) {
        out[n++] = g_damage.front();
        g_damage.pop_front();
    }
    return n;
}

int ui_state_pickup_take(imoq_ui_pickup* out, int max)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    int n = 0;
    while (n < max && !g_pickup.empty()) {
        out[n++] = g_pickup.front();
        g_pickup.pop_front();
    }
    return n;
}

int ui_state_pickup_toast_take(imoq_ui_pickup* out, int max)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    int n = 0;
    while (n < max && !g_pickup_toast.empty()) {
        out[n++] = g_pickup_toast.front();
        g_pickup_toast.pop_front();
    }
    return n;
}

int autosave_take(imoq_autosave* out, int max)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    int n = 0;
    while (n < max && !g_autosave.empty()) {
        out[n++] = g_autosave.front();
        g_autosave.pop_front();
    }
    return n;
}

void name_request(int kind, const char* text)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_name_kind = kind;
    std::strncpy(g_name_text, text ? text : "", sizeof g_name_text - 1);
    g_name_text[sizeof g_name_text - 1] = 0;
    g_name_ms = static_cast<long long>(now_ms());
}

void dialog_request(int choice)
{
    g_dialog_req_ms.store(static_cast<long long>(now_ms()), std::memory_order_relaxed);
    g_dialog_req.store(choice < 0 ? 1 : 2 + choice, std::memory_order_release);
}

void trade_request(int peer)
{
    g_trade_req_ms.store(static_cast<long long>(now_ms()), std::memory_order_relaxed);
    g_trade_req.store(peer, std::memory_order_release);
}

std::mutex g_protected_mutex;
std::vector<int> g_protected; // sorted

void items_set_protected(const std::vector<int>& codes)
{
    std::vector<int> v = codes;
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
    std::lock_guard<std::mutex> lock(g_protected_mutex);
    g_protected.swap(v);
}

void hud_set_hidden(unsigned mask)
{
    g_hud_hidden.store(mask, std::memory_order_relaxed);
}

void effects_set_hidden(unsigned long long everyone, unsigned long long party)
{
    g_fx_hidden.store(everyone, std::memory_order_relaxed);
    g_fx_hidden_party.store(party, std::memory_order_relaxed);
}

bool ui_state_get(imoq_ui_state* out)
{
    std::shared_ptr<const imoq_ui_state> s = ui_state_latest();
    if (!s) {
        return false;
    }
    *out = *s;
    return true;
}

std::shared_ptr<const imoq_ui_state> ui_state_latest()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_latest;
}

} // namespace ps2

extern "C" int imoq_item_protected(int category, int id)
{
    if (category < 0 || id < 0) {
        return 0;
    }
    int code = category << 16 | (id & 0xFFFF);
    std::lock_guard<std::mutex> lock(ps2::g_protected_mutex);
    return std::binary_search(ps2::g_protected.begin(), ps2::g_protected.end(), code) ? 1 : 0;
}

extern "C" int imoq_hud_hidden(int part)
{
    return part >= 0 && part < 32 && (ps2::g_hud_hidden.load(std::memory_order_relaxed) >> part & 1u) ? 1 : 0;
}

extern "C" int imoq_effect_hidden(int kind, int party)
{
    if (kind < 0 || kind >= 64) {
        return 0;
    }
    unsigned long long bit = 1ull << kind;
    return (ps2::g_fx_hidden.load(std::memory_order_relaxed) & bit) || (party && (ps2::g_fx_hidden_party.load(std::memory_order_relaxed) & bit)) ? 1 : 0;
}

extern "C" int imoq_ui_name_take(char* text, int size)
{
    std::lock_guard<std::mutex> lock(ps2::g_mutex);
    int k = ps2::g_name_kind;
    ps2::g_name_kind = 0;
    if (!k || static_cast<long long>(ps2::now_ms()) - ps2::g_name_ms > 1000) {
        return 0;
    }
    std::strncpy(text, ps2::g_name_text, size - 1);
    text[size - 1] = 0;
    return k;
}

extern "C" void imoq_autosave_done(int file, int ok, const char* why)
{
    ps2::HostAllocScope host; // (the game's thread: the queue's memory is the host's)
    imoq_autosave a;
    std::memset(&a, 0, sizeof a);
    a.file = file;
    a.ok = ok;
    if (why) {
        std::strncpy(a.why, why, sizeof a.why - 1);
    }
    std::lock_guard<std::mutex> lock(ps2::g_mutex);
    if (ps2::g_autosave.size() < 8) {
        ps2::g_autosave.push_back(a);
    }
}

extern "C" int imoq_ui_trade_request_take(void)
{
    int r = ps2::g_trade_req.exchange(-1, std::memory_order_acq_rel);
    if (r >= 0 && static_cast<long long>(ps2::now_ms()) - ps2::g_trade_req_ms.load(std::memory_order_relaxed) > 1000) {
        return -1; // (stale)
    }
    return r;
}

extern "C" int imoq_ui_dialog_take(void)
{
    int r = ps2::g_dialog_req.exchange(0, std::memory_order_acq_rel);
    if (r && static_cast<long long>(ps2::now_ms()) - ps2::g_dialog_req_ms.load(std::memory_order_relaxed) > 1000) {
        return 0; // (stale: no message took it in time)
    }
    return r;
}

extern "C" void imoq_ui_damage_push(const imoq_ui_damage* d)
{
    if (!d || ps2::now_ms() - ps2::g_wanted.load(std::memory_order_relaxed) > 1000) {
        return; // (no UI mod drawing)
    }
    ps2::HostAllocScope host; // (the game's thread: the queue's memory is the host's)
    std::lock_guard<std::mutex> lock(ps2::g_mutex);
    if (ps2::g_damage.size() < 512) {
        ps2::g_damage.push_back(*d);
    }
}

extern "C" void imoq_ui_pickup_push(const imoq_ui_pickup* p)
{
    if (!p) {
        return;
    }
    ps2::HostAllocScope host; // (the game's thread: the queues' memory is the host's)
    std::lock_guard<std::mutex> lock(ps2::g_mutex);
    if (ps2::now_ms() - ps2::g_wanted.load(std::memory_order_relaxed) <= 1000 && ps2::g_pickup.size() < 64) {
        ps2::g_pickup.push_back(*p); // (while UI mods draw)
    }
    if (!p->quick) {
        return; // (the game showed its own box)
    }
    if (ps2::g_pickup_toast.size() >= 16) {
        ps2::g_pickup_toast.pop_front();
    }
    ps2::g_pickup_toast.push_back(*p);
}

namespace ps2 {
namespace {
MenuMask g_menu_hidden;
std::atomic<bool> g_menu_close { false };
std::atomic<bool> g_personal_claimed { false }; // a drawing mod claims the Personal button (menu.claim)
std::atomic<int> g_personal_pressed { 0 };      // presses the game left to it, not yet told
std::atomic<bool> g_personal_open { false };     // menu.open("personal"): the game's menu after all
} // namespace

void personal_open_request()
{
    g_personal_open.store(true, std::memory_order_relaxed);
}

void personal_set_claimed(bool on)
{
    g_personal_claimed.store(on, std::memory_order_relaxed);
}

bool personal_pressed_take()
{
    return g_personal_pressed.exchange(0) > 0;
}

void menu_set_hidden(const MenuMask& menus)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_menu_hidden = menus;
}

void menu_close_request()
{
    g_menu_close.store(true, std::memory_order_relaxed);
}
} // namespace ps2

extern "C" int imoq_menu_hidden(int type)
{
    if (static_cast<unsigned>(type) >= ps2::g_menu_hidden.size()) {
        return 0;
    }
    std::lock_guard<std::mutex> lock(ps2::g_mutex);
    return ps2::g_menu_hidden[type];
}

extern "C" int imoq_personal_claimed(void)
{
    return ps2::g_personal_claimed.load(std::memory_order_relaxed) ? 1 : 0;
}

extern "C" void imoq_personal_press(void)
{
    ps2::g_personal_pressed.fetch_add(1);
}

extern "C" int imoq_personal_open_take(void)
{
    return ps2::g_personal_open.exchange(false) ? 1 : 0;
}

extern "C" int imoq_menu_close_take(void)
{
    return ps2::g_menu_close.exchange(false) ? 1 : 0;
}

// menu.act's queue and results: a few at a time (one a click), fixed arrays (no allocation on the
// game's thread).
namespace ps2 {
namespace {
std::mutex g_act_mutex;
imoq_ui_action g_act_queue[8], g_act_done[8]; // (g_act_mutex)
int g_act_queued = 0, g_act_results = 0;
} // namespace

bool menu_act_queue(const imoq_ui_action& a)
{
    std::lock_guard<std::mutex> lock(g_act_mutex);
    if (g_act_queued >= 8) {
        return false;
    }
    g_act_queue[g_act_queued++] = a;
    return true;
}

int menu_act_results(imoq_ui_action* out, int max)
{
    std::lock_guard<std::mutex> lock(g_act_mutex);
    int n = g_act_results < max ? g_act_results : max;
    std::memcpy(out, g_act_done, sizeof(imoq_ui_action) * static_cast<size_t>(n));
    std::memmove(g_act_done, g_act_done + n, sizeof(imoq_ui_action) * static_cast<size_t>(g_act_results - n));
    g_act_results -= n;
    return n;
}
} // namespace ps2

namespace ps2 {
int g_prev_ask[3];
bool g_prev_asked = false; // (g_act_mutex)
imoq_gate_preview g_prev_done[8];
int g_prev_results = 0; // (g_act_mutex)

void gate_preview_ask(const int ids[3])
{
    std::lock_guard<std::mutex> lock(g_act_mutex);
    std::memcpy(g_prev_ask, ids, sizeof g_prev_ask);
    g_prev_asked = true;
}

int gate_preview_results(imoq_gate_preview* out, int max)
{
    std::lock_guard<std::mutex> lock(g_act_mutex);
    int n = g_prev_results < max ? g_prev_results : max;
    std::memcpy(out, g_prev_done, sizeof(imoq_gate_preview) * static_cast<size_t>(n));
    std::memmove(g_prev_done, g_prev_done + n, sizeof(imoq_gate_preview) * static_cast<size_t>(g_prev_results - n));
    g_prev_results -= n;
    return n;
}
} // namespace ps2

namespace ps2 {
// game.gate_find's scan (g_act_mutex): its server and columns, the next of their triples (in order:
// column 1's slowest), the triples asked again (a preview that couldn't), and the answers not yet taken.
int g_scan_server = -1;
std::vector<int> g_scan_cols[3];
size_t g_scan_next = 0, g_scan_total = 0, g_scan_answered = 0;
std::vector<std::array<int, 3>> g_scan_again;
std::vector<imoq_gate_preview> g_scan_done;

void gate_scan_start(int server, const std::vector<int> (&columns)[3])
{
    std::lock_guard<std::mutex> lock(g_act_mutex);
    g_scan_server = server;
    for (int c = 0; c < 3; c++) {
        g_scan_cols[c] = columns[c];
    }
    g_scan_next = g_scan_answered = 0;
    g_scan_total = columns[0].size() * columns[1].size() * columns[2].size();
    g_scan_again.clear();
    g_scan_done.clear();
}

size_t gate_scan_results(std::vector<imoq_gate_preview>& out)
{
    std::lock_guard<std::mutex> lock(g_act_mutex);
    out.insert(out.end(), g_scan_done.begin(), g_scan_done.end());
    g_scan_done.clear();
    return g_scan_total - g_scan_answered;
}
} // namespace ps2

extern "C" int imoq_gate_scan_take(int server, int ids[3])
{
    std::lock_guard<std::mutex> lock(ps2::g_act_mutex);
    if (server != ps2::g_scan_server) {
        return 0;
    }
    if (!ps2::g_scan_again.empty()) {
        std::copy(ps2::g_scan_again.back().begin(), ps2::g_scan_again.back().end(), ids);
        ps2::g_scan_again.pop_back();
        return 1;
    }
    if (ps2::g_scan_next >= ps2::g_scan_total) {
        return 0;
    }
    size_t n = ps2::g_scan_next++, n2 = ps2::g_scan_cols[2].size(), n1 = ps2::g_scan_cols[1].size();
    ids[0] = ps2::g_scan_cols[0][n / (n1 * n2)];
    ids[1] = ps2::g_scan_cols[1][n / n2 % n1];
    ids[2] = ps2::g_scan_cols[2][n % n2];
    return 1;
}

extern "C" void imoq_gate_scan_done(const imoq_gate_preview* p)
{
    std::lock_guard<std::mutex> lock(ps2::g_act_mutex);
    if (!p->ok) {
        ps2::g_scan_again.push_back({ p->ids[0], p->ids[1], p->ids[2] });
        return;
    }
    ps2::g_scan_answered++;
    ps2::g_scan_done.push_back(*p);
}

extern "C" int imoq_gate_preview_take(int ids[3])
{
    std::lock_guard<std::mutex> lock(ps2::g_act_mutex);
    if (!ps2::g_prev_asked) {
        return 0;
    }
    std::memcpy(ids, ps2::g_prev_ask, sizeof ps2::g_prev_ask);
    ps2::g_prev_asked = false;
    return 1;
}

extern "C" void imoq_gate_preview_done(const imoq_gate_preview* p)
{
    std::lock_guard<std::mutex> lock(ps2::g_act_mutex);
    if (ps2::g_prev_results >= 8) {
        std::memmove(ps2::g_prev_done, ps2::g_prev_done + 1, sizeof(imoq_gate_preview) * 7);
        ps2::g_prev_results = 7;
    }
    ps2::g_prev_done[ps2::g_prev_results++] = *p;
}

extern "C" int imoq_ui_action_take(imoq_ui_action* out)
{
    std::lock_guard<std::mutex> lock(ps2::g_act_mutex);
    if (ps2::g_act_queued == 0) {
        return 0;
    }
    *out = ps2::g_act_queue[0];
    std::memmove(ps2::g_act_queue, ps2::g_act_queue + 1, sizeof(imoq_ui_action) * static_cast<size_t>(ps2::g_act_queued - 1));
    ps2::g_act_queued--;
    return 1;
}

extern "C" void imoq_ui_action_done(const imoq_ui_action* a)
{
    std::lock_guard<std::mutex> lock(ps2::g_act_mutex);
    if (ps2::g_act_results >= 8) { // (the host hasn't taken them: the oldest goes)
        std::memmove(ps2::g_act_done, ps2::g_act_done + 1, sizeof(imoq_ui_action) * 7);
        ps2::g_act_results = 7;
    }
    ps2::g_act_done[ps2::g_act_results++] = *a;
}
