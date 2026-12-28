// UI mods' `menu` global (issue #2, sections 11-13): which of the game's menus is open, by name
// (menu.current), the names (menu.list); hiding one while a mod draws its own (menu.replace);
// closing it (menu.close) and doing what it does on confirm (menu.act) on the player's click.
//
// The game's menus are the types its menu thread dispatches (menu.cpp: ccThMenu). A mod sees
// names, never those numbers: an id (the menu: "personal", "shop", ...) and a page (the part of it
// open: "items", "buy", ...). A page reached from another menu (the merchant's Talk) takes its id
// from the first menu of its chain.
#include "host/ui_mods_internal.h"

#include "include/pc_desktop.h"
#include "ps2/ui_state_host.h"
#include "include/pc_hud.h" // (imoq_item_protected)
#if __has_include("net/online.h") // (the online branch: the party of players, request 64)
#include "net/online.h"
#endif

#include <algorithm>
#include <cstring>
#include <iterator>
#include <map>
#include <string>
#include <utility>

namespace host::ui_mods {

namespace {

const imoq_ui_state kNoMenuState {};
const imoq_ui_state* g_menu_state_p = &kNoMenuState; // (frame()'s, held there for the frame)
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
    { IMOQ_MENU_AURA, "aura_settings", "settings" },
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

// The open menu's type. The questions the online builds ask in the party menu (9, the Personal menu's
// Party page: menu_question's pages) open by themselves, with no Personal menu behind them: a mod that
// replaces that one must not take them. Another player's are "party", a server's character's "npc".
int open_type()
{
    const char* q = g_menu_state_p->opt_page_name;
    if (g_menu_state_p->menu_type == 9 && q[0]) {
        return std::strncmp(q, "dialogue", 8) == 0 ? 23 : 68;
    }
    return g_menu_state_p->menu_type;
}

const char* open_id()
{
    return id_of(open_type(), g_menu_state_p->menu_root);
}

// menu.current(): { id, page } of the game's open menu, or nil.
int l_current(lua_State* L)
{
    if (!g_menu_have || !g_menu_state_p->valid || g_menu_state_p->menu_type < 0) {
        lua_pushnil(L);
        return 1;
    }
    int t = g_menu_state_p->menu_type;
    const MenuName* m = name_of(t);
    lua_createtable(L, 0, 3);
    lua_pushboolean(L, g_menu_state_p->menu_closing);
    lua_setfield(L, -2, "closing");
    lua_pushstring(L, open_id());
    lua_setfield(L, -2, "id");
    if (g_menu_state_p->opt_page_name[0]) { // (a question it asks: request 61)
        lua_pushstring(L, g_menu_state_p->opt_page_name);
    }
    else if (m) {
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

// menu.replace(id): while this mod draws, the game doesn't draw menu `id` (its layer is hidden; it
// still opens, closes and keeps its state), and the pad and mouse go to the mod's windows, not to
// the hidden menu; Cancel still closes it. menu.release(id) gives it back.
int set_replacement(lua_State* L, bool on)
{
    const char* id = luaL_checkstring(L, 1);
    auto& hidden = mod_of(L).menus_replaced;
    bool found = false;
    for (const MenuName& page : kMenus) {
        if (page.id && std::strcmp(page.id, id) == 0) {
            hidden.set(page.type, on);
            found = true;
        }
    }
    if (!found && on) {
        return luaL_error(L, "no menu \"%s\" (menu.list())", id);
    }
    return 0;
}

int l_replace(lua_State* L)
{
    return set_replacement(L, true);
}

int l_release(lua_State* L)
{
    return set_replacement(L, false);
}

// menu.claim(id): on a field a server runs, the button that opens menu `id` doesn't open it (the
// game's menu would stop this game while the world goes on); this mod gets on("menu_claimed", id)
// instead. Elsewhere the game's menu opens as ever. Only "personal" for now. menu.unclaim(id).
int l_claim(lua_State* L)
{
    const char* id = luaL_checkstring(L, 1);
    if (std::strcmp(id, "personal") != 0) {
        return luaL_error(L, "menu.claim: only \"personal\" can be claimed");
    }
    Mod& m = mod_of(L);
    if (std::find(m.menus_claimed.begin(), m.menus_claimed.end(), id) == m.menus_claimed.end()) {
        m.menus_claimed.push_back(id);
    }
    return 0;
}

int l_unclaim(lua_State* L)
{
    const char* id = luaL_checkstring(L, 1);
    Mod& m = mod_of(L);
    m.menus_claimed.erase(std::remove(m.menus_claimed.begin(), m.menus_claimed.end(), id), m.menus_claimed.end());
    return 0;
}

// menu.open("personal"): the game's own Personal menu, as its button opens it, past the claim
// (mmo-server 5c: what a mod's window doesn't do, such as the key items' readings); only on the
// player's click, with no menu open, when the game could open it (game.personal_ready).
int l_open(lua_State* L)
{
    const char* id = luaL_checkstring(L, 1);
    if (std::strcmp(id, "personal") != 0) {
        return luaL_error(L, "menu.open: only \"personal\" can be opened");
    }
    Mod& m = mod_of(L);
    const char* why = !g_menu_have || !g_menu_state_p->valid || g_menu_state_p->menu_type >= 0 ? "menu open"
        : !g_menu_state_p->personal_ready ? "not now"
        : !may_act_menu(m) ? "no click"
                           : nullptr;
    if (why) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, why);
        return 2;
    }
    personal_open_request();
    lua_pushboolean(L, 1);
    return 1;
}

// menu.close(): closes the game's open menu, as Cancel would; only on the player's click.
int l_close(lua_State* L)
{
    Mod& m = mod_of(L);
    if (!g_menu_have || g_menu_state_p->menu_type < 0 || (g_menu_state_p->menu_type == IMOQ_MENU_AURA && g_menu_state_p->aura.busy) || !may_act_menu(m)) {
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
    std::string mod;
    const char* action;
};
std::vector<Pending> g_pending; // queued, waiting for the game's result
unsigned g_act_seq = 0;
std::vector<imoq_ui_action>* g_test_acts = nullptr; // (tests: queued here, not to the game)
std::vector<imoq_ui_action> g_test_results;

struct ActName {
    const char* name;
    int kind;         // 0: not one the runtime can do
    const char* menu; // the menu (menu.current().id) it needs open
};
const ActName kActs[] = {
    { "use_item", IMOQ_ACT_USE_ITEM, "personal" },
    { "use_skill", IMOQ_ACT_USE_SKILL, "personal" },
    { "equip", IMOQ_ACT_EQUIP, "personal" },
    { "discard", IMOQ_ACT_DISCARD, "personal" },
    { "buy", IMOQ_ACT_BUY, "shop" },
    { "sell", IMOQ_ACT_SELL, "shop" },
    { "gate", IMOQ_ACT_GATE, "gate" },
    { "gate_town", IMOQ_ACT_GATE_TOWN, "gate" },
    { "use_key_item", IMOQ_ACT_USE_KEY_ITEM, "personal" },
    { "option", IMOQ_ACT_OPTION, "options" },
    { "party_add", IMOQ_ACT_PARTY_ADD, "personal" },
    { "party_remove", IMOQ_ACT_PARTY_REMOVE, "personal" },
    { "party_disband", IMOQ_ACT_PARTY_DISBAND, "personal" },
    { "aura_settings", IMOQ_ACT_OPEN_AURA, "personal" },
    { "gate_out", IMOQ_ACT_GATE_OUT, "personal" },
    { "log_out", IMOQ_ACT_LOG_OUT, "personal" },
    { "deposit", IMOQ_ACT_DEPOSIT, "storage" },
    { "withdraw", IMOQ_ACT_WITHDRAW, "storage" },
    { "save", IMOQ_ACT_SAVE, "save" },
    { "save_card", IMOQ_ACT_SAVE_CARD, "save" },
    { "box_take", IMOQ_ACT_BOX_TAKE, "box" },
    { "box_leave", IMOQ_ACT_BOX_LEAVE, "box" },
    { "trade", IMOQ_ACT_TRADE, "trade" },
    { "present", IMOQ_ACT_PRESENT, "trade" },
    { "tutorial", IMOQ_ACT_TUTORIAL, "tutorial" },
    { "grunty_feed", IMOQ_ACT_FEED, "breeder" },
    // (the game has no unequip)
    { "unequip", 0, "personal" },
};

// game.options' ids, in IMOQ_OPT_* order.
const char* const kOptionIds[IMOQ_OPT_COUNT] = { "controller", "vibration", "screen_x", "screen_y", "main_volume", "bgm_volume", "se_volume", "output",
    "voice", "text_window" };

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

// The gate's words (menu.act "gate"): three texts as game.gate gives them, to the words' ids: a warp
// in the history or an event keyword (all three as listed), else three words Kite knows, one of each
// column. False when they aren't any of those.
bool gate_words(const imoq_ui_state& s, const char* const text[3], int ids[3])
{
    auto same = [&](const char (*row)[24]) {
        return std::strcmp(row[0], text[0]) == 0 && std::strcmp(row[1], text[1]) == 0 && std::strcmp(row[2], text[2]) == 0;
    };
    for (int k = 0; k < s.gate_record_count && k < 20; k++) {
        if (same(s.gate_records[k])) {
            std::copy(s.gate_record_ids[k], s.gate_record_ids[k] + 3, ids);
            return true;
        }
    }
    for (int k = 0; k < s.gate_event_count && k < 64; k++) {
        if (same(s.gate_events[k])) {
            std::copy(s.gate_event_ids[k], s.gate_event_ids[k] + 3, ids);
            return true;
        }
    }
    for (int col = 0; col < 3; col++) {
        ids[col] = -1;
        for (int k = 0; k < s.gate_word_count && k < 200 && ids[col] < 0; k++) {
            if (s.gate_words[k].column == col && std::strcmp(s.gate_words[k].text, text[col]) == 0) {
                ids[col] = s.gate_words[k].id;
            }
        }
        if (ids[col] < 0) {
            return false;
        }
    }
    return true;
}

const imoq_ui_item* kite_item(int category, int id)
{
    for (int i = 0; i < g_menu_state_p->item_count && i < IMOQ_UI_ITEMS; i++) {
        const imoq_ui_item& it = g_menu_state_p->items[i];
        if (it.category == category && it.id == id && it.count > 0) {
            return &it;
        }
    }
    return nullptr;
}

// What the snapshot can tell before the game is asked (it checks everything again): a reason, or null.
const char* precheck(const imoq_ui_action& a)
{
    const imoq_ui_state& s = *g_menu_state_p;
    const imoq_ui_item* it = kite_item(a.category, a.id);
    switch (a.kind) {
    case IMOQ_ACT_PARTY_ADD: {
        int in_party = 0;
        for (int i = 0; i < IMOQ_UI_PARTY; i++) {
            in_party += s.party[i].present ? 1 : 0;
        }
        if (s.area != 0) {
            return "only in town";
        }
        for (int i = 0; i < s.member_count && i < IMOQ_UI_MEMBERS; i++) {
            if (s.members[i].id == a.id) {
                if (s.members[i].in_party) {
                    return "already in the party";
                }
                if (in_party >= 3) {
                    return "party full";
                }
                return s.members[i].available ? nullptr : "can't come now";
            }
        }
        return "can't invite";
    }
    case IMOQ_ACT_PARTY_REMOVE:
        if (s.area != 0) {
            return "only in town";
        }
        for (int i = 1; i < IMOQ_UI_PARTY; i++) {
            if (s.party[i].present && s.party[i].key == a.target) {
                return nullptr;
            }
        }
        return "not in the party";
    case IMOQ_ACT_OPEN_AURA:
        return (s.menu_type >= 0 && s.menu_type <= 2) || s.personal_ready ? nullptr : "not now";
    case IMOQ_ACT_GATE_OUT:
        return s.gate_out_ok ? nullptr : s.in_battle ? "not in battle" : "not here";
    case IMOQ_ACT_LOG_OUT:
        return s.log_out_ok ? nullptr : "only in a town";
    case IMOQ_ACT_BOX_TAKE:
        if (!s.box_open) {
            return "not now";
        }
        return a.category == 15 ? "can't throw that away" : it ? nullptr : "Kite has none";
    case IMOQ_ACT_BOX_LEAVE:
        return s.box_open ? nullptr : "not now";
    case IMOQ_ACT_TUTORIAL:
        return s.tutorial_step ? nullptr : "not now";
    case IMOQ_ACT_SAVE_CARD:
        if (!s.save_cards_open) {
            return "not now";
        }
        if (a.id < 0 || a.id > 1) {
            return "no such slot";
        }
        return s.save_card_present[a.id] ? nullptr : "no card";
    case IMOQ_ACT_FEED: {
        if (!s.grunty_open) {
            return "not now";
        }
        for (int i = 0; i < s.grunty_food_count && i < 16; i++) {
            if (s.grunty_foods[i].id == a.id) {
                return a.count < 1 || s.grunty_foods[i].count < a.count ? "Kite hasn't that many" : nullptr;
            }
        }
        return a.id >= 26 && a.id < 42 ? "Kite has none" : "not a food";
    }
    case IMOQ_ACT_TRADE: { // (the worths and slots: the game checks them, "not enough")
        if (!s.trade_stage) {
            return "not now";
        }
        bool offered = false;
        for (int i = 0; i < s.trade_offer_count && i < 16; i++) {
            offered = offered || (s.trade_offers[i].category == a.category && s.trade_offers[i].id == a.id);
        }
        if (!offered) {
            return "they don't offer that";
        }
        int kinds = 0;
        for (int j = 0; j < 3; j++) {
            if (a.words[j] < 0) {
                continue;
            }
            kinds++;
            const imoq_ui_item* g = kite_item(a.words[j] >> 16, a.words[j] & 0xFFFF);
            if ((a.words[j] >> 16) == 15) {
                return "can't trade that";
            }
            if (!g || g->count < a.counts[j] || a.counts[j] < 1) {
                return "Kite hasn't that many";
            }
        }
        return kinds ? nullptr : "nothing offered";
    }
    case IMOQ_ACT_PRESENT:
        if (s.menu_type != 50) {
            return "not now";
        }
        if (a.category == 15) {
            return "can't give that";
        }
        return !it ? "Kite has none" : it->count < a.count || a.count < 1 ? "Kite hasn't that many" : nullptr;
    case IMOQ_ACT_SAVE: // (the save page: its file list, or the card's choice before it; the game says when not now)
        if (s.menu_type != 53) {
            return "not now";
        }
        return a.id >= 0 && a.id < 12 ? nullptr : "no such file";
    case IMOQ_ACT_DEPOSIT:
    case IMOQ_ACT_WITHDRAW: {
        if (a.count < 1 || a.category == 15) {
            return a.count < 1 ? "not that many" : "can't store that";
        }
        int stored = 0;
        for (int index = 0; index < s.storage_count && index < IMOQ_UI_STORAGE; index++) {
            if (s.storage[index].category == a.category && s.storage[index].id == a.id) {
                stored = s.storage[index].count;
                break;
            }
        }
        const bool deposit = a.kind == IMOQ_ACT_DEPOSIT;
        const int carried = it ? it->count : 0;
        const int source = deposit ? carried : stored;
        const int destination = deposit ? stored : carried;
        if (source < a.count) {
            return source ? "not that many" : "none there";
        }
        if (!destination && (deposit ? s.storage_count >= IMOQ_UI_STORAGE : s.item_count >= IMOQ_UI_ITEMS)) {
            return deposit ? "storage full" : "bag full";
        }
        return destination + a.count > 99 ? "too many" : nullptr;
    }
    case IMOQ_ACT_PARTY_DISBAND:
        if (s.area != 0) {
            return "only in town";
        }
        return s.party[1].present || s.party[2].present ? nullptr : "no one to leave";
    case IMOQ_ACT_USE_KEY_ITEM:
        if (s.menu_type != 6 && !(s.menu_type >= 0 && s.menu_type <= 2)) { // (the Personal menu's first page: the game opens Key Items itself)
            return "open the Key Items page";
        }
        for (int i = 0; i < s.key_item_count && i < 96; i++) {
            if (s.key_items[i].id == a.id) {
                return s.key_items[i].usable ? nullptr : "can't use";
            }
        }
        return "Kite has none";
    case IMOQ_ACT_OPTION: {
        static const short kMin[IMOQ_OPT_COUNT] = { 0, 0, -48, -16, 0, 0, 0, 0, 0, 0 };
        static const short kMax[IMOQ_OPT_COUNT] = { 3, 1, 48, 16, 32, 32, 32, 1, 1, 1 };
        return a.count < kMin[a.id] || a.count > kMax[a.id] ? "out of range" : nullptr;
    }
    case IMOQ_ACT_USE_ITEM:
        if (!it) {
            return "none left";
        }
        if (a.category == 13) {
            return nullptr; // (tools: the game says why not, "no treasure near", "only in a dungeon")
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
        for (int i = 0; i < s.shop_count && i < 64; i++) {
            sold = sold || s.shop_items[i] == ((a.category << 16) | (a.id & 0xFFFF));
        }
        imoq_ui_item_info info;
        if (!sold || a.count < 1 || !imoq_ui_item_info_get(a.category, a.id, &info)) {
            return "not sold here";
        }
        const bool stock = a.category == 16; // Randomizer stock never enters the bag.
        if (stock && a.count > 1) {
            return "not that many";
        }
        if (!stock && !it && s.item_count >= IMOQ_UI_ITEMS) {
            return "bag full";
        }
        if ((it ? it->count : 0) + a.count > 99) {
            return "full";
        }
        return static_cast<long long>(info.price) * a.count > s.party[0].gold ? "not enough gold" : nullptr;
    }
    case IMOQ_ACT_GATE:
        if (s.menu_type != 28) {
            return "not on the first page";
        }
        return a.words[0] < 0 ? "unknown words" : nullptr;
    case IMOQ_ACT_GATE_TOWN:
        if (s.menu_type != 28) {
            return "not on the first page";
        }
        return a.id >= 0 && a.id < 5 && (s.gate_towns >> a.id & 1) ? nullptr : "can't go there";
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

const ActName& Check_Action(lua_State* L, const char* name)
{
    const auto found = std::find_if(std::begin(kActs), std::end(kActs), [&](const ActName& act) {
        return std::strcmp(act.name, name) == 0;
    });
    if (found == std::end(kActs)) {
        luaL_Buffer names;
        luaL_buffinit(L, &names);
        for (const auto& action : kActs) {
            if (action.kind) {
                if (luaL_bufflen(&names)) {
                    luaL_addstring(&names, ", ");
                }
                luaL_addstring(&names, action.name);
            }
        }
        luaL_pushresult(&names);
        luaL_error(L, "no action \"%s\" (%s)", name, lua_tostring(L, -1));
    }
    return *found;
}

bool Menu_Open(const ActName& action)
{
    const auto& state = *g_menu_state_p;
    if (!g_menu_have || !state.valid) {
        return false;
    }
    if (state.menu_type < 0) {
        return action.kind == IMOQ_ACT_OPTION && state.options_valid;
    }
    return std::strcmp(open_id(), action.menu) == 0;
}

const char* act_prepare(lua_State* L, imoq_ui_action& a, const ActName& act)
{
    if (!act.kind) {
        return "not available";
    }
    a.kind = act.kind;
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
    case IMOQ_ACT_GATE_TOWN:
        a.id = static_cast<int>(luaL_checkinteger(L, 2));
        break;
    case IMOQ_ACT_PARTY_ADD:
        if (lua_istable(L, 2)) { // (game.members' entries)
            lua_getfield(L, 2, "id");
            a.id = static_cast<int>(luaL_checkinteger(L, -1));
            lua_pop(L, 1);
        }
        else {
            a.id = static_cast<int>(luaL_checkinteger(L, 2));
        }
        break;
    case IMOQ_ACT_PARTY_REMOVE:
        if (lua_istable(L, 2)) { // (game.party's entries)
            lua_getfield(L, 2, "key");
            a.target = check_key(L, -1, false);
            lua_pop(L, 1);
        }
        else {
            a.target = check_key(L, 2, false);
        }
        break;
    case IMOQ_ACT_PARTY_DISBAND:
    case IMOQ_ACT_OPEN_AURA:
    case IMOQ_ACT_GATE_OUT:
    case IMOQ_ACT_LOG_OUT:
    case IMOQ_ACT_BOX_LEAVE:
    case IMOQ_ACT_TUTORIAL:
        break;
    case IMOQ_ACT_BOX_TAKE:
        check_item(L, 2, a);
        break;
    case IMOQ_ACT_TRADE: {
        // menu.act("trade", get, give): get one of game.trade.offers; give an item (one of it), or a
        // list of up to three { item, count } (or items with a count field of their own: game.items'
        // count is how many Kite has, so a list entry's count is what's given).
        check_item(L, 2, a);
        for (int j = 0; j < 3; j++) {
            a.words[j] = -1;
            a.counts[j] = 0;
        }
        luaL_checktype(L, 3, LUA_TTABLE);
        lua_getfield(L, 3, "category");
        bool single = !lua_isnil(L, -1);
        lua_pop(L, 1);
        if (single) {
            imoq_ui_action g;
            check_item(L, 3, g);
            a.words[0] = (g.category << 16) | (g.id & 0xFFFF);
            a.counts[0] = 1;
            break;
        }
        int n = static_cast<int>(lua_rawlen(L, 3));
        if (n > 3) {
            luaL_argerror(L, 3, "at most three kinds of item");
        }
        for (int j = 0; j < n; j++) {
            lua_rawgeti(L, 3, j + 1);
            int e = lua_gettop(L);
            luaL_checktype(L, e, LUA_TTABLE);
            lua_rawgeti(L, e, 1);
            imoq_ui_action g;
            check_item(L, lua_gettop(L), g);
            lua_rawgeti(L, e, 2);
            a.words[j] = (g.category << 16) | (g.id & 0xFFFF);
            a.counts[j] = static_cast<int>(luaL_optinteger(L, -1, 1));
            lua_settop(L, e - 1);
        }
        break;
    }
    case IMOQ_ACT_FEED: // (game.grunty.foods' entry, or a key item's id)
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "id");
            a.id = static_cast<int>(luaL_checkinteger(L, -1));
            lua_pop(L, 1);
        }
        else {
            a.id = static_cast<int>(luaL_checkinteger(L, 2));
        }
        a.category = 15;
        a.count = static_cast<int>(std::clamp<lua_Integer>(luaL_optinteger(L, 3, 1), 1, 99));
        break;
    case IMOQ_ACT_PRESENT:
        check_item(L, 2, a);
        a.count = static_cast<int>(std::clamp<lua_Integer>(luaL_optinteger(L, 3, 1), 1, 99));
        break;
    case IMOQ_ACT_SAVE_CARD: // (game.save_cards' entry, or its slot: 1, 2)
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "slot");
            a.id = static_cast<int>(luaL_checkinteger(L, -1)) - 1;
            lua_pop(L, 1);
        }
        else {
            a.id = static_cast<int>(luaL_checkinteger(L, 2)) - 1;
        }
        break;
    case IMOQ_ACT_SAVE: // (game.saves' entry, or its slot from 1)
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "slot");
            a.id = static_cast<int>(luaL_checkinteger(L, -1)) - 1;
            lua_pop(L, 1);
        }
        else {
            a.id = static_cast<int>(luaL_checkinteger(L, 2)) - 1;
        }
        break;
    case IMOQ_ACT_USE_KEY_ITEM:
        if (lua_istable(L, 2)) { // (game.key_items' entries)
            lua_getfield(L, 2, "id");
            a.id = static_cast<int>(luaL_checkinteger(L, -1));
            lua_pop(L, 1);
        }
        else {
            a.id = static_cast<int>(luaL_checkinteger(L, 2));
        }
        a.category = 15;
        break;
    case IMOQ_ACT_OPTION: {
        const char* id = luaL_checkstring(L, 2);
        a.id = -1;
        for (int k = 0; k < IMOQ_OPT_COUNT; k++) {
            if (std::strcmp(id, kOptionIds[k]) == 0) {
                a.id = k;
            }
        }
        if (a.id < 0) {
            luaL_error(L, "no option \"%s\" (game.options' ids)", id);
            return "?";
        }
        a.count = lua_isboolean(L, 3) ? (lua_toboolean(L, 3) ? 1 : 0) : static_cast<int>(luaL_checkinteger(L, 3));
        break;
    }
    case IMOQ_ACT_GATE: {
        const char* text[3] = { luaL_checkstring(L, 2), luaL_checkstring(L, 3), luaL_checkstring(L, 4) };
        if (!g_menu_have || !gate_words(*g_menu_state_p, text, a.words)) {
            a.words[0] = -1;
        }
        break;
    }
    default:
        check_item(L, 2, a);
        a.count = static_cast<int>(std::clamp<lua_Integer>(luaL_optinteger(L, 3, 1), -1, 99));
        break;
    }
    if (!Menu_Open(act)) {
        // Personal actions can also run when the menu could open.
        const bool personal = std::strcmp(act.menu, "personal") == 0 && a.kind != IMOQ_ACT_USE_KEY_ITEM;
        if (!personal || !g_menu_have || !g_menu_state_p->valid) {
            return "menu not open";
        }
        if (!g_menu_state_p->personal_ready) {
            return g_menu_state_p->menu_type < 0 ? "not now" : "menu not open";
        }
    }
    bool parts = a.kind == IMOQ_ACT_SELL || a.kind == IMOQ_ACT_DISCARD || a.kind == IMOQ_ACT_BOX_TAKE || a.kind == IMOQ_ACT_PRESENT;
    bool locked = parts && imoq_item_protected(a.category, a.id);
    for (int j = 0; a.kind == IMOQ_ACT_TRADE && j < 3; j++) {
        locked = locked || (a.words[j] >= 0 && imoq_item_protected(a.words[j] >> 16, a.words[j] & 0xFFFF));
    }
    return locked ? "locked" : precheck(a);
}

