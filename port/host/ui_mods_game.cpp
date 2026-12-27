// UI mods' `game` table (milestone 3 of docs/ui-mods.md): the snapshot the game filled at its last
// buffer swap (port/ps2/ui_state.h), as plain Lua tables made afresh each frame, so a mod can't
// change what another reads, and nothing it does reaches the game.
#include "host/ui_mods_internal.h"

#include "host/debug_overlay.h"
#include "include/pc_loc.h"
#include "host/host.h"
#include "ps2/auto_attack.h"
#include "ps2/ps2.h"
#include "ps2/targeting.h"

#if __has_include("net/online.h") // (the online branch: game.players, request 60)
#include "net/online.h"
#include "net/presence.h"
#define IMOQ_UI_PLAYERS 1
#endif

#include "ps2/ps2_log.h"

#include <algorithm>
#include <chrono>
#include <utility>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace host::ui_mods {

namespace {

// ccCondition's fields, in order (ui_state.h): each a time left as the game counts it.
const char* const kConditions[IMOQ_UI_CONDITIONS] = { "dead", "hold", "drain_hp", "drain_sp", "critical", "dying", "invincible", "regen_sp", "curse", "sleep",
    "confusion", "charm", "regen_hp", "poison", "paralysis", "speed" };
const char* const kJobs[6] = { "Twin Blade", "Blademaster", "Heavy Blade", "Heavy Axeman", "Long Arm", "Wavemaster" };

void set_num(lua_State* L, const char* k, double v)
{
    lua_pushnumber(L, v);
    lua_setfield(L, -2, k);
}

void set_int(lua_State* L, const char* k, lua_Integer v)
{
    lua_pushinteger(L, v);
    lua_setfield(L, -2, k);
}

void set_str(lua_State* L, const char* k, const char* v)
{
    lua_pushstring(L, v);
    lua_setfield(L, -2, k);
}

void set_bool(lua_State* L, const char* k, bool v)
{
    lua_pushboolean(L, v);
    lua_setfield(L, -2, k);
}

void push_vec(lua_State* L, const float* v)
{
    lua_createtable(L, 0, 3);
    set_num(L, "x", v[0]);
    set_num(L, "y", v[1]);
    set_num(L, "z", v[2]);
}

// The status page's labels (menu.cpp ParameterDisp, BeffDisp; menumsg_text.inc).
const char* const kStats[16] = { "Physical attack", "Physical defense", "Physical accuracy", "Physical evade", "Magical attack", "Magical defense",
    "Magical accuracy", "Magical evade", "Earth", "Water", "Fire", "Wood", "Thunder", "Darkness", "Spirit", "Body" };
const char* const kEffects[5] = { "Life Drain", "Skill Drain", "Critical Hit", "Death", "No Damage" };
const char* const kSlots[5] = { "Weapon", "Head", "Body", "Hand", "Leg" };

// { { name, value }, ... }: the stats (only those not 0 when nonzero_only).
void push_stats(lua_State* L, const short* v, bool nonzero_only)
{
    lua_newtable(L);
    int n = 0;
    for (int k = 0; k < 16; k++) {
        if (nonzero_only && !v[k]) {
            continue;
        }
        lua_createtable(L, 0, 2);
        set_str(L, "name", kStats[k]);
        set_int(L, "value", v[k]);
        lua_rawseti(L, -2, ++n);
    }
}

void push_effects(lua_State* L, const short* v)
{
    lua_newtable(L);
    int n = 0;
    for (int k = 0; k < 5; k++) {
        if (v[k]) {
            lua_createtable(L, 0, 2);
            set_str(L, "name", kEffects[k]);
            set_int(L, "value", v[k]);
            lua_rawseti(L, -2, ++n);
        }
    }
}

// The skill menu's tab for a skill (menu.cpp SetSkillList's type bits).
const char* skill_kind(int id, int type)
{
    if (id >= 2 && id <= 5) {
        return "data_drain";
    }
    if (type & 0x40000 || (id >= 178 && id <= 180)) {
        return "recovery";
    }
    if (type & 0x10000) {
        return "strengthen";
    }
    if (type & 0x20000) {
        return "weaken";
    }
    if (type & 2) {
        return "magic";
    }
    return "attack";
}

} // namespace

// game.skill_info(id): { id, name, description = { lines }, sp_cost, kind, target, level, element },
// or nil; element (an elemental skill's: "Earth" ... "Darkness") is nil for one without.
int l_skill_info(lua_State* L)
{
    imoq_ui_skill_info si;
    int id = static_cast<int>(luaL_checkinteger(L, 1));
    if (!imoq_ui_skill_info_get(id, &si)) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 7);
    set_int(L, "id", id);
    set_str(L, "name", si.name);
    lua_createtable(L, 3, 0);
    for (int l = 0, n = 0; l < 3; l++) {
        if (si.description[l][0]) {
            lua_pushstring(L, si.description[l]);
            lua_rawseti(L, -2, ++n);
        }
    }
    lua_setfield(L, -2, "description");
    set_int(L, "sp_cost", si.cost);
    set_str(L, "kind", skill_kind(id, si.type));
    set_str(L, "target", (si.target_type & 3) ? "party" : "enemy");
    set_int(L, "level", si.level);
    if (si.element >= 2 && si.element <= 7) {
        static const char* const kElements[6] = { "Earth", "Water", "Fire", "Wood", "Thunder", "Darkness" };
        set_str(L, "element", kElements[si.element - 2]);
    }
    return 1;
}

// game.item_info(category, id): { name, description, price, sell_price, equip_slot, job,
// job_name, level, skill, skills, stats, effects }, or nil.
int l_item_info(lua_State* L)
{
    imoq_ui_item_info ii;
    int ca = static_cast<int>(luaL_checkinteger(L, 1)), id = static_cast<int>(luaL_checkinteger(L, 2));
    if (!imoq_ui_item_info_get(ca, id, &ii)) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 12);
    set_int(L, "category", ca);
    set_int(L, "id", id);
    set_str(L, "name", ii.name);
    lua_createtable(L, 3, 0);
    for (int l = 0, n = 0; l < 3; l++) {
        if (ii.description[l][0]) {
            lua_pushstring(L, ii.description[l]);
            lua_rawseti(L, -2, ++n);
        }
    }
    lua_setfield(L, -2, "description");
    set_int(L, "price", ii.price);
    set_int(L, "sell_price", ii.price / 2);
    if (ii.equip_slot >= 0) {
        set_str(L, "equip_slot", kSlots[ii.equip_slot]);
        set_int(L, "level", ii.level);
        if (ii.job >= 0 && ii.job < 6) {
            set_int(L, "job", ii.job);
            set_str(L, "job_name", kJobs[ii.job]);
        }
        lua_newtable(L);
        for (int k = 0, n = 0; k < 3; k++) {
            if (ii.skills[k] > 0) {
                lua_pushinteger(L, ii.skills[k]);
                lua_rawseti(L, -2, ++n);
            }
        }
        lua_setfield(L, -2, "skills");
        push_stats(L, ii.stats, true);
        lua_setfield(L, -2, "stats");
        push_effects(L, ii.effects);
        lua_setfield(L, -2, "effects");
    }
    if (ii.skill > 0) {
        set_int(L, "skill", ii.skill);
    }
    return 1;
}

