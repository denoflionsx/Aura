// On-screen controls for touch screens (docs/android.md): a stick where the left thumb lands, the
// PS2 pad's buttons, the camera by dragging and pinching, and taps as the mouse's clicks.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>

namespace host::touch {

enum Mode { AUTO, ON, OFF }; // AUTO: on Android, until a gamepad is used

void init(SDL_Window* window);
void set(int mode, float size); // (input.cpp's settings: the Controller window)

// SDL's events; true when it was a finger's (nothing else needs it).
bool event(const SDL_Event& e);
// Once a frame, before the pad is read.
void update();

bool visible();
bool in_use(); // the last input was a finger's (the controls may be hidden behind a window)
float chat_width(); // how far from the left the chat's lines can go
// What the fingers hold: the pad's buttons (PS2 bits) and the left stick (-1..1 each way).
uint16_t buttons();
void stick(float* x, float* y);

void draw(); // inside an ImGui frame, under its windows

} // namespace host::touch