// Queues a, for the mod that asked; the reason when it can't be.
const char* act_queue(Mod& m, imoq_ui_action& a, const char* name)
{
    a.seq = ++g_act_seq;
    bool queued = g_test_acts ? (g_test_acts->push_back(a), true) : ps2::menu_act_queue(a);
    if (!queued) {
        return "busy";
    }
    if (g_pending.size() >= 32) {
        g_pending.erase(g_pending.begin()); // (results the game never gave)
    }
    g_pending.push_back({ a.seq, m.name, name });
    return nullptr;
}

std::vector<std::string>* g_name_test = nullptr; // (the self-test: the registration screen's asked-for actions)

// menu.act(name, ...) --> ok [, reason]: what the game's open menu does when the player confirms,
// run by the game the next frame with its own checks (port/game/ui_actions.cpp). Only on the
// player's click (one action a click), only while the menu that does it is open (the Personal
// menu; buy and sell: a shop). ok is the runtime's own checks; the game's result comes as
// on("menu_act", { action, ok, reason }).
//   menu.act("use_item", item [, target])        menu.act("use_skill", skill_id [, target])
//   menu.act("equip", character, item)           menu.act("discard", item [, count])
//   menu.act("buy", item [, count])              menu.act("sell", item [, count])
//   menu.act("gate", word1, word2, word3)        menu.act("gate_town", server)  (the Chaos Gate's first page)
// The registration screen's actions (request 43): menu.act("name_next"), ("name_set", field,
// text), ("name_enter" [, text]), ("name_default"), ("name_back"), ("name_confirm", yes): taken
// by the screen itself (NameEntry.cpp), on the player's click, while game.name_entry shows the
// stage they belong to.
int name_act(lua_State* L, const char* name)
{
    const imoq_ui_state& s = *g_menu_state_p;
    int stage = g_menu_have && s.valid && s.name_open ? s.name_stage : 0;
    int kind = 0;
    std::string text;
    const char* why = nullptr;
    auto grid_text = [&](int arg, int max) -> const char* {
        size_t n = 0;
        const char* t = luaL_checklstring(L, arg, &n);
        if (static_cast<int>(n) > max) {
            return "too long";
        }
        for (size_t i = 0; i < n; i++) {
            char c = t[i];
            bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || (c && std::strchr(".,&<>()+-*/:;$|=?!{}'\"~^", c));
            if (!ok) {
                return "not allowed"; // (only the grid's characters)
            }
        }
        text.assign(t, n);
        return nullptr;
    };
    if (std::strcmp(name, "name_next") == 0) {
        kind = 1;
        why = stage == 1 ? nullptr : "not now";
    }
    else if (std::strcmp(name, "name_set") == 0) {
        const char* field = luaL_checkstring(L, 2);
        bool user = std::strcmp(field, "user") == 0;
        if (!user && std::strcmp(field, "character") != 0) {
            return luaL_error(L, "menu.act(\"name_set\"): field \"user\" or \"character\"");
        }
        kind = user ? 2 : 3;
        why = stage == 2 ? grid_text(3, user ? s.name_max_user : s.name_max_char) : "not now";
    }
    else if (std::strcmp(name, "name_enter") == 0) {
        kind = 4;
        why = stage != 2 ? "not now" : lua_isnoneornil(L, 2) ? nullptr : grid_text(2, s.name_field == 2 ? s.name_max_char : s.name_max_user);
        if (!why && !lua_isnoneornil(L, 2) && text.empty()) {
            why = "no name";
        }
    }
    else if (std::strcmp(name, "name_default") == 0) {
        kind = 5;
        why = stage == 2 ? nullptr : "not now";
    }
    else if (std::strcmp(name, "name_back") == 0) {
        kind = 8;
        why = stage == 2 && s.name_field == 2 ? nullptr : "not now";
    }
    else if (std::strcmp(name, "name_confirm") == 0) {
        kind = lua_toboolean(L, 2) ? 6 : 7;
        why = stage == 3 ? nullptr : "not now";
    }
    else {
        return luaL_error(L, "no action \"%s\" (name_next, name_set, name_enter, name_default, name_back, name_confirm)", name);
    }
    if (!why && !may_act_menu(mod_of(L))) {
        why = "no click";
    }
    if (!why) {
        if (g_name_test) {
            g_name_test->push_back(std::to_string(kind) + ":" + text);
        }
        else {
            ps2::name_request(kind, text.c_str());
        }
    }
    return act_result(L, why == nullptr, why);
}

