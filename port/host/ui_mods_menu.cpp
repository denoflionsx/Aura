// UI mods' `menu` global (issue #2, sections 11-13): which of the game's menus is open, by name
// (menu.current), the names (menu.list); hiding one while a mod draws its own (menu.replace) and
// closing it on the player's click (menu.close) come after.
//
// The game's menus are the types its menu thread dispatches (menu.cpp: ccThMenu, 0-88). A mod sees
// names, never those numbers: an id (the menu: "personal", "shop", ...) and a page (the part of it
// open: "items", "buy", ...). A page reached from another menu (the merchant's Talk) takes its id
// from the first menu of its chain.
#include "host/ui_mods_internal.h"

#include "ps2/ui_state_host.h"

#include <algorithm>
#include <cstring>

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
        { "close", l_close }, { nullptr, nullptr } };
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

} // namespace host::ui_mods
