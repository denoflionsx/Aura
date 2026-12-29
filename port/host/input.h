// Controller input for the SDL host (docs/modernization.md, milestone 6: input actions): every
// DualShock 2 control the game reads is an action bound to up to four inputs (keys, mouse buttons
// and wheel, gamepad buttons and axes), the mouse can turn the camera (the right stick), all saved
// to imoq_input.ini next to the executable and edited in the overlay's "Controller" window (the
// ` menu).
#pragma once

#include <SDL3/SDL.h>

#include <string>
#include <vector>

namespace host::input {

void init();
void shutdown();

// SDL events: gamepad hot-plug, and the key or button that completes a rebinding.
void event(const SDL_Event& e);

// Reads the bound keys and the chosen gamepad into port 1's pad state.
void update();

// The binding window (inside an ImGui frame). *open is cleared when it is closed.
void draw_window(bool* open);

// True while the window waits for a key or button: the game sees nothing pressed.
bool capturing();
SDL_Gamepad* Navigation_Pad();
void Navigation_Sticks(bool enabled);
void Wait_For_Release();
uint16_t Target_Buttons();
bool Target_Messages();
bool Prefer_Aura_Keyboard();
bool Cursor_Active();
const char* Cursor_Source();
void Cursor_Frame();

// While on, the keyboard drives nothing (typing in the overlay's chat box); gamepads still do.
// Turning it off takes effect once every key has been let go.
void block_keyboard(bool on);

// The control a key is bound to (its label, "Cross"), or "" when none (UI mods' hotkeys).
std::string key_use(int scancode);

// What the controls put on a pad control ("cross", "l2", "up", ... as imoq_input.ini names them), as
// they are now: keys (as SDL names them), mouse buttons ("left", "middle", "right", "x1", "x2"), wheel
// directions ("up", "down") and gamepad inputs ("a", "lefttrigger", ...). False for an unknown
// control (UI mods' input.bindings, request 50).
struct ControlBindings {
    std::vector<std::string> keys, mouse, wheel, pad;
};
bool bindings_of(const char* control, ControlBindings* out);

// The kind of input the player used last ("keyboard", "mouse", "pad"; "" before any), and the
// chosen gamepad's family ("xbox", "playstation", "nintendo", "other"; "" without one).
std::string last_device(bool ignore_motion = false);
const char* last_key_device();
std::string pad_type();

} // namespace host::input
