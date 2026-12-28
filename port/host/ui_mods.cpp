// See ui_mods.h. Milestone 1 of docs/ui-mods.md: the Lua host on the client, its sandbox, and the
// first drawing calls.
//
// The sandbox is the server's (docs/server-scripting.md, mmo/script):
// only Lua's base (less dofile, loadfile, collectgarbage, require and binary chunks: `load` takes
// text only), string (less dump), table, math, utf8 and coroutine libraries are opened; io, os,
// debug and package aren't, so a script reaches nothing outside its state but the functions
// below. Every call into a mod (a file's body, an event's handler) has an instruction budget,
// checked every 1000 instructions, and each mod's state has a memory cap (its allocator refuses
// past it: an out-of-memory error that ends that call). An error ends only that call, logged with
// its place; an error in a "frame" handler stops that mod's frame handlers until the mods are
// loaded again (Ctrl+F5, the Mods window), so one broken frame doesn't log sixty times a second.
//
// Drawing: windows a mod's call left open are closed after it (ImGui requires every Begin to
// have its End), so an error halfway through a window can't upset the overlay's frame. Window
// names are the mod's own: a title's ImGui ID has the mod's name after "##".
#include "host/ui_mods.h"
#include "host/ui_mods_internal.h"
#include "host/debug_overlay.h"

#include "ps2/ps2.h"
#include "ps2/ps2_log.h"
#include "ps2/ui_state_host.h"
#include "include/pc_hud.h"
#include "ps2/zip.h"
#include "ps2/savedata.h"
#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#endif

#include <cstddef>
#include <imgui.h>

#include <miniz.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string_view>
#include <thread>

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

#include <SDL3/SDL.h>

namespace fs = std::filesystem;

namespace host::ui_mods {

namespace {

using Clock = std::chrono::steady_clock;

long long env_ll(const char* name, long long def)
{
    const char* e = std::getenv(name);
    long long v = e ? std::atoll(e) : 0;
    return v > 0 ? v : def;
}

// A call's instructions: a frame's handlers share the frame with the game's picture, so far fewer
// than the server's 20 million; a file's body (its setup) gets more.
long long frame_budget()
{
    static const long long b = env_ll("IMOQ_UI_BUDGET", 2000000); // (instructions a mod's frame call may take)
    return b;
}
long long load_budget()
{
    return frame_budget() * 10;
}
size_t memory_cap()
{
    static const size_t m = static_cast<size_t>(env_ll("IMOQ_UI_MEMORY", 32)) << 20; // (MB a UI mod may hold)
    return m;
}

// A mod's scripts as read: its name, its ui/*.lua files in name order, its ui/**/*.png images and
// its ui/**/*.ttf, *.otf fonts.
struct Source {
    std::string mod;
    std::vector<std::pair<std::string, std::string>> files;  // (path as shown, text)
    std::vector<std::pair<std::string, std::string>> images; // (path below ui/, bytes)
    std::vector<std::pair<std::string, std::string>> fonts;  // (path below ui/, bytes)
};

std::vector<std::unique_ptr<Mod>> g_mods;
std::atomic<bool> g_reload { true };
// The latest error, shown in the corner for a while.
std::string g_notice;
Clock::time_point g_notice_at;
// Tests: sources instead of the mods folder, the game's snapshot, and where log lines go.
std::vector<Source>* g_test_sources = nullptr;
const imoq_ui_state* g_test_state = nullptr;
const imoq_ui_damage* g_test_damage = nullptr; // (tests: these instead of the game's, once)
int g_test_damage_n = 0;
std::vector<std::string>* g_test_log = nullptr;


} // namespace
void say(const Mod& m, const std::string& line);
namespace {

void failed(Mod& m, const std::string& what)
{
    if (what == m.error) {
        return; // (a handler failing the same way at every event: logged and shown once)
    }
    m.error = what;
    say(m, what);
    g_notice = m.name + ": " + what;
    g_notice_at = Clock::now();
}


void* alloc(void* ud, void* ptr, size_t osize, size_t nsize)
{
    Mod* m = static_cast<Mod*>(ud);
    size_t old = ptr ? osize : 0;
    if (nsize == 0) {
        std::free(ptr);
        m->bytes -= old;
        return nullptr;
    }
    if (nsize > old && m->bytes - old + nsize > memory_cap()) {
        return nullptr; // (Lua raises "not enough memory" in the call that asked)
    }
    void* p = std::realloc(ptr, nsize);
    if (p) {
        m->bytes = m->bytes - old + nsize;
    }
    return p;
}

void hook(lua_State* L, lua_Debug*)
{
    Mod& m = mod_of(L);
    m.left -= 1000;
    if (m.left <= 0) {
        luaL_error(L, "took too long (its call ran out of instructions)");
    }
}

// A protected call with a budget: nargs below the function on the stack, no results. On an error
// the message is recorded with `what` and false returned.
// base: what the runtime opened around the call (the settings window, a mod's menu on the menu
// bar), which the runtime ends: not the mod's to close.
bool call(Mod& m, int nargs, long long budget, const std::string& what, const Scope* base = nullptr)
{
    m.left = budget;
    m.scopes.clear();
    m.base = 0;
    m.gesture = m.gesture_next; // (a click lets only the call it happened in act; a hotkey, its handler)
    m.gesture_next = false;
    if (base) {
        m.scopes.push_back(*base);
        m.base = 1;
    }
    lua_sethook(m.L, hook, LUA_MASKCOUNT, 1000);
    int r = lua_pcall(m.L, nargs, 0, 0);
    lua_sethook(m.L, nullptr, 0, 0);
    unwind(m); // (what the call left open: see the top)
    m.scopes.clear();
    m.base = 0;
    if (r != LUA_OK) {
        const char* e = lua_tostring(m.L, -1);
        failed(m, what + ": " + (e ? e : "an error"));
        lua_pop(m.L, 1);
        return false;
    }
    return true;
}

std::string args_text(lua_State* L)
{
    std::string out;
    int n = lua_gettop(L);
    for (int i = 1; i <= n; i++) {
        size_t len = 0;
        const char* t = luaL_tolstring(L, i, &len);
        out += (i > 1 ? "\t" : "") + std::string(t, len);
        lua_pop(L, 1);
    }
    return out;
}

// on("damage")'s event: { source, target (keys), source_id, target_id, amount, heal, sp, miss,
// skill, skill_id, crit, elemental, element }.
int push_damage(lua_State* L, const void* p)
{
    const imoq_ui_damage& d = *static_cast<const imoq_ui_damage*>(p);
    lua_createtable(L, 0, 13);
    auto num = [&](const char* k, lua_Integer v) {
        lua_pushinteger(L, v);
        lua_setfield(L, -2, k);
    };
    auto flag = [&](const char* k, bool v) {
        lua_pushboolean(L, v);
        lua_setfield(L, -2, k);
    };
    if (d.source_key) {
        num("source", d.source_key);
        num("source_id", d.source_id);
    }
    num("target", d.target_key);
    num("target_id", d.target_id);
    num("amount", d.amount < 0 ? 0 : d.amount);
    flag("miss", d.amount < 0);
    flag("heal", d.color == 20 || d.color == 5);
    flag("sp", d.color == 5 || d.color == 3);
    flag("crit", d.crit != 0);
    flag("elemental", d.elemental != 0);
    if (d.elemental && d.element >= 2 && d.element <= 7) {
        static const char* const kElements[6] = { "Earth", "Water", "Fire", "Wood", "Thunder", "Darkness" };
        lua_pushstring(L, kElements[d.element - 2]);
        lua_setfield(L, -2, "element");
    }
    if (d.skill > 1) {
        num("skill_id", d.skill);
        lua_pushstring(L, d.skill_name);
        lua_setfield(L, -2, "skill");
    }
    return 1;
}

// on("bubble")'s event (request 39): { key, name, text }, a speech bubble that just opened.
int push_bubble(lua_State* L, const void* p)
{
    const imoq_ui_bubble& b = *static_cast<const imoq_ui_bubble*>(p);
    lua_createtable(L, 0, 3);
    lua_pushinteger(L, b.key);
    lua_setfield(L, -2, "key");
    lua_pushstring(L, b.name);
    lua_setfield(L, -2, "name");
    lua_pushstring(L, b.text);
    lua_setfield(L, -2, "text");
    return 1;
}

// on("autosave")'s event (issue #7): { slot (1-12, nil when none was chosen), ok, why }.
struct AutosaveEvent {
    int file;
    bool ok;
    std::string why;
};
std::vector<AutosaveEvent> g_autosave_events;

int push_autosave(lua_State* L, const void* p)
{
    const AutosaveEvent& a = *static_cast<const AutosaveEvent*>(p);
    lua_createtable(L, 0, 3);
    if (a.file >= 0) {
        lua_pushinteger(L, a.file + 1);
        lua_setfield(L, -2, "slot");
    }
    lua_pushboolean(L, a.ok);
    lua_setfield(L, -2, "ok");
    if (!a.ok) {
        lua_pushstring(L, a.why.c_str());
        lua_setfield(L, -2, "why");
    }
    return 1;
}

// on("pickup")'s event: { name, category, id, count, source ("field", "chest", "object", "other") }.
int push_pickup(lua_State* L, const void* p)
{
    const imoq_ui_pickup& u = *static_cast<const imoq_ui_pickup*>(p);
    static const char* const kSources[4] = { "other", "field", "chest", "object" };
    lua_createtable(L, 0, 5);
    lua_pushstring(L, u.name);
    lua_setfield(L, -2, "name");
    lua_pushinteger(L, u.category);
    lua_setfield(L, -2, "category");
    lua_pushinteger(L, u.id);
    lua_setfield(L, -2, "id");
    lua_pushinteger(L, u.count);
    lua_setfield(L, -2, "count");
    lua_pushstring(L, kSources[u.source >= 0 && u.source < 4 ? u.source : 0]);
    lua_setfield(L, -2, "source");
    return 1;
}

// on("party_invite")'s event (request 64): { peer, name, accepted, reason (when not accepted) }.
int push_invite_answer(lua_State* L, const void* p)
{
    const InviteAnswer& a = *static_cast<const InviteAnswer*>(p);
    lua_createtable(L, 0, 4);
    lua_pushinteger(L, a.peer);
    lua_setfield(L, -2, "peer");
    lua_pushstring(L, a.name.c_str());
    lua_setfield(L, -2, "name");
    lua_pushboolean(L, a.accepted);
    lua_setfield(L, -2, "accepted");
    if (!a.accepted) {
        lua_pushstring(L, a.reason.c_str());
        lua_setfield(L, -2, "reason");
    }
    return 1;
}

// on("menu_claimed")'s argument: the menu's id.
int push_claimed(lua_State* L, const void* id)
{
    lua_pushstring(L, static_cast<const char*>(id));
    return 1;
}

// on("menu_act")'s event: { action, ok, reason (when not ok) }.
int push_menu_act(lua_State* L, const void* p)
{
    const MenuActResult& r = *static_cast<const MenuActResult*>(p);
    lua_createtable(L, 0, 3);
    lua_pushstring(L, r.action.c_str());
    lua_setfield(L, -2, "action");
    lua_pushboolean(L, r.ok);
    lua_setfield(L, -2, "ok");
    if (!r.ok) {
        lua_pushstring(L, r.reason.c_str());
        lua_setfield(L, -2, "reason");
    }
    return 1;
}

// ---- the functions mods call ----

// log(...), print(...): a line in the game's log.
int l_log(lua_State* L)
{
    say(mod_of(L), args_text(L));
    return 0;
}

// load(text [, name [, mode [, env]]]): Lua's, text chunks only.
int l_load(lua_State* L)
{
    size_t len = 0;
    const char* text = luaL_checklstring(L, 1, &len);
    const char* name = luaL_optstring(L, 2, "=(load)");
    if (len > 0 && text[0] == LUA_SIGNATURE[0]) {
        lua_pushnil(L);
        lua_pushstring(L, "binary chunks aren't allowed");
        return 2;
    }
    int env = !lua_isnone(L, 4) ? 4 : 0;
    if (luaL_loadbufferx(L, text, len, name, "t") != LUA_OK) {
        lua_pushnil(L);
        lua_insert(L, -2);
        return 2;
    }
    if (env) {
        lua_pushvalue(L, env);
        if (!lua_setupvalue(L, -2, 1)) {
            lua_pop(L, 1);
        }
    }
    return 1;
}

// on(event, fn): fn runs at each of the event ("frame": each presented frame, where a mod draws;
// "load": its scripts were loaded).
int l_on(lua_State* L)
{
    const char* ev = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    if (std::strcmp(ev, "frame") != 0 && std::strcmp(ev, "load") != 0 && std::strcmp(ev, "battle") != 0 && std::strcmp(ev, "area") != 0
        && std::strcmp(ev, "settings") != 0 && std::strcmp(ev, "menu_bar") != 0 && std::strcmp(ev, "damage") != 0 && std::strcmp(ev, "chat") != 0
        && std::strcmp(ev, "menu_act") != 0 && std::strcmp(ev, "menu_claimed") != 0 && std::strcmp(ev, "hotkey") != 0 && std::strcmp(ev, "pickup") != 0 && std::strcmp(ev, "bubble") != 0 && std::strcmp(ev, "autosave") != 0
        && std::strcmp(ev, "save_loaded") != 0 && std::strcmp(ev, "party_invite") != 0 && std::strcmp(ev, "trade_request") != 0) {
        return luaL_error(L, "no event \"%s\" (frame, load, battle, area, damage, chat, menu_act, hotkey, pickup, bubble, autosave, save_loaded, party_invite, trade_request, settings, menu_bar)", ev);
    }
    lua_pushvalue(L, 2);
    mod_of(L).handlers.emplace_back(ev, luaL_ref(L, LUA_REGISTRYINDEX));
    return 0;
}

int l_hud_hide(lua_State* L); // (the HUD parts, below)
int l_hud_show(lua_State* L);
int l_hud_hidden(lua_State* L);
int l_hud_parts(lua_State* L);
int l_hud_hide_effect(lua_State* L);
int l_hud_show_effect(lua_State* L);
int l_hud_effect_hidden(lua_State* L);
int l_hud_effect_kinds(lua_State* L);

void open_api(lua_State* L)
{
    static const luaL_Reg libs[] = { { LUA_GNAME, luaopen_base }, { LUA_TABLIBNAME, luaopen_table }, { LUA_STRLIBNAME, luaopen_string },
        { LUA_MATHLIBNAME, luaopen_math }, { LUA_UTF8LIBNAME, luaopen_utf8 }, { LUA_COLIBNAME, luaopen_coroutine } };
    for (const luaL_Reg& lib : libs) {
        luaL_requiref(L, lib.name, lib.func, 1);
        lua_pop(L, 1);
    }
    for (const char* name : { "dofile", "loadfile", "collectgarbage", "require" }) {
        lua_pushnil(L);
        lua_setglobal(L, name);
    }
    lua_getglobal(L, "string");
    lua_pushnil(L);
    lua_setfield(L, -2, "dump");
    lua_pop(L, 1);
    lua_register(L, "load", l_load);
    lua_register(L, "print", l_log);
    lua_register(L, "log", l_log);
    lua_register(L, "on", l_on);
    open_imgui(L);
    lua_getglobal(L, "ui");
    lua_pushcfunction(L, l_world_to_screen);
    lua_setfield(L, -2, "world_to_screen");
    lua_pop(L, 1);
    open_input(L);
    open_hotkeys(L);
    open_menu(L);
    open_chat(L);
    static const luaL_Reg hud[] = { { "hide", l_hud_hide }, { "show", l_hud_show }, { "hidden", l_hud_hidden }, { "parts", l_hud_parts },
        { "hide_effect", l_hud_hide_effect }, { "show_effect", l_hud_show_effect }, { "effect_hidden", l_hud_effect_hidden }, { "effect_kinds", l_hud_effect_kinds }, { nullptr, nullptr } };
    luaL_newlib(L, hud);
    lua_setglobal(L, "hud");
}

// ---- the game's HUD parts (milestone 4) ----

// pc_hud.h's parts, by the names mods use.
const char* const kHudParts[PC_HUD_PARTS] = { "party_panels", "conditions", "target", "minimap", "damage_numbers", "enemy_bars", "hotbar", "level_up",
    "elemental_hit", "pickup_toast", "map_arrow", "critical_hit",
    "message_window", "speech_bubbles", "name_entry", "condition_effects", "party_condition_effects", "npc_names", "condition_glow", "loot_roll",
    "player_names", "auto_attack", "mail_notice" };

int hud_part(lua_State* L, int i)
{
    const char* name = luaL_checkstring(L, i);
    for (int k = 0; k < PC_HUD_PARTS; k++) {
        if (std::strcmp(name, kHudParts[k]) == 0) {
            return k;
        }
    }
    luaL_error(L, "no HUD part \"%s\" (party_panels, conditions, target, minimap, damage_numbers, enemy_bars)", name);
    return 0;
}

// hud.hide(part), hud.show(part): the game's own part not drawn while this mod draws (an error
// that stops the mod's frame handlers gives it back).
int l_hud_hide(lua_State* L)
{
    mod_of(L).hud_hidden |= 1u << hud_part(L, 1);
    return 0;
}

int l_hud_show(lua_State* L)
{
    mod_of(L).hud_hidden &= ~(1u << hud_part(L, 1));
    return 0;
}

// hud.hidden(part): whether any mod hides it.
int l_hud_hidden(lua_State* L)
{
    lua_pushboolean(L, imoq_hud_hidden(hud_part(L, 1)) != 0);
    return 1;
}

int l_hud_parts(lua_State* L)
{
    lua_createtable(L, PC_HUD_PARTS, 0);
    for (int k = 0; k < PC_HUD_PARTS; k++) {
        lua_pushstring(L, kHudParts[k]);
        lua_rawseti(L, -2, k + 1);
    }
    return 1;
}

// The kinds of effects the game draws on characters (ccChar::conditionNum: common.cpp,
// DispConditionEffect, chooses the first on in its order and draws only that), named as `conditions`
// and `stat_changes` name them (request 55). 19 isn't a kind.
const char* const kEffectKinds[35] = { "poison", "paralysis", "slow", "charm", "confusion", "sleep", "curse",
    "Physical attack down", "Physical defense down", "Physical accuracy down", "Magical attack down", "Magical defense down", "Magical accuracy down",
    "Earth down", "Water down", "Fire down", "Wood down", "Thunder down", "Darkness down", nullptr,
    "regen_hp", "regen_sp", "haste",
    "Physical attack up", "Physical defense up", "Physical accuracy up", "Magical attack up", "Magical defense up", "Magical accuracy up",
    "Earth up", "Water up", "Fire up", "Wood up", "Thunder up", "Darkness up" };

// A kind's bits: one name, a stat's name alone (its raise and its lowering), or "speed" (slow and haste).
unsigned long long effect_bits(lua_State* L, int i)
{
    const char* name = luaL_checkstring(L, i);
    unsigned long long bits = 0;
    for (int k = 0; k < 35; k++) {
        const char* n = kEffectKinds[k];
        if (!n) {
            continue;
        }
        size_t len = std::strlen(name);
        if (std::strcmp(n, name) == 0 || (std::strncmp(n, name, len) == 0 && (std::strcmp(n + len, " up") == 0 || std::strcmp(n + len, " down") == 0))) {
            bits |= 1ull << k;
        }
    }
    if (std::strcmp(name, "speed") == 0) {
        bits = 1ull << 2 | 1ull << 22;
    }
    if (!bits) {
        luaL_error(L, "no effect kind \"%s\" (hud.effect_kinds() lists them: poison, sleep, haste, Physical defense up, ...)", name);
    }
    return bits;
}

// hud.hide_effect(kind [, party_only]), hud.show_effect(kind [, party_only]): that kind of effect not
// drawn on characters (on the party only, with party_only) while this mod draws; the next kind on
// is drawn in its place, as the game draws one at a time. The conditions themselves stay.
int l_hud_hide_effect(lua_State* L)
{
    Mod& m = mod_of(L);
    (lua_toboolean(L, 2) ? m.effects_hidden_party : m.effects_hidden) |= effect_bits(L, 1);
    return 0;
}

int l_hud_show_effect(lua_State* L)
{
    Mod& m = mod_of(L);
    (lua_toboolean(L, 2) ? m.effects_hidden_party : m.effects_hidden) &= ~effect_bits(L, 1);
    return 0;
}

// hud.effect_hidden(kind [, party]): whether any drawing mod hides it (on a party member, with party).
int l_hud_effect_hidden(lua_State* L)
{
    unsigned long long bits = effect_bits(L, 1);
    bool hidden = true;
    for (int k = 0; k < 35; k++) {
        if (bits >> k & 1ull) {
            hidden = hidden && imoq_effect_hidden(k, lua_toboolean(L, 2)) != 0;
        }
    }
    lua_pushboolean(L, hidden);
    return 1;
}

// hud.effect_kinds(): the kinds' names, in the game's order (the first on is the one drawn).
int l_hud_effect_kinds(lua_State* L)
{
    static const int kOrder[] = { 1, 5, 4, 3, 22, 2, 23, 7, 24, 8, 25, 9, 26, 10, 27, 11, 28, 12, 29, 13, 30, 14, 31, 15, 32, 16, 33, 17, 34, 18, 20, 21, 0, 6 };
    lua_createtable(L, std::size(kOrder), 0);
    int n = 0;
    for (int k : kOrder) {
        lua_pushstring(L, kEffectKinds[k]);
        lua_rawseti(L, -2, ++n);
    }
    return 1;
}

bool Has_Handler(const Mod& mod, std::string_view event)
{
    return std::any_of(mod.handlers.begin(), mod.handlers.end(), [event](const auto& handler) { return handler.first == event; });
}

bool draws(const Mod& mod)
{
    return !mod.frame_stopped && Has_Handler(mod, "frame");
}

// What every mod that still draws hides, for the game.
// Whether the open menu is one a drawing mod draws itself: the game hides it, the input goes to
// the mods' windows (menu_takes_pad).
bool g_menu_taken = false;

void publish_menu()
{
    ps2::MenuMask hidden;
    bool claimed = false;
    for (const auto& m : g_mods) {
        if (draws(*m)) {
            hidden |= m->menus_replaced;
            claimed = claimed || std::find(m->menus_claimed.begin(), m->menus_claimed.end(), "personal") != m->menus_claimed.end();
        }
    }
    ps2::personal_set_claimed(claimed);
    bool on = publish_replacements(hidden);
    if (on != g_menu_taken) {
        g_menu_taken = on;
        ImGuiIO& io = ImGui::GetIO(); // (the pad and keys move through the mods' windows meanwhile)
        if (on) {
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad | ImGuiConfigFlags_NavEnableKeyboard;
        }
        else {
            io.ConfigFlags &= ~(ImGuiConfigFlags_NavEnableGamepad | ImGuiConfigFlags_NavEnableKeyboard);
        }
    }
}

void publish_hud()
{
    publish_protected();
    unsigned mask = 0;
    unsigned long long effects = 0, effects_party = 0;
    for (const auto& m : g_mods) {
        if (draws(*m)) {
            mask |= m->hud_hidden;
            effects |= m->effects_hidden;
            effects_party |= m->effects_hidden_party;
        }
    }
    ps2::hud_set_hidden(mask);
    ps2::effects_set_hidden(effects, effects_party);
}

std::string hides_text(unsigned mask)
{
    std::string out;
    for (int k = 0; k < PC_HUD_PARTS; k++) {
        if (mask >> k & 1u) {
            out += (out.empty() ? "" : ", ") + std::string(kHudParts[k]);
        }
    }
    return out;
}

// ---- loading ----

bool lua_file(const std::string& rel, std::string* name)
{
    // ui/<name>.lua, or <folder>/ui/<name>.lua in a zip made of the mod's folder
    std::string p = rel;
    std::replace(p.begin(), p.end(), '\\', '/');
    size_t at = p.rfind("ui/");
    if (at == std::string::npos || (at != 0 && p[at - 1] != '/') || p.size() < 4 || p.compare(p.size() - 4, 4, ".lua") != 0) {
        return false;
    }
    if (p.find('/', at + 3) != std::string::npos || std::count(p.begin(), p.begin() + static_cast<std::ptrdiff_t>(at), '/') > 1) {
        return false; // (only ui/'s own files, and ui/ at the top or one folder down)
    }
    *name = p;
    return true;
}

bool is_font(const std::string& rel)
{
    if (rel.size() < 5) {
        return false;
    }
    std::string ext = rel.substr(rel.size() - 4);
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext == ".ttf" || ext == ".otf";
}

bool is_png(const std::string& rel)
{
    if (rel.size() < 5) {
        return false;
    }
    std::string ext = rel.substr(rel.size() - 4);
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext == ".png";
}

// An archive member's path below its ui/ folder (ui/ at the top or one folder down), or "".
std::string below_ui(const std::string& name)
{
    std::string p = name;
    std::replace(p.begin(), p.end(), '\\', '/');
    size_t at = p.find("ui/");
    if (at == std::string::npos || (at != 0 && p[at - 1] != '/') || std::count(p.begin(), p.begin() + static_cast<std::ptrdiff_t>(at), '/') > 1) {
        return "";
    }
    return p.substr(at + 3);
}

// The mods that are on, with their scripts.
std::vector<Source> read_sources()
{
    std::vector<Source> out;
    std::vector<fs::path> dirs; // (a mod's folder or zip)
#ifdef IMOQ_HAVE_ASSETS
    fs::path folder = assets::mods_folder();
    if (!folder.empty()) {
        for (const assets::ModEntry& e : assets::mods_list()) {
            if (e.enabled) {
                dirs.push_back(folder / fs::u8path(e.name));
            }
        }
    }
#endif
    if (const char* e = std::getenv("IMOQ_UI_MOD")) { // IMOQ_UI_MOD=dir[;dir...]: mod folders of UI scripts loaded besides the mods folder's (testing a mod)
        std::stringstream ss(e);
        std::string d;
        while (std::getline(ss, d, ';')) {
            if (!d.empty()) {
                dirs.push_back(fs::u8path(d));
            }
        }
    }
    std::error_code ec;
    for (const fs::path& d : dirs) {
        Source s;
        s.mod = d.filename().u8string();
        if (fs::is_directory(d, ec)) {
            for (auto it = fs::recursive_directory_iterator(d / "ui", ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (!it->is_regular_file(ec)) {
                    continue;
                }
                // (lexically: fs::relative resolves links, and the web build's mod folders are links to the player's files)
                std::string rel = it->path().lexically_relative(d / "ui").generic_u8string();
                std::string name;
                bool lua = lua_file("ui/" + rel, &name), png = is_png(rel), font = is_font(rel);
                if (lua || png || font) {
                    std::ifstream in(it->path(), std::ios::binary);
                    std::stringstream text;
                    text << in.rdbuf();
                    (lua ? s.files : png ? s.images : s.fonts).emplace_back(lua ? name : rel, text.str());
                }
            }
        }
        else {
            ps2::ZipReader zip;
            if (zip.open(d)) {
                for (const auto& e : zip.entries()) {
                    std::string name;
                    std::string below = below_ui(e.name);
                    bool lua = lua_file(e.name, &name), png = !below.empty() && is_png(below), font = !below.empty() && is_font(below);
                    if ((lua || png || font) && e.size < (64u << 20)) {
                        std::vector<uint8_t> bytes;
                        if (zip.extract(e, &bytes)) { // (compressed or not)
                            const std::string text(bytes.begin(), bytes.end());
                            if (lua) {
                                s.files.emplace_back(name.substr(name.rfind("ui/")), text);
                            }
                            else {
                                (png ? s.images : s.fonts).emplace_back(below, text);
                            }
                        }
                    }
                }
            }
        }
        std::sort(s.files.begin(), s.files.end());
        if (!s.files.empty()) { // (a mod's images matter only with its scripts)
            out.push_back(std::move(s));
        }
    }
    return out;
}

void unload()
{
    for (auto& m : g_mods) {
        unwind(*m);
        savedata_push(*m, true);
        settings_save(*m, true);
        free_images(*m);
        free_fonts(*m);
        lua_close(m->L);
    }
    g_mods.clear();
    ps2::items_set_protected({});
}

// Every handler of `event`, each with the arguments push pushes (its count returned).
void emit(Mod& m, const char* event, int (*push)(lua_State*, const void*) = nullptr, const void* arg = nullptr)
{
    std::vector<int> refs;
    for (const auto& [ev, ref] : m.handlers) {
        if (ev == event) {
            refs.push_back(ref);
        }
    }
    for (int ref : refs) {
        lua_rawgeti(m.L, LUA_REGISTRYINDEX, ref);
        int nargs = push ? push(m.L, arg) : 0;
        if (!call(m, nargs, std::strcmp(event, "frame") == 0 ? frame_budget() : load_budget(), std::string("on(\"") + event + "\")")) {
            if (std::strcmp(event, "frame") == 0) {
                m.frame_stopped = true;
                say(m, "its frame handlers are stopped until the UI mods are loaded again (Ctrl+F5)");
                return;
            }
        }
    }
}

// on("hotkey", fn(id)): each handler's call is the player's action (as a click on the mod's widget).
void emit_hotkey(Mod& m, const std::string& id)
{
    std::vector<int> refs;
    for (const auto& [ev, ref] : m.handlers) {
        if (ev == "hotkey") {
            refs.push_back(ref);
        }
    }
    bool available = true;
    for (int ref : refs) {
        lua_rawgeti(m.L, LUA_REGISTRYINDEX, ref);
        lua_pushstring(m.L, id.c_str());
        m.gesture_next = available;
        available = call(m, 1, load_budget(), "on(\"hotkey\")") && m.gesture;
    }
}

const std::vector<std::unique_ptr<Mod>>& mods_loaded_impl()
{
    return g_mods;
}

void load_all()
{
    unload();
    std::vector<Source> sources = g_test_sources ? *g_test_sources : read_sources();
    for (Source& src : sources) {
        auto m = std::make_unique<Mod>();
        m->name = src.mod;
        const size_t length = src.mod.size();
        const bool zipped = length > 4 && src.mod.compare(length - 4, 4, ".zip") == 0;
        const std::string alias = zipped ? src.mod.substr(0, length - 4) : src.mod + ".zip";
        if (std::none_of(sources.begin(), sources.end(), [&](const Source& other) { return other.mod == alias; })) {
            m->savedata_alias = alias;
        }
        m->files = static_cast<int>(src.files.size());
        m->L = lua_newstate(alloc, m.get(), luaL_makeseed(nullptr));
        if (!m->L) {
            continue;
        }
        *static_cast<Mod**>(lua_getextraspace(m->L)) = m.get();
        open_api(m->L);
        settings_open_api(*m); // (the settings table, from its file)
        savedata_open_api(*m); // (the savedata table: the loaded save's)
        for (const auto& [name, bytes] : src.images) {
            Image img;
            std::string why;
            if (decode_png(bytes, &img.w, &img.h, &img.rgba, &why)) {
                m->images[name] = std::move(img);
            }
            else {
                failed(*m, "ui/" + name + ": " + why);
            }
        }
        // Fonts: up to 32 files, 32 MB in all, a mod (added to the atlas when first used).
        size_t font_bytes = 0;
        std::sort(src.fonts.begin(), src.fonts.end());
        for (auto& [name, bytes] : src.fonts) {
            if (!font_file(bytes)) {
                failed(*m, "ui/" + name + ": not a TrueType or OpenType font");
            }
            else if (m->fonts.size() >= 32 || font_bytes + bytes.size() > (32u << 20)) {
                failed(*m, "ui/" + name + ": too many fonts (32, 32 MB a mod)");
            }
            else {
                font_bytes += bytes.size();
                m->fonts[name].bytes = std::move(bytes);
            }
        }
        set_game_table(m->L, nullptr); // (game while it loads: no game yet, its calls there, as game.loot_auto)
        for (const auto& [name, text] : src.files) {
            std::string chunk = "@" + src.mod + "/" + name;
            if (luaL_loadbufferx(m->L, text.data(), text.size(), chunk.c_str(), "t") != LUA_OK) {
                const char* e = lua_tostring(m->L, -1);
                failed(*m, e ? e : "doesn't load");
                lua_pop(m->L, 1);
                continue;
            }
            call(*m, 0, load_budget(), name);
        }
        emit(*m, "load");
        if (!g_test_log) {
            ps2_log("[ui] %s: %d script(s) loaded%s", m->name.c_str(), m->files, m->error.empty() ? "" : " (with an error)");
        }
        g_mods.push_back(std::move(m));
    }
}

// The latest error, in a small window in the bottom left corner for 12 seconds.
void draw_notice()
{
    if (g_notice.empty() || Clock::now() - g_notice_at > std::chrono::seconds(12)) {
        return;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + 8, vp->WorkPos.y + vp->WorkSize.y - 8), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(vp->WorkSize.x * 0.6f, vp->WorkSize.y * 0.3f));
    ImGui::Begin("##ui-mods-notice", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings
        | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs);
    ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "UI mod error");
    ImGui::PushTextWrapPos(vp->WorkSize.x * 0.58f);
    ImGui::TextUnformatted(g_notice.c_str());
    ImGui::PopTextWrapPos();
    ImGui::TextDisabled("Ctrl+F5 loads the UI mods again");
    ImGui::End();
}

} // namespace