namespace {

void Push_Items(lua_State* L, const imoq_ui_item* items, int count, bool inventory)
{
    lua_createtable(L, count, 0);
    for (int index = 0; index < count; index++) {
        const auto& item = items[index];
        lua_createtable(L, 0, inventory ? 6 : 5);
        set_str(L, "name", item.name);
        set_int(L, "category", item.category);
        set_int(L, "id", item.id);
        set_int(L, "acquired", item.acquired);
        set_int(L, "count", item.count);
        if (inventory) {
            set_bool(L, "usable", item.usable != 0);
        }
        lua_rawseti(L, -2, index + 1);
    }
    lua_setfield(L, -2, "items");
}

// One item as game.shop lists it: what game.item_info gives, its price the shop's.
void push_shop_item(lua_State* L, int code)
{
    int ca = (code >> 16) & 0xFFFF, id = code & 0xFFFF;
    lua_pushcfunction(L, l_item_info);
    lua_pushinteger(L, ca);
    lua_pushinteger(L, id);
    lua_call(L, 2, 1);
}

// game.shop (a shop open): { kind, items = { item_info tables } }; game.gate (the Chaos Gate
// open): { server, server_name, words = { {column 1}, {2}, {3} }, recent = { {w1, w2, w3} },
// events = { {w1, w2, w3} } }.
void push_shop_gate(lua_State* L, const imoq_ui_state& s)
{
    if (s.shop_count > 0) {
        static const char* kinds[] = { "items", "equipment", "magic" };
        lua_createtable(L, 0, 2);
        set_str(L, "kind", s.shop_kind >= 0 && s.shop_kind <= 2 ? kinds[s.shop_kind] : "items");
        lua_createtable(L, s.shop_count, 0);
        int n = 0;
        for (int i = 0; i < s.shop_count && i < 64; i++) {
            push_shop_item(L, s.shop_items[i]);
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                continue;
            }
            lua_rawseti(L, -2, ++n);
        }
        lua_setfield(L, -2, "items");
        lua_setfield(L, -2, "shop");
    }
    if (s.menu_type >= 0 && (s.menu_root == 28 || s.menu_type == 28 || s.menu_type == 78 || s.menu_type == 79)) {
        static const char* servers[] = { "Delta", "Theta", "Lambda", "Sigma", "Omega" };
        lua_createtable(L, 0, 7);
        set_int(L, "server", s.gate_server);
        set_str(L, "server_name", s.gate_server >= 0 && s.gate_server < 5 ? servers[s.gate_server] : "?");
        lua_createtable(L, 3, 0); // words and word_ids use the same column and row.
        lua_createtable(L, 3, 0);
        for (int column = 0; column < 3; column++) {
            lua_newtable(L);
            lua_newtable(L);
            int row = 0;
            for (int index = 0; index < s.gate_word_count && index < 200; index++) {
                const auto& word = s.gate_words[index];
                if (word.column == column) {
                    lua_pushstring(L, word.text);
                    lua_rawseti(L, -3, ++row);
                    lua_pushinteger(L, word.id);
                    lua_rawseti(L, -2, row);
                }
            }
            lua_rawseti(L, -3, column + 1);
            lua_rawseti(L, -3, column + 1);
        }
        lua_setfield(L, -3, "word_ids");
        lua_setfield(L, -2, "words");
        auto triples = [&](const char (*rows)[3][24], const short (*ids)[3], int count, const char* field, const char (*notes)[160] = nullptr) {
            lua_createtable(L, count, 0);
            for (int k = 0; k < count; k++) {
                lua_createtable(L, 3, notes ? 2 : 1);
                lua_createtable(L, 3, 0);
                for (int index = 0; index < 3; index++) {
                    lua_pushstring(L, rows[k][index]);
                    lua_rawseti(L, -3, index + 1);
                    lua_pushinteger(L, ids[k][index]);
                    lua_rawseti(L, -2, index + 1);
                }
                lua_setfield(L, -2, "ids");
                if (notes && notes[k][0]) {
                    set_str(L, "note", notes[k]);
                }
                lua_rawseti(L, -2, k + 1);
            }
            lua_setfield(L, -2, field);
        };
        triples(s.gate_records, s.gate_record_ids, std::min<int>(s.gate_record_count, 20), "recent");
        triples(s.gate_events, s.gate_event_ids, std::min<int>(s.gate_event_count, 64), "events", s.gate_event_notes);
        lua_newtable(L); // (Other Servers: the root towns Kite may warp to now)
        for (int k = 0, n = 0; k < 5; k++) {
            if (s.gate_towns >> k & 1) {
                lua_createtable(L, 0, 2);
                set_int(L, "server", k);
                set_str(L, "name", servers[k]);
                lua_rawseti(L, -2, ++n);
            }
        }
        lua_setfield(L, -2, "towns");
        lua_setfield(L, -2, "gate");
    }
}

// The party's status page (ui_state.h): stats, effects, EXP, equipment, skills.
void push_party_menu(lua_State* L, const imoq_ui_char& c)
{
    push_stats(L, c.stats, false);
    lua_setfield(L, -2, "stats");
    push_effects(L, c.effects);
    lua_setfield(L, -2, "effects");
    set_int(L, "exp", c.exp);
    set_int(L, "exp_next", c.level >= 99 ? 0 : 1000 - c.exp); // (1000 a level: common.cpp CheckLevelUp)
    lua_createtable(L, 5, 0);
    for (int k = 0; k < 5; k++) {
        lua_createtable(L, 0, 2);
        set_str(L, "slot", kSlots[k]);
        int ca = k == 0 ? c.job : k + 5; // (weapons by class: the category is the class)
        imoq_ui_item_info ii;
        if (c.equip[k] >= 0 && ca >= 0 && imoq_ui_item_info_get(ca, c.equip[k], &ii)) {
            lua_createtable(L, 0, 3);
            set_int(L, "category", ca);
            set_int(L, "id", c.equip[k]);
            set_str(L, "name", ii.name);
            lua_setfield(L, -2, "item");
        }
        lua_rawseti(L, -2, k + 1);
    }
    lua_setfield(L, -2, "equipment");
    lua_newtable(L);
    for (int k = 0, n = 0; k < 20; k++) {
        imoq_ui_skill_info si;
        if (c.skills[k] > 0 && imoq_ui_skill_info_get(c.skills[k], &si)) {
            lua_createtable(L, 0, 5);
            set_int(L, "id", c.skills[k]);
            set_int(L, "acquired", c.skill_acquired[k]);
            set_str(L, "name", si.name);
            set_int(L, "sp_cost", si.cost);
            set_str(L, "kind", skill_kind(c.skills[k], si.type));
            set_bool(L, "usable", (c.skills_usable >> k) & 1);
            lua_rawseti(L, -2, ++n);
        }
    }
    lua_setfield(L, -2, "skills");
}

// character.portrait: the face panel's picture for a party member (menu.cpp: menuFaceCcsList; the
// panel draws its 96x96 corner of the 128x128 texture), or nothing. While the party's heads are drawn
// (port/game/heads.cpp, the Vulkan renderer: request 52), its head as its model shows it, in its own
// colours: file "@head", the slot's part of the heads picture (u0..v1), rendered = true, and the
// face panel's picture as portrait.face.
void push_face(lua_State* L, int face)
{
    char tex[16];
    if (face >= 100) { // (a mod body's own, laid out the same)
        std::snprintf(tex, sizeof tex, face >= 1000 ? "p%d" : "%d", face >= 1000 ? face - 1000 : face - 100); // (p: another player's)
        set_str(L, "file", "@portrait");
    }
    else {
        std::snprintf(tex, sizeof tex, "TEX_xwin_f%02d", face);
        set_str(L, "file", "menu/XWIN_F00.CCS");
    }
    set_str(L, "texture", tex);
    set_num(L, "u0", 0.0);
    set_num(L, "v0", 0.0);
    set_num(L, "u1", 0.75);
    set_num(L, "v1", 0.75);
}

void push_portrait(lua_State* L, int face, int head)
{
    if (face < 0 || (face > 21 && face < 100)) { // (TEX_xwin_f00 to f21, then mod bodies' own)
        return;
    }
    lua_createtable(L, 0, 8);
    if (head >= 0 && head < 4 && overlay::head_ready(head)) {
        char slot[4];
        std::snprintf(slot, sizeof slot, "%d", head);
        set_str(L, "file", "@head");
        set_str(L, "texture", slot);
        set_num(L, "u0", head / 4.0);
        set_num(L, "v0", 0.0);
        set_num(L, "u1", (head + 1) / 4.0);
        set_num(L, "v1", 1.0);
        set_bool(L, "rendered", true);
        lua_createtable(L, 0, 6);
        push_face(L, face);
        lua_setfield(L, -2, "face");
    }
    else {
        overlay::want_heads(); // (the heads drawn until this one's is ready; after that only while a mod draws "@head")
        push_face(L, face);
        set_bool(L, "rendered", false);
    }
    lua_setfield(L, -2, "portrait");
}

