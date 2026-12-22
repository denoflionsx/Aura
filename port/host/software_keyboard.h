#pragma once

#include <SDL3/SDL.h>

namespace host::SoftwareKeyboard {

bool Active();
const char* Modifier_Label();
bool Bounds(float& x, float& y, float& width, float& height);
bool Event(const SDL_Event& event);
void Update(SDL_Window* window, SDL_Gamepad* controller);
void Draw();

} // namespace host::SoftwareKeyboard