Mod& mod_of(lua_State* L)
{
    return **static_cast<Mod**>(lua_getextraspace(L));
}

void say(const Mod& m, const std::string& line)
{
    if (g_test_log) {
        g_test_log->push_back(m.name + ": " + line);
        return;
    }
    ps2_log("[ui:%s] %s", m.name.c_str(), line.c_str());
}

void request_reload()
{
    g_reload = true;
}

bool g_name_taken = false; // (frame(): a mod draws the registration screen itself)

bool menu_takes_pad()
{
    return g_menu_taken || g_name_taken;
}

bool editor_open()
{
    return in_layout() || (aura::Active() && std::any_of(g_mods.begin(), g_mods.end(), [](const auto& mod) { return mod->settings_open; }));
}

void open_settings(const std::string& mod)
{
    for (auto& m : g_mods) {
        if (m->name == mod) {
            m->settings_open = true;
        }
    }
}

void toggle_layout()
{
    layout_toggle();
}

// A mod's on("menu_bar") handlers, inside the menu the runtime opened for it (an error stops them
// until a reload).
void menu_handlers(Mod& m)
{
    for (const auto& [ev, ref] : std::vector<std::pair<std::string, int>>(m.handlers)) {
        if (ev == "menu_bar" && !m.menu_stopped) {
            lua_rawgeti(m.L, LUA_REGISTRYINDEX, ref);
            static const Scope kMenu = Scope::Menu;
            if (!call(m, 0, frame_budget(), "on(\"menu_bar\")", &kMenu)) {
                m.menu_stopped = true;
            }
        }
    }
}

// The overlay's menu bar (its ` menu): a "UI mods" menu with the runtime's own items, then a menu
// for each mod with on("menu_bar"), whose handlers draw its items (the runtime opens and ends it).
void draw_menu()
{
    if (!ImGui::BeginMenu("UI mods")) {
        return;
    }
    if (ImGui::MenuItem("Load again", "Ctrl+F5")) {
        request_reload();
    }
    if (ImGui::MenuItem("Move windows", "Ctrl+F6", layout_mode())) {
        layout_toggle();
    }
    bool first = true;
    for (auto& m : g_mods) {
        if (!Has_Handler(*m, "menu_bar")) {
            continue;
        }
        if (first) {
            ImGui::Separator();
            first = false;
        }
        if (m->menu_stopped) {
            ImGui::BeginDisabled();
            ImGui::MenuItem((m->name + " (stopped by an error)").c_str());
            ImGui::EndDisabled();
            continue;
        }
        ImGui::PushID(m->name.c_str());
        if (ImGui::BeginMenu(m->name.c_str())) {
            menu_handlers(*m);
            ImGui::EndMenu();
        }
        ImGui::PopID();
    }
    if (first) {
        ImGui::Separator();
        ImGui::TextDisabled("No UI mod adds a menu here.");
    }
    ImGui::EndMenu();
}

bool in_layout()
{
    return layout_mode();
}

void reset_layout(const std::string& mod)
{
    for (auto& m : g_mods) {
        if (m->name == mod) {
            layout_reset(*m);
        }
    }
}

bool active()
{
    if (g_reload || layout_mode()) {
        return true;
    }
    publish_protected(); // (whether they draw or not)
    for (const auto& m : g_mods) {
        if (draws(*m) || m->settings_open) {
            return true;
        }
    }
    ps2::hud_set_hidden(0); // (no mod draws: the game's HUD is its own, and its menus)
    ps2::effects_set_hidden(0, 0);
    g_name_taken = false;
    ps2::menu_set_hidden({});
    if (g_menu_taken) {
        g_menu_taken = false;
        if (ImGui::GetCurrentContext()) {
            ImGui::GetIO().ConfigFlags &= ~(ImGuiConfigFlags_NavEnableGamepad | ImGuiConfigFlags_NavEnableKeyboard);
        }
    }
    return !g_notice.empty() && Clock::now() - g_notice_at < std::chrono::seconds(12);
}

void frame()
{
    // The game's snapshot (milestone 3): the newest the game filled; the game fills them while asked.
    ps2::ui_state_want();
    // Held, not copied: the newest the game published (it never changes), and the last frame's.
    static const imoq_ui_state kNone {};
    static std::shared_ptr<const imoq_ui_state> cur, last;
    static bool had = false;
    std::shared_ptr<const imoq_ui_state> got = g_test_state ? std::make_shared<const imoq_ui_state>(*g_test_state) : ps2::ui_state_latest(); // (the self-test's own: copied, as it edits it between frames)
    bool have = got != nullptr;
    if (have) {
        cur = std::move(got);
    }
    const imoq_ui_state& st = cur ? *cur : kNone;
    const imoq_ui_state& prev = last ? *last : kNone;
    input_set_state(have ? &st : nullptr); // (before a load: its scripts may ask for the player's buttons)
    menu_set_state(have ? &st : nullptr);
    world_set_state(have ? &st : nullptr);
    if (g_reload.exchange(false)) {
        load_all();
    }
    bool battle_changed = have && had && st.valid && prev.valid && (st.in_battle != 0) != (prev.in_battle != 0);
    bool area_changed = have && st.valid && (!had || !prev.valid || st.area != prev.area || st.server != prev.server || st.town != prev.town || st.field != prev.field
                                                || st.dungeon != prev.dungeon || st.floor != prev.floor || st.block != prev.block);
    publish_hud(); // (what the mods hide as loaded; again after, as their handlers may change it)
    // The damage numbers shown since the last frame (on("damage")), in order, before the frame.
    static imoq_ui_damage damage[512];
    int damages = g_test_damage ? g_test_damage_n : ps2::ui_state_damage_take(damage, 512);
    const imoq_ui_damage* dmg = g_test_damage ? g_test_damage : damage;
    g_test_damage = nullptr;
    std::vector<ChatEvent> chat_lines = chat_new_lines(); // (the chat's new lines: on("chat"))
    std::vector<MenuActResult> acts = menu_act_new_results(); // (the game's results of menu.act)
    std::vector<std::pair<std::string, std::string>> hotkeys = hotkeys_pressed(); // (on("hotkey"): the player's presses)
    static imoq_ui_pickup pickups[64]; // (on("pickup"): what Kite picked up since the last frame)
    int npick = ps2::ui_state_pickup_take(pickups, 64);
    std::vector<AutosaveEvent> autosaves;
    autosaves.swap(g_autosave_events); // (on("autosave"): what the overlay was told since)
    std::vector<InviteAnswer> answers = invite_answers(); // (on("party_invite"): our invitations' answers)
    std::vector<InviteAnswer> trade_ans = trade_answers(); // (on("trade_request"): the trades' answers)
    loot_auto_frame(); // (game.loot_auto: new loot rolls answered)
    // on("bubble"): the speech bubbles opened since the last frame (a serial not seen before).
    static unsigned bubble_seen = 0;
    std::vector<int> bubbles_new;
    if (have && st.valid) {
        unsigned top = bubble_seen;
        for (int i = 0; i < st.bubble_count && i < 4; i++) {
            if (st.bubbles[i].serial > bubble_seen) {
                bubbles_new.push_back(i);
                top = std::max(top, st.bubbles[i].serial);
            }
        }
        bubble_seen = top;
    }
    bool save_loaded = savedata_take(); // (on("save_loaded"): a save loaded since the last frame)
    bool personal = ps2::personal_pressed_take(); // (on("menu_claimed"): the game left the button to the mods)
    for (auto& m : g_mods) {
        set_game_table(m->L, have ? &st : nullptr);
        if (save_loaded) {
            savedata_reset(*m);
            emit(*m, "save_loaded");
        }
        if (personal && draws(*m) && std::find(m->menus_claimed.begin(), m->menus_claimed.end(), "personal") != m->menus_claimed.end()) {
            emit(*m, "menu_claimed", push_claimed, "personal");
        }
        for (const MenuActResult& r : acts) {
            if (r.mod == m->name) {
                emit(*m, "menu_act", push_menu_act, &r);
            }
        }
        for (int i = 0; i < damages; i++) {
            emit(*m, "damage", push_damage, &dmg[i]);
        }
        for (int i = 0; i < npick; i++) {
            emit(*m, "pickup", push_pickup, &pickups[i]);
        }
        for (int i : bubbles_new) {
            emit(*m, "bubble", push_bubble, &st.bubbles[i]);
        }
        for (const AutosaveEvent& a : autosaves) {
            emit(*m, "autosave", push_autosave, &a);
        }
        for (const InviteAnswer& a : answers) {
            emit(*m, "party_invite", push_invite_answer, &a);
        }
        for (const InviteAnswer& a : trade_ans) {
            emit(*m, "trade_request", push_invite_answer, &a);
        }
        for (const auto& [mod, id] : hotkeys) {
            if (mod == m->name) {
                emit_hotkey(*m, id);
            }
        }
        for (const ChatEvent& c : chat_lines) {
            emit(*m, "chat", [](lua_State* L, const void* p) { push_chat_line(L, *static_cast<const ChatEvent*>(p)); return 1; }, &c);
        }
        if (battle_changed) {
            emit(*m, "battle", [](lua_State* L, const void* a) { lua_pushboolean(L, *static_cast<const int*>(a) != 0); return 1; }, &st.in_battle);
        }
        if (area_changed) {
            emit(*m, "area", [](lua_State* L, const void* a) { push_place(L, *static_cast<const imoq_ui_state*>(a)); return 1; }, &st);
        }
        m->pad_chords.clear();
        m->navigating = false;
        m->scrollable = false;
        m->focused = 0;
        if (!m->frame_stopped) {
            m->in_frame = true;
            emit(*m, "frame");
            m->in_frame = false;
        }
    }
    if (have) {
        last = cur;
        had = true;
    }
    publish_hud();
    publish_menu();
    // A mod hides the registration screen (hud.hide "name_entry") while it's up: the pad and the
    // keyboard are the mod's window's, as with a replaced menu (request 43).
    g_name_taken = have && st.valid && st.name_open && imoq_hud_hidden(PC_HUD_NAME_ENTRY);
    draw_link_confirm(); // (a mod's ui.open_url to a new site: the player says)
    // Settings windows (the Mods window's Settings button): the runtime's window, the mod's contents.
    for (auto& m : g_mods) {
        if (!m->settings_open) {
            continue;
        }
        std::string title = m->name + " settings##ui-settings:" + m->name;
        const bool native = aura::Active();
        if (native) {
            const auto* view = ImGui::GetMainViewport();
            ImGui::SetNextWindowPos(view->GetWorkCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
            const ImVec2 size(std::min(overlay::px(560), view->WorkSize.x * 0.92f), std::min(overlay::px(420), view->WorkSize.y * 0.92f));
            ImGui::SetNextWindowSize(size, ImGuiCond_Appearing);
        }
        else {
            ImGui::SetNextWindowSize(ImVec2(overlay::px(360), overlay::px(260)), ImGuiCond_FirstUseEver);
        }
        bool open = true;
        if (ImGui::Begin(title.c_str(), &open, native ? ImGuiWindowFlags_NoSavedSettings : ImGuiWindowFlags_NoFocusOnAppearing)) {
            for (const auto& [ev, ref] : std::vector<std::pair<std::string, int>>(m->handlers)) {
                if (ev == "settings") {
                    lua_rawgeti(m->L, LUA_REGISTRYINDEX, ref);
                    static const Scope kWindow = Scope::Window;
                    call(*m, 0, frame_budget(), "on(\"settings\")", &kWindow);
                }
            }
        }
        if (native && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::IsAnyItemActive()
            && (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false))) {
            open = false;
        }
        ImGui::End();
        m->settings_open = open;
    }
    if (draw_layout_panel()) {
        for (auto& m : g_mods) {
            layout_reset(*m);
        }
    }
    // By the clock, not by rendered frames (at a high refresh rate or uncapped, frame counts made
    // these many times a second, and a dragged window rewrote every mod's settings file as often).
    static Clock::time_point last_push = Clock::now(), last_save = Clock::now();
    Clock::time_point now = Clock::now();
    if (now - last_push >= std::chrono::milliseconds(166)) { // (a sixth of a second: savedata's changes, for the next save)
        last_push = now;
        for (auto& m : g_mods) {
            savedata_push(*m);
        }
    }
    if (now - last_save >= std::chrono::seconds(2)) { // (what changed is written)
        last_save = now;
        for (auto& m : g_mods) {
            settings_save(*m);
        }
    }
    draw_notice();
}