// A character: { name, id, type, level, job, job_name, hp, hp_max, sp, sp_max, gold, pos, facing,
// distance, conditions = { poison = time left, ... only those on }, speed_value, targeted }.
void push_char(lua_State* L, const imoq_ui_char& c)
{
    lua_createtable(L, 0, 18);
    set_str(L, "name", c.name);
    set_int(L, "id", c.id);
    set_int(L, "key", c.key);
    set_int(L, "type", c.type);
    set_int(L, "level", c.level);
    set_int(L, "hp", c.hp);
    set_int(L, "hp_max", c.hp_max);
    set_int(L, "sp", c.sp);
    set_int(L, "sp_max", c.sp_max);
    if (c.job >= 0 && c.job < 6) {
        set_int(L, "job", c.job);
        set_str(L, "job_name", kJobs[c.job]);
    }
    if (c.gold) {
        set_int(L, "gold", c.gold);
    }
    push_vec(L, c.pos);
    lua_setfield(L, -2, "pos");
    set_num(L, "facing", std::atan2(c.dir[1], c.dir[0])); // (radians, on the ground plane: z is up)
    set_num(L, "distance", c.distance);
    lua_createtable(L, 0, 4);
    for (int k = 0; k < IMOQ_UI_CONDITIONS; k++) {
        if (c.cond[k] != 0) {
            set_int(L, kConditions[k], c.cond[k]);
        }
    }
    lua_setfield(L, -2, "conditions");
    lua_createtable(L, 0, 4); // conditions_total: each one's length as it was applied
    for (int k = 0; k < IMOQ_UI_CONDITIONS; k++) {
        if (c.cond[k] != 0 && c.cond_total[k] > 0) {
            set_int(L, kConditions[k], c.cond_total[k]);
        }
    }
    lua_setfield(L, -2, "conditions_total");
    // stat_changes (request 54): the raises and lowerings on now, { { stat, index, amount, time,
    // total } } in stats' order; amount in the status page's points (the game's units / 10).
    lua_newtable(L);
    for (int k = 0, n = 0; k < 16; k++) {
        if (c.stat_change[k] && c.stat_time[k] > 0) {
            lua_createtable(L, 0, 5);
            set_str(L, "stat", kStats[k]);
            set_int(L, "index", k + 1);
            set_num(L, "amount", c.stat_change[k] / 10.0);
            set_int(L, "time", c.stat_time[k]);
            set_int(L, "total", c.stat_total[k] > 0 ? c.stat_total[k] : c.stat_time[k]);
            lua_rawseti(L, -2, ++n);
        }
    }
    lua_setfield(L, -2, "stat_changes");
    set_num(L, "speed_value", c.speed_value);
    set_bool(L, "targeted", c.targeted != 0);
    set_bool(L, "dead", c.cond[0] != 0);
    push_portrait(L, c.face, c.head);
    if (c.protect_break > 0) { // enemies in Protect Break: the game's count left (300 when it begins)
        set_int(L, "protect_break", c.protect_break);
    }
    set_bool(L, "drainable", c.drainable != 0);
    if (c.acting_id > 0) { // character.acting: the skill it's using
        lua_createtable(L, 0, 4);
        set_int(L, "id", c.acting_id);
        set_str(L, "name", c.acting_name);
        set_str(L, "state", c.acting_state == 2 ? "acting" : "requested");
        if (c.acting_item) {
            set_bool(L, "item", true);
        }
        lua_setfield(L, -2, "acting");
    }
}

// game.actions: what Kite can use now without a menu (port/game/actions.cpp publishes it each frame:
// his skills and his items of the kinds used in a fight), for a mod's own hotbar. Test: a table.
const imoq_action_entry* g_test_actions = nullptr;
int g_test_actions_n = 0;

int action_entries(imoq_action_entry* out, int max, int* active)
{
    if (g_test_actions) {
        int n = g_test_actions_n < max ? g_test_actions_n : max;
        for (int i = 0; i < n; i++) {
            out[i] = g_test_actions[i];
        }
        *active = 1;
        return n;
    }
    return imoq_actions_entries(out, max, active);
}

void push_actions(lua_State* L)
{
    static imoq_action_entry entries[IMOQ_ACTIONS_MAX];
    int active = 0;
    int n = action_entries(entries, IMOQ_ACTIONS_MAX, &active);
    lua_createtable(L, 0, 2);
    set_bool(L, "active", active != 0); // (they work now: a field, no menu)
    lua_createtable(L, n, 0);
    for (int i = 0; i < n; i++) {
        const imoq_action_entry& e = entries[i];
        lua_createtable(L, 0, 7);
        set_str(L, "kind", e.kind == IMOQ_ACTION_SKILL ? "skill" : "item");
        set_int(L, "id", e.kind == IMOQ_ACTION_ITEM ? (e.id & 0xFFFF) : e.id);
        if (e.kind == IMOQ_ACTION_ITEM) {
            set_int(L, "category", (e.id >> 16) & 0xFFFF);
            set_int(L, "count", e.count);
        }
        else {
            set_int(L, "sp_cost", e.cost);
        }
        set_str(L, "name", e.name);
        set_bool(L, "usable", active && e.usable);
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "list");
    lua_setfield(L, -2, "actions");
}

} // namespace

// input.use_skill / use_item: whether Kite can use (kind, id) now (game.actions lists it usable).
bool action_usable(int kind, int id)
{
    static imoq_action_entry entries[IMOQ_ACTIONS_MAX];
    int active = 0;
    int n = action_entries(entries, IMOQ_ACTIONS_MAX, &active);
    for (int i = 0; i < n; i++) {
        if (entries[i].kind == kind && entries[i].id == id) {
            return active && entries[i].usable;
        }
    }
    return false;
}

void set_test_actions(const imoq_action_entry* e, int n)
{
    g_test_actions = e;
    g_test_actions_n = n;
}

namespace {
imoq_ui_state g_cam; // the snapshot's camera (world_set_state)
bool g_have_cam = false;
int g_map_kind = 0;  // ... and the minimap's (0: none)
float g_map[6] {};   // Kite's u, v and world x, y; the scale (u, v per world unit)

const char* const kMapKinds[4] = { "", "town", "field", "dungeon" };
const char* const kIconKinds[7] = { "", "portal", "object", "up", "down", "place", "dungeon" };

// game.map: the minimap the game draws now, in the picture's coordinates (0-1, as ui.map_image).
void push_map(lua_State* L, const imoq_ui_state& s)
{
    lua_createtable(L, 0, 4);
    set_str(L, "kind", kMapKinds[s.map_kind >= 1 && s.map_kind <= 3 ? s.map_kind : 0]);
    if (s.map_kind == 1) {
        set_int(L, "top", s.map_top);
    }
    lua_createtable(L, 0, 3);
    set_num(L, "u", s.map_kite_u);
    set_num(L, "v", s.map_kite_v);
    set_num(L, "facing", s.map_facing);
    lua_setfield(L, -2, "kite");
    lua_createtable(L, s.map_icon_count, 0);
    for (int i = 0; i < s.map_icon_count && i < IMOQ_UI_MAP_ICONS; i++) {
        const imoq_ui_map_icon& ic = s.map_icons[i];
        lua_createtable(L, 0, 6);
        set_str(L, "kind", kIconKinds[ic.kind >= 1 && ic.kind <= 6 ? ic.kind : 0]);
        set_num(L, "u", ic.u);
        set_num(L, "v", ic.v);
        if (ic.kind == IMOQ_MAP_PLACE) {
            set_int(L, "index", ic.index + 1);
        }
        if (ic.name[0]) {
            set_str(L, "name", ic.name);
        }
        if (ic.has_pos) {
            lua_createtable(L, 0, 2);
            set_num(L, "x", ic.pos[0]);
            set_num(L, "y", ic.pos[1]);
            lua_setfield(L, -2, "pos");
        }
        if (ic.kind == IMOQ_MAP_PORTAL) {
            set_bool(L, "used", ic.faded != 0);
        }
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "icons");
    if (s.map_kind == 3) {
        lua_createtable(L, s.map_room_count, 0);
        for (int i = 0; i < s.map_room_count && i < 15; i++) {
            lua_createtable(L, 0, 2);
            set_num(L, "x", s.map_rooms[i][0]);
            set_num(L, "y", s.map_rooms[i][1]);
            lua_rawseti(L, -2, i + 1);
        }
        lua_setfield(L, -2, "explored");
    }
}

// game.map_to_picture(x, y [, z]): where a point of the world (x, y as character.pos's) is on the
// minimap's picture (u, v: 0-1 across it; outside it when off the map), or nil with no map.
int l_map_to_picture(lua_State* L)
{
    float x = static_cast<float>(luaL_checknumber(L, 1)), y = static_cast<float>(luaL_checknumber(L, 2));
    if (!g_map_kind) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, g_map[0] + (x - g_map[2]) * g_map[4]);
    lua_pushnumber(L, g_map[1] + (y - g_map[3]) * g_map[5]);
    return 2;
}
} // namespace

void world_set_state(const imoq_ui_state* s)
{
    g_map_kind = s && s->valid ? s->map_kind : 0;
    if (g_map_kind) {
        g_map[0] = s->map_kite_u;
        g_map[1] = s->map_kite_v;
        g_map[2] = s->map_kite_pos[0];
        g_map[3] = s->map_kite_pos[1];
        g_map[4] = s->map_scale_u;
        g_map[5] = s->map_scale_v;
    }
    g_have_cam = s && s->valid && s->have_camera;
    if (g_have_cam) {
        std::memcpy(g_cam.world_screen, s->world_screen, sizeof g_cam.world_screen);
        g_cam.screen_w = s->screen_w;
        g_cam.screen_h = s->screen_h;
    }
}

// ui.world_to_screen(x, y, z): where a point of the world (character.pos's) is in the window's
// pixels (sx, sy; off the picture too, to point towards it), and whether it's in front of the
// camera. As the game places its tags (gamectrl.cpp ccCalcTagPos: the view's world_screen, its
// screen of screen_w x screen_h), on the picture (game.screen).
// (and game.npcs' x, y: false with no camera; on_picture: in front and on the picture)
// The picture's rectangle in the window (or the whole display), asked of the window once a frame:
// ui.world_to_screen may be called hundreds of times a frame.
static void picture_rect_this_frame(float* x, float* y, float* w, float* h)
{
    static int frame = -1;
    static float r[4];
    if (frame != ImGui::GetFrameCount()) {
        frame = ImGui::GetFrameCount();
        r[0] = r[1] = 0;
        if (!picture_window_rect(&r[0], &r[1], &r[2], &r[3])) {
            ImVec2 d = ImGui::GetIO().DisplaySize;
            r[0] = r[1] = 0;
            r[2] = d.x;
            r[3] = d.y;
        }
    }
    *x = r[0], *y = r[1], *w = r[2], *h = r[3];
}

