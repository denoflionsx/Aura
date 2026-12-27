// Mod actions require a player gesture (click or hotkey), consumed once per action.
#include "host/ui_mods.h"
#include "host/ui_mods_internal.h"
#include "host/debug_overlay.h"
#include "host/input.h"

#include "include/pc_hud.h"
#include "include/pc_input.h"
#include "ps2/auto_attack.h"
#include "ps2/ps2.h"
#include "ps2/ui_state_host.h"
#include "ps2/targeting.h"

#include <SDL3/SDL.h>
#include <cstdlib>
#include <cstring>

namespace host::ui_mods {

namespace {

const imoq_ui_state kNoState {};
const imoq_ui_state* g_state_p = &kNoState; // (frame()'s, held there for the frame)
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

unsigned bits_of(lua_State* L, int i, bool buttons_only = false)
{
    const char* name = luaL_checkstring(L, i);
    for (const Button& b : kButtons) {
        if (std::strcmp(name, b.name) == 0) {
            return b.bits;
        }
    }
    if (buttons_only) {
        return static_cast<unsigned>(luaL_error(L, "unknown pad button %s", name));
    }
    for (int k = 0; k < IMOQ_UI_PAD_ACTIONS; k++) {
        if (std::strcmp(name, kActions[k]) == 0) {
            if (!g_have || !g_state_p->valid) {
                return 0; // (no scene: the save's buttons aren't known)
            }
            return g_state_p->pad_assign[k];
        }
    }
    return static_cast<unsigned>(luaL_error(L, "no button or action \"%s\" (see input.buttons() and input.actions())", name));
}

constexpr uint16_t kTriggers = ps2::PAD_L2 | ps2::PAD_R2;
constexpr uint16_t kBumpers = ps2::PAD_L1 | ps2::PAD_R1;
constexpr uint16_t kShoulders = kTriggers | kBumpers;
uint16_t sHeld;
uint16_t sFirst; // (which of each held pair came first)

// Two held together, in the order they were pressed.
struct Pair {
    const char* name;
    uint16_t buttons, first;
};
const Pair kPairs[] = { { "l2+r2", kTriggers, ps2::PAD_L2 }, { "r2+l2", kTriggers, ps2::PAD_R2 }, { "l1+r1", kBumpers, ps2::PAD_L1 },
    { "r1+l1", kBumpers, ps2::PAD_R1 } };

const Pair* pair_of(const char* name)
{
    for (const Pair& pair : kPairs) {
        if (std::strcmp(name, pair.name) == 0) {
            return &pair;
        }
    }
    return nullptr;
}

bool is_pair(uint16_t buttons)
{
    return buttons == kTriggers || buttons == kBumpers;
}
uint16_t sNavigationButtons;
uint16_t sTabTaps; // (bumpers tapped for a live panel, for one poll)

struct TriggerTap {
    uint16_t waiting, held;
    double deadline;
    bool menu;
};
TriggerTap sTap;

uint16_t wire_bits(unsigned bits)
{
    return static_cast<uint16_t>((bits << 8) | (bits >> 8));
}

uint16_t pad_button(lua_State* L, int index)
{
    return wire_bits(bits_of(L, index, true));
}

int l_bind_pad(lua_State* L)
{
    const char* id = luaL_checkstring(L, 1);
    const char* name = luaL_checkstring(L, 2);
    const Pair* both = pair_of(name);
    const bool reverse = both && (both->first & (ps2::PAD_R1 | ps2::PAD_R2));
    const uint16_t modifier = both ? both->buttons : pad_button(L, 2);
    const uint16_t button = lua_isnoneornil(L, 3) ? 0 : pad_button(L, 3);
    const char* double_id = luaL_optstring(L, 4, "");
    const int double_ms = static_cast<int>(luaL_optinteger(L, 5, 200));
    if (*double_id && (!button || !(modifier & kShoulders))) {
        return luaL_error(L, "input.bind_pad needs a shoulder chord for a double tap");
    }
    if (*double_id && (double_ms < 50 || double_ms > 1000)) {
        return luaL_error(L, "input.bind_pad double tap window must be 50 to 1000 ms");
    }
    // (a trigger can be the button of a held L1 or R1, as those are of a trigger)
    const uint16_t excluded = ps2::PAD_L3 | ps2::PAD_R3 | (modifier & kTriggers ? kTriggers : 0);
    const bool valid = button ? (modifier & kShoulders) && !(button & excluded) && !(modifier & button)
                              : !both && (modifier & (kShoulders | ps2::PAD_L3 | ps2::PAD_R3));
    if (!*id || !valid) {
        return luaL_error(L, "input.bind_pad needs an id and a shoulder chord or a shoulder/stick tap");
    }
    auto& mod = mod_of(L);
    if (!mod.in_frame || layout_mode()) {
        return 0;
    }
    auto& chords = mod.pad_chords;
    for (auto& chord : chords) {
        if (chord.modifier == modifier && chord.button == button && chord.reverse == reverse) {
            chord.id = id;
            chord.double_id = double_id;
            chord.double_ms = double_ms;
            return 0;
        }
    }
    // An explicit reverse chord wins over the original two-way binding, then single triggers.
    if (both) {
        auto position = chords.begin();
        while (!reverse && position != chords.end() && position->reverse) {
            ++position;
        }
        chords.insert(position, { modifier, button, id, double_id, double_ms, reverse });
    }
    else {
        chords.push_back({ modifier, button, id, double_id, double_ms });
    }
    return 0;
}

int l_pad_held(lua_State* L)
{
    const char* name = luaL_checkstring(L, 1);
    const Pair* both = pair_of(name);
    const uint16_t button = both ? both->first : pad_button(L, 1);
    const bool held = both ? (sHeld & both->buttons) == both->buttons && (sFirst & button) : (sHeld & button) != 0;
    lua_pushboolean(L, held && !layout_mode() && (!lua_toboolean(L, 2) || sTap.held == button));
    return 1;
}

int l_navigate(lua_State* L)
{
    auto& mod = mod_of(L);
    if (mod.in_frame) {
        mod.navigating = true;
    }
    return 0;
}

bool live_input()
{
    return g_have && g_state_p->valid && g_state_p->menu_type < 0 && !g_state_p->name_open && !g_state_p->cutscene && !g_state_p->dialog_kind && !g_state_p->paused
        && !menu_takes_pad() && !layout_mode() && !hotkey_capturing() && !overlay::Controller_Menu() && !overlay::screen_up();
}

const Mod* navigation_mod(bool menu = false)
{
    if (!menu && !live_input()) {
        return nullptr;
    }
    const Mod* first = nullptr;
    for (const auto& mod : mods_loaded()) {
        if (mod->navigating && !mod->frame_stopped) {
            if (mod->focused) {
                return mod.get();
            }
            if (!menu && !first) {
                first = mod.get();
            }
        }
    }
    return first;
}

void Press_Buttons(unsigned bits)
{
    if (g_test_presses) {
        g_test_presses->push_back(bits);
    }
    else {
        PC_PadPress(bits);
    }
}

// Aura handles Back. Tutorial windows own OK except while the lesson is speaking.
uint16_t Menu_Press(uint16_t down)
{
    if (!down) {
        return 0;
    }
    const auto latest = ps2::ui_state_latest();
    const auto& state = latest ? *latest : *g_state_p;
    if (!state.valid) {
        return 0;
    }
    const uint16_t cancel = wire_bits(state.pad_assign[6]);
    if ((down & cancel) && !navigation_cancel()) {
        if (state.menu_type == IMOQ_MENU_AURA) {
            return down & cancel;
        }
        menu_close_request();
    }
    if (state.menu_type < 75 || state.menu_type > 85) {
        return 0;
    }
    down &= ~cancel;
    const uint16_t confirm = wire_bits(state.pad_assign[5]);
    if (state.tutorial_step == 0) {
        return down & confirm;
    }
    const auto* window = navigation_mod(true);
    if (window && window->focused && (state.tutorial_step == 2 || state.tutorial_button == 3)) {
        return 0;
    }
    if (state.tutorial_step == 2 && (down & confirm)) {
        imoq_ui_action action {};
        action.kind = IMOQ_ACT_TUTORIAL;
        ps2::menu_act_queue(action);
    }
    if (state.tutorial_step == 1) {
        if (state.tutorial_button == 0) {
            return down & wire_bits(state.pad_assign[1]);
        }
        if (state.tutorial_button == 1) {
            return down & wire_bits(state.pad_assign[2]);
        }
        if (state.tutorial_button == 2) {
            return down & wire_bits(state.pad_assign[0]);
        }
        if (state.tutorial_button == 3) {
            return down & confirm;
        }
    }
    return 0;
}

// Only opted-in triggers defer their unused tap. A chord consumes its trigger immediately.
uint16_t Trigger_Taps(uint16_t pressed, uint16_t& pending, bool menu)
{
    uint16_t enabled = 0;
    int interval = 0;
    for (const auto& mod : mods_loaded()) {
        if (mod->frame_stopped || (menu && !(mod->navigating && mod->focused))) {
            continue;
        }
        for (const auto& chord : mod->pad_chords) {
            if (!chord.double_id.empty()) {
                enabled |= chord.modifier;
                if ((pressed & chord.modifier) && chord.double_ms > interval) {
                    interval = chord.double_ms;
                }
            }
        }
    }
    if (sTap.menu != menu) {
        pending = 0;
        sTap = {};
        sTap.menu = menu;
    }
    uint16_t taps = pending & ~sHeld;
    pending &= sHeld;
    if (!enabled) {
        sTap.waiting = sTap.held = 0;
        sTap.deadline = 0;
        return taps;
    }
    const double now = ImGui::GetTime();
    sTap.held &= sHeld & enabled;
    sTap.waiting &= enabled;
    if (sTap.waiting && (pressed || now >= sTap.deadline)) {
        if (now < sTap.deadline && (pressed & (kTriggers | enabled)) == sTap.waiting) {
            sTap.held = sTap.waiting;
        }
        else {
            taps |= sTap.waiting;
        }
        sTap.waiting = 0;
    }
    if (now < sTap.deadline && !pressed && (taps & enabled)) {
        sTap.waiting = taps & enabled;
        taps &= ~enabled;
    }
    if (interval) {
        sTap.deadline = now + interval * 0.001;
    }
    return taps;
}

uint16_t Pad_Chords(uint16_t pressed, uint16_t& pending, bool menu)
{
    uint16_t taps = Trigger_Taps(pressed, pending, menu);
    uint16_t modifiers = 0;
    uint16_t sets = 0; // (what picks between sets of shortcuts: a pair's, or tapped first)
    uint16_t used = sTap.held;
    for (const auto& mod : mods_loaded()) {
        if (mod->frame_stopped || (menu && !(mod->navigating && mod->focused))) {
            continue;
        }
        for (const auto& chord : mod->pad_chords) {
            if (chord.reverse && !(sFirst & chord.modifier & (ps2::PAD_R1 | ps2::PAD_R2))) {
                continue;
            }
            modifiers |= chord.modifier;
            if (is_pair(chord.modifier) || !chord.double_id.empty()) {
                sets |= chord.modifier;
            }
            if (is_pair(chord.modifier) && (sHeld & chord.modifier) == chord.modifier) {
                used |= chord.modifier;
            }
            if (!chord.button && !menu && (taps & chord.modifier)) {
                queue_hotkey(*mod, chord.id);
                taps &= ~chord.modifier;
            }
            if ((sHeld & chord.modifier) == chord.modifier && (pressed & chord.button) && !(used & chord.button)) {
                const bool twice = (chord.modifier & sTap.held) && !chord.double_id.empty();
                queue_hotkey(*mod, twice ? chord.double_id : chord.id);
                used |= chord.modifier | chord.button;
            }
        }
    }
    // Defer modifier taps until release so a chord never also moves the camera.
    pending = (pending | pressed) & modifiers & ~used;
    if (menu) {
        pending &= kShoulders;
        return used | (sHeld & sets & kBumpers); // (they'd turn the window's tabs too)
    }
    // A live panel's tabs turn on a bumper's tap (Filter_Pad), as they do without shortcuts on it.
    if (live_navigation()) {
        sTabTaps = taps & kBumpers;
        taps &= ~kBumpers;
    }
    if (taps) {
        Press_Buttons(wire_bits(taps));
    }
    return used | pending;
}

bool may_act(const Mod& m)
{
    return m.gesture && !layout_mode() && g_have && g_state_p->valid;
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
    Press_Buttons(bits);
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
        known |= is(g_state_p->party[i]);
    }
    for (int i = 0; i < g_state_p->enemy_count && i < IMOQ_UI_ENEMIES; i++) {
        known |= is(g_state_p->enemies[i]);
    }
    known |= is(g_state_p->target);
    if (g_state_p->party[0].present && g_state_p->party[0].key == (unsigned)key) {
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

// input.use_skill(id [, key]) / input.use_item(category, id [, key]): Kite uses a skill or item he
// has now, as the skill and item menus would but without one (port/game/actions.cpp), on the
// character with that key when it may go there (as mouse-over casting), else the usual target. The
// player's click or a hotkey's press, once, as input.press; false when it may not act, or Kite
// can't use it now (game.actions doesn't list it usable).
int use_action(lua_State* L, int kind, int id, int key_arg)
{
    Mod& m = mod_of(L);
    lua_Integer key = luaL_optinteger(L, key_arg, 0);
    if (!may_act(m) || key < 0 || key > 0xFFFFFFFFll || !action_usable(kind, id)) {
        lua_pushboolean(L, 0);
        return 1;
    }
    m.gesture = false; // (targeting and using: one action)
    if (g_test_presses) {
        g_test_presses->push_back(0x10000000u | (static_cast<unsigned>(kind) << 24) | (static_cast<unsigned>(id) & 0xFFFFFF));
        if (key) {
            g_test_presses->push_back(0x40000000u | (static_cast<unsigned>(key) & 0x3FFFFFFFu));
        }
    }
    else {
        if (key) {
            imoq_target_hover(static_cast<unsigned>(key)); // (it goes to that character: actions.cpp target_for)
        }
        imoq_action_use(kind, id);
    }
    lua_pushboolean(L, 1);
    return 1;
}

int l_use_skill(lua_State* L)
{
    return use_action(L, IMOQ_ACTION_SKILL, static_cast<int>(luaL_checkinteger(L, 1)), 2);
}

int l_use_item(lua_State* L)
{
    int id = static_cast<int>((luaL_checkinteger(L, 1) & 0xFFFF) << 16 | (luaL_checkinteger(L, 2) & 0xFFFF));
    return use_action(L, IMOQ_ACTION_ITEM, id, 3);
}

// input.hover_target(key): the character whose frame is under the mouse this frame (call it each
// frame it is). A skill or item the player then uses (input.use_skill, use_item) goes to it,
// when it may; the current target stays. No click needed (nothing happens until the player
// presses something); not in layout mode or without a scene. The last call in a frame wins.
int l_hover_target(lua_State* L)
{
    lua_Integer key = luaL_checkinteger(L, 1);
    if (layout_mode() || !g_have || !g_state_p->valid || key <= 0 || key > 0xFFFFFFFFll) {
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

// input.auto_attack(on): auto-attack on or off (port/game/auto_attack.cpp), whatever the Game
// page's row says. Only on the player's click or a mod hotkey's press, as input.press; false when
// it may not act. The game may still refuse (not in a field: it says so), and game.auto_attack says.
int l_auto_attack(lua_State* L)
{
    Mod& m = mod_of(L);
    bool on = lua_toboolean(L, 1) != 0;
    if (!may_act(m)) {
        lua_pushboolean(L, 0);
        return 1;
    }
    m.gesture = false; // (one action a click)
    if (g_test_presses) {
        g_test_presses->push_back(0x20000000u | (on ? 1u : 0u));
    }
    else {
        imoq_auto_attack_request(on ? IMOQ_AUTO_ATTACK_ON : IMOQ_AUTO_ATTACK_OFF);
    }
    lua_pushboolean(L, 1);
    return 1;
}

#ifndef __EMSCRIPTEN__
int l_targeting(lua_State* L)
{
    const auto buttons = input::Target_Buttons();
    lua_pushboolean(L, buttons & ps2::PAD_UP);
    lua_pushboolean(L, buttons & ps2::PAD_L1);
    lua_pushboolean(L, (buttons & ps2::PAD_CIRCLE) && imoq_target_locked());
    return 3;
}
#endif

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

int l_last_device(lua_State* L)
{
    const auto device = input::last_device(mod_of(L).keyboard_navigation);
    const auto family = input::pad_type();
    lua_pushstring(L, device.empty() ? nullptr : device.c_str());
    lua_pushstring(L, family.empty() ? nullptr : family.c_str());
    const char* source = input::Cursor_Source();
    lua_pushboolean(L, source != nullptr);
    lua_pushstring(L, source);
    lua_pushstring(L, input::last_key_device());
    return 5;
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
        { "navigate", l_navigate },
        { "bind_pad", l_bind_pad },
        { "pad_held", l_pad_held },
#ifndef __EMSCRIPTEN__
        { "targeting", l_targeting },
#endif
        { "target", l_target },
        { "hover_target", l_hover_target },
        { "auto_attack", l_auto_attack },
        { "use_skill", l_use_skill },
        { "use_item", l_use_item },
        { nullptr, nullptr } };
    luaL_newlib(L, fns);
    lua_setglobal(L, "input");
}

bool live_navigation()
{
    return navigation_mod() != nullptr;
}

bool keyboard_navigation()
{
    const bool native_aura = !menu_takes_pad() && aura::Active() && g_state_p->menu_type == IMOQ_MENU_AURA;
    if (!menu_takes_pad() && !native_aura) {
        const auto* mod = navigation_mod();
        return mod && mod->keyboard_navigation;
    }
    const auto page = static_cast<unsigned>(g_state_p->menu_type);
    for (const auto& mod : mods_loaded()) {
        if (!mod->keyboard_navigation || mod->frame_stopped) {
            continue;
        }
        if (native_aura) {
            return !g_state_p->aura.busy;
        }
        if (g_state_p->name_open && (mod->hud_hidden & (1u << PC_HUD_NAME_ENTRY))) {
            return true;
        }
        if (page < mod->menus_replaced.size() && mod->menus_replaced.test(page)) {
            return true;
        }
    }
    return false;
}

// Follow the user's confirm and cancel assignments when a panel enters native Aura Settings.
bool Aura_Key(int sc, bool repeat)
{
    const auto state = ps2::ui_state_latest();
    if (!state || state->menu_type != IMOQ_MENU_AURA || state->aura.busy) {
        return false;
    }
    uint16_t button;
    switch (sc) {
    case SDL_SCANCODE_W: case SDL_SCANCODE_UP: button = ps2::PAD_UP; break;
    case SDL_SCANCODE_D: case SDL_SCANCODE_RIGHT: button = ps2::PAD_RIGHT; break;
    case SDL_SCANCODE_S: case SDL_SCANCODE_DOWN: button = ps2::PAD_DOWN; break;
    case SDL_SCANCODE_A: case SDL_SCANCODE_LEFT: button = ps2::PAD_LEFT; break;
    case SDL_SCANCODE_Q: case SDL_SCANCODE_PAGEUP: button = ps2::PAD_L1; break;
    case SDL_SCANCODE_E: case SDL_SCANCODE_PAGEDOWN: button = ps2::PAD_R1; break;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE: button = wire_bits(state->pad_assign[5]); break;
    case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_BACKSPACE: button = wire_bits(state->pad_assign[6]); break;
    default: return false;
    }
    if (!repeat || (button & (ps2::PAD_UP | ps2::PAD_RIGHT | ps2::PAD_DOWN | ps2::PAD_LEFT))) {
        Press_Buttons(wire_bits(button));
    }
    return true;
}

bool navigation_cancel()
{
    if (const auto* mod = navigation_mod(menu_takes_pad())) {
        queue_hotkey(*mod, "nav_cancel");
        return true;
    }
    return false;
}

// Physical edges only. A consumed button stays hidden from the game until released,
// even if its chord or panel goes away before the next poll.
void Filter_Pad(ps2::PadState& pad, uint16_t physical, bool blocked)
{
    static uint16_t previous, swallowed, pending, passing;
    uint16_t& buttons = pad.buttons;
    const uint16_t down = buttons & ~previous;
    const uint16_t pressed = physical & ~sHeld;
    previous = buttons;
    sHeld = physical;
    for (const uint16_t pair : { kTriggers, kBumpers }) {
        if (!(sFirst & physical & pair)) {
            const uint16_t left = physical & pair & (ps2::PAD_L1 | ps2::PAD_L2);
            sFirst = static_cast<uint16_t>((sFirst & ~pair) | (left ? left : physical & pair));
        }
    }
    swallowed &= buttons;
    sNavigationButtons &= buttons;
    sTabTaps = 0;
    const bool menu = menu_takes_pad();
    const bool active = !blocked && (menu || live_input());
    for (const auto& mod : mods_loaded()) {
        mod->scroll = 0;
        if (active && mod->scrollable && !mod->frame_stopped) {
            mod->scroll = (static_cast<int>(pad.ry) - 128) / 128.0f;
            pad.rx = pad.ry = 128;
        }
    }
    if (!active) {
        pending = sNavigationButtons = 0;
        sTap = {};
        if (blocked && live_navigation()) {
            swallowed |= buttons;
        }
    }
    else {
        swallowed |= Pad_Chords(pressed, pending, menu);
        if (pad.stick_zoom) {
            pending &= ~ps2::PAD_R3;
        }
    }
    if (menu) {
        if (active) {
            sNavigationButtons = physical & ~swallowed;
        }
        passing = (passing | Menu_Press(down & ~swallowed)) & buttons;
        buttons = passing;
        pad.lx = pad.ly = pad.rx = pad.ry = 128;
        return;
    }
    passing = 0;
    if (const auto* mod = active ? navigation_mod() : nullptr) {
        const auto ok = wire_bits(g_state_p->pad_assign[5]);
        const auto cancel = wire_bits(g_state_p->pad_assign[6]) | ps2::PAD_SELECT;
        const auto controls = ok | cancel | ps2::PAD_UP | ps2::PAD_DOWN | ps2::PAD_LEFT | ps2::PAD_RIGHT | ps2::PAD_L1 | ps2::PAD_R1 | ps2::PAD_R3;
        if (down & cancel & ~swallowed & (physical | ~ps2::PAD_SELECT)) {
            queue_hotkey(*mod, "nav_cancel");
        }
        sNavigationButtons |= (down & controls & ~swallowed) | sTabTaps;
        swallowed |= buttons & (controls | ps2::PAD_START);
    }
    else {
        sNavigationButtons = 0;
    }
    buttons &= ~swallowed;
}

// Use the same bindings for live panels, replaced menus and their popups.
void navigation_frame()
{
    ImGuiIO& io = ImGui::GetIO();
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    const bool popup = editor_open() || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
    uint16_t buttons = popup ? sHeld : sNavigationButtons;
    if (keyboard_navigation() && !io.WantTextInput && !io.KeyMods && !hotkey_capturing()) {
        buttons |= ImGui::IsKeyDown(ImGuiKey_A) ? ps2::PAD_LEFT : 0;
        buttons |= ImGui::IsKeyDown(ImGuiKey_D) ? ps2::PAD_RIGHT : 0;
        buttons |= ImGui::IsKeyDown(ImGuiKey_W) ? ps2::PAD_UP : 0;
        buttons |= ImGui::IsKeyDown(ImGuiKey_S) ? ps2::PAD_DOWN : 0;
    }
    const uint16_t confirm = g_state_p->pad_assign[5] ? wire_bits(g_state_p->pad_assign[5]) : ps2::PAD_CROSS;
    const uint16_t cancel = g_state_p->pad_assign[6] ? wire_bits(g_state_p->pad_assign[6]) : ps2::PAD_CIRCLE;
    const bool layout = layout_mode();
    // ImGui checks activation before restoring the navigation cursor after a mouse click.
    if (!popup && (buttons & confirm)) {
        ImGui::SetNavCursorVisible(true);
    }
    for (int key = ImGuiKey_GamepadStart; key <= ImGuiKey_GamepadR3; ++key) {
        uint16_t button = 0;
        switch (key) {
        case ImGuiKey_GamepadFaceDown: button = confirm; break;
        case ImGuiKey_GamepadFaceRight: button = popup ? cancel : 0; break;
        case ImGuiKey_GamepadStart: button = layout ? ps2::PAD_START : 0; break;
        case ImGuiKey_GamepadFaceUp: button = layout ? ps2::PAD_TRIANGLE : 0; break;
        case ImGuiKey_GamepadL2: button = layout ? ps2::PAD_L2 : 0; break;
        case ImGuiKey_GamepadR2: button = layout ? ps2::PAD_R2 : 0; break;
        case ImGuiKey_GamepadL1: button = ps2::PAD_L1; break;
        case ImGuiKey_GamepadR1: button = ps2::PAD_R1; break;
        case ImGuiKey_GamepadR3: button = ps2::PAD_R3; break;
        case ImGuiKey_GamepadDpadLeft: button = ps2::PAD_LEFT; break;
        case ImGuiKey_GamepadDpadRight: button = ps2::PAD_RIGHT; break;
        case ImGuiKey_GamepadDpadUp: button = ps2::PAD_UP; break;
        case ImGuiKey_GamepadDpadDown: button = ps2::PAD_DOWN; break;
        }
        io.AddKeyEvent(static_cast<ImGuiKey>(key), (buttons & button) != 0);
    }
}

void input_set_state(const imoq_ui_state* s)
{
    g_have = s != nullptr;
    if (s) {
        g_state_p = s;
    }
}

bool may_act_menu(Mod& m)
{
#if IMOQ_TEST_SWITCHES
    const char* test_clicks = std::getenv("IMOQ_TEST_UI_CLICKS");
    if (test_clicks && *test_clicks && *test_clicks != '0' && !layout_mode()) {
        return true;
    }
#endif
    if (!m.gesture || layout_mode()) {
        return false;
    }
    m.gesture = false; // (one action a click)
    return true;
}

void personal_open_request()
{
    if (g_test_presses) {
        g_test_presses->push_back(0x40000000u); // (tests: the game's Personal menu asked for)
        return;
    }
    ps2::personal_open_request();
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
