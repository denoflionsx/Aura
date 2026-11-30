// UI mods' actions (milestone 7 of docs/ui-mods.md): the global `input` table, through which a mod
// presses the pad's buttons the way the player would (PC_PadPress, as the game's own mouse support
// does). Nothing writes the game's state.
//
// A mod acts only for the player: input.press works in the call where the player clicked one of
// that mod's widgets (ui.button, small_button, invisible_button, selectable, is_item_clicked
// returning true), once per click, and not in layout mode. So a mod can make a skill bar or a
// clickable frame, but can't play by itself.
#include "host/ui_mods_internal.h"
#include "host/input.h"

#include "include/pc_input.h"
#include "ps2/ui_state_host.h"
#include "ps2/targeting.h"
#if __has_include("ps2/hotbar.h") // (the online branch's hotbar)
#include "ps2/hotbar.h"
#define IMOQ_UI_HOTBAR_INPUT 1
#endif

#include <cstring>

namespace host::ui_mods {

namespace {

imoq_ui_state g_state;
bool g_have = false;
std::vector<unsigned>* g_test_presses = nullptr;

// The pad's buttons in the game's ccPad order (pc_input.h's PC_PadPress).
struct Button {
    const char* name;
    unsigned bits;
};
const Button kButtons[] = { { "l2", 0x0001 }, { "r2", 0x0002 }, { "l1", 0x0004 }, { "r1", 0x0008 }, { "triangle", 0x0010 }, { "circle", 0x0020 },
    { "cross", 0x0040 }, { "square", 0x0080 }, { "select", 0x0100 }, { "l3", 0x0200 }, { "r3", 0x0400 }, { "start", 0x0800 }, { "up", 0x1000 },
    { "right", 0x2000 }, { "down", 0x4000 }, { "left", 0x8000 } };

// The game's actions, in imoq_ui_state.pad_assign's order: the button the player gave each.
const char* const kActions[IMOQ_UI_PAD_ACTIONS] = { "action", "personal", "chat", "option", "map", "ok", "cancel", "cam_in", "cam_out", "cam_reset",
    "cam_mode" };

unsigned bits_of(lua_State* L, int i)
{
    const char* name = luaL_checkstring(L, i);
    for (const Button& b : kButtons) {
        if (std::strcmp(name, b.name) == 0) {
            return b.bits;
        }
    }
    for (int k = 0; k < IMOQ_UI_PAD_ACTIONS; k++) {
        if (std::strcmp(name, kActions[k]) == 0) {
            if (!g_have || !g_state.valid) {
                return 0; // (no scene: the save's buttons aren't known)
            }
            return g_state.pad_assign[k];
        }
    }
    return static_cast<unsigned>(luaL_error(L, "no button or action \"%s\" (see input.buttons() and input.actions())", name));
}

bool may_act(const Mod& m)
{
    return m.gesture && !layout_mode() && g_have && g_state.valid;
}

// input.press(name [, name...]): those buttons pressed together, for the next two game frames (as a
// tap). Names are the pad's buttons or the game's actions (the player's button for it). True when
// pressed; false when the mod may not act now (no click of the player's in this call).
int l_press(lua_State* L)
{
    Mod& m = mod_of(L);
    unsigned bits = 0;
    int n = lua_gettop(L);
    if (n < 1) {
        return luaL_error(L, "input.press needs a button");
    }
    for (int i = 1; i <= n; i++) {
        bits |= bits_of(L, i);
    }
    if (!may_act(m) || bits == 0) {
        lua_pushboolean(L, 0);
        return 1;
    }
    m.gesture = false; // (one press a click)
    if (g_test_presses) {
        g_test_presses->push_back(bits);
    }
    else {
        PC_PadPress(bits);
    }
    lua_pushboolean(L, 1);
    return 1;
}

// input.target(key): Kite's target becomes the character with that key (character.key: a party
// member, an enemy, or the target), as the game's own targeting would hold it (the targeting
// lock, port/game/targeting.cpp). Only for the player's click, as input.press. True when asked;
// the game may still refuse (gone, out of range, a menu open), and game.target says.
int l_target(lua_State* L)
{
    Mod& m = mod_of(L);
    lua_Integer key = luaL_checkinteger(L, 1);
    if (!may_act(m) || key <= 0 || key > 0xFFFFFFFFll) {
        lua_pushboolean(L, 0);
        return 1;
    }
    bool known = false;
    auto is = [&](const imoq_ui_char& c) { return c.present && c.key == (unsigned)key && !c.cond[0]; };
    for (int i = 0; i < IMOQ_UI_PARTY; i++) {
        known |= is(g_state.party[i]);
    }
    for (int i = 0; i < g_state.enemy_count && i < IMOQ_UI_ENEMIES; i++) {
        known |= is(g_state.enemies[i]);
    }
    known |= is(g_state.target);
    if (g_state.party[0].present && g_state.party[0].key == (unsigned)key) {
        known = false; // (not Kite himself)
    }
    if (!known) {
        lua_pushboolean(L, 0);
        return 1;
    }
    m.gesture = false; // (one action a click)
    if (g_test_presses) {
        g_test_presses->push_back(0x80000000u | (unsigned)key);
    }
    else {
        imoq_target_key((unsigned)key);
    }
    lua_pushboolean(L, 1);
    return 1;
}

#ifdef IMOQ_UI_HOTBAR_INPUT
// input.use_hotbar(slot [, key]): uses the port hotbar's slot (1-10) as its key does (the game's
// own skill and item requests), on the character with that key when the skill may go there (as
// mouse-over casting), else the usual target. The player's click, once, as input.press; false
// when it may not act, or the slot is empty or not usable now.
int l_use_hotbar(lua_State* L)
{
    Mod& m = mod_of(L);
    lua_Integer slot = luaL_checkinteger(L, 1);
    lua_Integer key = luaL_optinteger(L, 2, 0);
    if (!may_act(m) || slot < 1 || slot > IMOQ_HOTBAR_SLOTS || key < 0 || key > 0xFFFFFFFFll || !hotbar_slot_usable(static_cast<int>(slot - 1))) {
        lua_pushboolean(L, 0);
        return 1;
    }
    m.gesture = false; // (targeting and using: one action)
    if (g_test_presses) {
        g_test_presses->push_back(0x10000000u | (static_cast<unsigned>(slot) << 16) | (static_cast<unsigned>(key) & 0xFFFF));
    }
    else {
        if (key) {
            imoq_target_hover(static_cast<unsigned>(key)); // (the slot's skill goes to it: hotbar.cpp target_for)
        }
        imoq_hotbar_press(static_cast<int>(slot - 1));
    }
    lua_pushboolean(L, 1);
    return 1;
}

// input.set_hotbar(slot, "skill", id) / (slot, "item", category, id) / (slot, nil): puts a skill
// or item Kite has (what the hotbar's own fill window lists) on the port hotbar's slot (1-10) of
// whoever is on, or clears it. On the player's click or drop, as input.press; false otherwise, or
// when Kite has no such thing.
int l_set_hotbar(lua_State* L)
{
    Mod& m = mod_of(L);
    lua_Integer slot = luaL_checkinteger(L, 1);
    int kind = IMOQ_HOTBAR_NONE, id = 0;
    if (!lua_isnoneornil(L, 2)) {
        const char* k = luaL_checkstring(L, 2);
        if (std::strcmp(k, "skill") == 0) {
            kind = IMOQ_HOTBAR_SKILL;
            id = static_cast<int>(luaL_checkinteger(L, 3));
        }
        else if (std::strcmp(k, "item") == 0) {
            kind = IMOQ_HOTBAR_ITEM;
            id = static_cast<int>((luaL_checkinteger(L, 3) & 0xFFFF) << 16 | (luaL_checkinteger(L, 4) & 0xFFFF));
        }
        else {
            return luaL_error(L, "no hotbar kind \"%s\" (skill, item)", k);
        }
    }
    if (slot < 1 || slot > IMOQ_HOTBAR_SLOTS || (kind != IMOQ_HOTBAR_NONE && !hotbar_has(kind, id)) || !may_act(m)) {
        lua_pushboolean(L, 0);
        return 1;
    }
    hotbar_put(static_cast<int>(slot - 1), kind, id);
    lua_pushboolean(L, 1);
    return 1;
}
#endif

// input.hover_target(key): the character whose frame is under the mouse this frame (call it each
// frame it is). A skill or item the player then uses with their own keys (the hotbar) goes to it,
// when it may; the current target stays. No click needed (nothing happens until the player
// presses something); not in layout mode or without a scene. The last call in a frame wins.
int l_hover_target(lua_State* L)
{
    lua_Integer key = luaL_checkinteger(L, 1);
    if (layout_mode() || !g_have || !g_state.valid || key <= 0 || key > 0xFFFFFFFFll) {
        return 0;
    }
    if (g_test_presses) {
        g_test_presses->push_back(0x40000000u | ((unsigned)key & 0x3FFFFFFFu));
    }
    else {
        imoq_target_hover((unsigned)key);
    }
    return 0;
}

// input.allowed(): whether input.press would act now.
int l_allowed(lua_State* L)
{
    lua_pushboolean(L, may_act(mod_of(L)));
    return 1;
}

// input.button(action): the pad button the player gave a game action ("map" -> "select"), or nil.
int l_button_of(lua_State* L)
{
    unsigned bits = bits_of(L, 1);
    for (const Button& b : kButtons) {
        if (b.bits == bits) {
            lua_pushstring(L, b.name);
            return 1;
        }
    }
    lua_pushnil(L);
    return 1;
}

// input.bindings(name) --> { keys, mouse, wheel, pad }: what the controls put on a pad button (or on a
// game action's button), as they are now (the Controller window's changes too; request 50). Each a
// list of names: keys as SDL names them ("F", "Return"), mouse buttons ("left", "middle", "right",
// "x1", "x2"), wheel directions ("up", "down"), gamepad inputs ("a", "leftshoulder", "righttrigger").
// nil for an action while there's no scene (its button isn't known).
int l_bindings(lua_State* L)
{
    unsigned bits = bits_of(L, 1);
    const char* control = nullptr;
    for (const Button& b : kButtons) {
        if (b.bits == bits) {
            control = b.name; // (the pad's button names are the controls' names in imoq_input.ini)
        }
    }
    host::input::ControlBindings cb;
    if (!control || !host::input::bindings_of(control, &cb)) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 4);
    const std::pair<const char*, const std::vector<std::string>*> lists[] = { { "keys", &cb.keys }, { "mouse", &cb.mouse }, { "wheel", &cb.wheel }, { "pad", &cb.pad } };
    for (const auto& [field, list] : lists) {
        lua_createtable(L, static_cast<int>(list->size()), 0);
        for (size_t i = 0; i < list->size(); i++) {
            lua_pushstring(L, (*list)[i].c_str());
            lua_rawseti(L, -2, static_cast<int>(i + 1));
        }
        lua_setfield(L, -2, field);
    }
    return 1;
}

// input.last_device() --> "keyboard", "mouse", "pad" or nil (nothing used yet), and the chosen
// gamepad's family ("xbox", "playstation", "nintendo", "other"; nil without one).
int l_last_device(lua_State* L)
{
    std::string d = host::input::last_device(), t = host::input::pad_type();
    if (d.empty()) {
        lua_pushnil(L);
    }
    else {
        lua_pushstring(L, d.c_str());
    }
    if (t.empty()) {
        lua_pushnil(L);
    }
    else {
        lua_pushstring(L, t.c_str());
    }
    return 2;
}

int l_buttons(lua_State* L)
{
    lua_createtable(L, static_cast<int>(std::size(kButtons)), 0);
    int k = 0;
    for (const Button& b : kButtons) {
        lua_pushstring(L, b.name);
        lua_rawseti(L, -2, ++k);
    }
    return 1;
}

int l_actions(lua_State* L)
{
    lua_createtable(L, IMOQ_UI_PAD_ACTIONS, 0);
    for (int k = 0; k < IMOQ_UI_PAD_ACTIONS; k++) {
        lua_pushstring(L, kActions[k]);
        lua_rawseti(L, -2, k + 1);
    }
    return 1;
}

} // namespace

