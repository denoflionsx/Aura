// UI mods (docs/ui-mods.md): Lua scripts in mods (a mod's ui/*.lua) that draw interface parts
// with the overlay's Dear ImGui. Each mod has its own sandboxed Lua state; its scripts run on the
// host's thread, inside the overlay's frame.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace host::ui_mods {

// The mods' scripts are loaded (again, when asked or when the mods folder changes) and their
// "frame" handlers run. Called by the overlay once per presented frame, inside its ImGui frame.
void frame();

// Whether any mod draws (the overlay runs its ImGui frame then, with its own windows closed).
bool active();
// Autosave's result (issue #7), from the overlay: on("autosave") next frame.
void autosave_event(int file, bool ok, const char* why);

// Load every mod's scripts again (the reload key, the Mods window's button), at the next frame.
void request_reload();

// The Mods window's list: each mod with scripts, its files and its last error.
struct Status {
    std::string mod;
    int files = 0;
    bool running = false; // its frame handlers still run (an error stops them until a reload)
    std::string error;
    std::string hides; // the game's HUD parts it hides ("party_panels, minimap")
    bool has_settings = false; // it has on("settings")
};
std::vector<Status> status();

// The Mods window: a mod's settings window opened; layout mode (every mod window movable, where
// they're put kept) on or off, and whether it's on; a mod's layout forgotten.
void open_settings(const std::string& mod);
void toggle_layout();
// The overlay's menu bar: the "UI mods" menu (each mod's on("menu_bar") items). Inside its
// BeginMainMenuBar.
void draw_menu();
// Mods' hotkeys (input.bind): a key pressed (SDL scancode, SDL_Keymod; typing: a text box has the
// keyboard). True when the Mods window's rebinding took it (nothing else should act on it). While
// that waits for a key, the game sees no keys. draw_hotkeys: the Mods window's rows for one mod.
bool hotkey_key(int sc, int mods, bool repeat, bool typing);
bool hotkey_capturing();
void draw_hotkeys(const std::string& mod);
// A UI mod draws the game's open menu itself (menu.replace): the pad and the mouse go to its
// windows, not to the hidden game menu (input.cpp).
bool menu_takes_pad();
// The player's Cancel button (the game's assignment, in the host's pad bits), or 0.
uint16_t cancel_button();
// While a replaced tutorial (menus 75-85) waits for OK or Action (game.tutorial step "press"),
// that button's pad bits: its press goes through to the game as well (request 45). 0 otherwise.
uint16_t tutorial_button();
// ... and while it waits on a "choose" step (a row, then OK), the OK button's pad bits: its press
// does the step as menu.act("tutorial") does (tutorial_choose: the wanted row, then OK; request 45b).
uint16_t tutorial_choose_button();
void tutorial_choose();
bool in_layout();
void reset_layout(const std::string& mod);

// --ui-mods-selftest: the sandbox and the drawing calls against an ImGui context without a
// window; 0 when every check passes.
int selftest();

} // namespace host::ui_mods