bool world_to_window(float wx, float wy, float wz, float* sx, float* sy, bool* in_front, bool* on_picture)
{
    float p[4] = { wx, wy, wz, 1.0f };
    if (!g_have_cam || g_cam.screen_w <= 0 || g_cam.screen_h <= 0) {
        return false;
    }
    const float* m = g_cam.world_screen; // (column-major: m[col * 4 + row], as libvu0's apply)
    float v[4];
    for (int i = 0; i < 4; i++) {
        v[i] = m[0 * 4 + i] * p[0] + m[1 * 4 + i] * p[1] + m[2 * 4 + i] * p[2] + m[3 * 4 + i] * p[3];
    }
    if (v[3] == 0.0f) {
        return false;
    }
    float x = v[0] / v[3] - 1792.0f, y = v[1] / v[3] - 1824.0f, z = v[2] / v[3]; // (the GS's offsets, as ccCalcTagPos takes off)
    float rx = 0, ry = 0, rw = 0, rh = 0;
    picture_rect_this_frame(&rx, &ry, &rw, &rh);
    *sx = rx + x / g_cam.screen_w * rw;
    *sy = ry + y / g_cam.screen_h * rh;
    *in_front = v[3] > 0.0f && z > 0.0f && z * 16.0f < 268435455.0f;
    if (on_picture) {
        *on_picture = *in_front && *sx >= rx && *sx <= rx + rw && *sy >= ry && *sy <= ry + rh;
    }
    return true;
}

int l_world_to_screen(lua_State* L)
{
    float sx, sy;
    bool front;
    if (!world_to_window(static_cast<float>(luaL_checknumber(L, 1)), static_cast<float>(luaL_checknumber(L, 2)), static_cast<float>(luaL_checknumber(L, 3)), &sx, &sy, &front, nullptr)) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, sx);
    lua_pushnumber(L, sy);
    lua_pushboolean(L, front);
    return 3;
}

void push_place(lua_State* L, const imoq_ui_state& s)
{
    static const char* kinds[] = { "town", "field", "dungeon" };
    lua_createtable(L, 0, 10);
    set_str(L, "kind", s.area >= 0 && s.area <= 2 ? kinds[s.area] : "none");
    set_int(L, "area", s.area);
    set_int(L, "server", s.server);
    set_int(L, "town", s.town);
    set_int(L, "field", s.field);
    set_int(L, "dungeon", s.dungeon);
    set_int(L, "floor", s.floor);
    set_int(L, "block", s.block);
    set_int(L, "level", s.area_level);
}

// game.restart() / game.quit() (issue #12): ask the player, in the overlay's own question, to restart
// the game from its start or quit it; only on the player's click. true when it asked.
int l_restart(lua_State* L)
{
    bool ok = may_act_menu(mod_of(L));
    if (ok) {
        overlay::ask_restart();
    }
    lua_pushboolean(L, ok);
    return 1;
}

int l_quit(lua_State* L)
{
    bool ok = may_act_menu(mod_of(L));
    if (ok) {
        overlay::ask_quit();
    }
    lua_pushboolean(L, ok);
    return 1;
}

#ifdef IMOQ_UI_PLAYERS
const char* const kLootChoices[4] = { "", "need", "greed", "pass" };

// --loot-native: the game asks in its party menu (menu.current's "loot_roll"), so game.loot is empty.
bool loot_native()
{
    static const char* e = std::getenv("IMOQ_LOOT_NATIVE");
    return e && *e && *e != '0';
}

// game.loot_choose(roll, choice): this player's choice in an open loot roll (game.loot's roll), choice
// "need", "greed" or "pass" (or 1-3); false if the roll isn't open or already chosen, or the mod
// may not act now (as menu.choose).
int l_loot_choose(lua_State* L)
{
    int id = static_cast<int>(luaL_checkinteger(L, 1));
    int choice = 0;
    if (lua_type(L, 2) == LUA_TNUMBER) {
        choice = static_cast<int>(lua_tointeger(L, 2));
    }
    else {
        const char* c = luaL_checkstring(L, 2);
        for (int k = 1; k <= 3; k++) {
            if (std::strcmp(c, kLootChoices[k]) == 0) {
                choice = k;
            }
        }
    }
    if (choice < 1 || choice > 3) {
        return luaL_argerror(L, 2, "\"need\", \"greed\" or \"pass\"");
    }
    bool open = false;
    if (online::started() && !loot_native()) {
        for (const online::LootOffer& o : online::loot_offers()) {
            open = open || (o.id == id && !o.chosen && !o.decided);
        }
    }
    bool ok = open && may_act_menu(mod_of(L));
    if (ok) {
        online::loot_choose(id, choice);
    }
    lua_pushboolean(L, ok);
    return 1;
}

// game.loot_auto([choice]) --> the setting (request 66): "need", "greed" or "pass" (or 1-3) answers
// each new loot roll with that choice as it opens, as the player's click on it would; nil turns it
// off. A standing setting, no click needed (as hud.hide); a reload clears it. With no argument, only
// the setting. Several mods with one: the first in the load order's counts.
int l_loot_auto(lua_State* L)
{
    Mod& m = mod_of(L);
    if (lua_gettop(L) >= 1) {
        int choice = 0;
        if (lua_type(L, 1) == LUA_TNUMBER) {
            choice = static_cast<int>(lua_tointeger(L, 1));
        }
        else if (!lua_isnil(L, 1)) {
            const char* c = luaL_checkstring(L, 1);
            for (int k = 1; k <= 3; k++) {
                if (std::strcmp(c, kLootChoices[k]) == 0) {
                    choice = k;
                }
            }
            if (!choice) {
                return luaL_argerror(L, 1, "\"need\", \"greed\", \"pass\" or nil");
            }
        }
        if (choice < 0 || choice > 3) {
            return luaL_argerror(L, 1, "\"need\", \"greed\", \"pass\" or nil");
        }
        m.loot_auto = choice;
    }
    if (m.loot_auto) {
        lua_pushstring(L, kLootChoices[m.loot_auto]);
    }
    else {
        lua_pushnil(L);
    }
    return 1;
}

// game.channel_request(n): asks an mmo server to move this player (and the party, from its leader) to
// channel n of this town, "any" for any with room or "new" for a new one; outside a town it's the
// wish for the next. False when not on an mmo server or the mod may not act now (as menu.choose).
// The server's answer comes as game.channels' change (or a line in the chat log).
int l_channel_request(lua_State* L)
{
    int n = 0;
    online::Channels c = online::channels();
    if (lua_type(L, 1) == LUA_TNUMBER) {
        n = static_cast<int>(lua_tointeger(L, 1));
        if (n < 1 || n > 254) {
            return luaL_argerror(L, 1, "a channel from 1, \"any\" or \"new\"");
        }
    }
    else {
        const char* w = luaL_checkstring(L, 1);
        if (std::strcmp(w, "any") == 0) {
            n = 0;
        }
        else if (std::strcmp(w, "new") == 0) {
            n = static_cast<int>(c.players.size()) + 1;
        }
        else {
            return luaL_argerror(L, 1, "a channel from 1, \"any\" or \"new\"");
        }
    }
    bool ok = online::started() && c.known && may_act_menu(mod_of(L)) && online::request_channel(n);
    lua_pushboolean(L, ok);
    return 1;
}
#endif

