// Controller input for the SDL host (docs/modernization.md, milestone 6: input actions): every
// DualShock 2 control the game reads is an action bound to up to four inputs (keys, mouse buttons
// and wheel, gamepad buttons and axes), the mouse can turn the camera (the right stick), all saved
// to imoq_input.ini next to the executable and edited in the overlay's "Controller" window (the
// ` menu).
#pragma once

#include <SDL3/SDL.h>

#include <string>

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

// The control a key is bound to (its label, "Cross"), or "" when none (UI mods' hotkeys).
std::string key_use(int scancode);

} // namespace host::input