// The party of players (request 64), as the Online (F4) window's buttons, no menu needed:
//   menu.act("party_invite", peer)         asks the player to join (the answer: on("party_invite"))
//   menu.act("party_leave")                leaves the party; its leader breaks it up
//   menu.act("party_remove_player", peer)  its leader puts a player out
//   menu.act("trade_request", peer)        asks the player to trade (request 65; the answer:
//                                          on("trade_request")), as the Party menu's Trade does
// peer: a game.players entry's, or the entry. act: do it (menu.act); otherwise only whether it
// would be done (menu.can).
bool is_party_net(const char* name)
{
    return std::strcmp(name, "party_invite") == 0 || std::strcmp(name, "party_leave") == 0 || std::strcmp(name, "party_remove_player") == 0
        || std::strcmp(name, "trade_request") == 0;
}

int party_net(lua_State* L, const char* name, bool act)
{
    bool leave = std::strcmp(name, "party_leave") == 0, invite = std::strcmp(name, "party_invite") == 0;
    bool trade = std::strcmp(name, "trade_request") == 0;
    bool which = !leave && (act || lua_gettop(L) > 1); // (menu.can(name) alone: no one in particular)
    int peer = -1;
    if (which) {
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "peer");
            peer = static_cast<int>(luaL_checkinteger(L, -1));
            lua_pop(L, 1);
        }
        else {
            peer = static_cast<int>(luaL_checkinteger(L, 2));
        }
    }
    const char* why = nullptr;
