// UI mods (docs/ui-mods.md): Lua scripts in mods (a mod's ui/*.lua) that draw interface parts
// with the overlay's Dear ImGui. Each mod has its own sandboxed Lua state; its scripts run on the
// host's thread, inside the overlay's frame.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ps2 {
struct PadState;
}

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
bool editor_open();
void toggle_layout();
// The overlay's menu bar: the "UI mods" menu (each mod's on("menu_bar") items). Inside its
// BeginMainMenuBar.
void draw_menu();
// Mods' hotkeys (input.bind): a key pressed (SDL scancode, SDL_Keymod; typing: a text box has the
// keyboard). True when rebinding or live navigation took it. The game sees no keys while rebinding.
bool hotkey_key(int sc, int mods, bool repeat, bool typing);
bool hotkey_capturing();
void draw_hotkeys(const std::string& mod);
// A UI mod draws the game's open menu itself (menu.replace): the pad and the mouse go to its
// windows, not to the hidden game menu (input.cpp).
bool menu_takes_pad();
// Live panels keep movement and take the right stick only for scrollable details.
bool live_navigation();
bool keyboard_navigation();
void navigation_frame();
void Filter_Pad(ps2::PadState& pad, uint16_t physical, bool blocked, uint16_t targets = 0);
bool in_layout();
void reset_layout(const std::string& mod);

// --ui-mods-selftest: the sandbox and the drawing calls against an ImGui context without a
// window; 0 when every check passes.
int selftest();

} // namespace host::ui_mods