void open_input(lua_State* L)
{
    static const luaL_Reg fns[] = { { "press", l_press }, { "allowed", l_allowed }, { "button", l_button_of }, { "buttons", l_buttons },
        { "bindings", l_bindings }, { "last_device", l_last_device },
        { "actions", l_actions },
        { "target", l_target },
        { "hover_target", l_hover_target },
#ifdef IMOQ_UI_HOTBAR_INPUT
        { "use_hotbar", l_use_hotbar },
        { "set_hotbar", l_set_hotbar },
#endif
        { nullptr, nullptr } };
    luaL_newlib(L, fns);
    lua_setglobal(L, "input");
}

void input_set_state(const imoq_ui_state* s)
{
    g_have = s != nullptr;
    if (s) {
        g_state = *s;
    }
}

bool may_act_menu(Mod& m)
{
    if (!m.gesture || layout_mode()) {
        return false;
    }
    m.gesture = false; // (one action a click)
    return true;
}

void menu_close_request()
{
    if (g_test_presses) {
        g_test_presses->push_back(0x20000000u); // (tests: a close asked for)
        return;
    }
    ps2::menu_close_request();
}

void input_clicked(lua_State* L)
{
    mod_of(L).gesture = true;
}

void input_test_presses(std::vector<unsigned>* presses)
{
    g_test_presses = presses;
}

} // namespace host::ui_mods