#if __has_include("net/online.h")
    if (!online::active()) {
        why = "offline";
    }
    else {
        online::Party party = online::party();
        bool member = party.in && std::find(party.members.begin(), party.members.end(), peer) != party.members.end();
        if (leave) {
            why = party.in ? nullptr : "not in a party";
        }
        else if (trade) {
            // The game trades only with the players in Kite's party whose characters are here (its
            // Party menu's Trade), and while he is free: no menu open, no fight, no trade under way.
            const imoq_ui_state& s = *g_menu_state_p;
            bool here = false;
            for (int i = 0; i < s.trade_peer_count && i < 2; i++) {
                here = here || s.trade_peers[i] == peer;
            }
            why = which && !member                              ? "not in the party"
                : which && !here                                    ? "not here" // (Kite himself too)
                : !s.valid || !s.trade_free || s.menu_type >= 0     ? "busy"
                                                                   : nullptr;
        }
        else if (invite) {
            if (which) {
                online::RemotePlayer r[net::kMaxPeers];
                int n = online::remote_players(r, net::kMaxPeers);
                why = "not here";
                for (int i = 0; i < n; i++) {
                    if (r[i].peer == peer && r[i].has_info) { // (a server has none)
                        why = nullptr;
                    }
                }
            }
            if (!why) {
                why = member ? "already in a party"
                    : party.in && !party.leading ? "not the party's leader"
                    : static_cast<int>(party.members.size()) >= online::kPartyMax ? "party full"
                                                                                 : nullptr;
            }
        }
        else {
            why = !party.in ? "not in a party" : !party.leading ? "not the party's leader" : which && (!member || peer == party.leader) ? "not in the party" : nullptr;
        }
    }
#else
    why = "offline";
#endif
    if (act && !may_act_menu(mod_of(L))) {
        why = "no click";
    }
#if __has_include("net/online.h")
    if (act && !why) {
        if (leave) {
            online::leave_party();
        }
        else if (trade) {
            ps2::trade_request(peer);
        }
        else if (invite) {
            online::invite(peer);
        }
        else {
            online::remove_member(peer);
        }
    }
#endif
    return act_result(L, why == nullptr, why);
}

int l_act(lua_State* L)
{
    const char* name = luaL_checkstring(L, 1);
    if (std::strncmp(name, "name_", 5) == 0) {
        return name_act(L, name);
    }
    if (is_party_net(name)) {
        return party_net(L, name, true);
    }
    const auto& act = Check_Action(L, name);
    imoq_ui_action action {};
    const char* why = act_prepare(L, action, act);
    if (why && (std::strcmp(why, "menu not open") == 0 || std::strcmp(why, "not available") == 0)) {
        return act_result(L, false, why);
    }
    Mod& mod = mod_of(L);
    if (!may_act_menu(mod)) {
        return act_result(L, false, "no click");
    }
    if (!why) {
        why = act_queue(mod, action, act.name);
    }
    return act_result(L, why == nullptr, why);
}

