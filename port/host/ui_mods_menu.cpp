// UI mods' `menu` global (issue #2, sections 11-13): which of the game's menus is open, by name
// (menu.current), the names (menu.list); hiding one while a mod draws its own (menu.replace);
// closing it (menu.close) and doing what it does on confirm (menu.act) on the player's click.
//
// The game's menus are the types its menu thread dispatches (menu.cpp: ccThMenu, 0-88). A mod sees
// names, never those numbers: an id (the menu: "personal", "shop", ...) and a page (the part of it
// open: "items", "buy", ...). A page reached from another menu (the merchant's Talk) takes its id
// from the first menu of its chain.
#include "host/ui_mods_internal.h"

#include "ps2/ui_state_host.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <utility>

namespace host::ui_mods {

namespace {

imoq_ui_state g_menu_state;
bool g_menu_have = false;

struct MenuName {
    short type;
    const char* id;   // nullptr: the chain's first menu's
    const char* page;
};

// By type (menu.cpp: menuElementData, the dispatch's cases).
const MenuName kMenus[] = {
    { 0, "personal", "main" }, { 1, "personal", "main" }, { 2, "personal", "main" }, // (town, field, dungeon)
    { 3, "chat", "main" },
    { 4, "personal", "skills" },
    { 5, "personal", "items" },
    { 6, "personal", "key_items" },
    { 7, "personal", "discard" },
    { 8, "personal", "status" },
    { 9, "personal", "party" },
    { 10, "personal", "gate_out" },
    { 11, "personal", "log_out" },
    { 12, "options", "main" },
    { 13, "options", "controller" },
    { 14, "options", "vibration" },
    { 15, "options", "screen" },
    { 16, "options", "sound" },
    { 17, "options", "reset" },
    { 18, "data_drain", "demo" },
    { 19, "options", "voice" },
    { 20, "options", "text_window" },
    { 21, "party_member", "main" },
    { 22, "player", "main" },
    { 23, "npc", "main" },
    { 24, "shop", "main" },
    { 25, "save", "main" },
    { 26, "storage", "main" },
    { 27, "breeder", "main" },
    { 28, "gate", "main" },
    { 29, "box", "get_item" },
    { 30, "box", "replace_item" },
    { 31, nullptr, "item_status" },
    { 32, "box", "item_box" },
    { 33, "box", "trap_box" },
    { 34, "box", "item_object" },
    { 35, "box", "trap_object" },
    { 36, "symbol", "main" },
    { 37, "virus", "main" },
    { 38, "idol", "item" },
    { 39, "idol", "time" },
    { 40, "fountain", "main" }, { 41, "fountain", "second" }, { 42, "fountain", "third" },
    { 43, "food", "main" },
    { 44, "dog", "stray" }, { 45, "dog", "grown" }, { 46, "dog", "main" },
    { 47, nullptr, "talk" },
    { 48, "trade", "main" },
    { 49, "trade", "sub" },
    { 50, "trade", "present" },
    { 51, "shop", "sell" },
    { 52, "shop", "buy" },
    { 53, "save", "save" },
    { 54, "storage", "deposit" },
    { 55, "storage", "withdraw" },
    { 56, "breeder", "breeding" },
    { 57, "gate", "random" },
    { 58, "gate", "new_word" },
    { 59, "gate", "words" },
    { 60, "gate", "history" },
    { 61, "gate", "servers" },
    { 62, "gate", "hack" },
    { 63, "personal", "equipment" },
    { 64, "personal", "equipment_status" },
    { 65, "target", "main" },
    { 66, "data_drain", "main" },
    { 67, "data_drain", "sub" },
    { 68, "party", "invite" },
    { 69, "party", "leave" },
    { 70, "party", "disband" },
    { 71, "chat", "first" }, { 72, "chat", "second" }, { 73, "chat", "third" },
    { 74, "stream", "main" },
    { 75, "tutorial", "personal" }, { 76, "tutorial", "party" }, { 77, "tutorial", "party_invite" },
    { 78, "tutorial", "gate" }, { 79, "tutorial", "gate_new_word" }, { 80, "tutorial", "personal_skills" },
    { 81, "tutorial", "skills" }, { 82, "tutorial", "target" }, { 83, "tutorial", "chat" },
    { 84, "tutorial", "item_box" }, { 85, "tutorial", "item_box" },
    { 86, "field_transfer", "main" },
    { 87, "personal", "area_info" },
};

const MenuName* name_of(int type)
{
    for (const MenuName& m : kMenus) {
        if (m.type == type) {
            return &m;
        }
    }
    return nullptr;
}

// The id a type gives: its own, or (none of its own) its chain's first menu's.
const char* id_of(int type, int root)
{
    const MenuName* m = name_of(type);
    if (m && m->id) {
        return m->id;
    }
    const MenuName* r = name_of(root);
    return r && r->id ? r->id : "other";
}

// menu.current(): { id, page } of the game's open menu, or nil.
int l_current(lua_State* L)
{
    if (!g_menu_have || !g_menu_state.valid || g_menu_state.menu_type < 0) {
        lua_pushnil(L);
        return 1;
    }
    int t = g_menu_state.menu_type;
    const MenuName* m = name_of(t);
    lua_createtable(L, 0, 2);
    lua_pushstring(L, id_of(t, g_menu_state.menu_root));
    lua_setfield(L, -2, "id");
    if (m) {
        lua_pushstring(L, m->page);
    }
    else {
        lua_pushfstring(L, "type_%d", t);
    }
    lua_setfield(L, -2, "page");
    return 1;
}

// menu.list(): the menus' ids, in the game's order, each once.
int l_list(lua_State* L)
{
    lua_newtable(L);
    int n = 0;
    for (size_t i = 0; i < sizeof kMenus / sizeof kMenus[0]; i++) {
        const char* id = kMenus[i].id;
        if (!id) {
            continue;
        }
        bool seen = false;
        for (size_t k = 0; k < i && !seen; k++) {
            seen = kMenus[k].id && std::strcmp(kMenus[k].id, id) == 0;
        }
        if (!seen) {
            lua_pushstring(L, id);
            lua_rawseti(L, -2, ++n);
        }
    }
    return 1;
}

bool known_id(const char* id)
{
    for (const MenuName& m : kMenus) {
        if (m.id && std::strcmp(m.id, id) == 0) {
            return true;
        }
    }
    return false;
}

// menu.replace(id): while this mod draws, the game doesn't draw menu `id` (its layer is hidden; it
// still opens, closes and keeps its state), and the pad and mouse go to the mod's windows, not to
// the hidden menu; Cancel still closes it. menu.release(id) gives it back.
int l_replace(lua_State* L)
{
    const char* id = luaL_checkstring(L, 1);
    if (!known_id(id)) {
        return luaL_error(L, "no menu \"%s\" (menu.list())", id);
    }
    Mod& m = mod_of(L);
    if (std::find(m.menus_replaced.begin(), m.menus_replaced.end(), id) == m.menus_replaced.end()) {
        m.menus_replaced.push_back(id);
    }
    return 0;
}

int l_release(lua_State* L)
{
    const char* id = luaL_checkstring(L, 1);
    Mod& m = mod_of(L);
    m.menus_replaced.erase(std::remove(m.menus_replaced.begin(), m.menus_replaced.end(), id), m.menus_replaced.end());
    return 0;
}

// menu.close(): closes the game's open menu, as Cancel would; only on the player's click.
int l_close(lua_State* L)
{
    Mod& m = mod_of(L);
    if (!g_menu_have || g_menu_state.menu_type < 0 || !may_act_menu(m)) {
        lua_pushboolean(L, 0);
        return 1;
    }
    menu_close_request();
    lua_pushboolean(L, 1);
    return 1;
}

// ---- menu.act (section 13) ----

struct Pending {
    unsigned seq;
    std::string mod, action;
};
std::vector<Pending> g_pending; // queued, waiting for the game's result
unsigned g_act_seq = 0;
std::vector<imoq_ui_action>* g_test_acts = nullptr; // (tests: queued here, not to the game)
std::vector<imoq_ui_action> g_test_results;

struct ActName {
    const char* name;
    int kind; // 0: not one the runtime can do
    bool shop;
};
const ActName kActs[] = {
    { "use_item", IMOQ_ACT_USE_ITEM, false },
    { "use_skill", IMOQ_ACT_USE_SKILL, false },
    { "equip", IMOQ_ACT_EQUIP, false },
    { "discard", IMOQ_ACT_DISCARD, false },
    { "buy", IMOQ_ACT_BUY, true },
    { "sell", IMOQ_ACT_SELL, true },
    // The game has no unequip; leaving the party and the Chaos Gate are menus of several questions
    // (PartyOutMenu, the gate's confirm), not one call.
    { "unequip", 0, false },
    { "party_leave", 0, false },
    { "gate", 0, false },
};

const char* act_name(int kind)
{
    for (const ActName& a : kActs) {
        if (a.kind == kind) {
            return a.name;
        }
    }
    return "?";
}

// An item argument: a table with category and id (game.items' entries, game.item_info's, ...).
void check_item(lua_State* L, int arg, imoq_ui_action& a)
{
    luaL_checktype(L, arg, LUA_TTABLE);
    lua_getfield(L, arg, "category");
    lua_getfield(L, arg, "id");
    if (!lua_isinteger(L, -2) || !lua_isinteger(L, -1)) {
        luaL_argerror(L, arg, "an item: { category, id }");
    }
    a.category = static_cast<int>(lua_tointeger(L, -2));
    a.id = static_cast<int>(lua_tointeger(L, -1));
    lua_pop(L, 2);
}

unsigned check_key(lua_State* L, int arg, bool optional)
{
    if (optional && lua_isnoneornil(L, arg)) {
        return 0;
    }
    lua_Integer k = luaL_checkinteger(L, arg);
    if (k < 0 || k > 0xFFFFFFFFll) {
        luaL_argerror(L, arg, "a character's key");
    }
    return static_cast<unsigned>(k);
}

const imoq_ui_item* kite_item(int category, int id)
{
    for (int i = 0; i < g_menu_state.item_count && i < IMOQ_UI_ITEMS; i++) {
        const imoq_ui_item& it = g_menu_state.items[i];
        if (it.category == category && it.id == id && it.count > 0) {
            return &it;
        }
    }
    return nullptr;
}

// What the snapshot can tell before the game is asked (it checks everything again): a reason, or null.
const char* precheck(const imoq_ui_action& a)
{
    const imoq_ui_state& s = g_menu_state;
    const imoq_ui_item* it = kite_item(a.category, a.id);
    switch (a.kind) {
    case IMOQ_ACT_USE_ITEM:
        if (!it) {
            return "none left";
        }
        return it->usable ? nullptr : "can't use";
    case IMOQ_ACT_USE_SKILL:
        for (int i = 0; i < 20; i++) {
            if (s.party[0].skills[i] == a.id && a.id >= 2) {
                return (s.party[0].skills_usable >> i & 1u) ? nullptr : "can't use";
            }
        }
        return "no such skill";
    case IMOQ_ACT_EQUIP:
        for (int i = 0; i < IMOQ_UI_PARTY; i++) {
            if (s.party[i].present && s.party[i].key == a.who) {
                return i == 0 && !it ? "none left" : nullptr; // (the others' own items aren't in the snapshot)
            }
        }
        return "not in the party";
    case IMOQ_ACT_DISCARD:
    case IMOQ_ACT_SELL:
        if (a.count < 1 || a.category == 15 || !it) {
            return a.count < 1 ? "not that many" : "none left";
        }
        return it->count < a.count ? "not that many" : nullptr;
    case IMOQ_ACT_BUY: {
        bool sold = false;
        for (int i = 0; i < s.shop_count && i < 24; i++) {
            sold = sold || s.shop_items[i] == ((a.category << 16) | (a.id & 0xFFFF));
        }
        imoq_ui_item_info info;
        if (!sold || a.count < 1 || !imoq_ui_item_info_get(a.category, a.id, &info)) {
            return "not sold here";
        }
        if ((it ? it->count : 0) + a.count > 99) {
            return "full";
        }
        return static_cast<long long>(info.price) * a.count > s.party[0].gold ? "not enough gold" : nullptr;
    }
    }
    return "no such action";
}

int act_result(lua_State* L, bool ok, const char* why)
{
    lua_pushboolean(L, ok);
    if (ok) {
        return 1;
    }
    lua_pushstring(L, why);
    return 2;
}

// menu.act(name, ...) --> ok [, reason]: what the game's open menu does when the player confirms,
// run by the game the next frame with its own checks (port/game/ui_actions.cpp). Only on the
// player's click (one action a click), only while the menu that does it is open (the Personal
// menu; buy and sell: a shop). ok is the runtime's own checks; the game's result comes as
// on("menu_act", { action, ok, reason }).
//   menu.act("use_item", item [, target])        menu.act("use_skill", skill_id [, target])
//   menu.act("equip", character, item)           menu.act("discard", item [, count])
//   menu.act("buy", item [, count])              menu.act("sell", item [, count])
int l_act(lua_State* L)
{
    const char* name = luaL_checkstring(L, 1);
    const ActName* act = nullptr;
    for (const ActName& a : kActs) {
        if (std::strcmp(a.name, name) == 0) {
            act = &a;
        }
    }
    if (!act) {
        return luaL_error(L, "no action \"%s\" (use_item, use_skill, equip, discard, buy, sell)", name);
    }
    if (!act->kind) {
        return act_result(L, false, "not available");
    }
    imoq_ui_action a;
    std::memset(&a, 0, sizeof a);
    a.kind = act->kind;
    a.count = 1;
    switch (a.kind) {
    case IMOQ_ACT_USE_ITEM:
        check_item(L, 2, a);
        a.target = check_key(L, 3, true);
        break;
    case IMOQ_ACT_USE_SKILL:
        a.id = static_cast<int>(luaL_checkinteger(L, 2));
        a.target = check_key(L, 3, true);
        break;
    case IMOQ_ACT_EQUIP:
        a.who = check_key(L, 2, false);
        check_item(L, 3, a);
        break;
    default:
        check_item(L, 2, a);
        a.count = static_cast<int>(std::clamp<lua_Integer>(luaL_optinteger(L, 3, 1), -1, 99));
        break;
    }
    Mod& m = mod_of(L);
    bool open = g_menu_have && g_menu_state.valid && g_menu_state.menu_type >= 0
        && std::strcmp(id_of(g_menu_state.menu_type, g_menu_state.menu_root), act->shop ? "shop" : "personal") == 0;
    if (!open) {
        return act_result(L, false, "menu not open");
    }
    if (!may_act_menu(m)) {
        return act_result(L, false, "no click");
    }
    if (const char* why = precheck(a)) {
        return act_result(L, false, why);
    }
    a.seq = ++g_act_seq;
    bool queued = g_test_acts ? (g_test_acts->push_back(a), true) : ps2::menu_act_queue(a);
    if (!queued) {
        return act_result(L, false, "busy");
    }
    if (g_pending.size() >= 32) {
        g_pending.erase(g_pending.begin()); // (results the game never gave)
    }
    g_pending.push_back({ a.seq, m.name, name });
    return act_result(L, true, nullptr);
}

} // namespace

bool menu_replaced_now(const std::vector<const Mod*>& drawing)
{
    if (!g_menu_have || !g_menu_state.valid || g_menu_state.menu_type < 0) {
        return false;
    }
    const char* id = id_of(g_menu_state.menu_type, g_menu_state.menu_root);
    for (const Mod* m : drawing) {
        if (std::find(m->menus_replaced.begin(), m->menus_replaced.end(), id) != m->menus_replaced.end()) {
            return true;
        }
    }
    return false;
}

void open_menu(lua_State* L)
{
    static const luaL_Reg fns[] = { { "current", l_current }, { "list", l_list }, { "replace", l_replace }, { "release", l_release },
        { "close", l_close }, { "act", l_act }, { nullptr, nullptr } };
    luaL_newlib(L, fns);
    lua_setglobal(L, "menu");
}

void menu_set_state(const imoq_ui_state* s)
{
    g_menu_have = s != nullptr;
    if (s) {
        g_menu_state = *s;
    }
}

std::vector<MenuActResult> menu_act_new_results()
{
    std::vector<MenuActResult> out;
    imoq_ui_action got[8];
    int n = ps2::menu_act_results(got, 8);
    std::vector<imoq_ui_action> all(got, got + n);
    all.insert(all.end(), g_test_results.begin(), g_test_results.end());
    g_test_results.clear();
    for (const imoq_ui_action& a : all) {
        auto p = std::find_if(g_pending.begin(), g_pending.end(), [&](const Pending& q) { return q.seq == a.seq; });
        if (p == g_pending.end()) {
            continue;
        }
        out.push_back({ p->mod, act_name(a.kind), a.ok != 0, a.reason });
        g_pending.erase(p);
    }
    return out;
}

void menu_act_test(std::vector<imoq_ui_action>* queued)
{
    g_test_acts = queued;
}

void menu_act_test_result(const imoq_ui_action& a)
{
    g_test_results.push_back(a);
}

} // namespace host::ui_mods