// The game table's lists, built when a mod first reads them in a frame (lazy_index): rebuilding
// every list for every mod every frame was a quarter of a HUD mod's frame, read or not. Each
// builder sets its fields on the table at the top of the stack.
namespace lazy {

const imoq_ui_state* g_state = nullptr; // the newest snapshot (frame()'s static copy)
const char kMeta = 0;                   // registry key: the game tables' metatable

void build_map(lua_State* L, const imoq_ui_state& s)
{
    if (s.map_kind) {
        push_map(L, s);
        lua_setfield(L, -2, "map");
    }
}

void build_party(lua_State* L, const imoq_ui_state& s)
{
    lua_createtable(L, IMOQ_UI_PARTY, 0);
    const int heal_target = imoq_target_party_index();
    int n = 0;
    for (int i = 0; i < IMOQ_UI_PARTY; i++) {
        if (s.party[i].present) {
            push_char(L, s.party[i]);
            set_bool(L, "heal_target", i == heal_target);
            if (s.party[i].job >= 0) { // (the cast's: the status page's data)
                push_party_menu(L, s.party[i]);
            }
            lua_rawseti(L, -2, ++n);
        }
    }
    if (n > 0) {
        lua_rawgeti(L, -1, 1);
        // Kite's infection from Data Drain (saveData->erosion), its limit, and the level the
        // drain panel warns at (60, 80: menu.cpp).
        set_int(L, "infection", s.erosion);
        set_int(L, "infection_max", 100);
        set_str(L, "infection_level", s.erosion >= 80 ? "danger" : s.erosion >= 60 ? "warning" : "safe");
        lua_setfield(L, -3, "player");
    }
    lua_setfield(L, -2, "party");
}

void build_enemies(lua_State* L, const imoq_ui_state& s)
{
    lua_createtable(L, s.enemy_count, 0);
    for (int i = 0; i < s.enemy_count && i < IMOQ_UI_ENEMIES; i++) {
        push_char(L, s.enemies[i]);
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "enemies");
}

#ifdef IMOQ_UI_PLAYERS
// The other players in the session (request 60), as their games last said: imoq_presence_remotes
// (port/net/online.cpp), with the party from online::party().
struct Players {
    imoq_remote r[IMOQ_MAX_REMOTES];
    int n = 0;
    online::Party party;
    Players()
    {
        if (online::status().active) {
            n = imoq_presence_remotes(r, IMOQ_MAX_REMOTES);
            party = online::party();
        }
    }
    const imoq_remote* by_peer(int peer) const
    {
        for (int i = 0; i < n; i++) {
            if (r[i].has_info && r[i].peer == peer) {
                return &r[i];
            }
        }
        return nullptr;
    }
    const imoq_remote* by_name(const char* name) const
    {
        for (int i = 0; i < n; i++) {
            if (r[i].has_info && std::strcmp(r[i].name, name) == 0) {
                return &r[i];
            }
        }
        return nullptr;
    }
    bool in_party(int peer) const
    {
        for (int m : party.members) {
            if (m == peer) {
                return party.in;
            }
        }
        return false;
    }
};

// A player's level, class, HP and SP and party, into the table on top.
void set_player_fields(lua_State* L, const Players& p, const imoq_remote& r)
{
    set_int(L, "peer", r.peer);
    if (r.staff) {
        set_str(L, "staff", staff_name(r.staff));
    }
    set_int(L, "level", r.level);
    set_int(L, "job", r.job);
    set_str(L, "job_name", r.job >= 0 && r.job < 6 ? kJobs[r.job] : "");
    set_int(L, "hp_max", r.maxhp);
    set_int(L, "sp_max", r.maxsp);
    if (r.has_state) {
        set_int(L, "hp", r.state.hp);
        set_int(L, "sp", r.state.sp);
    }
    set_bool(L, "in_party", p.in_party(r.peer));
    set_bool(L, "leader", p.party.in && p.party.leader == r.peer);
}

void build_players(lua_State* L, const imoq_ui_state&)
{
    // game.players: { peer, name, level, job, job_name, hp, hp_max, sp, sp_max, in_party, leader,
    // area, floor, block }, each other player in the session (those whose game hasn't said who
    // they are yet left out).
    Players p;
    lua_createtable(L, p.n, 0);
    int k = 0;
    for (int i = 0; i < p.n; i++) {
        const imoq_remote& r = p.r[i];
        if (!r.has_info) {
            continue;
        }
        lua_createtable(L, 0, 14);
        set_str(L, "name", r.name);
        set_player_fields(L, p, r);
        if (r.has_state) {
            static const char* const kAreas[3] = { "town", "field", "dungeon" };
            set_str(L, "area", r.state.area >= 0 && r.state.area < 3 ? kAreas[r.state.area] : "away");
            if (r.state.area == 2) {
                set_int(L, "floor", r.state.floor);
                set_int(L, "block", r.state.block);
            }
        }
        lua_rawseti(L, -2, ++k);
    }
    lua_setfield(L, -2, "players");
}

void build_loot(lua_State* L, const imoq_ui_state&)
{
    // game.loot (request 62): the open Need/Greed rolls, oldest first, then their results for a few
    // seconds: { roll, category, id, name, seconds_left, chosen, choice, decided, winner,
    // winner_name, won, result, players = { { peer, name, you, choice, roll, winner } } }.
    std::vector<online::LootOffer> offers;
    if (online::started() && !loot_native()) {
        offers = online::loot_offers();
    }
    lua_createtable(L, static_cast<int>(offers.size()), 0);
    int k = 0;
    for (const online::LootOffer& o : offers) {
        lua_createtable(L, 0, 14);
        set_int(L, "roll", o.id);
        set_int(L, "category", o.item >> 16);
        set_int(L, "id", o.item & 0xFFFF);
        set_str(L, "name", o.name.c_str());
        set_bool(L, "chosen", o.chosen);
        if (o.chosen && o.choice >= 1 && o.choice <= 3) {
            set_str(L, "choice", kLootChoices[o.choice]);
        }
        set_bool(L, "decided", o.decided);
        if (o.decided) {
            set_str(L, "result", o.result.c_str());
            if (o.winner >= 0) {
                set_int(L, "winner", o.winner);
            }
        }
        else {
            set_int(L, "seconds_left", o.seconds_left);
        }
        bool won = false;
        lua_createtable(L, static_cast<int>(o.picks.size()), 0);
        int j = 0;
        for (const online::LootPick& p : o.picks) {
            lua_createtable(L, 0, 5);
            set_int(L, "peer", p.peer);
            set_str(L, "name", p.name.c_str());
            set_bool(L, "you", p.you);
            if (p.choice >= 1 && p.choice <= 3) {
                set_str(L, "choice", kLootChoices[p.choice]);
            }
            if (p.roll > 0) {
                set_int(L, "roll", p.roll);
            }
            if (o.decided && o.winner >= 0 && p.peer == o.winner) { // (-2, out of view, may be several)
                set_bool(L, "winner", true);
                won = p.you;
            }
            lua_rawseti(L, -2, ++j);
        }
        lua_setfield(L, -2, "players");
        if (o.decided && o.winner == -2) { // someone out of view (an mmo server's)
            set_str(L, "winner_name", TR("ui_mods.someone", "Someone"));
        }
        else if (o.decided && o.winner >= 0) {
            for (const online::LootPick& p : o.picks) {
                if (p.peer == o.winner) {
                    set_str(L, "winner_name", p.name.c_str());
                }
            }
        }
        set_bool(L, "won", won);
        lua_rawseti(L, -2, ++k);
    }
    lua_setfield(L, -2, "loot");
}

void build_channels(lua_State* L, const imoq_ui_state&)
{
    // game.channels: an mmo server's town channels, nil elsewhere: { town, channel, total, cap,
    // list = { { channel, players, full, here } } }; town and channel nil outside a town, total the
    // players on the server ("N online").
    online::Channels c = online::channels();
    if (!online::started() || !c.known) {
        lua_pushnil(L);
        lua_setfield(L, -2, "channels");
        return;
    }
    lua_createtable(L, 0, 5);
    if (c.town >= 0 && c.channel > 0) {
        set_int(L, "town", c.town);
        set_int(L, "channel", c.channel);
    }
    set_int(L, "total", c.total);
    set_int(L, "cap", c.cap);
    lua_createtable(L, static_cast<int>(c.players.size()), 0);
    for (size_t i = 0; i < c.players.size(); i++) {
        lua_createtable(L, 0, 4);
        set_int(L, "channel", static_cast<int>(i) + 1);
        set_int(L, "players", c.players[i]);
        set_bool(L, "full", c.cap > 0 && c.players[i] >= c.cap);
        set_bool(L, "here", c.channel == static_cast<int>(i) + 1);
        lua_rawseti(L, -2, static_cast<int>(i) + 1);
    }
    lua_setfield(L, -2, "list");
    lua_setfield(L, -2, "channels");
}
#endif

void build_npcs(lua_State* L, const imoq_ui_state& s)
{
    // game.npcs (request 56): the people here, nearest first, with where their heads are on the
    // window (as the game raises speech bubbles: 0.9 of the height).
    static const char* const kNpcKinds[8] = { "cast", "player", "npc", "merchant", "elf_shop", "save_keeper", "breeder", "spring" };
#ifdef IMOQ_UI_PLAYERS
    Players players; // (a player's level, class, HP and SP: request 60)
#endif
    lua_createtable(L, s.npc_count, 0);
    for (int i = 0; i < s.npc_count && i < IMOQ_UI_NPCS; i++) {
        const auto& n = s.npcs[i];
        lua_createtable(L, 0, 12);
#ifdef IMOQ_UI_PLAYERS
        if (n.kind == 1) {
            // (another player's avatar by its peer; the town's own player characters by name)
            if (const imoq_remote* r = n.peer >= 0 ? players.by_peer(n.peer) : players.by_name(n.name)) {
                set_player_fields(L, players, *r);
            }
        }
#endif
        set_int(L, "key", static_cast<lua_Integer>(n.key));
        set_str(L, "name", n.name);
        set_int(L, "type", n.type);
        set_str(L, "kind", n.kind >= 0 && n.kind < 8 ? kNpcKinds[n.kind] : "npc");
        set_bool(L, "targeted", n.targeted != 0);
        set_num(L, "distance", n.distance);
        set_num(L, "height", n.height);
        push_vec(L, n.pos);
        lua_setfield(L, -2, "pos");
        float sx, sy;
        bool front, on;
        if (world_to_window(n.pos[0], n.pos[1], n.pos[2] + 0.9f * n.height, &sx, &sy, &front, &on)) {
            set_num(L, "x", sx);
            set_num(L, "y", sy);
            set_bool(L, "on_screen", on);
        }
        else {
            set_bool(L, "on_screen", false);
        }
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "npcs");
}

void build_items(lua_State* L, const imoq_ui_state& s)
{
    Push_Items(L, s.items, std::min<int>(s.item_count, IMOQ_UI_ITEMS), true);
}

void build_key_items(lua_State* L, const imoq_ui_state& s)
{
    push_key_items_options(L, s);
}

void build_members(lua_State* L, const imoq_ui_state& s)
{
    lua_createtable(L, s.member_count, 0); // game.members: the Member Address list (request 27)
    for (int i = 0; i < s.member_count && i < IMOQ_UI_MEMBERS; i++) {
        lua_createtable(L, 0, 7);
        set_int(L, "id", s.members[i].id);
        set_str(L, "name", s.members[i].name);
        if (s.members[i].job >= 0 && s.members[i].job < 6) {
            set_int(L, "job", s.members[i].job);
            set_str(L, "job_name", kJobs[s.members[i].job]);
        }
        set_int(L, "level", s.members[i].level);
        set_bool(L, "in_party", s.members[i].in_party != 0);
        set_bool(L, "available", s.members[i].available != 0);
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "members");
}

// game.quests (port/game/quests.cpp): the open ones, the story's first, and the finished ones in
// .done. Worked out by the game only while a mod reads it: empty at the first read.
void push_quest(lua_State* L, int id, int side, int volume, const char* title)
{
    lua_createtable(L, 0, 5);
    set_int(L, "id", id);
    set_str(L, "kind", side ? "side" : "story");
    set_int(L, "volume", volume);
    if (title[0]) {
        set_str(L, "title", title);
    }
}

void build_quests(lua_State* L, const imoq_ui_state&)
{
    static const char* const kTaskKinds[] = { "mail", "board", "news", "desktop", "login", "town", "field", "dungeon", "search", "talk", "gate", "party", "item", "fight" };
    static const char* const kServers[] = { "Delta", "Theta", "Lambda", "Sigma", "Omega" };
    static imoq_ui_quests q; // (one thread: the overlay's)
    if (!imoq_ui_quests_get(&q)) {
        q.open_count = q.done_count = 0;
    }
    lua_createtable(L, q.open_count, 1);
    for (int i = 0; i < q.open_count; i++) {
        const imoq_ui_quest& o = q.open[i];
        push_quest(L, o.id, o.side, o.volume, o.title);
        lua_createtable(L, o.task_count, 0);
        for (int k = 0; k < o.task_count; k++) {
            const imoq_ui_quest_task& t = o.tasks[k];
            lua_createtable(L, 0, 8);
            set_str(L, "kind", kTaskKinds[t.kind]);
            set_str(L, "text", t.text);
            set_bool(L, "done", t.done != 0);
            if (t.name[0]) {
                set_str(L, "name", t.name);
            }
            if (t.from[0]) {
                set_str(L, "from", t.from);
            }
            if (t.id >= 0) {
                set_int(L, "id", t.id);
            }
            if (t.count > 0) {
                set_int(L, "count", t.count);
            }
            if (t.server >= 0 && t.server < 5) {
                set_int(L, "server", t.server);
                set_str(L, "server_name", kServers[t.server]);
            }
            if (t.words[0][0]) {
                lua_createtable(L, 3, 0);
                for (int w = 0; w < 3; w++) {
                    lua_pushstring(L, t.words[w]);
                    lua_rawseti(L, -2, w + 1);
                }
                lua_setfield(L, -2, "words");
            }
            lua_rawseti(L, -2, k + 1);
        }
        lua_setfield(L, -2, "tasks");
        lua_rawseti(L, -2, i + 1);
    }
    lua_createtable(L, q.done_count, 0);
    for (int i = 0; i < q.done_count; i++) {
        push_quest(L, q.done[i].id, q.done[i].side, q.done[i].volume, q.done[i].title);
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "done");
    lua_setfield(L, -2, "quests");
}

// game.town_traders (port/game/ui_state.cpp traders_poll): empty outside a town, and at the first read.
void build_town_traders(lua_State* L, const imoq_ui_state&)
{
    static imoq_ui_traders t; // (one thread: the overlay's)
    if (!imoq_ui_traders_get(&t)) {
        t.count = 0;
    }
    lua_createtable(L, t.count, 0);
    for (int i = 0; i < t.count; i++) {
        const imoq_ui_trader& o = t.list[i];
        lua_createtable(L, 0, 8);
        set_int(L, "id", o.id);
        set_str(L, "name", o.name);
        set_bool(L, "in_view", o.in_view != 0);
        set_bool(L, "fixed", o.fixed != 0);
        if (o.key) {
            set_int(L, "key", o.key);
            set_num(L, "distance", o.distance);
            lua_createtable(L, 0, 3);
            set_num(L, "x", o.pos[0]);
            set_num(L, "y", o.pos[1]);
            set_num(L, "z", o.pos[2]);
            lua_setfield(L, -2, "pos");
        }
        lua_createtable(L, o.offer_count, 0);
        for (int k = 0; k < o.offer_count; k++) {
            const auto& f = o.offers[k];
            lua_createtable(L, 0, 6);
            set_str(L, "name", f.name);
            set_int(L, "category", f.category);
            set_int(L, "id", f.id);
            set_int(L, "count", f.count);
            set_bool(L, "affordable", f.affordable != 0);
            if (o.fixed) {
                lua_createtable(L, 3, 0);
                int w = 0;
                for (int n = 0; n < 3; n++) {
                    if (f.need_category[n] >= 0) {
                        lua_createtable(L, 0, 4);
                        set_str(L, "name", f.need_name[n]);
                        set_int(L, "category", f.need_category[n]);
                        set_int(L, "id", f.need_id[n]);
                        set_int(L, "count", f.need_count[n]);
                        lua_rawseti(L, -2, ++w);
                    }
                }
                lua_setfield(L, -2, "wants");
            }
            else {
                set_int(L, "worth", f.worth);
            }
            lua_rawseti(L, -2, k + 1);
        }
        lua_setfield(L, -2, "offers");
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "town_traders");
}

void build_shop_gate(lua_State* L, const imoq_ui_state& s)
{
    push_shop_gate(L, s);
}

void build_actions(lua_State* L, const imoq_ui_state&)
{
    push_actions(L);
}

struct Section {
    const char* field;
    void (*build)(lua_State*, const imoq_ui_state&);
};
const Section kSections[] = {
    { "party", build_party },
    { "player", build_party },
    { "enemies", build_enemies },
    { "npcs", build_npcs },
    { "items", build_items },
    { "key_items", build_key_items },
    { "options", build_key_items },
    { "area_info", build_key_items },
    { "members", build_members },
    { "quests", build_quests },
    { "town_traders", build_town_traders },
    { "shop", build_shop_gate },
    { "gate", build_shop_gate },
    { "map", build_map },
    { "actions", build_actions },
#ifdef IMOQ_UI_PLAYERS
    { "players", build_players },
    { "loot", build_loot },
    { "channels", build_channels },
#endif
};

// __index of a game table: a list not built yet is built now, from the newest snapshot (a table
// a mod kept from an earlier frame gets that frame's lists if it read them then, else the newest).
int index(lua_State* L)
{
    const char* k = lua_type(L, 2) == LUA_TSTRING ? lua_tostring(L, 2) : nullptr;
    if (!k || !g_state) {
        return 0;
    }
    for (const Section& sec : kSections) {
        if (std::strcmp(sec.field, k) == 0) {
            lua_pushvalue(L, 1);
            sec.build(L, *g_state);
            lua_pop(L, 1);
            lua_pushvalue(L, 2);
            lua_rawget(L, 1);
            return 1;
        }
    }
    return 0;
}

// Gives the game table at the top its lists on demand, from s.
void install(lua_State* L, const imoq_ui_state* s)
{
    g_state = s;
    lua_rawgetp(L, LUA_REGISTRYINDEX, &kMeta);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_createtable(L, 0, 1);
        lua_pushcfunction(L, index);
        lua_setfield(L, -2, "__index");
        lua_pushvalue(L, -1);
        lua_rawsetp(L, LUA_REGISTRYINDEX, &kMeta);
    }
    lua_setmetatable(L, -2);
}

} // namespace lazy