int l_can(lua_State* L)
{
    const char* name = luaL_checkstring(L, 1);
    if (is_party_net(name)) {
        return party_net(L, name, false);
    }
    const auto& act = Check_Action(L, name);
    if (lua_gettop(L) == 1 && act.kind != IMOQ_ACT_OPEN_AURA && act.kind != IMOQ_ACT_GATE_OUT && act.kind != IMOQ_ACT_LOG_OUT) {
        // With just the name, check availability without reading any arguments.
        if (!act.kind) {
            return act_result(L, false, "not available");
        }
        return act_result(L, Menu_Open(act), "menu not open");
    }
    imoq_ui_action action {};
    const char* why = act_prepare(L, action, act);
    return act_result(L, why == nullptr, why);
}

// menu.protect(item [, on]): locks one of Kite's kinds of item (an entry of game.items, or any
// { category, id }), or unlocks it (on false); menu.unprotect(item) the same. The game's menus then
// won't sell it, discard it, throw it away for a find, throw it in a Spring of Myst, trade it or
// give it, whoever asks (the player or a mod). Kept while the mod is loaded: save the list in
// `savedata` and lock again at load. menu.protected(item): locked by any mod. menu.protected_items():
// this mod's, { { category, id }, ... }.
int item_code(lua_State* L, int arg)
{
    imoq_ui_action a;
    check_item(L, arg, a);
    if (a.category < 0 || a.category > 15 || a.id < 0 || a.id > 0xFFFF) {
        luaL_argerror(L, arg, "no such item");
    }
    return a.category << 16 | a.id;
}

int l_protect(lua_State* L)
{
    int code = item_code(L, 1);
    bool on = lua_isnoneornil(L, 2) || lua_toboolean(L, 2);
    std::vector<int>& v = mod_of(L).protected_items;
    v.erase(std::remove(v.begin(), v.end(), code), v.end());
    if (on) {
        if (v.size() >= 512) {
            return luaL_error(L, "menu.protect: 512 items at most");
        }
        v.push_back(code);
    }
    publish_protected();
    return 0;
}

int l_unprotect(lua_State* L)
{
    lua_settop(L, 1);
    lua_pushboolean(L, 0);
    return l_protect(L);
}

int l_protected(lua_State* L)
{
    int code = item_code(L, 1);
    lua_pushboolean(L, imoq_item_protected(code >> 16, code & 0xFFFF) != 0);
    return 1;
}

int l_protected_items(lua_State* L)
{
    const std::vector<int>& v = mod_of(L).protected_items;
    lua_createtable(L, static_cast<int>(v.size()), 0);
    for (size_t i = 0; i < v.size(); i++) {
        lua_createtable(L, 0, 2);
        lua_pushinteger(L, v[i] >> 16);
        lua_setfield(L, -2, "category");
        lua_pushinteger(L, v[i] & 0xFFFF);
        lua_setfield(L, -2, "id");
        lua_rawseti(L, -2, static_cast<int>(i) + 1);
    }
    return 1;
}

// menu.options() --> { title, items = { { label, enabled }, ... }, selected } or nil: the choices
// the game's open menu shows now (its pages, a character's or a shop's menu, a question), in its
// order and words; nil when it isn't a list of choices (an item list, a status page).
int l_options(lua_State* L)
{
    const imoq_ui_state& s = *g_menu_state_p;
    const bool aura = s.menu_type == IMOQ_MENU_AURA;
    const bool unclaimed = aura && !mod_of(L).menus_replaced.test(IMOQ_MENU_AURA);
    if (!g_menu_have || !s.valid || s.menu_type < 0 || s.opt_count <= 0 || unclaimed) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, aura ? 8 : 3);
    if (aura) {
        lua_pushinteger(L, s.aura.first + 1);
        lua_setfield(L, -2, "first");
        lua_pushinteger(L, s.aura.total);
        lua_setfield(L, -2, "total");
        lua_pushboolean(L, s.aura.busy);
        lua_setfield(L, -2, "busy");
    }
    lua_pushstring(L, aura ? s.aura.title : s.opt_title);
    lua_setfield(L, -2, "title");
    if (s.opt_question[0]) { // (a question the menu asks, its words and who asks: request 61)
        lua_pushstring(L, s.opt_question);
        lua_setfield(L, -2, "question");
        if (s.opt_from[0]) {
            lua_pushstring(L, s.opt_from);
            lua_setfield(L, -2, "from");
        }
    }
    const int count = std::min<int>(s.opt_count, aura ? IMOQ_AURA_ROWS : IMOQ_OPT_ROWS);
    lua_createtable(L, count, 0);
    for (int index = 0; index < count; ++index) {
        lua_createtable(L, 0, aura ? 6 : 4);
        lua_pushstring(L, aura ? s.aura.label[index] : s.opt_label[index]);
        lua_setfield(L, -2, "label");
        lua_pushboolean(L, !(s.opt_disabled >> index & 1ull));
        lua_setfield(L, -2, "enabled");
        if (aura) {
            static const char* const kinds[] = { "choice", "action", "info", "confirm", "binding", "disabled" };
            lua_pushstring(L, s.aura.value[index]);
            lua_setfield(L, -2, "value");
            lua_pushstring(L, s.aura.hint[index]);
            lua_setfield(L, -2, "hint");
            lua_pushstring(L, s.aura.kind[index] == PC_DT_TEXT ? "action" : kinds[s.aura.kind[index]]);
            lua_setfield(L, -2, "kind");
            if (s.aura.opens[index] >= 0) {
                lua_pushstring(L, imoq_dt_id(s.aura.opens[index]));
                lua_setfield(L, -2, "opens");
            }
        }
        else if (s.opt_item[index] >= 0) { // (an item list, the Springs of Myst's: request 56)
            lua_pushinteger(L, s.opt_item[index] >> 16);
            lua_setfield(L, -2, "category");
            lua_pushinteger(L, s.opt_item[index] & 0xFFFF);
            lua_setfield(L, -2, "id");
            lua_pushinteger(L, s.opt_item_count[index]);
            lua_setfield(L, -2, "count");
        }
        if (!aura && s.opt_row_page[index] >= 0 && s.opt_row_page[index] < 5) { // (a list of several pages shown as one: each row's page and its heading, requests 48, 49)
            lua_pushinteger(L, s.opt_row_page[index] + 1);
            lua_setfield(L, -2, "page");
            lua_pushstring(L, s.opt_tabs[s.opt_row_page[index]]);
            lua_setfield(L, -2, "type");
        }
        lua_rawseti(L, -2, index + 1);
    }
    lua_setfield(L, -2, "items");
    lua_pushinteger(L, s.opt_selected + 1);
    lua_setfield(L, -2, "selected");
    if (s.opt_pages > 0) { // (a tabbed list: its tab, the tabs' names, the row in force now)
        lua_pushinteger(L, s.opt_page + 1);
        lua_setfield(L, -2, "page");
        lua_pushinteger(L, s.opt_pages);
        lua_setfield(L, -2, "pages");
        if (!aura) {
            lua_createtable(L, s.opt_pages, 0);
            for (int i = 0; i < s.opt_pages && i < 4; i++) {
                lua_pushstring(L, s.opt_tabs[i]);
                lua_rawseti(L, -2, i + 1);
            }
            lua_setfield(L, -2, "tabs");
        }
        if (s.opt_current >= 0) {
            lua_pushinteger(L, s.opt_current + 1);
            lua_setfield(L, -2, "current");
        }
    }
    return 1;
}

int menu_step(lua_State* L, int kind, const char* name)
{
    const lua_Integer position = kind == IMOQ_ACT_BACK ? 1 : luaL_checkinteger(L, 1);
    Mod& m = mod_of(L);
    const auto& state = *g_menu_state_p;
    if (!g_menu_have || !state.valid || state.menu_type < 0) {
        return act_result(L, false, "menu not open");
    }
    const bool aura = state.menu_type == IMOQ_MENU_AURA;
    if (aura && (!m.menus_replaced.test(IMOQ_MENU_AURA) || state.aura.busy)) {
        return act_result(L, false, "settings unavailable");
    }
    if (kind == IMOQ_ACT_CHOOSE) {
        const int count = std::min<int>(state.opt_count, aura ? IMOQ_AURA_ROWS : IMOQ_OPT_ROWS);
        if (position < 1 || position > count || (state.opt_disabled >> (position - 1) & 1ull)) {
            return act_result(L, false, "can't choose that");
        }
    }
    if (kind == IMOQ_ACT_PAGE && (position < 1 || position > state.opt_pages)) {
        return act_result(L, false, state.opt_pages ? "no such page" : "no pages");
    }
    if (!may_act_menu(m)) {
        return act_result(L, false, "no click");
    }
    imoq_ui_action a {};
    a.kind = kind;
    a.id = static_cast<int>(position) - 1;
    if (aura) {
        a.kind = IMOQ_ACT_AURA;
        a.who = state.aura.revision;
        a.category = kind;
        if (kind == IMOQ_ACT_CHOOSE) {
            static const char* const operations[] = { "select", "left", "right", "clear", "up", "down", nullptr };
            static const int directions[] = { 0, -1, 1, 2, -3, 3 };
            a.count = directions[luaL_checkoption(L, 2, "select", operations)];
            if ((a.count == 2 && state.aura.kind[a.id] != PC_DT_BINDING)
                || (std::abs(a.count) == 3 && std::strcmp(state.opt_page_name, "mods") != 0)) {
                return act_result(L, false, "not available");
            }
            a.id += state.aura.first;
        }
    }
    const char* why = act_queue(m, a, name);
    return act_result(L, why == nullptr, why);
}

