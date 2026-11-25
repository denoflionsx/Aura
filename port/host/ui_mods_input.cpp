// UI mods' actions (milestone 7 of docs/ui-mods.md): the global `input` table, through which a mod
// presses the pad's buttons the way the player would (PC_PadPress, as the game's own mouse support
// does). Nothing writes the game's state.
//
// A mod acts only for the player: input.press works in the call where the player clicked one of
// that mod's widgets (ui.button, small_button, invisible_button, selectable, is_item_clicked
// returning true), once per click, and not in layout mode. So a mod can make a skill bar or a
// clickable frame, but can't play by itself.
#include "host/ui_mods_internal.h"

#include "include/pc_input.h"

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
        { "actions", l_actions }, { nullptr, nullptr } };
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

void input_clicked(lua_State* L)
{
    mod_of(L).gesture = true;
}

void input_test_presses(std::vector<unsigned>* presses)
{
    g_test_presses = presses;
}

} // namespace host::ui_mods