std::vector<Status> status()
{
    std::vector<Status> out;
    for (const auto& m : g_mods) {
        Status s;
        s.mod = m->name;
        s.files = m->files;
        s.running = !m->frame_stopped;
        s.error = m->error;
        s.hides = draws(*m) ? hides_text(m->hud_hidden) : "";
        s.has_settings = Has_Handler(*m, "settings");
        out.push_back(s);
    }
    return out;
}

// ---- self-test ----

const std::vector<std::unique_ptr<Mod>>& mods_loaded()
{
    return mods_loaded_impl();
}

int selftest()
{
    int failures = 0;
    auto check = [&](bool ok, const char* what) {
        std::fprintf(stderr, "[ui-selftest] %s: %s\n", ok ? "ok" : "FAILED", what);
        failures += ok ? 0 : 1;
    };
    std::vector<std::string> log;
    std::vector<Source> sources;
    g_test_log = &log;
    g_test_sources = &sources;
    ImGuiContext* ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280, 720);
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures; // (as the overlay's renderers: fonts added at any time)
    auto run_frames = [&](int n) {
        for (int i = 0; i < n; i++) {
            io.DeltaTime = 1.0f / 60.0f;
            ImGui::NewFrame();
            frame();
            ImGui::Render();
            for (ImTextureData* t : ImGui::GetPlatformIO().Textures) { // (a renderer that makes no textures, but says it did)
                if (t->Status == ImTextureStatus_WantCreate || t->Status == ImTextureStatus_WantUpdates) {
                    t->SetTexID(static_cast<ImTextureID>(1));
                    t->SetStatus(ImTextureStatus_OK);
                }
                else if (t->Status == ImTextureStatus_WantDestroy) {
                    t->SetTexID(ImTextureID_Invalid);
                    t->SetStatus(ImTextureStatus_Destroyed);
                }
            }
        }
    };
    auto logged = [&](const char* text) {
        for (const std::string& l : log) {
            if (l.find(text) != std::string::npos) {
                return true;
            }
        }
        return false;
    };
    auto count_logged = [&](const char* text) {
        int n = 0;
        for (const std::string& l : log) {
            n += l.find(text) != std::string::npos;
        }
        return n;
    };
    auto mod_named = [&](const char* name) -> Mod* {
        for (auto& m : g_mods) {
            if (m->name == name) {
                return m.get();
            }
        }
        return nullptr;
    };

    run_frames(1);
    check(!active(), "an empty mods folder needs no more frames");
    request_reload();
    check(active(), "a reload after disc setup wakes the UI");
    sources = {
        { "hud", { { "ui/a.lua", "frames = 0\n"
                                 "on('load', function() log('loaded') end)\n"
                                 "on('frame', function()\n"
                                 "  frames = frames + 1\n"
                                 "  ui.set_next_window_pos(10, 10, 'first')\n"
                                 "  if ui.begin_window('Kite', { no_title = true, auto_resize = true }) then\n"
                                 "    ui.text('HP', 63, '/', 63) ui.same_line() ui.separator()\n"
                                 "    if ui.button('Reset') then frames = 0 end\n"
                                 "  end\n"
                                 "  ui.end_window()\n"
                                 "  if frames == 3 then log('three frames') end\n"
                                 "end)\n" },
                       { "ui/b.lua", "log('b sees frames', frames)\n" } } },
        { "sandbox", { { "ui/s.lua", "log('io', io, 'os', os, 'require', require, 'dump', string.dump, 'debug', debug)\n"
                                     "local f, e = load(string.char(27) .. 'Lua')\n"
                                     "log('binary', f, e)\n"
                                     "log('game at load', game.valid, type(game.skill_info))\n"
                                     "log('hud global', frames)\n" } } },
        { "loop", { { "ui/l.lua", "on('frame', function() while true do end end)\n" } } },
        { "hog", { { "ui/h.lua", "local t = {} for i = 1, 1e9 do t[i] = string.rep('x', 1000) .. i end\n" } } },
        { "unended", { { "ui/u.lua", "n = 0\non('frame', function() n = n + 1 ui.begin_window('Open') ui.text('x') error('halfway') end)\n" } } },
        { "extra", { { "ui/e.lua", "on('frame', function() ui.end_window() end)\n" } } },
        { "outside", { { "ui/o.lua", "on('frame', function() ui.text('no window') end)\n" } } },
        { "badevent", { { "ui/v.lua", "on('nonsense', function() end)\n" } } },
        { "syntax", { { "ui/x.lua", "this is not lua\n" } } },
    };
    run_frames(5);
    std::vector<Source> saved_sources = sources;
    check(g_mods.size() == sources.size(), "every mod with scripts is loaded");
    check(logged("hud: loaded"), "on(\"load\") runs");
    check(logged("hud: three frames"), "on(\"frame\") runs each frame");
    check(logged("hud: b sees frames\t0"), "a mod's files share its state, in name order");
    check(logged("sandbox: io\tnil\tos\tnil\trequire\tnil\tdump\tnil\tdebug\tnil"), "io, os, require, string.dump and debug aren't there");
    check(logged("sandbox: binary\tnil\tbinary chunks aren't allowed"), "load refuses binary chunks");
    check(logged("sandbox: game at load\tfalse\tfunction"), "game is available while scripts load");
    check(logged("sandbox: hud global\tnil"), "mods don't see each other's globals");
    check(logged("loop: on(\"frame\"): ") && logged("took too long"), "a loop without end is stopped by the budget");
    check(mod_named("loop") && mod_named("loop")->frame_stopped, "... and that mod's frame handlers stop");
    check(logged("hog: ui/h.lua: not enough memory"), "the memory cap stops a mod that takes too much");
    check(mod_named("unended") && mod_named("unended")->frame_stopped && logged("halfway"), "an error inside a window is caught (and the window closed)");
    check(logged("extra: on(\"frame\"): ") && logged("end_window, but nothing is open"), "end_window without begin_window is an error");
    check(logged("outside: on(\"frame\"): ") && logged("draw inside ui.begin_window"), "drawing outside a window is an error");
    check(logged("badevent: ui/v.lua: ") && logged("no event \"nonsense\""), "an unknown event is an error");
    check(logged("syntax: "), "a script that doesn't parse is reported");
    Mod* hud = mod_named("hud");
    check(hud && !hud->frame_stopped && hud->error.empty(), "the other mods' errors don't touch a good one");
    ImDrawData* dd = ImGui::GetDrawData();
    check(dd && dd->CmdListsCount > 0, "the frame drew (ImGui's Begin and End stayed matched)");

    // Milestone 2: the ImGui binding.
    {
        // A 2x2 RGBA PNG made here: red, green / blue, half-transparent white.
        auto chunk = [](std::string& out, const char* type, const std::string& data) {
            unsigned char len[4] = { static_cast<unsigned char>(data.size() >> 24), static_cast<unsigned char>(data.size() >> 16), static_cast<unsigned char>(data.size() >> 8),
                static_cast<unsigned char>(data.size()) };
            out.append(reinterpret_cast<char*>(len), 4);
            std::string td = std::string(type) + data;
            out += td;
            mz_ulong crc = mz_crc32(MZ_CRC32_INIT, reinterpret_cast<const unsigned char*>(td.data()), td.size());
            unsigned char c[4] = { static_cast<unsigned char>(crc >> 24), static_cast<unsigned char>(crc >> 16), static_cast<unsigned char>(crc >> 8), static_cast<unsigned char>(crc) };
            out.append(reinterpret_cast<char*>(c), 4);
        };
        std::string png = "\x89PNG\r\n\x1a\n";
        chunk(png, "IHDR", std::string("\0\0\0\x02\0\0\0\x02\x08\x06\0\0\0", 13));
        std::string raw = std::string("\0\xff\0\0\xff\0\xff\0\xff", 9) + std::string("\0\0\0\xff\xff\xff\xff\xff\x80", 9);
        std::vector<unsigned char> z(256);
        mz_ulong zlen = static_cast<mz_ulong>(z.size());
        mz_compress(z.data(), &zlen, reinterpret_cast<const unsigned char*>(raw.data()), static_cast<mz_ulong>(raw.size()));
        chunk(png, "IDAT", std::string(reinterpret_cast<char*>(z.data()), zlen));
        chunk(png, "IEND", "");
        int pw = 0, ph = 0;
        std::vector<uint32_t> px;
        std::string why;
        check(decode_png(png, &pw, &ph, &px, &why) && pw == 2 && ph == 2 && px[0] == 0xff0000ffu && px[3] == 0x80ffffffu, "a PNG decodes to its pixels");
        check(!decode_png("not a png", &pw, &ph, &px, &why) && why == "not a PNG", "something that isn't a PNG is refused");

        log.clear();
        Source widgets { "widgets", { { "ui/w.lua", R"(
on('frame', function()
  ui.set_next_window_pos(100, 100, 'first', 0, 0)
  ui.set_next_window_size(300, 400, 'once')
  ui.set_next_window_bg_alpha(0.5)
  if ui.begin_window('All', { no_saved = true }) then
    ui.text_colored(0xff40c060, 'green') ui.text_disabled('dim') ui.text_wrapped('wrapped') ui.bullet_text('bullet')
    local _, on = ui.checkbox('Check', true)
    local _, v = ui.slider('Slide', 0.5, 0, 1)
    local _, i = ui.slider_int('Int', 3, 0, 9)
    local _, d = ui.drag('Drag', 2, 0.1, 0, 10)
    local _, t = ui.input_text('Name', 'Kite', 16)
    local _, c = ui.color_edit('Colour', 0x80ff0000)
    local _, k = ui.combo('Pick', 2, { 'a', 'b', 'c' })
    ui.radio_button('Radio', true) ui.selectable('Sel', false)
    ui.progress(0.7, 200, 12, '70%', 0xffc08030, 0xff202020) ui.tooltip('tip')
    if ui.collapsing_header('Head', true) then ui.text('in') end
    if ui.tree_node('Tree') then ui.text('leaf') ui.tree_pop() end
    if ui.begin_table('T', 2, { borders = true }) then
      ui.table_setup_column('A') ui.table_setup_column('B', 60) ui.table_headers_row()
      ui.table_next_row() ui.table_next_column() ui.text('1') ui.table_next_column() ui.text('2')
      ui.end_table()
    end
    ui.begin_child('C', 0, 40, true) ui.text('child') ui.end_child()
    ui.begin_group() ui.small_button('S') ui.end_group()
    ui.push_style_color('button', 0xff0000ff) ui.push_style_color('WindowBg', { 0, 0, 0, 0.5 })
    ui.push_style_var('frame_rounding', 4) ui.push_style_var('item_spacing', 4, 2)
    ui.push_id(7) ui.push_item_width(80) ui.button('B') ui.pop_item_width() ui.pop_id()
    ui.pop_style_var(2) ui.pop_style_color(2)
    ui.push_text_wrap(100) ui.text('w') ui.pop_text_wrap()
    ui.same_line(0, 4) ui.new_line() ui.spacing() ui.dummy(4, 4) ui.indent(8) ui.unindent(8)
    ui.set_next_item_width(50) ui.invisible_button('inv', 10, 10)
    local wx, wy = ui.window_pos() local sw, sh = ui.window_size() local cx, cy = ui.cursor_pos()
    local sx, sy = ui.cursor_screen_pos() local ax, ay = ui.content_region_avail()
    ui.set_cursor_pos(cx, cy) ui.set_window_font_scale(1.0)
    ui.image('icons/two.png', 16, 16) local iw, ih = ui.image_size('icons/two.png')
    local dl = ui.draw_list('window')
    dl:rect(wx, wy, wx + 10, wy + 10, 0xffffffff, 2, 1) dl:rect_filled(wx, wy, wx + 5, wy + 5, 0x80ff0000, 2)
    dl:rect_gradient(wx, wy, wx + 8, wy + 8, 0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffffff)
    dl:line(wx, wy, wx + 20, wy + 20, 0xffffff00, 2) dl:circle(wx + 30, wy + 30, 8, 0xffffffff, 1) dl:circle_filled(wx + 30, wy + 30, 4, 0xff00ffff)
    dl:triangle_filled(wx, wy, wx + 10, wy, wx + 5, wy + 8, 0xffff00ff)
    dl:poly({ wx, wy, wx + 10, wy, wx + 10, wy + 10 }, 0xffffffff, true, 1) dl:poly_filled({ wx, wy, wx + 10, wy, wx + 10, wy + 10 }, 0xff808080)
    dl:text(wx, wy, 0xffffffff, 'drawn') dl:text(wx, wy, 0xffffffff, 'big', 24) dl:image('icons/two.png', wx, wy, wx + 16, wy + 16)
    ui.draw_list('foreground'):rect(0, 0, 4, 4, 0xffffffff) ui.draw_list('background'):circle(4, 4, 2, 0xffffffff)
    log('all', on, v, i, d, t, string.format('%08x', c), k, iw, ih, string.format('%08x', ui.rgba(255, 0, 0)), ui.scale(), ui.font_size() > 0, ui.time() >= 0)
    local w, h = ui.display_size() local mx, my = ui.mouse_pos()
    log('display', w, h, ui.is_item_hovered(), ui.is_item_clicked(), ui.is_window_hovered(), ui.delta_time() > 0)
    local hh, mm, ss, yy, mo, dd = ui.clock()
    log('clock', hh >= 0 and hh <= 23, mm >= 0 and mm <= 59, ss >= 0 and ss <= 60, yy >= 2024, mo >= 1 and mo <= 12, dd >= 1 and dd <= 31)
  end
  ui.end_window()
  log('done')
end)
)" } }, { { "icons/two.png", png } } };
        Source unclosed { "unclosed", { { "ui/u.lua", R"(
on('frame', function()
  ui.begin_window('Left open')
  ui.push_style_color('text', 0xffff0000) ui.push_id('x') ui.begin_group()
  if ui.begin_table('T', 1) then ui.table_next_row() end
  if ui.tree_node('Open') then ui.text('x') end
  ui.begin_child('kid', 50, 50)
end)
)" } } };
        Source mismatched { "mismatched", { { "ui/m.lua", "on('frame', function() ui.begin_window('W') ui.push_id(1) ui.pop_style_color() end)\n" } } };
        Source badname { "badname", { { "ui/b.lua", "on('frame', function() ui.push_style_color('nonsense', 0) end)\n" } } };
        Source badimage { "badimage", { { "ui/i.lua", "on('frame', function() ui.begin_window('W') ui.image('missing.png') ui.end_window() end)\n" } },
            { { "broken.png", "not a png" } } };
        sources = { widgets, unclosed, mismatched, badname, badimage };
        request_reload();
        run_frames(3);
        check(logged("widgets: all\ttrue\t0.5\t3\t2.0\tKite\t80ff0000\t2\t2\t2\tffff0000\t1.0\ttrue\ttrue"), "every widget, layout, style and draw call runs, values coming back");
        check(logged("widgets: display\t1280.0\t720.0"), "display_size, mouse and item state are read");
        check(logged("widgets: clock\ttrue\ttrue\ttrue\ttrue\ttrue\ttrue"), "ui.clock reads the computer's local time");
        check(logged("widgets: done") && mod_named("widgets") && mod_named("widgets")->error.empty(), "... without an error");
        check(mod_named("unclosed") && mod_named("unclosed")->error.empty() && !mod_named("unclosed")->frame_stopped, "a window, style colour, id, group, table, tree node and child left open are closed after the call");
        check(logged("mismatched: on(\"frame\"): ") && logged("pop_style_color, but the newest thing open is an id (push_id)"), "a pop that doesn't match the newest push is an error naming it");
        check(logged("badname: on(\"frame\"): ") && logged("no style colour \"nonsense\""), "an unknown style colour is an error");
        check(logged("badimage: ui/broken.png: not a PNG") && logged("no image \"missing.png\""), "a broken PNG is reported at load, a missing image when drawn");
        ImDrawData* dd2 = ImGui::GetDrawData();
        check(dd2 && dd2->CmdListsCount > 0, "the frame drew (every Begin and Push matched)");

        sources = { { "follow", { { "ui/log.lua", R"lua(
local frame = 0
on("frame", function()
  frame = frame + 1
  ui.set_next_window_size(200, 150)
  ui.begin_window("Log")
  ui.begin_child("lines", 160, 80, false, false, frame == 4)
  local _, top = ui.window_pos()
  local _, y = ui.cursor_screen_pos()
  local previous_height = (frame - 1) * 100
  log(frame, y >= top and "top" or y + previous_height <= top + 80 and "bottom" or "middle")
  ui.dummy(100, frame * 100)
  ui.follow_end(frame == 5)
  ui.end_child()
  ui.end_window()
end)
)lua" } }, {}, {} } };
        request_reload();
        run_frames(6);
        check(logged("follow: 3\tbottom"), "follow_end keeps the last line visible as the log grows");
        check(logged("follow: 5\ttop"), "scrolling up stops following new lines");
        check(logged("follow: 6\tbottom"), "follow_end(true) returns to the bottom");
        sources = saved_sources;
    }
    // Issue #2, section 20: drag and drop, a drop being the player's action.
    {
        static imoq_ui_state dst;
        std::memset(&dst, 0, sizeof dst);
        dst.valid = 1;
        g_test_state = &dst;
        std::vector<unsigned> presses;
        input_test_presses(&presses);
        Source dd { "dragger", { { "ui/d.lua", R"(
on('frame', function()
  ui.set_next_window_pos(100, 100, 'always')
  if ui.begin_window('D', { no_title = true, no_saved = true, auto_resize = true }) then
    ui.invisible_button('src', 80, 40)
    if ui.begin_drag_source() then
      ui.set_drag_payload('skill', 'Gan Don')
      ui.text('Gan Don')
      log('dragging', ui.drag_payload())
      ui.end_drag_source()
    end
    ui.invisible_button('dst', 80, 40)
    if ui.begin_drop_target() then
      local t = ui.accept_drop('skill')
      if t then log('dropped', t, input.press('cross')) end
      ui.end_drop_target()
    end
  end
  ui.end_window()
end)
)" } } };
        sources = { dd };
        log.clear();
        request_reload();
        run_frames(1);
        io.AddMousePosEvent(120, 120);
        run_frames(1);
        io.AddMouseButtonEvent(0, true);
        run_frames(1);
        for (int y = 124; y <= 168; y += 4) {
            io.AddMousePosEvent(120, static_cast<float>(y));
            run_frames(1);
        }
        io.AddMouseButtonEvent(0, false);
        run_frames(2);
        check(logged("dragger: dragging\tskill\tGan Don"), "a drag source gives its payload while it's dragged");
        check(logged("dragger: dropped\tGan Don\ttrue") && presses.size() == 1, "a drop target accepts it, and the drop is the player's action (input.press)");
        input_test_presses(nullptr);
        g_test_state = nullptr;
        io.AddMousePosEvent(-1, -1);
        sources = {};
        request_reload();
        run_frames(1);
        sources = saved_sources;
    }
    // Issue #2, section 19: a mod's own fonts (a font ImGui ships, when the source tree is here).
    {
        std::string ttf;
        for (const char* p : { "third_party/imgui/misc/fonts/DroidSans.ttf", "../../third_party/imgui/misc/fonts/DroidSans.ttf" }) {
            std::ifstream in(p, std::ios::binary);
            if (in) {
                std::stringstream b;
                b << in.rdbuf();
                ttf = b.str();
                break;
            }
        }
        if (ttf.empty()) {
            std::fprintf(stderr, "[ui-selftest] skipped: fonts (no DroidSans.ttf from the source tree)\n");
        }
        else {
            Source fonts { "fonts", { { "ui/f.lua", R"(
log('list', table.concat(ui.fonts(), ','))
log('unknown', pcall(ui.push_font, 'nope.ttf'))
on('frame', function()
  ui.push_font('fonts/droid.ttf', 30) -- (outside a window: the foreground's text)
  local w1 = ui.text_size('Kite')
  ui.draw_list('foreground'):text(10, 10, 0xffffffff, 'Kite')
  ui.pop_font()
  local w0 = ui.text_size('Kite')
  if ui.begin_window('F') then
    ui.push_font('fonts/droid.ttf')
    ui.text('in the window')
    ui.pop_font()
  end
  ui.end_window()
  log('sizes', w1 > w0)
  ui.push_font('fonts/droid.ttf', 20) -- (left pushed: popped after the call)
end)
)" } },
                {}, { { "fonts/droid.ttf", ttf }, { "broken.ttf", "not a font at all" } } };
            sources = { fonts };
            log.clear();
            request_reload();
            run_frames(2);
            check(logged("fonts: list\tfonts/droid.ttf") && logged("fonts: ui/broken.ttf: not a TrueType or OpenType font"), "a mod's fonts are listed; a file that isn't one is reported at load");
            check(logged("fonts: unknown\tfalse") && logged("no font \"nope.ttf\""), "an unknown font is an error");
            const auto* mod = mod_named("fonts");
            ImFont* font = mod && mod->fonts.count("fonts/droid.ttf") ? mod->fonts.at("fonts/droid.ttf").font : nullptr;
            check(font && font->IsGlyphInFont(0x3042) && font->IsGlyphInFont(0xD55C), "mod fonts fall back to Japanese and Korean glyphs");
            check(logged("fonts: sizes\ttrue") && mod_named("fonts") && !mod_named("fonts")->frame_stopped, "push_font sets the font and size, outside windows too; one left pushed is popped after the call");
            sources = {};
            request_reload();
            run_frames(1);
            sources = saved_sources;
        }
    }

    // Milestone 3: the game's snapshot.
    {
        imoq_ui_state st {};
        st.valid = 1;
        st.area = 1;
        st.server = 0;
        st.field = 17;
        st.area_level = 5;
        st.frames = 1234;
        auto chr = [](imoq_ui_char& c, const char* name, int hp, int hpmax) {
            c.present = 1;
            std::snprintf(c.name, sizeof c.name, "%s", name);
            c.hp = hp;
            c.hp_max = hpmax;
            c.sp = 10;
            c.sp_max = 13;
            c.level = 7;
            c.face = -1; // (as the game fills them: ui_state.cpp)
        };
        chr(st.party[0], "den", 50, 63);
        st.party[0].job = 0;
        for (int k = 0; k < 5; k++) {
            st.party[0].equip[k] = -1;
        }
        for (int k = 0; k < 20; k++) {
            st.party[0].skills[k] = -1;
        }
        st.party[0].stats[0] = 12;
        st.party[0].stats[15] = 3;
        st.party[0].effects[2] = 5;
        st.party[0].exp = 250;
        st.party[0].equip[0] = 0; // (the class's first weapon)
        st.party[0].skills[0] = 2; // (Data Drain)
        st.party[0].skills_usable = 1;
        st.party[0].gold = 1500;
        st.party[0].dir[0] = 0;
        st.party[0].dir[1] = 1;
        chr(st.party[2], "Mistral", 40, 80); // (slot 1 empty: the table skips it)
        st.party[2].job = 5;
        st.party[2].face = 21;
        st.party[2].id = 16;
        st.party[2].cond[13] = 120; // poison
        st.party[2].cond_total[13] = 300;
        chr(st.target, "Goblin", 30, 90);
        st.target.targeted = 1;
        st.target.distance = 250.0f;
        st.enemy_count = 2;
        chr(st.enemies[0], "Goblin", 30, 90);
        chr(st.enemies[1], "Bat", 12, 12);
        st.enemies[0].key = 77;
        st.enemies[1].key = 78;
        st.enemies[0].protect_break = 150;
        st.enemies[0].drainable = 1;
        st.erosion = 65;
        st.menu_type = 47; // (the merchant's Talk)
        st.menu_closing = 1;
        st.menu_parent = 24;
        st.menu_root = 24;
        st.have_camera = 1; // (a camera that puts the world's origin at the screen's middle)
        st.screen_w = 512;
        st.screen_h = 448;
        st.world_screen[0] = st.world_screen[5] = st.world_screen[10] = st.world_screen[15] = 1.0f;
        st.world_screen[12] = 1792.0f + 256.0f;
        st.world_screen[13] = 1824.0f + 224.0f;
        st.world_screen[14] = 100.0f;
        st.map_kind = 3; // (a dungeon's map: Kite at its middle, 1/320 of it a world unit)
        st.map_kite_u = st.map_kite_v = 0.5f;
        st.map_kite_pos[0] = 1000.0f;
        st.map_kite_pos[1] = 2000.0f;
        st.map_scale_u = -1.0f / 320.0f;
        st.map_scale_v = 1.0f / 320.0f;
        st.map_icon_count = 1;
        st.map_icons[0].kind = IMOQ_MAP_OBJECT;
        st.map_icons[0].u = 0.25f;
        st.map_icons[0].v = 0.75f;
        st.map_icons[0].has_pos = 1;
        std::snprintf(st.map_icons[0].name, sizeof st.map_icons[0].name, "Treasure Box");
        st.map_room_count = 2;
        st.shop_kind = 0;
        st.shop_count = 2;
        st.shop_items[0] = (10 << 16) | 0; // (a Health Drink)
        st.shop_items[1] = (10 << 16) | 9999; // (none such: left out)
        st.enemies[0].acting_id = 0x20;
        st.enemies[0].acting_state = 2;
        std::snprintf(st.enemies[0].acting_name, sizeof st.enemies[0].acting_name, "Repth");
        st.item_count = 1;
        st.items[0].category = 3;
        st.items[0].id = 1;
        st.items[0].count = 5;
        std::snprintf(st.items[0].name, sizeof st.items[0].name, "Health Drink");
        g_test_state = &st;
        log.clear();
        Source reader { "reader", { { "ui/r.lua", R"(
on('area', function(p) log('area', p.kind, p.field, p.level) end)
on('battle', function(on) log('battle', on) end)
local n = 0
on('frame', function()
  n = n + 1
  if n == 2 then
    local p = game.player
    log('player', p.name, p.hp, p.hp_max, p.sp, p.level, p.job_name, p.gold, string.format('%.2f', p.facing))
    log('party', #game.party, game.party[2].name, game.party[2].job_name, game.party[2].conditions.poison)
    log('target', game.target.name, game.target.hp, game.target.distance, game.target.targeted)
    log('enemies', #game.enemies, game.enemies[2].name, 'items', #game.items, game.items[1].name, game.items[1].count)
    log('place', game.place.kind, game.place.field, game.battle.active, game.frames, game.valid, game.screen.w > 0, game.screen.scale)
    local pt = game.party[2].portrait
    log('keys', game.enemies[1].key, game.enemies[2].key)
    log('totals', game.party[2].conditions_total.poison, game.player.conditions_total.poison)
    local pl = game.player
    log('status', #pl.stats, pl.stats[1].name, pl.stats[1].value, pl.stats[16].name, pl.stats[16].value, pl.effects[1].name, pl.exp, pl.exp_next)
    log('equip', #pl.equipment, pl.equipment[1].slot, pl.equipment[1].item ~= nil and pl.equipment[1].item.name ~= '', pl.equipment[2].item, #pl.skills, pl.skills[1].id, pl.skills[1].kind, pl.skills[1].usable)
    local si, ii = game.skill_info(2), game.item_info(10, 0)
    log('info', si.name ~= '', si.kind, ii.name ~= '', ii.price, ii.sell_price, ii.equip_slot, game.item_info(99, 0), game.item_info(10, 9999), game.skill_info(999))
    for id = 1, 303 do local s = game.skill_info(id) if s and s.element then log('skill element', id, s.element) break end end
    log('no element', game.skill_info(2).element)
    local w = game.item_info(0, 0)
    log('weapon', w.equip_slot, w.job, w.job_name, type(w.stats), type(w.skills))
    local mc = menu.current()
    local ids = table.concat(menu.list(), ',')
    log('menu', mc.id, mc.page, ids:find('personal') ~= nil, ids:find('gate') ~= nil, mc.closing)
    local wx, wy, wf = ui.world_to_screen(0, 0, 0)
    log('w2s', string.format('%.0f %.0f', wx, wy), wf, game.screen.w)
    local mu, mv = game.map_to_picture(1000 + 32, 2000 + 64)
    local ic = game.map.icons[1]
    log('map', game.map.kind, game.map.kite.u, string.format('%.2f %.2f', mu, mv), ic.kind, ic.name, ic.u, ic.pos ~= nil, #game.map.explored)
    log('shop', game.shop.kind, #game.shop.items, game.shop.items[1].price > 0, game.gate)
    log('drain', game.enemies[1].protect_break, game.enemies[1].drainable, game.enemies[2].protect_break, game.enemies[2].drainable, game.player.infection, game.player.infection_max, game.player.infection_level)
    local a = game.enemies[1].acting
    log('acting', a.id, a.name, a.state, a.item, game.enemies[2].acting, game.player.acting)
    log('portrait', pt.file, pt.texture, pt.u1, pt.v1, game.target.portrait, game.enemies[1].portrait)
    game.player.hp = 0 -- (its own copy: changes nothing)
  end
end)
)" } } };
        Source other { "other", { { "ui/o.lua", "local n = 0 on('frame', function() n = n + 1 if n == 3 then log('other sees', game.player.hp) end end)\n" } } };
        sources = { reader, other };
        request_reload();
        run_frames(3);
        check(logged("reader: area\tfield\t17\t5"), "on(\"area\") tells where the game is when it starts");
        check(logged("reader: player\tden\t50\t63\t10\t7\tTwin Blade\t1500\t1.57"), "game.player: name, HP, SP, level, class, gold, facing");
        check(logged("reader: party\t2\tMistral\tWavemaster\t120"), "game.party: the members there, their classes and conditions");
        check(logged("reader: target\tGoblin\t30\t250.0\ttrue"), "game.target: name, HP, distance");
        check(logged("reader: keys\t77\t78"), "character.key tells characters apart");
        check(logged("reader: totals\t300\tnil"), "conditions_total: each condition's length as it was applied");
        check(logged("reader: status\t16\tPhysical attack\t12\tBody\t3\tCritical Hit\t250\t750"), "the status page: stats, effects, EXP");
        check(logged("reader: equip\t5\tWeapon\ttrue\tnil\t1\t2\tdata_drain\ttrue"), "equipment by slot, skills with usable");
        check(logged("reader: info\ttrue\tdata_drain\ttrue\t") && logged("\tnil\tnil\tnil\tnil"), "game.skill_info, game.item_info (nil for what isn't there)");
        check(logged("reader: weapon\tWeapon\t0\tTwin Blade\ttable\ttable"), "a weapon's slot, class, stats and skills");
        { // (the first elemental skill in the table, as the game's own check names it)
            static const char* const kEl[6] = { "Earth", "Water", "Fire", "Wood", "Thunder", "Darkness" };
            std::string want;
            imoq_ui_skill_info si;
            for (int id = 1; id <= 303 && want.empty(); id++) {
                if (imoq_ui_skill_info_get(id, &si) && si.element >= 2 && si.element <= 7) {
                    want = "reader: skill element\t" + std::to_string(id) + "\t" + kEl[si.element - 2];
                }
            }
            check(!want.empty() && logged(want.c_str()) && logged("reader: no element\tnil"), "game.skill_info: an elemental skill's element (nil without)");
        }
        check(logged("reader: menu\tshop\ttalk\ttrue\ttrue\ttrue"), "menu.current: the open menu by name (a page takes its chain's id); menu.list");
        check(logged("reader: shop\titems\t1\ttrue\tnil"), "game.shop while a shop is open (what isn't an item left out)");
        check(logged("reader: w2s\t640 360\ttrue\t1280.0"), "ui.world_to_screen: a point of the world on the picture, in front of the camera");
        check(logged("reader: map\tdungeon\t0.5\t0.40 0.70\tobject\tTreasure Box\t0.25\ttrue\t2"), "game.map and game.map_to_picture: the minimap's icons and a world point on its picture");
        check(logged("reader: drain\t150\ttrue\tnil\tfalse\t65\t100\twarning"), "protect_break, drainable and Kite's infection");
        check(logged("reader: acting\t32\tRepth\tacting\tnil\tnil\tnil"), "character.acting: the skill a character is using, nil when none");
        check(logged("reader: portrait\tmenu/XWIN_F00.CCS\tTEX_xwin_f21\t0.75\t0.75\tnil\tnil"), "character.portrait: the face panel's picture; none for enemies");
        check(logged("reader: enemies\t2\tBat\titems\t1\tHealth Drink\t5"), "game.enemies and game.items");
        check(logged("reader: place\tfield\t17\tfalse\t1234\ttrue\ttrue\t1.0"), "game.place, game.battle, frames and the screen");
        check(logged("other sees\t50"), "a mod changing its copy of the game changes nothing for another");
        log.clear();
        st.in_battle = 1;
        run_frames(1);
        st.in_battle = 0;
        st.field = 18;
        run_frames(1);
        check(logged("reader: battle\ttrue") && logged("reader: battle\tfalse"), "on(\"battle\") when a battle starts and ends");
        check(logged("reader: area\tfield\t18"), "on(\"area\") when the place changes");
        // Issue #2, section 9: on("damage").
        static imoq_ui_damage dm[3] = {};
        dm[0].target_key = 77;
        dm[0].target_id = 5;
        dm[0].source_key = 1234;
        dm[0].source_id = 0;
        dm[0].amount = 48;
        dm[0].color = 2;
        dm[0].skill = 0x20;
        dm[0].crit = 1;
        dm[0].elemental = 1;
        dm[0].element = 5;
        std::snprintf(dm[0].skill_name, sizeof dm[0].skill_name, "Repth");
        dm[1].target_key = 1234;
        dm[1].amount = 6;
        dm[1].color = 2;
        dm[2].target_key = 1234;
        dm[2].source_key = 1234;
        dm[2].amount = 30;
        dm[2].color = 20;
        Source dmg { "dmg", { { "ui/d.lua", "on('damage', function(e) log('hit', e.source, e.target, e.target_id, e.amount, e.heal, e.sp, e.crit, e.skill, e.skill_id, e.miss, e.elemental, e.element) end)\non('frame', function() end)\n" } } };
        sources = { dmg };
        request_reload();
        run_frames(1);
        log.clear();
        g_test_damage = dm;
        g_test_damage_n = 3;
        run_frames(1);
        check(logged("dmg: hit\t1234\t77\t5\t48\tfalse\tfalse\ttrue\tRepth\t32\tfalse\ttrue\tWood") && logged("dmg: hit\tnil\t1234\t0\t6\tfalse\tfalse\tfalse\tnil\tnil\tfalse\tfalse\tnil")
                && logged("dmg: hit\t1234\t1234\t0\t30\ttrue\tfalse\tfalse\tnil\tnil\tfalse"),
            "on(\"damage\"): each number shown, its source (none for poison), target, amount, kind, skill, crit and elemental hit");
        // Issue #2, section 12: game.gate.
        st.menu_type = 59; // (the Gate's word list)
        st.menu_parent = 28;
        st.menu_root = 28;
        st.shop_count = 0;
        st.gate_server = 0;
        st.gate_word_count = 3;
        const char* gw[3] = { "Hidden", "Forbidden", "Holy Ground" };
        for (int k = 0; k < 3; k++) {
            st.gate_words[k].id = (short)k;
            st.gate_words[k].column = (short)k;
            std::snprintf(st.gate_words[k].text, sizeof st.gate_words[k].text, "%s", gw[k]);
        }
        st.gate_record_count = 1;
        for (int k = 0; k < 3; k++) {
            std::snprintf(st.gate_records[0][k], sizeof st.gate_records[0][k], "%s", gw[k]);
        }
        st.gate_event_count = 0;
        Source gate { "gate", { { "ui/g.lua", "on('frame', function() local g = game.gate\n"
                                              "  log('gate', g.server_name, #g.words, g.words[1][1], g.words[3][1], #g.recent, g.recent[1][2], #g.events, game.shop)\n"
                                              "end)\n" } } };
        sources = { gate };
        log.clear();
        request_reload();
        run_frames(1);
        check(logged("gate: gate\tDelta\t3\tHidden\tHoly Ground\t1\tForbidden\t0\tnil"), "game.gate while the Chaos Gate is open: words by column, history, keywords");
        // Actions available without a menu.
        imoq_action_entry ae[2] = {};
        ae[0].kind = IMOQ_ACTION_SKILL;
        ae[0].id = 0x10;
        std::snprintf(ae[0].name, sizeof ae[0].name, "Gan Don");
        ae[0].cost = 12;
        ae[0].usable = 1;
        ae[1].kind = IMOQ_ACTION_ITEM;
        ae[1].id = (3 << 16) | 1;
        std::snprintf(ae[1].name, sizeof ae[1].name, "Health Drink");
        ae[1].count = 4;
        set_test_actions(ae, 2);
        Source acts { "acts", { { "ui/a.lua", "on('frame', function() local a = game.actions\n"
                                              "  log('actions', a.active, #a.list, a.list[1].kind, a.list[1].name, a.list[1].sp_cost, a.list[1].usable, a.list[2].kind, a.list[2].category, a.list[2].id, a.list[2].count, a.list[2].usable)\n"
                                              "end)\n" } } };
        sources = { acts };
        log.clear();
        request_reload();
        run_frames(1);
        check(logged("acts: actions\ttrue\t2\tskill\tGan Don\t12\ttrue\titem\t3\t1\t4\tfalse"), "game.actions: what Kite can use, with the game's name, cost, count and usable");
        set_test_actions(nullptr, 0);
        g_test_state = nullptr;
        sources = saved_sources;
    }

    // Milestone 4: hiding the game's HUD parts.
    {
        Source hider { "hider", { { "ui/h.lua", "hud.hide('party_panels') hud.hide('minimap') hud.hide('level_up')\non('frame', function() if hud.hidden('minimap') then log('sees minimap hidden') end end)\n" } } };
        Source shower { "shower", { { "ui/s.lua", "hud.hide('target') hud.show('target') log(#hud.parts(), hud.parts()[5], hud.parts()[21], hud.parts()[22], hud.parts()[23])\non('frame', function() end)\n" } } };
        Source quitter { "quitter", { { "ui/q.lua", "hud.hide('damage_numbers')\nlocal n = 0 on('frame', function() n = n + 1 if n == 2 then error('stop') end end)\n" } } };
        Source nodraw { "nodraw", { { "ui/n.lua", "hud.hide('conditions')\n" } } };
        Source badpart { "badpart", { { "ui/b.lua", "hud.hide('everything')\n" } } };
        Source fx { "fx", { { "ui/f.lua", "hud.hide_effect('Physical defense') hud.show_effect('Physical defense down') hud.hide_effect('poison', true)\n"
                                          "log(#hud.effect_kinds(), hud.effect_kinds()[1])\non('frame', function() end)\n" } } };
        Source badfx { "badfx", { { "ui/g.lua", "hud.hide_effect('glow')\n" } } };
        sources = { hider, shower, quitter, nodraw, badpart, fx, badfx };
        log.clear();
        request_reload();
        run_frames(1);
        check(imoq_hud_hidden(PC_HUD_PARTY_PANELS) && imoq_hud_hidden(PC_HUD_MINIMAP) && imoq_hud_hidden(PC_HUD_DAMAGE) && imoq_hud_hidden(PC_HUD_LEVEL_UP), "hud.hide: the game's parts are hidden while the mods draw");
        check(!imoq_hud_hidden(PC_HUD_TARGET) && logged("shower: 23\tdamage_numbers\tplayer_names\tauto_attack\tmail_notice"), "hud.show gives a part back; hud.parts lists them");
        check(!imoq_hud_hidden(PC_HUD_CONDITIONS), "a mod without a frame handler hides nothing (it draws nothing in place)");
        check(logged("hider: sees minimap hidden"), "hud.hidden tells");
        check(logged("badpart: ui/b.lua: ") && logged("no HUD part \"everything\""), "an unknown part is an error");
        check(imoq_effect_hidden(24, 0) && !imoq_effect_hidden(8, 0), "hud.hide_effect: a stat's name hides its raise and its lowering, show_effect gives one back");
        check(!imoq_effect_hidden(0, 0) && imoq_effect_hidden(0, 1), "hud.hide_effect(kind, true): on the party only");
        check(logged("fx: 34\tparalysis"), "hud.effect_kinds lists the kinds in the game's order");
        check(logged("no effect kind \"glow\""), "an unknown effect kind is an error");
        run_frames(2);
        check(!imoq_hud_hidden(PC_HUD_DAMAGE) && imoq_hud_hidden(PC_HUD_MINIMAP), "a mod stopped by an error gives its parts back, the others' stay");
        std::vector<Status> st = status();
        bool listed = false;
        for (const Status& x : st) {
            listed |= x.mod == "hider" && x.hides == "party_panels, minimap, level_up";
        }
        check(listed, "the Mods window lists what each mod hides");
        sources = {};
        request_reload();
        run_frames(1);
        check(!imoq_hud_hidden(PC_HUD_PARTY_PANELS) && !imoq_hud_hidden(PC_HUD_MINIMAP), "with no mod drawing, the game's HUD is whole again");
        sources = saved_sources;
    }

    // Milestone 5: settings and layouts.
    {
        std::error_code ec;
        fs::path dir = fs::temp_directory_path(ec) / ("imoq-ui-selftest-" + std::to_string(static_cast<long long>(Clock::now().time_since_epoch().count())));
        fs::create_directories(dir, ec);
        settings_test_dir(dir.u8string());
        Source prefs { "prefs", { { "ui/p.lua", "settings.default{ scale = 1.5, show = { hp = true }, list = { 'a', 'b' } }\n"
                                                "log('settings', settings.scale, settings.show.hp, settings.list[2], settings.name, settings.fn)\n"
                                                "on('frame', function()\n"
                                                "  if not settings.name then settings.name = 'Kite' settings.fn = print settings.scale = 2 end\n"
                                                "  ui.set_next_window_pos(10, 20)\n"
                                                "  if ui.begin_window('Frame') then log('pos', ui.window_pos()) ui.text('x') end ui.end_window()\n"
                                                "end)\n"
                                                "on('settings', function() ui.text('Scale') log('settings window', ui.window_pos() ~= nil) end)\n" } } };
        Source closer { "closer", { { "ui/c.lua", "on('frame', function() end)\non('settings', function() ui.end_window() end)\n" } } };
        sources = { prefs, closer };
        log.clear();
        request_reload();
        run_frames(1);
        check(logged("prefs: settings\t1.5\ttrue\tb\tnil\tnil"), "settings.default fills in what's missing");
        log.clear();
        request_reload(); // (its settings saved at the unload, loaded again)
        run_frames(1);
        std::stringstream text;
        {
            std::ifstream in(dir / "prefs.json", std::ios::binary); // (closed again: Windows won't replace an open file)
            text << in.rdbuf();
        }
        check(text.str().find("\"Kite\"") != std::string::npos && text.str().find("fn") == std::string::npos && text.str().find("default") == std::string::npos,
            "settings are written to ui-settings/<mod>.json, without functions");
        check(logged("prefs: settings\t2\ttrue\tb\tKite\tnil"), "the settings a mod changed are there after a reload");
        {
            // savedata: kept with the loaded save (port/ps2/savedata.h), not beside the game.
            Source keep { "keep", { { "ui/k.lua", "on('save_loaded', function() log('loaded', savedata.slots and savedata.slots[2]) savedata.slots[3] = 9\n"
                                                     "  local s = savedata.sparse log('sparse', s[4], s[-2], s['04'], s[1], s['4']) end)\n" } } };
            std::vector<Source> before = sources;
            sources = { keep };
            log.clear();
            request_reload();
            run_frames(1);
            const char* file = "{\"keep\":{\"slots\":[1,2],\"sparse\":{\"4\":\"a\",\"-2\":\"b\",\"04\":\"c\"}},\"gone\":{\"x\":1}}";
            imoq_savedata_loaded(reinterpret_cast<const unsigned char*>(file), static_cast<int>(std::strlen(file)));
            for (int i = 0; i < 12; i++) { // (handed over six times a second, by the clock)
                run_frames(1);
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
            }
            unsigned char out[1024];
            int n = imoq_savedata_file(out, sizeof out);
            std::string kept(reinterpret_cast<char*>(out), n > 0 ? n : 0);
            check(logged("keep: loaded\t2"), "savedata: a save's own comes with on(\"save_loaded\")");
            check(logged("keep: sparse\ta\tb\tc\tnil\tnil"), "savedata: a table's whole-number keys come back numbers (issue #18)");
            check(kept.find("\"keep\":{") != std::string::npos && kept.find("\"slots\": [1, 2, 9]") != std::string::npos && kept.find("\"gone\":{\"x\": 1}") != std::string::npos,
                "savedata: a mod's changes go into the save's file, beside a mod not loaded now");
            if (kept.find("[1, 2, 9]") == std::string::npos) {
                ps2_log("[ui-selftest] savedata file: %s", kept.c_str());
            }
            Source zipped { "keep.zip", { { "ui/k.lua", "log('slot', savedata.slots and savedata.slots[3])" } } };
            sources = { zipped };
            request_reload();
            run_frames(1);
            check(logged("keep.zip: slot\t9"), "savedata: a zip reuses a folder's slots");
            sources = { keep, zipped };
            request_reload();
            run_frames(1);
            check(logged("keep.zip: slot\tnil"), "savedata: separately loaded mods keep separate slots");
            imoq_savedata_loaded(nullptr, -1); // (no save: nothing kept)
            sources = before;
            request_reload();
            run_frames(1);
        }
        bool listed = false;
        for (const Status& x : status()) {
            listed |= x.mod == "prefs" && x.has_settings;
        }
        check(listed, "the Mods window knows which mods have settings");
        log.clear();
        open_settings("prefs");
        open_settings("closer");
        run_frames(1);
        check(logged("prefs: settings window\ttrue"), "on(\"settings\") draws in the settings window the runtime opens");
        check(logged("closer: on(\"settings\"): ") && logged("the settings window is the runtime's"), "a mod can't end the settings window");
        // Layout mode: the player's place for a window is kept, and wins afterwards.
        Mod* pm = mod_named("prefs");
        layout_toggle();
        run_frames(3);
        bool kept = pm && pm->layout.count("Frame") && std::fabs(pm->layout["Frame"].x * 1280 - 10) < 1 && std::fabs(pm->layout["Frame"].y * 720 - 20) < 1;
        check(kept, "layout mode keeps where each mod window is");
        layout_toggle();
        if (pm) {
            pm->layout["Frame"].x = 0.5f; // (as if dragged there)
        }
        log.clear();
        run_frames(2);
        check(logged("prefs: pos\t640"), "outside layout mode the player's place wins over the mod's");
        log.clear();
        request_reload();
        run_frames(1);
        pm = mod_named("prefs");
        check(pm && pm->layout.count("Frame") && std::fabs(pm->layout["Frame"].x - 0.5f) < 0.001f, "layouts are saved with the settings");
        if (pm) {
            layout_reset(*pm);
        }
        log.clear();
        run_frames(1);
        check(logged("prefs: pos\t10.0\t20.0"), "a reset layout gives the mod its own placement back");
        sources = {};
        request_reload();
        run_frames(1);
        settings_test_dir("");
        fs::remove_all(dir, ec);
        sources = saved_sources;
    }

    // Milestone 7: actions, only for the player's clicks.
    {
        static imoq_ui_state ist;
        std::memset(&ist, 0, sizeof ist);
        ist.valid = 1;
        ist.pad_assign[0] = 0x40;  // action: cross
        ist.pad_assign[4] = 0x100; // map: select
        ist.enemy_count = 1;
        ist.enemies[0].present = 1;
        ist.enemies[0].key = 77;
        ist.party[0].present = 1; // (Kite)
        ist.party[0].key = 55;
        g_test_state = &ist;
        std::vector<unsigned> presses;
        input_test_presses(&presses);
        Source actor { "actor", { { "ui/a.lua", "local n = 0\n"
                                                "log('map is', input.button('map'), #input.buttons(), #input.actions())\n"
                                                "log('unknown', pcall(input.press, 'jump'))\n"
                                                "on('frame', function()\n"
                                                "  n = n + 1\n"
                                                "  if n == 1 then log('unasked', input.press('cross'), input.allowed()) end\n"
                                                "  ui.set_next_window_pos(100, 100, 'always')\n"
                                                "  if ui.begin_window('Bar', { no_title = true, no_saved = true, auto_resize = true }) then\n"
                                                "    if ui.invisible_button('map', 80, 40) then\n"
                                                "      log('clicked', input.allowed(), input.press('map'), input.press('cross'))\n"
                                                "    end\n"
                                                "    if ui.invisible_button('tgt', 80, 40) and input.target then\n"
                                                "      log('target', input.target(99), input.target(55), input.target(77), input.target(77))\n"
                                                "    end\n"
                                                "  end\n"
                                                "  ui.end_window()\n"
                                                "end)\n" } } };
        Source other { "other", { { "ui/o.lua", "on('frame', function() if input.press('l1', 'r1') then log('other pressed') end end)\n" } } };
        sources = { actor, other };
        log.clear();
        request_reload();
        auto click = [&](float x, float y) {
            io.AddMousePosEvent(x, y);
            run_frames(1);
            io.AddMouseButtonEvent(0, true);
            run_frames(1);
            io.AddMouseButtonEvent(0, false);
            run_frames(1);
        };
        run_frames(2);
        check(logged("actor: map is\tselect\t16\t11"), "input.button gives the player's button for a game action");
        check(logged("actor: unknown\tfalse") && logged("no button or action \"jump\""), "an unknown button is an error");
        check(logged("actor: unasked\tfalse\tfalse") && presses.empty(), "without the player's click a mod can't press");
        click(120, 120);
        check(presses.size() == 1 && presses[0] == 0x100 && logged("actor: clicked\ttrue\ttrue\tfalse"), "a click on a mod's widget lets it press once (the player's button)");
        check(!logged("other pressed"), "another mod's click lets nothing of this one's act");
        presses.clear();
        click(120, 160); // (the second button, below the first)
        check(logged("actor: target\tfalse\tfalse\ttrue\tfalse") && presses.size() == 1 && presses[0] == (0x80000000u | 77),
            "input.target: a character there, once a click (an unknown key, and Kite's own, refused)");
        presses.clear();
        lua_getglobal(mod_named("actor")->L, "input");
        lua_getfield(mod_named("actor")->L, -1, "hover_target");
        lua_pushinteger(mod_named("actor")->L, 77);
        lua_pcall(mod_named("actor")->L, 1, 0, 0);
        lua_pop(mod_named("actor")->L, 1);
        check(presses.size() == 1 && presses[0] == (0x40000000u | 77), "input.hover_target: no click needed");
        {
            imoq_action_entry ae[2] = {};
            ae[0].kind = IMOQ_ACTION_SKILL;
            ae[0].id = 0x10;
            ae[0].usable = 1;
            ae[1].kind = IMOQ_ACTION_ITEM;
            ae[1].id = (3 << 16) | 1; // (not usable now)
            set_test_actions(ae, 2);
            lua_State* AL = mod_named("actor")->L;
            auto act = [&](bool click, const char* lua) {
                mod_named("actor")->gesture = click;
                check(luaL_dostring(AL, lua) == LUA_OK && lua_isboolean(AL, -1), lua);
                bool r = lua_toboolean(AL, -1);
                lua_pop(AL, 1);
                return r;
            };
            presses.clear();
            check(!act(false, "return input.auto_attack(true)") && presses.empty(), "auto-attack needs a click");
            check(act(true, "return input.auto_attack(true)") && presses.size() == 1 && presses[0] == 0x20000001u, "auto-attack on");
            check(act(true, "return input.auto_attack(false)") && presses.size() == 2 && presses[1] == 0x20000000u, "auto-attack off");
            bool refused = !act(false, "return input.use_skill(16)");
            presses.clear();
            bool used = act(true, "return input.use_skill(16, 77)");
            std::vector<unsigned> use_presses = presses;
            bool not_had = !act(true, "return input.use_skill(99)");
            bool not_usable = !act(true, "return input.use_item(3, 1)");
            set_test_actions(nullptr, 0);
            check(refused && used && not_had && not_usable && use_presses.size() == 2 && use_presses[0] == (0x10000000u | (1u << 24) | 0x10)
                    && use_presses[1] == (0x40000000u | 77),
                "input.use_skill / use_item: what Kite can use now, on the player's click (on a character); not without a click, or what he hasn't or can't use now");
        }
        presses.clear();
        log.clear();
        layout_toggle();
        run_frames(2);
        click(120, 120);
        layout_toggle();
        check(presses.empty(), "nothing is pressed in layout mode");
        input_test_presses(nullptr);
        g_test_state = nullptr;
        io.AddMousePosEvent(-1, -1);
        sources = {};
        request_reload();
        run_frames(1);
        sources = saved_sources;
    }

    // Controller chords and navigation without a native menu.
    {
        static imoq_ui_state state{};
        state.valid = 1;
        state.menu_type = -1;
        state.pad_assign[5] = 0x40;
        state.pad_assign[6] = 0x20;
        g_test_state = &state;
        std::vector<unsigned> presses;
        input_test_presses(&presses);
        sources = { { "pad", { { "ui/pad.lua", R"lua(
local open, focus, list = false, false, false
input.bind("bank", "Switch bank", "Shift+Space")
on("hotkey", function(id)
  log(id, input.pad_held("l2"))
  if id == "slot" then input.press("map") end
  if id == "panel" or id == "list" then open, focus, list = true, true, id == "list" end
  if id == "nav_cancel" then open = false end
end)
on("hotkey", function(id) if id == "slot" then input.press("square") end end)
on("frame", function()
  input.bind_pad("slot", "l2", "cross")
  input.bind_pad("reverse", "r2+l2", "cross")
  input.bind_pad("extra", "l2+r2", "cross")
  input.bind_pad("legacy", "l2+r2", "square")
  if input.pad_held("r2+l2") then log("right first") end
  if input.pad_held("l2+r2") then log("left first") end
  input.bind_pad("view", "r3")
  input.bind_pad("panel", "r2", "start")
  input.bind_pad("list", "r2", "square")
  if not open then return end
  input.navigate()
  if ui.begin_window("Panel", { focus = focus, auto_resize = true, no_saved = true }) then
    if list then
      ui.begin_group(0, false)
      ui.focus_next()
      ui.button("preview")
      if ui.is_item_focused() then log("preview focus") end
      ui.end_group()
      local first, last, target = ui.begin_list("rows", 130, 3, 8, 30, focus and 1 or nil, true)
      for index = first, last do
        ui.set_cursor_pos(0, (index - 1) * 30)
        if index == target then ui.focus_next() end
        ui.invisible_button("row" .. index, 100, 25)
        if ui.is_item_focused() then log("row", index) end
      end
      ui.end_child()
      ui.same_line()
      local _, overflow = ui.begin_child("details", 150, 90, false, true, input.pad_held("l1"))
      local _, y = ui.cursor_screen_pos()
      local _, top = ui.window_pos()
      if overflow then log("scroll", y < top) end
      ui.dummy(100, 300)
      ui.end_child()
      ui.end_window()
      focus = false
      return
    end
    local step = ui.category_step()
    if step ~= 0 then log("category", step) end
    ui.begin_group(80)
    if ui.invisible_button("one", 80, 40) then log("first click") ui.focus_next() end
    if ui.is_item_focused() then log("first focus") end
    if ui.invisible_button("two", 80, 40) then log("second click") end
    if ui.is_item_focused() then log("second focus") end
    ui.end_group()
  end
  ui.end_window()
  focus = false
end)
)lua" } } } };
        state.pad_assign[4] = 0x100;
        request_reload();
        run_frames(2);
        ps2::PadState pad;
        auto poll = [&](uint16_t buttons, bool blocked = false, uint16_t targets = 0) {
            pad.buttons = buttons;
            pad.target_buttons = targets;
            Filter_Pad(pad, buttons, blocked);
            if (live_navigation() || menu_takes_pad()) {
                navigation_frame();
            }
            run_frames(1);
            return pad.buttons;
        };
        using namespace ps2;
        check(poll(PAD_CROSS) == PAD_CROSS && !poll(0), "a plain button reaches gameplay");
        check(!poll(PAD_L2) && !poll(0) && presses == std::vector<unsigned>{ 1 }, "unused modifier tap reaches gameplay on release");
        presses.clear();
        check(!poll(PAD_R3) && !poll(PAD_R3) && !poll(0) && count_logged("pad: view") == 1 && presses.empty(), "bound stick tap fires once on release");
        check(!poll(PAD_L2) && !poll(PAD_L2 | PAD_R2) && !poll(PAD_R2) && !poll(0) && presses.empty(), "previewing the extra bank does not fire either trigger");
        check(!poll(PAD_L2 | PAD_R2 | PAD_CROSS) && !poll(0) && count_logged("pad: extra") == 1 && !logged("pad: slot") && presses.empty(),
            "dual triggers take precedence over a single trigger");
        check(logged("pad: left first") && !logged("pad: right first"), "simultaneous triggers start on the left");
        check(!poll(PAD_R2) && !poll(PAD_R2 | PAD_L2 | PAD_CROSS) && !poll(PAD_L2) && !poll(PAD_L2 | PAD_R2 | PAD_CROSS) && !poll(0)
            && logged("pad: right first") && count_logged("pad: reverse") == 1 && count_logged("pad: extra") == 2 && presses.empty(),
            "the remaining trigger leads after the other is released");
        check(!poll(PAD_R2) && !poll(PAD_R2 | PAD_L2 | PAD_SQUARE) && !poll(0) && logged("pad: legacy") && presses.empty(),
            "a binding without a reverse chord still accepts either order");
        poll(PAD_L2);
        check(!poll(PAD_L2 | PAD_CROSS) && !poll(PAD_L2 | PAD_CROSS) && !poll(PAD_CROSS) && !poll(0), "chord stays consumed through release");
        check(count_logged("pad: slot\ttrue") == 1 && presses == std::vector<unsigned>{ 0x100 }, "one chord edge grants one gesture across handlers");
        poll(PAD_L2 | PAD_CROSS, true);
        poll(0);
        check(presses.size() == 1, "capture suppresses chords");
        poll(PAD_R2 | PAD_START);
        poll(0);
        poll(0);
        check(live_navigation() && logged("pad: first focus"), "focus reaches an invisible button");
        pad.rx = 173;
        pad.ry = 255;
        poll(0);
        check(pad.rx == 173 && pad.ry == 255, "a live panel without overflow keeps camera control");
        pad.rx = pad.ry = 128;
        check(!poll(PAD_R1) && !poll(PAD_R1) && !poll(0) && !poll(PAD_L1) && !poll(0) && count_logged("pad: category\t1") == 1 && count_logged("pad: category\t-1") == 1,
            "shoulders switch categories once per press");
        check(!poll(PAD_DOWN) && !poll(0) && !poll(PAD_CROSS) && !poll(0) && logged("pad: second click"), "D-pad and OK operate the live panel");
        io.AddKeyEvent(ImGuiKey_Enter, true);
        poll(0);
        io.AddKeyEvent(ImGuiKey_Enter, false);
        poll(0);
        check(count_logged("pad: second click") == 2, "keyboard confirm operates the focused button");
        io.AddKeyEvent(ImGuiKey_Space, true);
        poll(0);
        io.AddKeyEvent(ImGuiKey_Space, false);
        poll(0);
        check(count_logged("pad: second click") == 3, "Space operates the focused button");
        check(hotkey_key(SDL_SCANCODE_SPACE, SDL_KMOD_SHIFT, false, false), "a modified hotkey takes precedence over navigation");
        poll(0);
        check(logged("pad: bank") && count_logged("pad: second click") == 3, "Shift+Space fires just the hotkey");
        poll(PAD_UP);
        poll(0);
        int before = count_logged("pad: second focus");
        poll(PAD_CROSS);
        poll(0);
        poll(0);
        check(logged("pad: first click") && count_logged("pad: second focus") > before && count_logged("pad: second click") == 3, "focus_next moves focus without activating");
        ImGui::SetNavCursorVisible(false);
        check(!poll(PAD_CROSS) && !poll(0) && count_logged("pad: second click") == 4, "first OK after pointer input activates the focused button");
        check(!poll(PAD_CIRCLE) && !poll(PAD_CIRCLE) && !live_navigation() && count_logged("pad: nav_cancel") == 1, "Cancel closes once without leaking");
        poll(0);
        poll(PAD_R2 | PAD_START);
        poll(0);
        check(hotkey_key(SDL_SCANCODE_ESCAPE, 0, false, false), "the panel takes Escape");
        poll(0);
        check(!live_navigation() && count_logged("pad: nav_cancel") == 2, "Escape cancels the panel");
        poll(PAD_R2 | PAD_START);
        poll(0);
        check(!hotkey_key(SDL_SCANCODE_ESCAPE, 0, false, true), "typing takes Escape");
        check(!poll(PAD_CIRCLE, true) && live_navigation(), "typing suppresses controller navigation");
        poll(0);
        check(!poll(PAD_SELECT) && !live_navigation() && count_logged("pad: nav_cancel") == 3, "controller Back cancels the panel");
        poll(0);
        poll(PAD_R2 | PAD_SQUARE);
        poll(0);
        poll(0);
        check(logged("pad: row\t1") && !logged("pad: preview focus"), "disabled groups stay out of list navigation");
        pad.rx = 173;
        pad.ry = 255;
        poll(0, true);
        check(pad.rx == 173 && pad.ry == 255 && !logged("pad: scroll\ttrue"), "blocked input cannot scroll the pane underneath");
        poll(0);
        poll(0);
        check(pad.rx == 128 && pad.ry == 128 && logged("pad: scroll\ttrue"), "the right stick scrolls details while the list has focus");
        before = count_logged("pad: scroll\tfalse");
        poll(PAD_L1);
        poll(0);
        check(count_logged("pad: scroll\tfalse") > before, "resetting a detail pane returns it to the top");
        auto move = [&](uint16_t button) {
            poll(button);
            poll(0);
            poll(0);
        };
        move(PAD_DOWN);
        move(PAD_RIGHT);
        check(logged("pad: row\t2") && logged("pad: row\t5"), "right advances by the number of visible rows");
        move(PAD_RIGHT);
        check(logged("pad: row\t8"), "paging reaches the last row");
        before = count_logged("pad: row\t5");
        move(PAD_LEFT);
        check(count_logged("pad: row\t5") > before, "left pages back without wrapping");
        move(PAD_RIGHT);
        before = count_logged("pad: row\t1");
        move(PAD_DOWN);
        check(count_logged("pad: row\t1") > before, "down wraps from the last row to the first");
        before = count_logged("pad: row\t8");
        move(PAD_UP);
        check(count_logged("pad: row\t8") > before, "up wraps from the first row to the last");
        move(PAD_CIRCLE);
        state.menu_type = 0;
        poll(0);
        check(poll(PAD_L2 | PAD_CROSS) == (PAD_L2 | PAD_CROSS) && presses.size() == 1, "native menus keep the controller");
        poll(0);
        state.menu_type = -1;
        sources = { { "double", { { "ui/double.lua", R"lua(
for i = 1, 48 do input.bind("slot" .. i, "Slot " .. i) end
on("hotkey", function(id) log(id) end)
on("frame", function()
  input.bind_pad("camera", "l2")
  input.bind_pad("left", "l2", "cross", "twice left")
  input.bind_pad("right", "r2", "cross", "twice right", 400)
  input.bind_pad("both", "l2+r2", "cross", "twice both")
  input.bind_pad("reverse", "r2+l2", "cross", "twice reverse")
  if input.pad_held("r2+l2", true) then log("reverse held") end
end)
)lua" } } } };
        request_reload();
        run_frames(2);
        presses.clear();
        check(!poll(PAD_L2) && !poll(0) && !poll(PAD_L2 | PAD_CROSS) && !poll(PAD_L2) && !poll(0)
            && count_logged("double: twice left") == 1 && !logged("double: camera") && presses.empty(), "double trigger on the button edge consumes both taps");
        check(!poll(PAD_R2) && !poll(0) && !poll(PAD_R2) && !poll(PAD_R2 | PAD_L2 | PAD_CROSS) && !poll(PAD_L2) && !poll(PAD_L2 | PAD_CROSS)
            && !poll(0) && logged("double: reverse held") && logged("double: twice reverse") && logged("double: left") && presses.empty(),
            "double tap follows the leading trigger only");
        poll(PAD_L2);
        poll(0);
        run_frames(9);
        poll(0);
        check(!logged("double: camera"), "a trigger tap waits for a second press");
        run_frames(1);
        poll(0);
        poll(0);
        check(count_logged("double: camera") == 1, "the default 200 ms interval releases an isolated tap once");
        poll(PAD_R2);
        poll(0);
        run_frames(14);
        check(!poll(PAD_R2 | PAD_CROSS) && !poll(0) && logged("double: twice right") && presses.empty(), "a configured 400 ms interval accepts a later press");
        poll(PAD_R2);
        poll(0);
        run_frames(25);
        poll(0);
        check(presses == std::vector<unsigned>{ 2 }, "an unused trigger reaches the game after the double-tap interval");
        poll(PAD_L2);
        poll(0);
        poll(0, true);
        poll(PAD_L2 | PAD_CROSS);
        poll(0);
        check(count_logged("double: left") == 2 && count_logged("double: camera") == 1, "input capture cancels a pending tap");
        sources = { { "bumpers", { { "ui/bumpers.lua", R"lua(
on("hotkey", function(id) log(id) end)
on("frame", function()
  input.bind_pad("left", "l1", "cross", "twice left")
  input.bind_pad("right", "r1", "cross", "twice right")
  input.bind_pad("both", "l1+r1", "cross", "twice both")
  input.bind_pad("reverse", "r1+l1", "cross", "twice reverse")
  input.bind_pad("ally", "r1", "l2")
  if input.pad_held("r1+l1") then log("right first") end
  if input.pad_held("l1", true) then log("held twice") end
  log("refused", not pcall(input.bind_pad, "x", "l2", "r2"))
end)
)lua" } } } };
        request_reload();
        run_frames(2);
        presses.clear();
        check(logged("bumpers: refused\ttrue"), "a trigger can't be another trigger's button");
        check(!poll(PAD_L1) && !poll(PAD_L1 | PAD_CROSS) && !poll(0) && count_logged("bumpers: left") == 1 && presses.empty(), "a held bumper picks a set");
        check(!poll(PAD_L1) && !poll(PAD_L1 | PAD_R1) && !poll(PAD_L1 | PAD_R1 | PAD_CROSS) && !poll(0) && count_logged("bumpers: both") == 1
            && !logged("bumpers: right first") && presses.empty(), "both bumpers pick another set");
        check(!poll(PAD_R1) && !poll(PAD_R1 | PAD_L1) && !poll(PAD_R1 | PAD_L1 | PAD_CROSS) && !poll(0) && logged("bumpers: right first")
            && count_logged("bumpers: reverse") == 1 && count_logged("bumpers: both") == 1 && presses.empty(), "the bumpers' order matters");
        check(!poll(PAD_L1) && !poll(0) && !poll(PAD_L1) && !poll(PAD_L1 | PAD_CROSS) && !poll(0) && logged("bumpers: held twice")
            && count_logged("bumpers: twice left") == 1 && presses.empty(), "a bumper tapped, then held picks its second set");
        check(poll(PAD_L2) == PAD_L2 && poll(PAD_L2 | PAD_CROSS) == (PAD_L2 | PAD_CROSS) && !poll(0), "the triggers stay the game's");
        check(!poll(PAD_R1) && !poll(PAD_R1 | PAD_L2) && !poll(0) && logged("bumpers: ally") && presses.empty(), "a trigger is a held bumper's button");
        poll(PAD_L1);
        poll(0);
        run_frames(25);
        poll(0);
        check(presses == std::vector<unsigned>{ 4 }, "an unused bumper reaches the game after the double-tap interval");
        presses.clear();
        poll(PAD_R1, false, PAD_R1);
        poll(0, false, PAD_R1);
        run_frames(25);
        check(!poll(0, false, PAD_R1) && pad.target_taps == PAD_R1 && !poll(0, false, PAD_R1) && !pad.target_taps && presses.empty(),
            "an unused bumper tap reaches targeting once");
        sources = { { "tabs", { { "ui/tabs.lua", R"lua(
local open, first, title = true, true, "Tabs"
menu.replace("personal")
input.bind("panel", "Toggle panel", "P")
input.bind("other", "Switch panel", "O")
on("hotkey", function(id)
  if id == "panel" then open, first = not open, true
  elseif id == "other" then title, first = "Other tabs", true end
  log(id)
end)
on("frame", function()
  input.bind_pad("slot", "l1", "cross", "twice")
  input.bind_pad("slot right", "r1", "cross", "twice right")
  if not open then return end
  input.navigate()
  if ui.begin_window(title, { focus = first, auto_resize = true, no_saved = true }) then
    local step = ui.category_step()
    if step ~= 0 then log("step", step) end
    ui.button("one")
  end
  ui.end_window()
  first = false
end)
)lua" } } } };
        request_reload();
        run_frames(3);
        poll(0);
        poll(PAD_R1);
        poll(0);
        run_frames(25);
        poll(0);
        poll(0);
        poll(0);
        check(count_logged("tabs: step\t1") == 1 && presses.empty(), "a bumper tap changes the live panel's tab once");
        check(!poll(PAD_L1) && !poll(PAD_L1 | PAD_CROSS) && !poll(0) && logged("tabs: slot") && !logged("tabs: step\t-1"), "a bumper chord fires the shortcut without changing tabs");
        auto tap_cancelled = [&](SDL_Scancode key) {
            log.clear();
            poll(PAD_L1, false, PAD_L1);
            poll(0, false, PAD_L1);
            const bool was_open = live_navigation();
            const bool consumed = hotkey_key(key, 0, false, false);
            poll(0);
            run_frames(25);
            const bool idle = !poll(0, false, PAD_L1) && !pad.target_taps;
            poll(0);
            return consumed == was_open && idle && !logged("tabs: step\t-1") && presses.empty();
        };
        check(tap_cancelled(SDL_SCANCODE_P) && !live_navigation(), "closing a panel cancels its deferred tab switch");
        check(tap_cancelled(SDL_SCANCODE_P) && live_navigation(), "opening a panel cancels a deferred target change");
        check(tap_cancelled(SDL_SCANCODE_O) && live_navigation() && logged("tabs: other"), "switching panels cancels a deferred tab switch");
        log.clear();
        state.menu_type = 1;
        run_frames(2);
        poll(PAD_L1);
        poll(0);
        run_frames(25);
        poll(0);
        poll(0);
        check(menu_takes_pad() && count_logged("tabs: step\t-1") == 1 && presses.empty(), "a bumper tap also turns a replaced menu's tabs");
        state.menu_type = -1;
        io.ConfigFlags &= ~(ImGuiConfigFlags_NavEnableGamepad | ImGuiConfigFlags_NavEnableKeyboard);
        io.BackendFlags &= ~ImGuiBackendFlags_HasGamepad;
        sources = {};
        request_reload();
        run_frames(1);
        check(poll(PAD_L2 | PAD_CROSS) == (PAD_L2 | PAD_CROSS), "unloading releases the controller");
        poll(0);
        input_test_presses(nullptr);
        g_test_state = nullptr;
        sources = saved_sources;
    }

    // Issue #2, section 11: menu.replace, release, close.
    {
        static imoq_ui_state mst;
        std::memset(&mst, 0, sizeof mst);
        mst.valid = 1;
        mst.menu_type = 5; // (personal, items)
        mst.pad_assign[6] = 0x20;
        mst.menu_parent = 1;
        mst.menu_root = 1;
        g_test_state = &mst;
        std::vector<unsigned> presses;
        input_test_presses(&presses);
        Source rep { "menus2", { { "ui/r.lua", "local n = 0\n"
                                               "menu.replace('party_member') menu.replace('npc')\n"
                                               "log('unknown', pcall(menu.replace, 'nothing'))\n"
                                               "on('frame', function()\n"
                                               "  n = n + 1\n"
                                               "  if n == 1 then menu.replace('personal') log('unasked close', menu.close()) end\n"
                                               "  if n == 3 then menu.release('personal') end\n"
                                               "  ui.set_next_window_pos(100, 100, 'always')\n"
                                               "  if ui.begin_window('M', { no_title = true, no_saved = true, auto_resize = true }) then\n"
                                               "    if ui.invisible_button('close', 80, 40) then log('close', menu.close()) end\n"
                                               "  end\n"
                                               "  ui.end_window()\n"
                                               "end)\n" } } };
        sources = { rep };
        log.clear();
        request_reload();
        run_frames(2);
        check(logged("menus2: unknown\tfalse") && logged("no menu \"nothing\""), "menu.replace: an unknown menu is an error");
        check(menu_takes_pad() && logged("menus2: unasked close\tfalse"), "menu.replace takes the open menu (and the pad) while the mod draws; close needs a click");
        ps2::PadState pad;
        pad.lx = 0;
        for (int poll = 0; poll < 2; poll++) {
            pad.buttons = ps2::PAD_CIRCLE;
            Filter_Pad(pad, pad.buttons, false);
        }
        check(!pad.buttons && pad.lx == 128 && presses == std::vector<unsigned>{ 0x20000000u }, "a replacement hides gameplay input and cancels once per press");
        presses.clear();
        Filter_Pad(pad, 0, false);
        run_frames(2);
        check(!menu_takes_pad(), "menu.release gives it back");
        io.AddMousePosEvent(120, 120);
        run_frames(1);
        io.AddMouseButtonEvent(0, true);
        run_frames(1);
        io.AddMouseButtonEvent(0, false);
        run_frames(1);
        check(logged("menus2: close\ttrue") && presses.size() == 1 && presses[0] == 0x20000000u, "menu.close on the player's click");
        check(imoq_menu_hidden(21) && !imoq_menu_hidden(22) && !imoq_menu_hidden(5), "a declared replacement hides its first frame without taking another menu's pad");
        mst.menu_type = 47;
        mst.menu_root = 21;
        run_frames(1);
        check(menu_takes_pad() && imoq_menu_hidden(47), "Talk inherits its character's replacement");
        mst.menu_root = 22;
        run_frames(1);
        check(!menu_takes_pad() && !imoq_menu_hidden(47), "an unreplaced character keeps Talk");
        mst.menu_type = 9;
        std::snprintf(mst.opt_page_name, sizeof mst.opt_page_name, "dialogue");
        run_frames(1);
        check(menu_takes_pad() && imoq_menu_hidden(9), "an NPC replacement takes server dialogue");
        std::snprintf(mst.opt_page_name, sizeof mst.opt_page_name, "invite");
        run_frames(1);
        check(!menu_takes_pad() && !imoq_menu_hidden(9), "the party keeps its own questions");
        input_test_presses(nullptr);
        g_test_state = nullptr;
        io.AddMousePosEvent(-1, -1);
        sources = {};
        request_reload();
        run_frames(1);
        check(!menu_takes_pad(), "no mod drawing: the game's menus are its own");
        check(!imoq_menu_hidden(21), "unloading releases unopened menus");
        sources = saved_sources;
    }
    // mmo-server 5b: menu.claim("personal"): the game leaves the button to the mod.
    {
        Source cl { "claim", { { "ui/c.lua", "log('other', pcall(menu.claim, 'gate'))\n"
                                            "local n = 0\n"
                                            "on('menu_claimed', function(id) log('claimed', id) end)\n"
                                            "on('frame', function()\n"
                                            "  n = n + 1\n"
                                            "  if n == 1 then menu.claim('personal') end\n"
                                            "  if n == 4 then menu.unclaim('personal') end\n"
                                            "end)\n" } } };
        static imoq_ui_state cst;
        std::memset(&cst, 0, sizeof cst);
        cst.valid = 1;
        cst.menu_type = -1;
        g_test_state = &cst;
        sources = { cl };
        log.clear();
        request_reload();
        run_frames(2);
        check(logged("claim: other\tfalse"), "menu.claim: only the Personal menu");
        check(imoq_personal_claimed() == 1, "menu.claim: claimed while the mod draws");
        imoq_personal_press();
        run_frames(1);
        check(logged("claim: claimed\tpersonal"), "menu.claim: the game's press comes as on(\"menu_claimed\")");
        run_frames(2);
        check(imoq_personal_claimed() == 0, "menu.unclaim gives the button back");
        g_test_state = nullptr;
        sources = {};
        request_reload();
        run_frames(1);
        sources = saved_sources;
    }
    // mmo-server 5c: menu.open("personal"), the game's own menu past the claim, on a click.
    {
        static imoq_ui_state ost;
        std::memset(&ost, 0, sizeof ost);
        ost.valid = 1;
        ost.menu_type = -1;
        g_test_state = &ost;
        std::vector<unsigned> presses;
        input_test_presses(&presses);
        Source op { "open", { { "ui/o.lua", "log('other', pcall(menu.open, 'gate'))\n"
                                            "local n = 0\n"
                                            "on('frame', function()\n"
                                            "  n = n + 1\n"
                                            "  if n == 1 then log('unasked', menu.open('personal')) end\n"
                                            "  ui.set_next_window_pos(100, 100, 'always')\n"
                                            "  if ui.begin_window('O', { no_title = true, no_saved = true, auto_resize = true }) then\n"
                                            "    if ui.invisible_button('open', 80, 40) then log('open', menu.open('personal')) end\n"
                                            "  end\n"
                                            "  ui.end_window()\n"
                                            "end)\n" } } };
        sources = { op };
        log.clear();
        request_reload();
        run_frames(2);
        check(logged("open: other\tfalse") && logged("open: unasked\tfalse\tnot now"), "menu.open: only the Personal menu, only when it could open");
        ost.personal_ready = 1;
        io.AddMousePosEvent(120, 120);
        run_frames(1);
        io.AddMouseButtonEvent(0, true);
        run_frames(1);
        io.AddMouseButtonEvent(0, false);
        run_frames(1);
        check(logged("open: open\ttrue") && presses.size() == 1 && presses[0] == 0x40000000u, "menu.open(\"personal\") on the player's click");
        input_test_presses(nullptr);
        g_test_state = nullptr;
        io.AddMousePosEvent(-1, -1);
        sources = {};
        request_reload();
        run_frames(1);
        sources = saved_sources;
    }
    // A replaced tutorial: the button each step waits for reaches the game, OK moves its words on, and
    // OK is a mod's window's while it takes the pad (input.navigate).
    {
        static imoq_ui_state lesson;
        std::memset(&lesson, 0, sizeof lesson);
        lesson.valid = 1;
        lesson.menu_type = lesson.menu_root = 75;
        lesson.menu_parent = -1;
        lesson.pad_assign[1] = 0x10; // triangle
        lesson.pad_assign[2] = 0x80; // square
        lesson.pad_assign[5] = 0x40; // cross
        lesson.pad_assign[6] = 0x20;
        g_test_state = &lesson;
        sources = { Source { "lesson", { { "ui/l.lua", "local n = 0\n"
                                                       "on('frame', function()\n"
                                                       "  n = n + 1\n"
                                                       "  if n == 1 then menu.replace('tutorial') end\n"
                                                       "  if n < 12 then return end\n"
                                                       "  input.navigate()\n"
                                                       "  if ui.begin_window('L', { menu = true, focus = n == 12, no_saved = true }) then ui.button('row') end\n"
                                                       "  ui.end_window()\n"
                                                       "end)\n" } } } };
        request_reload();
        run_frames(2);
        ps2::PadState pad;
        auto reaches = [&](int step, int button, uint16_t press) {
            lesson.tutorial_step = static_cast<short>(step);
            lesson.tutorial_button = static_cast<short>(button);
            run_frames(1); // (the state is taken once a frame)
            Filter_Pad(pad, pad.buttons = 0, false);
            pad.buttons = press;
            Filter_Pad(pad, press, false);
            return pad.buttons == press;
        };
        check(menu_takes_pad(), "a replaced tutorial takes the pad");
        check(reaches(1, 0, ps2::PAD_TRIANGLE), "a replaced tutorial gets the Personal button it asks for");
        check(reaches(1, 1, ps2::PAD_SQUARE), "a replaced tutorial gets the chat button it asks for");
        check(!reaches(1, 0, ps2::PAD_CROSS), "a replaced tutorial doesn't get a button it doesn't ask for");
        check(reaches(0, 3, ps2::PAD_CROSS) && !reaches(0, 3, ps2::PAD_TRIANGLE) && reaches(1, 3, ps2::PAD_CROSS), "OK moves the lesson on");
        run_frames(8);
        check(!reaches(1, 3, ps2::PAD_CROSS), "OK is the window's while it takes the pad");
        check(reaches(0, 3, ps2::PAD_CROSS), "OK still moves the lesson's words on under a window");
        check(reaches(1, 0, ps2::PAD_TRIANGLE), "the Personal button still reaches the lesson under a window");
        Filter_Pad(pad, pad.buttons = 0, false);
        g_test_state = nullptr;
        sources = saved_sources;
    }
    // Issue #2, section 13: menu.act.
    {
        static imoq_ui_state ast;
        std::memset(&ast, 0, sizeof ast);
        ast.valid = 1;
        ast.menu_type = 5; // (personal, items)
        ast.menu_parent = 1;
        ast.menu_root = 1;
        ast.party[0].present = 1;
        ast.party[0].key = 7;
        ast.party[0].gold = 100;
        ast.item_count = 1;
        ast.items[0] = { 10, 0, 3, 1, "Health Drink" };
        g_test_state = &ast;
        std::vector<imoq_ui_action> queued;
        menu_act_test(&queued);
        Source act { "acts", { { "ui/a.lua", "local clicks = 0\n"
                                             "local drink = { category = 10, id = 0 }\n"
                                             "log('unknown', pcall(menu.act, 'fly'))\n"
                                             "log('unequip', menu.act('unequip', 7, 0))\n"
                                             "log('invite', menu.can('party_invite', { peer = 3 })) log('invite act', menu.act('party_invite', 3))\n"
                                             "log('leave', menu.can('party_leave')) log('remove', menu.can('party_remove_player', 3)) on('party_invite', function() end)\n"
                                             "log('trade req', menu.can('trade_request', { peer = 3 })) log('trade req act', menu.act('trade_request', 3)) on('trade_request', function() end)\n"
                                             "on('menu_act', function(ev) log('result', ev.action, ev.ok, ev.reason) end)\n"
                                             "on('bubble', function(b) log('bubble', b.name, b.text, b.key) end)\n"
                                             "on('frame', function()\n"
                                             "  if clicks == 0 then log('unclicked', menu.act('use_item', drink)) end\n"
                                             "  if not auto_once then auto_once = true log('loot auto', tostring(game.loot_auto()), game.loot_auto('greed'), game.loot_auto(), tostring(game.loot_auto(nil)), (pcall(game.loot_auto, 'roll'))) end\n"
                                             "  if clicks == 0 and not locked_once then locked_once = true menu.protect(drink) log('locked', menu.protected(drink), #menu.protected_items(),"
                                             " menu.can('discard', drink, 1)) menu.unprotect(drink) log('unlocked', menu.protected(drink), #menu.protected_items()) end\n"
                                             "  ui.set_next_window_pos(100, 100, 'always')\n"
                                             "  if ui.begin_window('A', { no_title = true, no_saved = true, auto_resize = true }) then\n"
                                             "    if ui.invisible_button('act', 80, 40) then\n"
                                             "      clicks = clicks + 1\n"
                                             "      if clicks == 1 then log('too many', menu.act('discard', drink, 5)) end\n"
                                             "      if clicks == 2 then log('use', menu.act('use_item', drink, 7)) log('again', menu.act('use_item', drink)) end\n"
                                             "      if clicks == 3 then log('sell here', menu.act('sell', drink, 2)) end\n"
                                             "      if clicks == 4 then log('sell', menu.act('sell', drink, 2)) end\n"
                                             "      if clicks == 5 then log('gate page', menu.act('gate', 'Hidden', 'Forbidden', 'Holy Ground')) end\n"
                                             "      if clicks == 6 then log('ids', game.language, game.gate.word_ids[2][1], game.gate.events[1].ids[3], game.gate.recent[1].ids[2]) end\n"
                                             "      if clicks == 6 then log('gate note', #game.gate.events[1], game.gate.events[1].note) log('gate unknown', menu.act('gate', 'Hidden', 'Nowhere', 'Holy Ground')) end\n"
                                             "      if clicks == 7 then log('gate', menu.act('gate', 'Hidden', 'Forbidden', 'Holy Ground')) end\n"
                                             "      if clicks == 8 then log('gate event', menu.act('gate', 'Lonely', 'Silent', 'Field')) end\n"
                                             "      if clicks == 9 then log('town no', menu.act('gate_town', 2)) end\n"
                                             "      if clicks == 10 then log('town', menu.act('gate_town', 1), #game.gate.towns, game.gate.towns[1].name)"
                                             " local st = game.gate_status('Hidden', 'Forbidden', 'Holy Ground')"
                                             " log('status', st.rows[1].label, st.rows[1].ranks[1], st.rows[1].ranks[2], st.rows[1].ranks[3], st.rows[6].ranks[3], #st.rows, st.rows[1].gems[2], st.rows[1].gems[1], st.pending)"
                                             " local f = game.gate_find{} log('find', f.pending, f.scanned, f.total) end\n"
                                             "      if clicks == 11 then local g2 = game.gate_status('Hidden', 'Forbidden', 'Holy Ground') log('area', g2.battle_level, g2.element, g2.protected, g2.pending)"
                                             " log('area enemies', #g2.enemies, g2.enemies[1].kind, g2.enemies[1].name ~= '', g2.enemies[1].level) end\n"
                                             "      if clicks == 11 then local f = game.gate_find{ max_level = 20 } log('found', f.pending, #f.results, f.results[1].words[3], f.results[1].battle_level,"
                                             " f.results[1].element, #f.results[1].enemies, f.results[1].story)"
                                             " local all = game.gate_find{} log('found all', #all.results, all.results[1].battle_level, all.results[2].battle_level, all.results[2].enemies[1].kind)"
                                             " local e = game.gate_find{ elements = { 'Earth' } } log('found earth', #e.results, e.results[1].words[3])"
                                             " log('found one', #game.gate_find{ limit = 1 }.results) end\n"
                                             "      if clicks == 11 then local o = menu.options() log('options', o.title, #o.items, o.items[1].label, o.items[2].enabled, o.selected,"
                                             " menu.choose(2)) log('rows', o.items[1].category, o.items[3].category, o.items[3].id, o.items[3].count, #game.npcs, game.npcs[1].name, game.npcs[1].kind, game.npcs[1].pos.z)"
                                             " log('can', menu.can('use_item', drink)) log('can gate', menu.can('gate')) log('book', game.book) log('mode', game.mode, game.cutscene, game.dialog.kind, game.dialog.w > 0, game.dialog.opacity, game.dialog.closing) end\n"
                                             "      if clicks == 12 then log('choose', menu.choose(3)) log('again', menu.back()) end\n"
                                             "      if clicks == 13 then log('back', menu.back()) end\n"
                                             "      if clicks == 14 then local d = game.dialog log('dialog', d.text[1], d.full[1], d.speaker, d.speaker_key, d.waiting, #d.choices,"
                                             " d.choices[2], d.selected, dialog.choose(2)) log('again', dialog.next()) end\n"
                                             "      if clicks == 16 then local g = game.grunty log('grunty', g.name, g.level, g.traits.iq, #g.foods, g.foods[1].name, g.foods[1].effects.size,"
                                             " menu.act('grunty_feed', g.foods[1], 2)) log('feed many', menu.act('grunty_feed', g.foods[1], 9)) end\n"
                                             "      if clicks == 17 then log('clip', ui.set_clipboard('hello')) log('clip again', ui.set_clipboard('x')) end\n"
                                             "      if clicks == 18 then log('url bad', ui.open_url('javascript:alert(1)')) log('url', ui.open_url('https://Example.com/a?b')) end\n"
                                             "      if clicks == 19 then local n = game.name_entry log('name', n.stage, n.field, n.user, n.character, n.max.user, n.message[1],"
                                             " menu.act('name_enter', 'Kite!')) log('name again', menu.act('name_enter', 'x')) end\n"
                                             "      if clicks == 20 then log('name bad', menu.act('name_set', 'user', 'K#te')) log('name late', menu.act('name_confirm', true)) end\n"
                                             "      if clicks == 21 then local s = game.storage local last = s.items[#s.items] log('storage', #s.items, s.capacity, last.count, menu.can('withdraw', last, 7))"
                                             " log('storage over', menu.can('withdraw', last, 8)) end\n"
                                             "      if clicks == 22 then local m = game.members log('members', #m, m[20].id, m[20].name, menu.can('party_add', m[19])) log('member', menu.can('party_add', 20)) end\n"
                                             "      if clicks == 23 then local q = game.quests local t = q[1].tasks log('quests', #q, #q.done, q[1].kind, q[1].title, #t, t[1].kind, t[1].text, t[1].done, t[2].server_name, t[2].words[3], q[2].title, q.done[1].id) end\n"
                                             "      if clicks == 24 then local t = game.town_traders local a, b = t[1], t[2] log('traders', #t, a.name, a.in_view, a.distance, a.offers[1].name, a.offers[1].worth, a.offers[1].affordable, b.in_view, b.distance, b.fixed, b.offers[1].wants[1].name, b.offers[1].wants[1].count, b.offers[1].worth) end\n"
                                             "      if clicks == 15 then log('dialog none', dialog.next()) local b = game.bubbles[1] log('bubbles', #game.bubbles, b.name, b.text, b.key, b.time, b.x ~= nil) end\n"
                                             "    end\n"
                                             "  end\n"
                                             "  ui.end_window()\n"
                                             "end)\n" } } };
        sources = { act };
        log.clear();
        request_reload();
        run_frames(1);
        auto click = [&] {
            io.AddMousePosEvent(120, 120);
            run_frames(1);
            io.AddMouseButtonEvent(0, true);
            run_frames(1);
            io.AddMouseButtonEvent(0, false);
            run_frames(1);
        };
        check(logged("acts: unknown\tfalse") && logged("no action \"fly\""), "menu.act: an unknown action is an error");
        check(logged("acts: unequip\tfalse\tnot available"), "menu.act: actions the game has no one call for aren't available");
        check(logged("acts: unclicked\tfalse\tno click") && queued.empty(), "menu.act needs the player's click");
        check(logged("acts: invite\tfalse\toffline") && logged("acts: invite act\tfalse\tno click") && logged("acts: leave\tfalse\toffline")
                  && logged("acts: remove\tfalse\toffline") && logged("acts: trade req\tfalse\toffline") && logged("acts: trade req act\tfalse\tno click"),
            "menu.can and menu.act: the party of players and trade_request, offline and unclicked");
        check(logged("acts: loot auto\tnil\tgreed\tgreed\tnil\tfalse"), "game.loot_auto: set, read, off, and a wrong choice refused");
        check(logged("acts: locked\ttrue\t1\tfalse\tlocked") && logged("acts: unlocked\tfalse\t0") && !imoq_item_protected(10, 0),
            "menu.protect: a locked item can't be discarded; unprotect gives it back");
        click();
        check(logged("acts: too many\tfalse\tnot that many") && queued.empty(), "menu.act: the snapshot's checks first");
        click();
        check(logged("acts: use\ttrue") && logged("acts: again\tfalse\tno click") && queued.size() == 1 && queued[0].kind == IMOQ_ACT_USE_ITEM
                  && queued[0].category == 10 && queued[0].id == 0 && queued[0].target == 7,
            "menu.act: one action a click, queued for the game");
        click();
        check(logged("acts: sell here\tfalse\tmenu not open") && queued.size() == 1, "menu.act: buy and sell only in a shop");
        ast.menu_type = 51; // (the shop's sell page)
        ast.menu_parent = 24;
        ast.menu_root = 24;
        click();
        check(logged("acts: sell\ttrue") && queued.size() == 2 && queued[1].kind == IMOQ_ACT_SELL && queued[1].count == 2, "menu.act: sell in a shop");
        imoq_ui_action r = queued[0];
        r.ok = 0;
        std::snprintf(r.reason, sizeof r.reason, "no target");
        menu_act_test_result(r);
        r = queued[1];
        r.ok = 1;
        menu_act_test_result(r);
        run_frames(1);
        check(logged("acts: result\tuse_item\tfalse\tno target") && logged("acts: result\tsell\ttrue"), "on(\"menu_act\"): the game's result, to the mod that asked");
        // The Chaos Gate's warp: from its first page, to words game.gate lists (known, or an event's).
        ast.menu_type = 59; // (its word list)
        ast.menu_parent = 28;
        ast.menu_root = 28;
        ast.gate_word_count = 3;
        const char* known[3] = { "Hidden", "Forbidden", "Holy Ground" };
        const char* event[3] = { "Lonely", "Silent", "Field" };
        for (int k = 0; k < 3; k++) {
            ast.gate_words[k].id = (short)(10 * (k + 1));
            ast.gate_words[k].column = (short)k;
            std::snprintf(ast.gate_words[k].text, sizeof ast.gate_words[k].text, "%s", known[k]);
            std::snprintf(ast.gate_events[0][k], sizeof ast.gate_events[0][k], "%s", event[k]);
            ast.gate_event_ids[0][k] = (short)(101 * (k + 1));
        }
        std::snprintf(ast.gate_event_notes[0], sizeof ast.gate_event_notes[0], "From a mail.");
        ast.gate_event_count = 1;
        ast.language = "japanese";
        ast.gate_record_count = 1;
        ast.gate_record_ids[0][1] = 42;
        click();
        check(logged("acts: gate page\tfalse\tnot on the first page") && queued.size() == 2, "menu.act(\"gate\"): only from the gate's first page");
        ast.menu_type = 28;
        ast.menu_parent = -1;
        click();
        check(logged("acts: ids\tjapanese\t20\t303\t42"), "the active language and the gate's stable keyword IDs");
        check(logged("acts: gate note\t3\tFrom a mail."), "game.gate.events: the story's keywords, with where they come from");
        check(logged("acts: gate unknown\tfalse\tunknown words") && queued.size() == 2, "menu.act(\"gate\"): only words the gate lists");
        click();
        check(logged("acts: gate\ttrue") && queued.size() == 3 && queued[2].kind == IMOQ_ACT_GATE && queued[2].words[0] == 10 && queued[2].words[1] == 20
                  && queued[2].words[2] == 30,
            "menu.act(\"gate\"): three known words, one of each column, queued by id");
        click();
        check(logged("acts: gate event\ttrue") && queued.size() == 4 && queued[3].words[0] == 101 && queued[3].words[2] == 303,
            "menu.act(\"gate\"): an event's keywords");
        ast.gate_towns = 2; // (Theta's root town)
        ast.gate_word_count = 4; // (a second word in column 3, for game.gate_find: two areas)
        ast.gate_words[3].id = 40;
        ast.gate_words[3].column = 2;
        std::snprintf(ast.gate_words[3].text, sizeof ast.gate_words[3].text, "%s", "Lost Ground");
        ast.gate_word_pri[10] = 5, ast.gate_word_marks[10] = 1; // (Field Type)
        ast.gate_word_pri[20] = 9, ast.gate_word_marks[20] = 1;
        ast.gate_word_pri[30] = 1, ast.gate_word_marks[30] = 1u << 5; // (Area Level)
        click();
        check(logged("acts: town no\tfalse\tcan't go there") && queued.size() == 4, "menu.act(\"gate_town\"): only towns the gate lists");
        click();
        check(logged("acts: town\ttrue\t1\tTheta") && queued.size() == 5 && queued[4].kind == IMOQ_ACT_GATE_TOWN && queued[4].id == 1,
            "menu.act(\"gate_town\"): another server's root town; game.gate.towns");
        check(logged("acts: status\tField Type\t2\t1\tfalse\t1\t9\tred\tgreen\ttrue"), "game.gate_status: the STATUS window's ranks, by priority");
        { // (the game's answer for those words: game.gate_status's area)
            imoq_gate_preview p;
            std::memset(&p, 0, sizeof p);
            p.ids[0] = 10, p.ids[1] = 20, p.ids[2] = 30;
            p.ok = 1, p.level = 17, p.element = 1;
            p.enemies[0] = 0, p.enemies[1] = p.enemies[2] = -1;
            int asked[3];
            check(imoq_gate_preview_take(asked) && asked[0] == 10 && asked[2] == 30, "game.gate_status: asks the game for the words' area");
            imoq_gate_preview_done(&p);
        }
        check(logged("acts: find\ttrue\t0\t2"), "game.gate_find: pending while the game works through the gate's words");
        { // (the game's part: every three words once, one asked again after a preview that couldn't)
            int a[3], b[3], again[3], none[3];
            bool took = imoq_gate_scan_take(ast.gate_server, a) && imoq_gate_scan_take(ast.gate_server, b);
            check(took && !imoq_gate_scan_take(ast.gate_server + 1, none) && a[0] == 10 && a[1] == 20 && a[2] == 30 && b[2] == 40,
                "game.gate_find: the game takes every three words of the gate's columns, on its server");
            imoq_gate_preview p;
            std::memset(&p, 0, sizeof p);
            std::memcpy(p.ids, b, sizeof p.ids);
            imoq_gate_scan_done(&p); // (ok 0: asked again)
            check(imoq_gate_scan_take(ast.gate_server, again) && again[2] == 40 && !imoq_gate_scan_take(ast.gate_server, none),
                "game.gate_find: words a preview couldn't do are asked again, then the scan is done");
            p.ok = 1, p.level = 30, p.element = 0; // (Earth)
            p.enemies[0] = 0, p.enemies[1] = p.enemies[2] = -1;
            imoq_gate_scan_done(&p);
            std::memcpy(p.ids, a, sizeof p.ids);
            p.level = 17, p.element = 2; // (Fire)
            p.enemies[0] = p.enemies[1] = p.enemies[2] = -1;
            imoq_gate_scan_done(&p);
        }
        // menu.options, menu.choose, menu.back, menu.can; game.mode, game.cutscene, game.dialog.
        ast.opt_count = 3;
        std::memset(ast.opt_item, -1, sizeof ast.opt_item);
        ast.opt_selected = 0;
        ast.opt_disabled = 2;
        std::snprintf(ast.opt_title, sizeof ast.opt_title, "PARTY");
        std::snprintf(ast.opt_label[0], sizeof ast.opt_label[0], "Add");
        std::snprintf(ast.opt_label[1], sizeof ast.opt_label[1], "Remove");
        std::snprintf(ast.opt_label[2], sizeof ast.opt_label[2], "Disband");
        ast.opt_item[2] = (3 << 16) | 7, ast.opt_item_count[2] = 4; // (an item row, as the Springs of Myst's list has: request 56)
        ast.npc_count = 1; // (game.npcs)
        std::snprintf(ast.npcs[0].name, sizeof ast.npcs[0].name, "Monsieur");
        ast.npcs[0].kind = 7, ast.npcs[0].pos[2] = 12.5f, ast.npcs[0].key = 99, ast.npcs[0].peer = -1;
        ast.status = 5;
        ast.cutscene = 1;
        ast.book = 1;
        ast.dialog_kind = 3;
        ast.dialog_alpha = 64;
        ast.dialog_closing = 1;
        ast.dialog_box[0] = 0.1f, ast.dialog_box[1] = 0.7f, ast.dialog_box[2] = 0.9f, ast.dialog_box[3] = 0.9f;
        click();
        check(logged("acts: options\tPARTY\t3\tAdd\tfalse\t1\tfalse\tcan't choose that") && queued.size() == 5,
            "menu.options: the open list's choices; menu.choose refuses a greyed one");
        check(logged("acts: rows\tnil\t3\t7\t4\t1\tMonsieur\tspring\t12.5"), "menu.options: an item list's rows (category, id, count); game.npcs");
        check(logged("acts: area\t17\tWater\tfalse\tnil"), "game.gate_status: the area's Battle Level, Element, protection, once the game answers");
        check(logged("acts: area enemies\t1\t0\ttrue\t"), "game.gate_status: the area's enemies, from the game's tables");
        check(logged("acts: found\tnil\t1\tHoly Ground\t17\tFire\t0\tfalse"), "game.gate_find: the areas in a Battle Level range");
        check(logged("acts: found all\t2\t17\t30\t0"), "game.gate_find: every area, by Battle Level, with its enemies");
        check(logged("acts: found earth\t1\tLost Ground"), "game.gate_find: elements (the area's)");
        check(logged("acts: found one\t1"), "game.gate_find: limit");
        check(logged("acts: can\tfalse\tmenu not open") && logged("acts: can gate\ttrue"), "menu.can: menu.act's checks without acting; an action alone");
        check(logged("acts: mode\tworld\ttrue\tchoice\ttrue\t0.5\ttrue"), "game.mode, game.cutscene, game.dialog");
        check(logged("acts: book\ttrue"), "game.book: a Ryu Book's pages");
        click();
        check(logged("acts: choose\ttrue") && logged("acts: again\tfalse\tno click") && queued.size() == 6 && queued[5].kind == IMOQ_ACT_CHOOSE
                  && queued[5].id == 2,
            "menu.choose: queued by row, one a click");
        click();
        check(logged("acts: back\ttrue") && queued.size() == 7 && queued[6].kind == IMOQ_ACT_BACK, "menu.back: queued as Cancel");
        { // game.dialog's words, dialog.next/choose (request 37)
            std::vector<int> asked;
            ast.dialog_closing = 0;
            dialog_test(&asked);
            std::snprintf(ast.party[0].name, sizeof ast.party[0].name, "Kite");
            std::snprintf(ast.dialog_speaker, sizeof ast.dialog_speaker, "Kite");
            ast.dialog_lines = 1, ast.dialog_choices = 2, ast.dialog_select = 0, ast.dialog_waiting = 1;
            std::snprintf(ast.dialog_full[0], sizeof ast.dialog_full[0], "Go on?");
            std::snprintf(ast.dialog_text[0], sizeof ast.dialog_text[0], "Go");
            std::snprintf(ast.dialog_choice[0], sizeof ast.dialog_choice[0], "Yes");
            std::snprintf(ast.dialog_choice[1], sizeof ast.dialog_choice[1], "No");
            click();
            check(logged("acts: dialog\tGo\tGo on?\tKite\t7\ttrue\t2\tNo\t1\ttrue") && logged("acts: again\tfalse\tno click") && asked.size() == 1
                      && asked[0] == 1,
                "game.dialog: the words, speaker, choices; dialog.choose, one a click");
            ast.dialog_kind = 0;
            ast.bubble_count = 1; // (request 39: a speech bubble)
            ast.bubbles[0].key = 9;
            ast.bubbles[0].serial = 1;
            ast.bubbles[0].frames_left = 90;
            std::snprintf(ast.bubbles[0].name, sizeof ast.bubbles[0].name, "Mutsuki");
            std::snprintf(ast.bubbles[0].text, sizeof ast.bubbles[0].text, "Hello!");
            click();
            check(logged("acts: dialog none\tfalse\tno dialog") && asked.size() == 1, "dialog.next: only with a message window up");
            check(logged("acts: bubbles\t1\tMutsuki\tHello!\t9\t1.5\tfalse") && count_logged("acts: bubble\tMutsuki\tHello!\t9") == 1,
                "game.bubbles: the speech bubbles up now; on(\"bubble\") once as one opens");
            ast.bubble_count = 0;
            // game.grunty, menu.act("grunty_feed") (request 36.5): the feeding list.
            ast.menu_type = 56, ast.menu_root = 27, ast.menu_parent = 27;
            ast.grunty_open = 1, ast.grunty_key = 11, ast.grunty_food_count = 1;
            std::snprintf(ast.grunty_name, sizeof ast.grunty_name, "Chim");
            ast.grunty_growth[0] = 3, ast.grunty_growth[5] = 12;
            ast.grunty_foods[0].id = 31, ast.grunty_foods[0].count = 5, ast.grunty_foods[0].effect[0] = 2;
            std::snprintf(ast.grunty_foods[0].name, sizeof ast.grunty_foods[0].name, "Cordyceps");
            size_t before = queued.size();
            click();
            check(logged("acts: grunty\tChim\t3\t12\t1\tCordyceps\t2\ttrue") && logged("acts: feed many\tfalse\tno click") && queued.size() == before + 1
                      && queued.back().kind == IMOQ_ACT_FEED && queued.back().id == 31 && queued.back().count == 2,
                "game.grunty: the Grunty and the foods; menu.act(\"grunty_feed\") queued");
            ast.grunty_open = 0;
            // ui.set_clipboard, ui.open_url (request 40): on a click; a new site asked about first.
            std::vector<std::string> links;
            links_test(&links);
            click();
            check(logged("acts: clip\ttrue") && logged("acts: clip again\tfalse\tno click") && links.size() == 1 && links[0] == "clipboard:hello",
                "ui.set_clipboard: on the player's click, one a click");
            click();
            check(logged("acts: url bad\tfalse\tnot an http(s) link") && logged("acts: url\ttrue") && links.size() == 1,
                "ui.open_url: only http(s) links; a new site is asked about, not opened");
            links_test(nullptr);
            // game.name_entry, menu.act("name_*") (request 43): the registration screen.
            std::vector<std::string> names;
            name_test(&names);
            ast.name_open = 1, ast.name_stage = 2, ast.name_field = 1, ast.name_max_user = 18, ast.name_max_char = 14, ast.name_lines = 1;
            std::snprintf(ast.name_user, sizeof ast.name_user, "Ki");
            std::snprintf(ast.name_char, sizeof ast.name_char, "Kite");
            std::snprintf(ast.name_msg[0], sizeof ast.name_msg[0], "Please enter your user name.");
            click();
            check(logged("acts: name\tentry\tuser\tKi\tKite\t18\tPlease enter your user name.\ttrue") && logged("acts: name again\tfalse\tno click")
                      && names.size() == 1 && names[0] == "4:Kite!",
                "game.name_entry: the registration screen; menu.act(\"name_enter\", text), one a click");
            click();
            check(logged("acts: name bad\tfalse\tnot allowed") && logged("acts: name late\tfalse\tnot now") && names.size() == 1,
                "menu.act(\"name_set\"): only the grid's characters; name_confirm only at the question");
            name_test(nullptr);
            ast.name_open = 0;
            // game.storage and game.members to their last entries, and the actions on those.
            ast.menu_type = 55, ast.menu_root = ast.menu_parent = 55;
            ast.storage_open = 1;
            ast.storage_count = IMOQ_UI_STORAGE;
            for (int i = 0; i < IMOQ_UI_STORAGE; i++) {
                ast.storage[i].category = static_cast<short>(i / 60);
                ast.storage[i].id = static_cast<short>(i % 60);
                ast.storage[i].count = 7;
                std::snprintf(ast.storage[i].name, sizeof ast.storage[i].name, "Thing %d", i);
            }
            click();
            check(logged("acts: storage\t198\t198\t7\ttrue") && logged("acts: storage over\tfalse\tnot that many"),
                "game.storage: all 198 kinds, and menu.act(\"withdraw\") for the last");
            ast.storage_open = 0;
            ast.menu_type = ast.menu_root = ast.menu_parent = 0;
            ast.area = 0;
            ast.personal_ready = 1;
            ast.party[1].present = ast.party[2].present = 0;
            ast.member_count = IMOQ_UI_MEMBERS - 1; // (all but Kite)
            for (int i = 0; i < ast.member_count; i++) {
                ast.members[i].id = static_cast<short>(i + 1);
                ast.members[i].available = 1;
                ast.members[i].in_party = 0;
                std::snprintf(ast.members[i].name, sizeof ast.members[i].name, "Member %d", i + 1);
            }
            click();
            check(logged("acts: members\t20\t20\tMember 20\ttrue") && logged("acts: member\ttrue"),
                "game.members: all 20, and menu.act(\"party_add\") for the last two");
            static imoq_ui_quests tq; // (the game's part: port/game/quests.cpp)
            tq = {};
            tq.valid = 1;
            tq.open_count = 2;
            tq.done_count = 1;
            tq.done[0].id = 1;
            imoq_ui_quest& story = tq.open[0];
            story.id = 5, story.volume = 1, story.task_count = 2;
            std::snprintf(story.title, sizeof story.title, "A mail");
            story.tasks[0] = {}, story.tasks[1] = {};
            story.tasks[0].kind = IMOQ_TASK_MAIL, story.tasks[0].done = 1, story.tasks[0].server = -1;
            std::snprintf(story.tasks[0].text, sizeof story.tasks[0].text, "Read it");
            story.tasks[1].kind = IMOQ_TASK_FIELD, story.tasks[1].server = 1;
            for (int w = 0; w < 3; w++) {
                std::snprintf(story.tasks[1].words[w], sizeof story.tasks[1].words[w], "Word%d", w + 1);
            }
            tq.open[1].id = 50, tq.open[1].side = 1; // (no title, no task)
            imoq_ui_quests_set(&tq);
            click();
            check(logged("acts: quests\t2\t1\tstory\tA mail\t2\tmail\tRead it\ttrue\tTheta\tWord3\tnil\t1") && imoq_ui_quests_wanted(),
                "game.quests: the open ones with their tasks, and the finished ones");
            tq = {};
            imoq_ui_quests_set(&tq);
            static imoq_ui_traders tt; // (the game's part: port/game/ui_state.cpp)
            tt = {};
            tt.valid = 1, tt.count = 2;
            for (int i = 0; i < 2; i++) {
                std::snprintf(tt.list[i].name, sizeof tt.list[i].name, "Trader%d", i + 1);
                std::snprintf(tt.list[i].offers[0].name, sizeof tt.list[i].offers[0].name, "Offer%d", i + 1);
                tt.list[i].offer_count = tt.list[i].offers[0].count = 1;
            }
            tt.list[0].in_view = 1, tt.list[0].key = 7, tt.list[0].distance = 2.5f, tt.list[0].offers[0].worth = 900, tt.list[0].offers[0].affordable = 1;
            tt.list[1].fixed = 1;
            tt.list[1].offers[0].need_category[1] = tt.list[1].offers[0].need_category[2] = -1;
            tt.list[1].offers[0].need_category[0] = 3, tt.list[1].offers[0].need_count[0] = 2;
            std::snprintf(tt.list[1].offers[0].need_name[0], sizeof tt.list[1].offers[0].need_name[0], "Axe");
            imoq_ui_traders_set(&tt);
            click();
            check(logged("acts: traders\t2\tTrader1\ttrue\t2.5\tOffer1\t900\ttrue\tfalse\tnil\ttrue\tAxe\t2\tnil") && imoq_ui_traders_wanted(),
                "game.town_traders: who's in town, what they offer and want");
            tt = {};
            imoq_ui_traders_set(&tt);
            dialog_test(nullptr);
        }
        menu_act_test(nullptr);
        g_test_state = nullptr;
        io.AddMousePosEvent(-1, -1);
        sources = {};
        request_reload();
        run_frames(1);
        sources = saved_sources;
    }

    // Issue #2, section 16: input_text's options (enter, focus, hint) and chat (the online branch's).
    {
        Source typer { "typer", { { "ui/t.lua", "local text, n = '', 0\n"
                                                "on('frame', function()\n"
                                                "  n = n + 1\n"
                                                "  ui.set_next_window_pos(100, 100, 'always')\n"
                                                "  if ui.begin_window('T', { no_saved = true, auto_resize = true }) then\n"
                                                "    local c, t, e = ui.input_text('##say', text, 70, { enter = true, focus = n < 3, hint = 'Say something' })\n"
                                                "    text = t\n"
                                                "    if e then log('entered', t, tostring(chat and chat.say(t))) end\n"
                                                "  end\n"
                                                "  ui.end_window()\n"
                                                "  if n == 1 then log('chat', chat ~= nil, chat and chat.active()) end\n"
                                                "end)\n" } } };
        sources = { typer };
        log.clear();
        request_reload();
        run_frames(2);
        io.AddInputCharactersUTF8("hi");
        run_frames(1);
        io.AddKeyEvent(ImGuiKey_Enter, true);
        run_frames(1);
        io.AddKeyEvent(ImGuiKey_Enter, false);
        run_frames(1);
#if __has_include("net/online.h")
        check(logged("typer: entered\thi\tfalse") && logged("typer: chat\ttrue\tfalse"), "input_text: Enter returns entered; chat.say needs a session");
#else
        check(logged("typer: entered\thi\tnil") && logged("typer: chat\tfalse\tnil"), "input_text: Enter returns entered (chat is the online branch's)");
#endif
        sources = {};
        request_reload();
        run_frames(1);
        sources = saved_sources;
    }

    // Issue #2, section 4: a window's scale (the wheel in layout mode), kept with the layout.
    {
        std::error_code ec;
        fs::path dir = fs::temp_directory_path(ec) / ("imoq-ui-selftest-scale-" + std::to_string(static_cast<long long>(Clock::now().time_since_epoch().count())));
        fs::create_directories(dir, ec);
        settings_test_dir(dir.u8string());
        Source sc { "scaler", { { "ui/s.lua", "local n = 0\non('frame', function()\n"
                                              "  n = n + 1\n"
                                              "  ui.set_next_window_pos(400, 400)\n"
                                              "  if ui.begin_window('S', { no_saved = true, auto_resize = true }) then ui.dummy(100, 60) end\n"
                                              "  ui.end_window()\n"
                                              "  if n % 4 == 0 then log('scale', ui.layout_scale('S'), ui.layout_scale('none')) end\n"
                                              "end)\n" } } };
        sources = { sc };
        log.clear();
        request_reload();
        run_frames(1);
        layout_toggle();
        io.AddMousePosEvent(440, 430);
        run_frames(3);
        io.AddMouseWheelEvent(0, 1);
        run_frames(1);
        layout_toggle();
        log.clear();
        run_frames(4);
        check(logged("scaler: scale\t1.1\t1.0"), "the wheel over a window in layout mode sets its ui.layout_scale");
        log.clear();
        request_reload(); // (saved with the layout, loaded again)
        run_frames(4);
        check(logged("scaler: scale\t1.1\t1.0"), "a window's scale is kept with the layout");
        io.AddMousePosEvent(-1, -1);
        sources = {};
        request_reload();
        run_frames(1);
        settings_test_dir("");
        fs::remove_all(dir, ec);
        sources = saved_sources;
    }

    // Issue #2, sections 10 and 14: clear_layout, menus.
    {
        Source menus { "menus", { { "ui/m.lua", "on('menu_bar', function()\n"
                                                "  local c, sel = ui.menu_item('Show HUD', nil, true)\n"
                                                "  log('menu item', c, sel, ui.set_layout_mode(true))\n"
                                                "  if ui.begin_menu('Theme') then ui.end_menu() end\n"
                                                "  ui.separator()\n"
                                                "end)\n"
                                                "on('frame', function()\n"
                                                "  if ui.begin_window('W', { menu_bar = true, no_saved = true }) then\n"
                                                "    if ui.begin_menu_bar() then ui.menu_item('File') ui.end_menu_bar() end\n"
                                                "    log('outside', pcall(ui.menu_item, 'x'))\n"
                                                "  end\n"
                                                "  ui.end_window()\n"
                                                "  log('end_menu alone', pcall(ui.end_menu))\n"
                                                "  if ui.begin_window('W2', { menu_bar = true, no_saved = true }) then ui.begin_menu_bar() end\n" // (both left open: closed after the call)
                                                "end)\n" } } };
        Source broken { "broken", { { "ui/b.lua", "on('menu_bar', function() error('boom') end)\non('frame', function() end)\n" } } };
        sources = { menus, broken };
        log.clear();
        request_reload();
        run_frames(1);
        check(logged("menus: outside\tfalse") && logged("only inside a menu"), "a menu item outside a menu is an error");
        check(logged("menus: end_menu alone\tfalse"), "end_menu without begin_menu is an error");
        check(!logged("menus: on(\"frame\")"), "a window and its menu bar left open are closed after the call");
        Mod* mm = mod_named("menus");
        Mod* mb = mod_named("broken");
        io.DeltaTime = 1.0f / 60.0f;
        ImGui::NewFrame();
        ImGui::Begin("menu test");
        if (mm) {
            menu_handlers(*mm);
        }
        if (mb) {
            menu_handlers(*mb);
            menu_handlers(*mb);
        }
        ImGui::End();
        ImGui::Render();
        check(logged("menus: menu item\tfalse\ttrue\tfalse"), "on(\"menu_bar\") runs in the runtime's menu; set_layout_mode needs a click");
        check(mb && mb->menu_stopped && logged("broken: on(\"menu_bar\"): ") && !layout_mode(), "an error stops only that mod's menu handler");
        if (mm) {
            mm->layout["W"] = Layout { 0.5f, 0.5f, 100, 100 };
            lua_getglobal(mm->L, "ui");
            lua_getfield(mm->L, -1, "clear_layout");
            lua_pushstring(mm->L, "W");
            lua_pcall(mm->L, 1, 0, 0);
            lua_pop(mm->L, 1);
        }
        check(mm && !mm->layout.count("W"), "ui.clear_layout forgets the player's place for that window");
        sources = {};
        request_reload();
        run_frames(1);
        sources = saved_sources;
    }

    // Issue #2, request 28: hotkeys.
    {
        std::error_code ec;
        fs::path hdir = fs::temp_directory_path(ec) / "imoq_hotkeys_test";
        fs::remove_all(hdir, ec);
        hotkeys_test_dir(hdir.u8string());
        Source hk1 { "hk1", { { "ui/a.lua", "log('bind', input.bind('menu', 'Personal menu', 'P'))\n"
                                            "log('bind2', input.bind('ov', 'Overlay', 'F2'))\n"
                                            "log('bad', pcall(input.bind, 'x', 'X', 'NotAKey'))\n"
                                            "on('hotkey', function(id) log('pressed', id, input.hotkey(id)) end)\non('frame', function() end)\n" } } };
        Source hk2 { "hk2", { { "ui/b.lua", "log('bind', input.bind('dup', 'Same key', 'P'))\non('frame', function() end)\n" } } };
        sources = { hk1, hk2 };
        log.clear();
        request_reload();
        run_frames(1);
        check(logged("hk1: bind\tP") && logged("hk2: bind\tnil\tP is hk1's Personal menu"), "input.bind takes a free key; another mod's is a clash");
        check(logged("hk1: bind2\tnil\tF2 is the overlay's") && logged("hk1: bad\tfalse"), "the overlay's keys aren't taken; an unknown key name is an error");
        log.clear();
        hotkey_key(SDL_SCANCODE_P, 0, false, true);  // (typing in a box)
        hotkey_key(SDL_SCANCODE_P, 0, true, false);  // (a repeat)
        hotkey_key(SDL_SCANCODE_P, SDL_KMOD_CTRL, false, false); // (Ctrl+P: another key)
        run_frames(1);
        check(!logged("hk1: pressed"), "a hotkey doesn't fire while typing, on a key's repeat, or with other modifiers");
        hotkey_key(SDL_SCANCODE_P, SDL_KMOD_NUM, false, false); // (Num Lock doesn't count)
        run_frames(1);
        check(logged("hk1: pressed\tmenu\tP") && count_logged("hk1: pressed") == 1, "on(\"hotkey\") runs once for a press, with the id");
        hotkeys_test_capture("hk1", "menu");
        check(hotkey_key(SDL_SCANCODE_LCTRL, SDL_KMOD_CTRL, false, false) && hotkey_capturing(), "rebinding waits past a modifier alone");
        check(hotkey_key(SDL_SCANCODE_K, SDL_KMOD_CTRL, false, false) && !hotkey_capturing(), "rebinding takes the next key");
        log.clear();
        hotkey_key(SDL_SCANCODE_K, SDL_KMOD_CTRL, false, false);
        run_frames(1);
        check(logged("hk1: pressed\tmenu\tCtrl+K"), "the hotkey is on its new key");
        hotkeys_test_dir(hdir.u8string()); // (forgotten in memory: read from the file again)
        request_reload(); // (the player's choice is kept: loaded again)
        run_frames(1);
        log.clear();
        hotkey_key(SDL_SCANCODE_K, SDL_KMOD_CTRL, false, false);
        run_frames(1);
        check(logged("hk1: pressed\tmenu\tCtrl+K"), "a rebinding is kept (ui-settings/hotkeys.txt)");
        // input.set_hotkey / input.capture_key (request 38): on the player's action (a hotkey's press counts).
        Source hk3 { "hk3", { { "ui/c.lua", "input.bind('go', 'Go', 'J')\nlog('unclicked', input.set_hotkey('go', 'L'), input.capture_key())\nlocal n, waiting = 0, false\n"
                                            "on('hotkey', function(id) n = n + 1\n"
                                            "  if n == 1 then log('taken', input.set_hotkey('go', 'F2')) log('set', input.set_hotkey('go', 'L'), input.hotkey('go')) end\n"
                                            "  if n == 2 then log('cap', input.capture_key()) waiting = true end end)\n"
                                            "on('frame', function() if waiting then local k = input.capture_key() if k ~= nil then log('got', k, input.set_hotkey('go', k), input.hotkey('go')) waiting = false end end end)\n" } } };
        sources = { hk3 };
        log.clear();
        request_reload();
        run_frames(1);
        check(logged("hk3: unclicked\tfalse\tnil\tno click"), "input.set_hotkey, input.capture_key need the player's action");
        hotkey_key(SDL_SCANCODE_J, 0, false, false);
        run_frames(1);
        check(logged("hk3: taken\tfalse\tF2 is the overlay's") && logged("hk3: set\ttrue\tL"), "input.set_hotkey: a taken key refused with why; a free one taken");
        hotkey_key(SDL_SCANCODE_L, 0, false, false);
        run_frames(1);
        check(logged("hk3: cap\tnil") && hotkey_capturing(), "input.capture_key waits for a key");
        check(hotkey_key(SDL_SCANCODE_LSHIFT, SDL_KMOD_SHIFT, false, false) && hotkey_key(SDL_SCANCODE_M, SDL_KMOD_SHIFT, false, false) && !hotkey_capturing(),
            "input.capture_key takes the next key (past a modifier alone), kept from the game");
        run_frames(1);
        check(logged("hk3: got\tShift+M\ttrue\tShift+M"), "input.capture_key gives the key pressed, a press set_hotkey takes");
        hotkey_key(SDL_SCANCODE_L, 0, false, false); // (L: hk3's go, n = 3: nothing)
        run_frames(1);
        sources = {};
        request_reload();
        run_frames(1);
        hotkeys_test_dir("");
        fs::remove_all(hdir, ec);
        sources = saved_sources;
    }

    // A window placed off the screen (a place kept for a bigger game window) comes back on it.
    {
        Source off { "offscreen", { { "ui/o.lua", "on('frame', function()\n"
                                                  "  ui.set_next_window_pos(5000, 5000)\n"
                                                  "  ui.set_next_window_size(300, 200)\n"
                                                  "  if ui.begin_window('Far', { no_saved = true }) then local x, y = ui.window_pos() local dw, dh = ui.display_size() log('far', x + 300 <= dw + 0.5, y + 200 <= dh + 0.5, x >= 0, y >= 0) end\n"
                                                  "  ui.end_window()\n"
                                                  "  ui.set_next_window_pos(50, 50) ui.set_next_window_size(300, 200)\n"
                                                  "  if ui.begin_window('Fixed', {no_title = true, no_resize = true, no_saved = true}) then\n"
                                                  "    log('fixed', ui.window_pos()) ui.drag_header(30)\n"
                                                  "    ui.set_cursor_pos(8, 32) ui.begin_child('list', 160, 100) ui.end_child()\n"
                                                  "  end\n"
                                                  "  ui.end_window()\n"
                                                  "  ui.set_next_window_pos(65, 45)\n"
                                                  "  if ui.begin_window('Meter', {auto_resize = true, no_saved = true, avoid = 'Fixed'}) then ui.dummy(300, 180) log('meter', ui.window_pos()) end\n"
                                                  "  ui.end_window()\n"
                                                  "end)\n" } } };
        sources = { off };
        log.clear();
        request_reload();
        run_frames(2);
        check(logged("offscreen: far\ttrue\ttrue\ttrue\ttrue"), "a mod window placed off the screen is moved back onto it");
        Mod* fixed = mod_named("offscreen");
        if (fixed) {
            fixed->layout["Fixed"] = fixed->layout["Meter"] = { 0.5f, 0.9f };
        }
        log.clear();
        run_frames(1);
        check(fixed && logged("offscreen: fixed\t50.0\t50.0") && fixed->layout["Fixed"].y == 0.9f, "a fixed window falls back without losing its saved position");
        check(fixed && logged("offscreen: meter\t65.0\t45.0") && fixed->layout["Meter"].y == 0.9f, "an auto-sized window falls back without losing its saved position");
        if (fixed) {
            fixed->layout["Fixed"].y = fixed->layout["Meter"].y = 0.5f;
        }
        log.clear();
        run_frames(1);
        check(logged("offscreen: fixed\t640.0\t360.0"), "a fixed window uses a saved position that fits");
        check(fixed && logged("offscreen: meter\t65.0\t45.0") && fixed->layout["Meter"].y == 0.5f, "avoid keeps the other window clear without moving the saved anchor");
        if (fixed) {
            fixed->layout.erase("Fixed");
        }
        log.clear();
        run_frames(1);
        check(logged("offscreen: meter\t640.0\t360.0"), "an auto-sized window uses a saved position that fits");
        auto starts_drag = [&](float x, float y) {
            io.AddMousePosEvent(x, y);
            run_frames(1);
            io.AddMouseButtonEvent(0, true);
            run_frames(1);
            const bool dragging = layout_dragging("Fixed##ui:offscreen");
            io.AddMouseButtonEvent(0, false);
            run_frames(1);
            return dragging;
        };
        check(!starts_drag(300, 100) && !starts_drag(100, 100), "a custom header excludes the body and child windows from dragging");
        check(starts_drag(100, 65), "a custom header can move the window");
        layout_toggle();
        check(starts_drag(100, 100), "layout mode also allows dragging by the body");
        layout_toggle();
        io.AddMousePosEvent(-1, -1);
        sources = {};
        request_reload();
        run_frames(1);
        sources = saved_sources;
    }

    // Issue #2, request 30: ui.mouse_wheel.
    {
        Source wheel { "wheel", { { "ui/w.lua", "on('frame', function() local w = ui.mouse_wheel() if w ~= 0 then log('wheel', w) end end)\n" } } };
        sources = { wheel };
        log.clear();
        request_reload();
        run_frames(1);
        io.AddMouseWheelEvent(0, -2);
        run_frames(1);
        run_frames(1);
        check(logged("wheel: wheel\t-2.0") && count_logged("wheel: wheel") == 1, "ui.mouse_wheel gives the frame's wheel movement, then 0");
        sources = {};
        request_reload();
        run_frames(1);
        sources = saved_sources;
    }

    log.clear();
    request_reload();
    run_frames(1);
    check(logged("hud: loaded") && logged("loop: on(\"frame\")"), "a reload loads every mod again and runs stopped ones");

    unload();
    request_reload();
    g_test_log = nullptr;
    g_test_sources = nullptr;
    ImGui::DestroyContext(ctx);
    std::fprintf(stderr, "[ui-selftest] %s\n", failures ? "some checks failed" : "every check passed");
    return failures ? 1 : 0;
}

void autosave_event(int file, bool ok, const char* why)
{
    if (g_autosave_events.size() < 8) {
        g_autosave_events.push_back({ file, ok, why ? why : "" });
    }
}

} // namespace host::ui_mods

void host::aura::Interface(Page& page)
{
    using namespace ui_mods;
    if (page.Id == PC_DT_PAGE_INTERFACE) {
        page.Link(PC_DT_PAGE_MODS);
#if defined(IMOQ_HAVE_ASSETS) && !defined(__EMSCRIPTEN__)
        page.Link(PC_DT_PAGE_GET_MODS);
        page.Link(PC_DT_PAGE_PACKS);
        page.Link(PC_DT_PAGE_UPDATES);
#endif
        const auto& mods = mods_loaded();
        if (std::any_of(mods.begin(), mods.end(), [](const auto& mod) { return !mod->menu_stopped && Has_Handler(*mod, "menu_bar"); })) {
            page.Link(PC_DT_PAGE_MOD_MENU);
        }
        if (std::any_of(mods.begin(), mods.end(), [](const auto& mod) { return !mod->hotkeys.empty(); })) {
            page.Link(PC_DT_PAGE_SHORTCUTS);
        }
        if (page.Add({ TRG("options.reload_mods", "Reload UI mods"), "Ctrl + F5", PC_DT_ACTION, TRG("options.reload_hint", "Run UI scripts again from disk.") })) {
            request_reload();
        }
        if (std::any_of(mods.begin(), mods.end(), [](const auto& mod) { return draws(*mod); })
            && page.Add({ TRG("options.move_windows", "Move windows"), "Ctrl + F6", PC_DT_ACTION, TRG("options.move_hint", "Drag mod windows into position.") })) {
            toggle_layout();
        }
        for (const auto& mod : mods) {
            if (Has_Handler(*mod, "settings") && page.Add({ mod->name, TRG("options.mod_settings", "Settings"), PC_DT_ACTION,
                    TRG("options.mod_settings_hint", "Open this mod's settings.") })) {
                open_settings(mod->name);
            }
            if (draws(*mod) && page.Add({ mod->name, TRG("options.reset_layout", "Reset layout"), PC_DT_CONFIRM,
                    TRG("options.reset_layout_hint", "Restore this mod's window positions.") })) {
                reset_layout(mod->name);
            }
        }
    }
    else if (page.Id == PC_DT_PAGE_SHORTCUTS) {
        Mod_Hotkeys(page);
    }
    else {
        for (const auto& mod : mods_loaded()) {
            if (mod->menu_stopped || !Has_Handler(*mod, "menu_bar")) {
                continue;
            }
            if (page.Submenu(mod->name)) {
                mod->native_menu = &page;
                menu_handlers(*mod);
                mod->native_menu = nullptr;
                break;
            }
        }
    }
    page.Hidden = editor_open();
}