int l_choose(lua_State* L)
{
    return menu_step(L, IMOQ_ACT_CHOOSE, "choose");
}

int l_back(lua_State* L)
{
    return menu_step(L, IMOQ_ACT_BACK, "back");
}

int l_page(lua_State* L)
{
    return menu_step(L, IMOQ_ACT_PAGE, "page");
}

} // namespace

// game.gate_status(word1, word2, word3) --> { rows = { { label, ranks = { r1, r2, r3 } }, ... } } or
// nil, reason: the Chaos Gate's STATUS window for three words (texts as game.gate lists them, as
// menu.act("gate") takes them), as menu.cpp GtNewMenuDisp marks it: for each row, each word that
// affects it gets a rank, 1 for the one that decides it (the highest priority among those that
// affect it: ccGetGtNewColor), false for one that doesn't. While the gate is open.
namespace {
// game.gate_status's areas, worked out by the game per three words (word ids packed), while the gate
// is open; the one asked for and not answered yet (-1 none).
std::map<long long, imoq_gate_preview> g_gate_areas;
long long g_gate_asked = -1;
} // namespace

// What every loaded mod locks (menu.protect), for the game: a mod stopped by an error keeps its
// locks (they fail safe); a reload or an unload lets them go, and the mods lock again as they load.
void publish_protected()
{
    std::vector<int> codes;
    for (const auto& m : mods_loaded()) {
        codes.insert(codes.end(), m->protected_items.begin(), m->protected_items.end());
    }
    ps2::items_set_protected(codes);
}

std::vector<InviteAnswer> trade_answers()
{
    std::vector<InviteAnswer> out;
#if __has_include("net/online.h")
    for (const online::InviteAnswer& a : online::take_trade_answers()) {
        out.push_back({ a.peer, a.name, a.accepted, a.reason });
    }
#endif
    return out;
}

std::vector<InviteAnswer> invite_answers()
{
    std::vector<InviteAnswer> out;
#if __has_include("net/online.h")
    for (const online::InviteAnswer& a : online::take_invite_answers()) {
        out.push_back({ a.peer, a.name, a.accepted, a.reason });
    }
#endif
    return out;
}

// The gate's STATUS rows for three words (game.gate_status, game.area_info): { label, ranks, gems }
// each, a word's rank 1-3 where its parameter decides the row (the highest priority first), false
// where it has none. pri, marks: each word's (gate_word_pri, gate_word_marks); marks 0: none.
void push_status_rows(lua_State* L, const short pri[3], const unsigned short marks[3])
{
    static const char* const kRows[9] = { "Field Type", "Dungeon", "Weather", "Ground Level", "Structures", "Area Level",
        "Monsters", "Items", "Magic Portals" };
    static const char* const kGems[4] = { nullptr, "red", "green", "blue" }; // (ccSpriteColorTable 2, 4, 17)
    lua_createtable(L, 9, 0);
    for (int r = 0; r < 9; r++) {
        lua_createtable(L, 0, 3);
        lua_pushstring(L, kRows[r]);
        lua_setfield(L, -2, "label");
        int rank[3];
        for (int n = 0; n < 3; n++) {
            rank[n] = 0;
            if (marks[n] >> r & 1u) {
                rank[n] = 1;
                for (int o = 0; o < 3; o++) {
                    if (o != n && (marks[o] >> r & 1u) && pri[n] < pri[o]) {
                        rank[n]++;
                    }
                }
            }
        }
        lua_createtable(L, 3, 0);
        for (int n = 0; n < 3; n++) {
            if (rank[n]) {
                lua_pushinteger(L, rank[n]);
            }
            else {
                lua_pushboolean(L, 0);
            }
            lua_rawseti(L, -2, n + 1);
        }
        lua_setfield(L, -2, "ranks");
        lua_createtable(L, 3, 0);
        for (int n = 0; n < 3; n++) {
            if (rank[n] >= 1 && rank[n] <= 3) {
                lua_pushstring(L, kGems[rank[n]]);
            }
            else {
                lua_pushboolean(L, 0);
            }
            lua_rawseti(L, -2, n + 1);
        }
        lua_setfield(L, -2, "gems");
        lua_rawseti(L, -2, r + 1);
    }
}

// game.area_info: the Area Info page's details for the field or dungeon Kite is in (nil in a town):
// { words = { three texts }, battle_level, element, rows = as game.gate_status's }.
void push_area_info(lua_State* L, const imoq_ui_state& s)
{
    if (!s.area_info_valid) {
        return; // (nil)
    }
    static const char* const kElements[6] = { "Earth", "Water", "Fire", "Wood", "Thunder", "Darkness" };
    lua_createtable(L, 0, 4);
    lua_createtable(L, 3, 0);
    for (int n = 0; n < 3; n++) {
        lua_pushstring(L, s.area_words[n]);
        lua_rawseti(L, -2, n + 1);
    }
    lua_setfield(L, -2, "words");
    lua_pushinteger(L, s.area_battle_level);
    lua_setfield(L, -2, "battle_level");
    if (s.area_element >= 0 && s.area_element < 6) {
        lua_pushstring(L, kElements[s.area_element]);
        lua_setfield(L, -2, "element");
    }
    push_status_rows(L, s.area_word_pri, s.area_word_marks);
    lua_setfield(L, -2, "rows");
    lua_setfield(L, -2, "area_info");
}

namespace {
const char* const kGateElements[6] = { "Earth", "Water", "Fire", "Wood", "Thunder", "Darkness" };

// An attribute (2 Earth ... 7 Darkness) in the game's words, or nil.
void push_attribute(lua_State* L, int a)
{
    if (a >= 2 && a <= 7) {
        lua_pushstring(L, kGateElements[a - 2]);
    }
    else {
        lua_pushnil(L);
    }
}

// An area's enemies (game.gate_status, game.gate_find): { { kind, name, level, element, weak_to }, ... },
// kind the enemy's table index, element its strongest attribute (nil for a tie), weak_to the one an
// Elemental Hit needs against it (a skill's element: skill.cpp).
void push_gate_enemies(lua_State* L, const short ids[3])
{
    lua_createtable(L, 3, 0);
    int n = 0;
    for (int i = 0; i < 3; i++) {
        imoq_ui_enemy_info e;
        if (ids[i] < 0 || !imoq_ui_enemy_info_get(ids[i], &e)) {
            continue;
        }
        lua_createtable(L, 0, 5);
        lua_pushinteger(L, ids[i]);
        lua_setfield(L, -2, "kind");
        lua_pushstring(L, e.name);
        lua_setfield(L, -2, "name");
        lua_pushinteger(L, e.level);
        lua_setfield(L, -2, "level");
        push_attribute(L, e.element);
        lua_setfield(L, -2, "element");
        push_attribute(L, e.weak_to);
        lua_setfield(L, -2, "weak_to");
        lua_rawseti(L, -2, ++n);
    }
}
} // namespace