void set_game_table(lua_State* L, const imoq_ui_state* s)
{
    lua_createtable(L, 0, 12);
    set_bool(L, "valid", s && s->valid);
    lua_pushcfunction(L, l_skill_info);
    lua_setfield(L, -2, "skill_info");
    lua_pushcfunction(L, l_item_info);
    lua_setfield(L, -2, "item_info");
    lua_pushcfunction(L, l_map_to_picture);
    lua_setfield(L, -2, "map_to_picture");
    lua_pushcfunction(L, l_gate_status);
    lua_setfield(L, -2, "gate_status");
    lua_pushcfunction(L, l_gate_find);
    lua_setfield(L, -2, "gate_find");
    lua_pushcfunction(L, l_restart);
    lua_setfield(L, -2, "restart");
    lua_pushcfunction(L, l_quit);
    lua_setfield(L, -2, "quit");
#ifdef IMOQ_UI_PLAYERS
    lua_pushcfunction(L, l_loot_choose);
    lua_setfield(L, -2, "loot_choose");
    lua_pushcfunction(L, l_loot_auto);
    lua_setfield(L, -2, "loot_auto");
    lua_pushcfunction(L, l_channel_request);
    lua_setfield(L, -2, "channel_request");
#endif
    // game.screen: the picture's rectangle in the window's pixels (where ImGui draws), and the UI scale.
    lua_createtable(L, 0, 5);
    float x = 0, y = 0, w = 0, h = 0;
    picture_rect_this_frame(&x, &y, &w, &h);
    set_num(L, "x", x);
    set_num(L, "y", y);
    set_num(L, "w", w);
    set_num(L, "h", h);
    set_num(L, "scale", overlay::ui_scale());
    lua_setfield(L, -2, "screen");
    // game.mode: ccGame::status by name (mother.cpp's ccSetup*; 4 is the setup of a new game or a
    // log-in, before The World runs); game.cutscene: an event scene (the game's HUD off).
    static const char* const kModes[] = { "boot", "demo", "desktop", "title", "entering", "world", "game_over" };
    int st = s && s->valid ? s->status : 0;
    set_str(L, "mode", st >= 0 && st <= 6 ? kModes[st] : "boot");
    // A movie (the story's: Aura chased by Skeith; request 53) is a scene too. While one plays the
    // game's threads sleep and the state stays as it was before it, so the movie is asked here.
    const bool movie = ps2::movie_active();
    set_bool(L, "cutscene", movie || (s && s->valid && s->cutscene != 0));
    set_bool(L, "book", s && s->valid && s->book != 0); // (a Ryu Book's pages: the game draws them, and its own messages)
    set_bool(L, "hud_hidden", movie || (s && s->valid && s->hud_hidden != 0));
    if (s && s->valid && s->dialog_kind > 0 && s->dialog_kind <= 4) {
        // game.dialog: the message window, in the window's pixels (as game.screen). Narration
        // (request 44): words with no window, the box where their text is drawn (nil when nothing
        // was, as when a mod hides it).
        static const char* const kKinds[] = { "", "message", "notice", "choice", "narration" };
        lua_createtable(L, 0, 5);
        set_str(L, "kind", kKinds[s->dialog_kind]);
        if (s->dialog_box[2] > s->dialog_box[0]) {
            set_num(L, "x", x + s->dialog_box[0] * w);
            set_num(L, "y", y + s->dialog_box[1] * h);
            set_num(L, "w", (s->dialog_box[2] - s->dialog_box[0]) * w);
            set_num(L, "h", (s->dialog_box[3] - s->dialog_box[1]) * h);
        }
        // Its words (request 37): the text as typed so far and whole, the speaker (and their key when
        // they're in the party), a question's choices and cursor, whether it waits for OK.
        auto lines = [&](const char (*src)[160], const char* field) {
            lua_createtable(L, s->dialog_lines, 0);
            for (int i = 0; i < s->dialog_lines && i < 4; i++) {
                lua_pushstring(L, src[i]);
                lua_rawseti(L, -2, i + 1);
            }
            lua_setfield(L, -2, field);
        };
        lines(s->dialog_text, "text");
        lines(s->dialog_full, "full");
        if (s->dialog_speaker[0]) {
            set_str(L, "speaker", s->dialog_speaker);
            for (int i = 0; i < IMOQ_UI_PARTY; i++) {
                if (s->party[i].key && std::strcmp(s->party[i].name, s->dialog_speaker) == 0) {
                    set_int(L, "speaker_key", s->party[i].key);
                    break;
                }
            }
        }
        set_bool(L, "waiting", s->dialog_waiting != 0);
        set_num(L, "opacity", std::clamp(s->dialog_alpha / 128.0f, 0.0f, 1.0f));
        set_bool(L, "closing", s->dialog_closing != 0);
        if (s->dialog_choices > 0) {
            lua_createtable(L, s->dialog_choices, 0);
            for (int i = 0; i < s->dialog_choices && i < 2; i++) {
                lua_pushstring(L, s->dialog_choice[i]);
                lua_rawseti(L, -2, i + 1);
            }
            lua_setfield(L, -2, "choices");
            set_int(L, "selected", s->dialog_select + 1);
        }
        lua_setfield(L, -2, "dialog");
    }
    if (s && s->valid) {
        lazy::install(L, s);
        set_int(L, "frames", s->frames);
        set_int(L, "seq", s->seq);
        set_bool(L, "paused", s->paused != 0);
        push_place(L, *s);
        lua_setfield(L, -2, "place");
        lua_createtable(L, 0, 1);
        set_bool(L, "active", s->in_battle != 0);
        lua_setfield(L, -2, "battle");
        if (s->target.present) {
            imoq_ui_char t = s->target;
            for (int i = 0; i < IMOQ_UI_PARTY && t.face < 0; i++) { // (a party member targeted: their face)
                if (s->party[i].present && s->party[i].id == t.id && s->party[i].type == t.type && !strcmp(s->party[i].name, t.name)) {
                    t.face = s->party[i].face;
                    t.head = s->party[i].head;
                }
            }
            push_char(L, t);
            lua_setfield(L, -2, "target");
        }
        if (imoq_auto_attack_scene()) {
            // game.auto_attack (port/game/auto_attack.cpp): whether it's on, and whether it swings
            // this frame (a fight, Kite free, his target a live enemy in reach)
            lua_createtable(L, 0, 2);
            set_bool(L, "on", imoq_auto_attack_on() != 0);
            set_bool(L, "swinging", imoq_auto_attack_swinging() != 0);
            lua_setfield(L, -2, "auto_attack");
        }
        set_str(L, "language", s->language ? s->language : "english");
        if (s->new_mail[0]) {
            set_str(L, "new_mail", s->new_mail);
        }
        set_bool(L, "personal_ready", s->personal_ready != 0);
        if (s->storage_open) { // game.storage (request 36): while its menu is open
            lua_createtable(L, 0, 2);
            Push_Items(L, s->storage, std::min<int>(s->storage_count, IMOQ_UI_STORAGE), false);
            set_int(L, "capacity", IMOQ_UI_STORAGE);
            lua_setfield(L, -2, "storage");
        }
        lua_createtable(L, s->bubble_count, 0); // game.bubbles (request 39): the speech bubbles up now, oldest first
        for (int i = 0; i < s->bubble_count && i < 4; i++) {
            lua_createtable(L, 0, 4);
            set_int(L, "key", s->bubbles[i].key);
            set_str(L, "name", s->bubbles[i].name);
            set_str(L, "text", s->bubbles[i].text);
            set_num(L, "time", s->bubbles[i].frames_left / 60.0);
            if (s->bubbles[i].on_screen) { // (where the game draws it, in window pixels: as game.dialog)
                const float* b = s->bubbles[i].box;
                set_num(L, "x", x + b[0] * w);
                set_num(L, "y", y + b[1] * h);
                set_num(L, "w", (b[2] - b[0]) * w);
                set_num(L, "h", (b[3] - b[1]) * h);
            }
            lua_rawseti(L, -2, i + 1);
        }
        lua_setfield(L, -2, "bubbles");
        if (s->trade_stage) { // game.trade (request 36.4): while the trade's lists wait for a choice
            lua_createtable(L, 0, 6);
            set_str(L, "stage", s->trade_stage == 1 ? "choose" : "offer");
            lua_createtable(L, 0, 2);
            set_str(L, "name", s->trade_partner);
            set_int(L, "key", s->trade_partner_key);
            lua_setfield(L, -2, "partner");
            set_bool(L, "fixed", s->trade_fixed != 0);
            lua_createtable(L, s->trade_offer_count, 0);
            for (int i = 0; i < s->trade_offer_count && i < 16; i++) {
                const auto& o = s->trade_offers[i];
                lua_createtable(L, 0, 6);
                set_str(L, "name", o.name);
                set_int(L, "category", o.category);
                set_int(L, "id", o.id);
                set_int(L, "count", o.count);
                if (s->trade_fixed) {
                    lua_createtable(L, 3, 0);
                    int w = 0;
                    for (int k = 0; k < 3; k++) {
                        if (o.need_category[k] >= 0) {
                            lua_createtable(L, 0, 3);
                            set_int(L, "category", o.need_category[k]);
                            set_int(L, "id", o.need_id[k]);
                            set_int(L, "count", o.need_count[k]);
                            lua_rawseti(L, -2, ++w);
                        }
                    }
                    lua_setfield(L, -2, "wants");
                }
                else {
                    set_int(L, "worth", o.worth);
                }
                lua_rawseti(L, -2, i + 1);
            }
            lua_setfield(L, -2, "offers");
            lua_createtable(L, s->trade_value_count, 0); // (Kite's items, as game.items, with their worth to the partner)
            for (int i = 0; i < s->trade_value_count && i < 40; i++) {
                lua_createtable(L, 0, 4);
                set_int(L, "category", s->trade_values[i].category);
                set_int(L, "id", s->trade_values[i].id);
                set_int(L, "worth", s->trade_values[i].worth);
                for (int k = 0; k < s->item_count && k < IMOQ_UI_ITEMS; k++) {
                    if (s->items[k].category == s->trade_values[i].category && s->items[k].id == s->trade_values[i].id) {
                        set_str(L, "name", s->items[k].name);
                        set_int(L, "count", s->items[k].count);
                    }
                }
                lua_rawseti(L, -2, i + 1);
            }
            lua_setfield(L, -2, "items");
            lua_setfield(L, -2, "trade");
        }
        if (s->menu_type >= 75 && s->menu_type <= 85) { // game.tutorial (request 36.9): what its step waits for
            static const char* const kButtons[4] = { "personal", "chat", "action", "ok" };
            lua_createtable(L, 0, 4);
            set_str(L, "step", s->tutorial_step == 1 ? "press" : s->tutorial_step == 2 ? "choose" : "wait");
            if (s->tutorial_word) {
                set_int(L, "word", s->tutorial_word);
            }
            if (s->tutorial_step == 1) {
                set_str(L, "button", kButtons[s->tutorial_button >= 0 && s->tutorial_button < 4 ? s->tutorial_button : 3]);
            }
            if (s->tutorial_step == 2) {
                // (Kite's skill list, all pages as one in menu.options: the row in it, request 48)
                bool whole = (s->menu_type == 81 || s->menu_type == 83) && s->opt_want >= 0 && s->opt_want < s->opt_count;
                set_int(L, "row", (whole ? s->opt_want : s->tutorial_row) + 1);
                if (s->tutorial_page >= 0) {
                    set_int(L, "page", s->tutorial_page + 1);
                }
                if (whole) {
                    set_str(L, "label", s->opt_label[s->opt_want]);
                }
                else if (s->opt_count > s->tutorial_row && s->tutorial_page < 0) {
                    set_str(L, "label", s->opt_label[s->tutorial_row]);
                }
            }
            lua_setfield(L, -2, "tutorial");
        }
        if (s->grunty_open) { // game.grunty (request 36.5): the Grunty being fed, and the foods
            static const char* const kTraits[6] = { "size", "smell", "crooked", "cruel", "iq", "pure" };
            lua_createtable(L, 0, 5);
            set_str(L, "name", s->grunty_name);
            set_int(L, "key", s->grunty_key);
            set_int(L, "level", s->grunty_growth[0]);
            set_int(L, "eaten", s->grunty_growth[7]);
            lua_createtable(L, 0, 6);
            for (int k = 0; k < 6; k++) {
                set_int(L, kTraits[k], s->grunty_growth[1 + k]);
            }
            lua_setfield(L, -2, "traits");
            lua_createtable(L, s->grunty_food_count, 0);
            for (int i = 0; i < s->grunty_food_count && i < 16; i++) {
                lua_createtable(L, 0, 5);
                set_int(L, "id", s->grunty_foods[i].id);
                set_int(L, "category", 15);
                set_str(L, "name", s->grunty_foods[i].name);
                set_int(L, "count", s->grunty_foods[i].count);
                lua_createtable(L, 0, 6);
                for (int k = 0; k < 6; k++) {
                    set_int(L, kTraits[k], s->grunty_foods[i].effect[k]);
                }
                lua_setfield(L, -2, "effects");
                lua_rawseti(L, -2, i + 1);
            }
            lua_setfield(L, -2, "foods");
            lua_setfield(L, -2, "grunty");
        }
        if (s->name_open) { // game.name_entry (request 43): the new game's registration screen
            static const char* const kStages[4] = { "between", "info", "entry", "confirm" };
            lua_createtable(L, 0, 8);
            set_str(L, "stage", kStages[s->name_stage >= 0 && s->name_stage < 4 ? s->name_stage : 0]);
            lua_createtable(L, s->name_lines, 0);
            for (int i = 0; i < s->name_lines && i < 3; i++) {
                lua_pushstring(L, s->name_msg[i]);
                lua_rawseti(L, -2, i + 1);
            }
            lua_setfield(L, -2, "message");
            set_bool(L, "waiting", s->name_waiting != 0);
            set_str(L, "field", s->name_field == 2 ? "character" : "user");
            set_str(L, "user", s->name_user);
            set_str(L, "character", s->name_char);
            lua_createtable(L, 0, 2);
            set_int(L, "user", s->name_max_user);
            set_int(L, "character", s->name_max_char);
            lua_setfield(L, -2, "max");
            if (s->name_stage == 3) {
                set_int(L, "selected", s->name_selected);
            }
            lua_setfield(L, -2, "name_entry");
        }
        if (s->box_open) { // game.box (request 36): a full bag at a box, the game asking
            lua_createtable(L, 0, 1);
            lua_createtable(L, 0, 3);
            set_str(L, "name", s->box_name);
            set_int(L, "category", s->box_category);
            set_int(L, "id", s->box_id);
            lua_setfield(L, -2, "item");
            lua_setfield(L, -2, "box");
        }
        if (s->save_cards_open) { // game.save_cards (request 41): the save screen's card choice
            lua_createtable(L, 2, 0);
            for (int i = 0; i < 2; i++) {
                lua_createtable(L, 0, 5);
                set_int(L, "slot", i + 1);
                set_str(L, "label", s->save_card_label[i]);
                set_bool(L, "present", s->save_card_present[i] != 0);
                set_int(L, "free_kb", s->save_card_free[i]);
                set_bool(L, "selected", s->save_card_selected == i);
                lua_rawseti(L, -2, i + 1);
            }
            lua_setfield(L, -2, "save_cards");
        }
        if (s->saves_ready) { // game.saves (request 36): the save screen's files, while it waits for one
            lua_createtable(L, 12, 0);
            for (int i = 0; i < 12; i++) {
                lua_createtable(L, 0, 7);
                set_int(L, "slot", i + 1);
                set_bool(L, "used", s->saves[i].used != 0);
                if (s->saves[i].used) {
                    set_str(L, "label", s->saves[i].name);
                    set_int(L, "level", s->saves[i].level);
                    set_num(L, "playtime", s->saves[i].playtime / 60.0); // (seconds)
                    set_int(L, "volume", s->saves[i].cleared);
                    set_bool(L, "parody", s->saves[i].parody != 0);
                }
                lua_rawseti(L, -2, i + 1);
            }
            lua_setfield(L, -2, "saves");
        }
    }
    else {
        lua_newtable(L);
        lua_setfield(L, -2, "party");
        lua_newtable(L);
        lua_setfield(L, -2, "enemies");
        lua_newtable(L);
        lua_setfield(L, -2, "npcs");
        lua_newtable(L);
        lua_setfield(L, -2, "items");
        lua_newtable(L);
        lua_setfield(L, -2, "key_items");
        lua_newtable(L);
        lua_setfield(L, -2, "members");
        lua_newtable(L);
        lua_setfield(L, -2, "options");
    }
    lua_setglobal(L, "game");
}

// Each frame (ui_mods.cpp): game.loot_auto's choice (the first mod in the load order with one) for
// each open roll not chosen yet, once a roll.
void loot_auto_frame()
{
#ifdef IMOQ_UI_PLAYERS
    int choice = 0;
    for (const auto& m : mods_loaded()) {
        if (!choice && m->loot_auto) {
            choice = m->loot_auto;
        }
    }
    // (rolls answered: by number and arrival, as each server instance numbers its rolls from 1)
    static std::vector<std::pair<int, std::chrono::steady_clock::time_point>> answered;
    if (!choice || !online::started() || loot_native()) {
        return;
    }
    for (const online::LootOffer& o : online::loot_offers()) {
        const auto key = std::make_pair(o.id, o.at);
        if (o.chosen || o.decided || std::find(answered.begin(), answered.end(), key) != answered.end()) {
            continue;
        }
        answered.push_back(key);
        if (answered.size() > 64) {
            answered.erase(answered.begin());
        }
        online::loot_choose(o.id, choice);
        ps2_log("[ui] loot roll %d answered %s (game.loot_auto)", o.id, kLootChoices[choice]);
    }
#endif
}

} // namespace host::ui_mods