int l_gate_status(lua_State* L)
{
    static const char* const kRows[9] = { "Field Type", "Dungeon", "Weather", "Ground Level", "Structures", "Area Level",
        "Monsters", "Items", "Magic Portals" };
    const char* text[3] = { luaL_checkstring(L, 1), luaL_checkstring(L, 2), luaL_checkstring(L, 3) };
    const imoq_ui_state& s = *g_menu_state_p;
    bool open = g_menu_have && s.valid && s.menu_type >= 0
        && (std::strcmp(id_of(s.menu_type, s.menu_root), "gate") == 0 || s.menu_type == 78 || s.menu_type == 79); // (the tutorial's gate too)
    int ids[3];
    if (!open || !gate_words(s, text, ids)) {
        lua_pushnil(L);
        lua_pushstring(L, open ? "unknown words" : "menu not open");
        return 2;
    }
    lua_createtable(L, 0, 1);
    lua_createtable(L, 9, 0);
    for (int r = 0; r < 9; r++) {
        lua_createtable(L, 0, 2);
        lua_pushstring(L, kRows[r]);
        lua_setfield(L, -2, "label");
        lua_createtable(L, 3, 0);
        for (int n = 0; n < 3; n++) {
            bool has = ids[n] >= 0 && ids[n] < 480 && (s.gate_word_marks[ids[n]] >> r & 1u);
            if (!has) {
                lua_pushboolean(L, 0);
            }
            else {
                int rank = 1;
                for (int o = 0; o < 3; o++) {
                    if (o != n && ids[o] >= 0 && ids[o] < 480 && (s.gate_word_marks[ids[o]] >> r & 1u)
                        && s.gate_word_pri[ids[n]] < s.gate_word_pri[ids[o]]) {
                        rank++;
                    }
                }
                lua_pushinteger(L, rank);
            }
            lua_rawseti(L, -2, n + 1);
        }
        lua_setfield(L, -2, "ranks");
        // gems: the colour of the game's gem for each rank (ccSpriteColorTable 2, 4, 17: red, green, blue).
        static const char* const kGems[4] = { nullptr, "red", "green", "blue" };
        lua_getfield(L, -1, "ranks");
        lua_createtable(L, 3, 0);
        for (int n = 1; n <= 3; n++) {
            lua_rawgeti(L, -2, n);
            int rank = lua_isinteger(L, -1) ? static_cast<int>(lua_tointeger(L, -1)) : 0;
            lua_pop(L, 1);
            if (rank >= 1 && rank <= 3) {
                lua_pushstring(L, kGems[rank]);
            }
            else {
                lua_pushboolean(L, 0);
            }
            lua_rawseti(L, -2, n);
        }
        lua_setfield(L, -3, "gems");
        lua_pop(L, 1);
        lua_rawseti(L, -2, r + 1);
    }
    lua_setfield(L, -2, "rows");
    // The Warp/Cancel screen's Battle Level and Element, and whether the warp stops at the hack
    // questions: the game works them out (port/game/ui_actions.cpp); pending until it has.
    imoq_gate_preview got[8];
    for (int n; (n = ps2::gate_preview_results(got, 8)) > 0;) {
        for (int i = 0; i < n; i++) {
            long long k = got[i].ids[0] * 1000000ll + got[i].ids[1] * 1000ll + got[i].ids[2];
            if (got[i].ok) {
                g_gate_areas[k] = got[i];
            }
            if (k == g_gate_asked) {
                g_gate_asked = -1; // (not done: asked again below)
            }
        }
    }
    long long key = ids[0] * 1000000ll + ids[1] * 1000ll + ids[2];
    auto it = g_gate_areas.find(key);
    if (it != g_gate_areas.end()) {
        static const char* const kElements[6] = { "Earth", "Water", "Fire", "Wood", "Thunder", "Darkness" };
        const imoq_gate_preview& p = it->second;
        lua_pushinteger(L, p.level);
        lua_setfield(L, -2, "battle_level");
        lua_pushstring(L, p.element >= 0 && p.element < 6 ? kElements[p.element] : "?");
        lua_setfield(L, -2, "element");
        lua_pushboolean(L, p.prot != 0);
        lua_setfield(L, -2, "protected");
        lua_pushboolean(L, p.story != 0);
        lua_setfield(L, -2, "story");
        push_gate_enemies(L, p.enemies);
        lua_setfield(L, -2, "enemies");
    }
    else {
        if (g_gate_asked != key) {
            ps2::gate_preview_ask(ids);
            g_gate_asked = key;
        }
        lua_pushboolean(L, 1);
        lua_setfield(L, -2, "pending");
    }
    return 1;
}

// game.gate_find{ min_level, max_level, elements, limit } --> { results = { area, ... } }, or
// { pending = true, scanned, total } while the game works through the gate's words, or nil, reason
// (as game.gate_status). Every three words of the gate's columns (game.gate.words) on its first
// page, worked out as game.gate_status's are, a few hundred a frame (port/game/ui_actions.cpp): kept
// while the gate's words and server stay the same, so a new range doesn't scan again. An area:
// { words = { three texts }, battle_level, element, protected, story, enemies }, as game.gate_status
// gives them; those with min_level <= battle_level <= max_level (each optional), and with elements
// (optional, a list of "Earth" ... "Darkness") those whose Element is one of them or one of whose
// enemies is weak to one; by Battle Level, then the words; the first `limit` (optional).
namespace {
struct GateScan {
    int server = -1;
    std::vector<int> columns[3];
    std::vector<imoq_gate_preview> areas;
    size_t left = 0;
};
GateScan g_gate_scan;
} // namespace

int l_gate_find(lua_State* L)
{
    const imoq_ui_state& s = *g_menu_state_p;
    bool open = g_menu_have && s.valid && s.menu_type >= 0 && std::strcmp(id_of(s.menu_type, s.menu_root), "gate") == 0;
    if (!open) {
        lua_pushnil(L);
        lua_pushstring(L, "menu not open");
        return 2;
    }
    long long min_level = 0, max_level = 1 << 30, limit = -1;
    int elements = 0; // (bits: 1 << attribute)
    if (lua_istable(L, 1)) {
        lua_getfield(L, 1, "min_level");
        min_level = lua_isinteger(L, -1) ? lua_tointeger(L, -1) : min_level;
        lua_getfield(L, 1, "max_level");
        max_level = lua_isinteger(L, -1) ? lua_tointeger(L, -1) : max_level;
        lua_getfield(L, 1, "limit");
        limit = lua_isinteger(L, -1) ? lua_tointeger(L, -1) : limit;
        lua_getfield(L, 1, "elements");
        if (lua_istable(L, -1)) {
            for (lua_Integer i = 1;; i++) {
                lua_rawgeti(L, -1, i);
                const char* e = lua_tostring(L, -1);
                lua_pop(L, 1);
                if (!e) {
                    break;
                }
                for (int a = 0; a < 6; a++) {
                    if (std::strcmp(e, kGateElements[a]) == 0) {
                        elements |= 1 << (a + 2);
                    }
                }
            }
        }
        lua_pop(L, 4);
    }
    else if (!lua_isnoneornil(L, 1)) {
        return luaL_argerror(L, 1, "a table");
    }
    // the gate's words, by column; a scan of them on this server, unless the last one was
    std::vector<int> columns[3];
    for (int k = 0; k < s.gate_word_count && k < 200; k++) {
        if (s.gate_words[k].column >= 0 && s.gate_words[k].column < 3) {
            columns[s.gate_words[k].column].push_back(s.gate_words[k].id);
        }
    }
    GateScan& g = g_gate_scan;
    if (g.server != s.gate_server || g.columns[0] != columns[0] || g.columns[1] != columns[1] || g.columns[2] != columns[2]) {
        g = GateScan {};
        g.server = s.gate_server;
        for (int c = 0; c < 3; c++) {
            g.columns[c] = columns[c];
        }
        ps2::gate_scan_start(g.server, g.columns);
    }
    g.left = ps2::gate_scan_results(g.areas);
    if (g.left > 0) {
        lua_createtable(L, 0, 3);
        lua_pushboolean(L, 1);
        lua_setfield(L, -2, "pending");
        lua_pushinteger(L, static_cast<lua_Integer>(g.areas.size()));
        lua_setfield(L, -2, "scanned");
        lua_pushinteger(L, static_cast<lua_Integer>(g.areas.size() + g.left));
        lua_setfield(L, -2, "total");
        return 1;
    }
    std::vector<const imoq_gate_preview*> found;
    for (const imoq_gate_preview& p : g.areas) {
        if (p.level < min_level || p.level > max_level) {
            continue;
        }
        if (elements) {
            bool suits = p.element >= 0 && p.element < 6 && (elements >> (p.element + 2) & 1);
            for (int i = 0; i < 3 && !suits; i++) {
                imoq_ui_enemy_info e;
                suits = p.enemies[i] >= 0 && imoq_ui_enemy_info_get(p.enemies[i], &e) && e.weak_to >= 2 && (elements >> e.weak_to & 1);
            }
            if (!suits) {
                continue;
            }
        }
        found.push_back(&p);
    }
    auto text = [&](int column, int id) -> const char* {
        for (int k = 0; k < s.gate_word_count && k < 200; k++) {
            if (s.gate_words[k].column == column && s.gate_words[k].id == id) {
                return s.gate_words[k].text;
            }
        }
        return "?";
    };
    std::stable_sort(found.begin(), found.end(), [&](const imoq_gate_preview* a, const imoq_gate_preview* b) {
        if (a->level != b->level) {
            return a->level < b->level;
        }
        for (int c = 0; c < 3; c++) {
            if (int d = std::strcmp(text(c, a->ids[c]), text(c, b->ids[c]))) {
                return d < 0;
            }
        }
        return false;
    });
    if (limit >= 0 && found.size() > static_cast<size_t>(limit)) {
        found.resize(static_cast<size_t>(limit));
    }
    lua_createtable(L, 0, 1);
    lua_createtable(L, static_cast<int>(found.size()), 0);
    int n = 0;
    for (const imoq_gate_preview* p : found) {
        lua_createtable(L, 0, 6);
        lua_createtable(L, 3, 0);
        for (int c = 0; c < 3; c++) {
            lua_pushstring(L, text(c, p->ids[c]));
            lua_rawseti(L, -2, c + 1);
        }
        lua_setfield(L, -2, "words");
        lua_pushinteger(L, p->level);
        lua_setfield(L, -2, "battle_level");
        lua_pushstring(L, p->element >= 0 && p->element < 6 ? kGateElements[p->element] : "?");
        lua_setfield(L, -2, "element");
        lua_pushboolean(L, p->prot != 0);
        lua_setfield(L, -2, "protected");
        lua_pushboolean(L, p->story != 0);
        lua_setfield(L, -2, "story");
        push_gate_enemies(L, p->enemies);
        lua_setfield(L, -2, "enemies");
        lua_rawseti(L, -2, ++n);
    }
    lua_setfield(L, -2, "results");
    return 1;
}

bool publish_replacements(ps2::MenuMask hidden)
{
    const int type = g_menu_have && g_menu_state_p->valid ? g_menu_state_p->menu_type : -1;
    const auto* page = type >= 0 ? name_of(type) : nullptr;
    if (page) {
        const int root = page->id ? open_type() : g_menu_state_p->menu_root;
        hidden.set(type, static_cast<unsigned>(root) < hidden.size() && hidden[root]);
    }
    ps2::menu_set_hidden(hidden);
    return page && hidden[type];
}

// dialog.next() --> ok [, reason]: OK on the game's message window (finishes the typing, goes to
// the next page, closes it). dialog.choose(i) --> ok [, reason]: a question's choice i, as the
// cursor there and OK. The player's click or hotkey only, one a click (request 37).
std::vector<int>* g_dialog_test = nullptr; // (the self-test: the requests, not sent)

int dialog_ask(lua_State* L, int choice)
{
    Mod& m = mod_of(L);
    const imoq_ui_state& s = *g_menu_state_p;
    if (!g_menu_have || !s.valid || s.dialog_kind <= 0) {
        return act_result(L, false, "no dialog");
    }
    if (choice >= 0 && choice >= s.dialog_choices) {
        return act_result(L, false, "no such choice");
    }
    if (!may_act_menu(m)) {
        return act_result(L, false, "no click");
    }
    if (g_dialog_test) {
        g_dialog_test->push_back(choice);
    }
    else {
        ps2::dialog_request(choice);
    }
    return act_result(L, true, nullptr);
}

int l_dialog_next(lua_State* L)
{
    return dialog_ask(L, -1);
}

int l_dialog_choose(lua_State* L)
{
    lua_Integer i = luaL_checkinteger(L, 1);
    if (i < 1 || i > 2) {
        return act_result(L, false, "no such choice");
    }
    return dialog_ask(L, static_cast<int>(i) - 1);
}

void name_test(std::vector<std::string>* asked)
{
    g_name_test = asked;
}

void dialog_test(std::vector<int>* asked)
{
    g_dialog_test = asked;
}

void open_menu(lua_State* L)
{
    static const luaL_Reg dfns[] = { { "next", l_dialog_next }, { "choose", l_dialog_choose }, { nullptr, nullptr } };
    luaL_newlib(L, dfns);
    lua_setglobal(L, "dialog");
    static const luaL_Reg fns[] = { { "current", l_current }, { "list", l_list }, { "replace", l_replace }, { "release", l_release }, { "claim", l_claim }, { "unclaim", l_unclaim },
        { "close", l_close }, { "open", l_open }, { "act", l_act }, { "can", l_can }, { "options", l_options }, { "choose", l_choose },
        { "back", l_back }, { "page", l_page }, { "protect", l_protect }, { "unprotect", l_unprotect }, { "protected", l_protected },
        { "protected_items", l_protected_items }, { nullptr, nullptr } };
    luaL_newlib(L, fns);
    lua_setglobal(L, "menu");
}

void menu_set_state(const imoq_ui_state* s)
{
    if (!s || !s->valid || (s->menu_root != 28 && s->menu_type != 78 && s->menu_type != 79)) { // (the gate closed: its areas go, the save may change)
        g_gate_areas.clear();
        g_gate_asked = -1;
    }
    g_menu_have = s != nullptr;
    g_menu_state_p = s ? s : &kNoMenuState;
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
        out.push_back({ std::move(p->mod), p->action, a.ok != 0, a.reason });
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

// game.key_items and game.options (request 33): the Key Items page's list, and each setting the
// Options menu's screens show, in their order and the game's words.
void push_key_items_options(lua_State* L, const imoq_ui_state& s)
{
    lua_createtable(L, s.key_item_count, 0);
    for (int i = 0; i < s.key_item_count && i < 96; i++) {
        imoq_ui_item_info ii;
        bool info = imoq_ui_item_info_get(15, s.key_items[i].id, &ii) != 0;
        lua_createtable(L, 0, 7);
        lua_pushinteger(L, s.key_items[i].id);
        lua_setfield(L, -2, "id");
        lua_pushinteger(L, 15);
        lua_setfield(L, -2, "category");
        lua_pushstring(L, info ? ii.name : "");
        lua_setfield(L, -2, "name");
        lua_createtable(L, 3, 0);
        for (int l = 0, n = 0; info && l < 3; l++) {
            if (ii.description[l][0]) {
                lua_pushstring(L, ii.description[l]);
                lua_rawseti(L, -2, ++n);
            }
        }
        lua_setfield(L, -2, "description");
        lua_pushinteger(L, s.key_items[i].acquired);
        lua_setfield(L, -2, "acquired");
        lua_pushinteger(L, s.key_items[i].count);
        lua_setfield(L, -2, "count");
        lua_pushinteger(L, s.key_items[i].page + 1);
        lua_setfield(L, -2, "page");
        lua_pushboolean(L, s.key_items[i].usable != 0);
        lua_setfield(L, -2, "usable");
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "key_items");

    struct Opt {
        const char* group;
        const char* label;
        const char* kind;
        int min, max;
        const char* choices[4];
    };
    static const Opt kOpts[IMOQ_OPT_COUNT] = {
        { "Controller", "Controller", "choice", 0, 3, { "A-1", "A-2", "B-1", "B-2" } },
        { "Vibration", "Vibration", "toggle", 0, 1, {} },
        { "Screen", "Horizontal position", "range", -48, 48, {} },
        { "Screen", "Vertical position", "range", -16, 16, {} },
        { "Sound", "Main Volume", "range", 0, 32, {} },
        { "Sound", "BGM Volume", "range", 0, 32, {} },
        { "Sound", "SE Volume", "range", 0, 32, {} },
        { "Sound", "Output", "choice", 0, 1, { "Mono", "Stereo" } },
        { "Voice", "Voiceover", "choice", 0, 1, { "English", "Japanese" } },
        { "Text Window", "Dialog box", "toggle", 0, 1, {} },
    };
    push_area_info(L, s);
    if (!s.options_valid) {
        lua_newtable(L);
        lua_setfield(L, -2, "options");
        return;
    }
    lua_createtable(L, IMOQ_OPT_COUNT, 0);
    for (int k = 0; k < IMOQ_OPT_COUNT; k++) {
        const Opt& o = kOpts[k];
        lua_createtable(L, 0, 7);
        lua_pushstring(L, kOptionIds[k]);
        lua_setfield(L, -2, "id");
        lua_pushstring(L, o.group);
        lua_setfield(L, -2, "group");
        lua_pushstring(L, o.label);
        lua_setfield(L, -2, "label");
        lua_pushstring(L, o.kind);
        lua_setfield(L, -2, "kind");
        int v = s.options[k];
        if (std::strcmp(o.kind, "toggle") == 0) {
            lua_pushboolean(L, v != 0);
        }
        else if (std::strcmp(o.kind, "choice") == 0) {
            lua_pushinteger(L, v + 1); // (an index into choices)
        }
        else {
            lua_pushinteger(L, v);
        }
        lua_setfield(L, -2, "value");
        if (std::strcmp(o.kind, "choice") == 0) {
            lua_createtable(L, o.max + 1, 0);
            for (int c = 0; c <= o.max; c++) {
                lua_pushstring(L, o.choices[c]);
                lua_rawseti(L, -2, c + 1);
            }
            lua_setfield(L, -2, "choices");
        }
        else if (std::strcmp(o.kind, "range") == 0) {
            lua_pushinteger(L, o.min);
            lua_setfield(L, -2, "min");
            lua_pushinteger(L, o.max);
            lua_setfield(L, -2, "max");
        }
        lua_rawseti(L, -2, k + 1);
    }
    lua_setfield(L, -2, "options");
}

} // namespace host::ui_mods
