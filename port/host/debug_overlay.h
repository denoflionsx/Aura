// Debug overlay (Dear ImGui over the game picture, toggled with F1): frame times, game
// frame rate, and how busy the game, DMA, VU1 and rasterizer threads are, from the
// counters in port/ps2/perf.h. "Copy report" puts a text summary on the clipboard.
#pragma once

#include <SDL3/SDL.h>

namespace host::overlay {

void init(SDL_Window* window, SDL_Renderer* renderer);
void shutdown();

// Feeds an SDL event to the overlay (F1 toggles it).
void event(const SDL_Event& e);

// Samples the counters and, when the overlay is shown, draws it. Call once per presented
// frame, after the game picture is drawn and before SDL_RenderPresent.
void frame();

} // namespace host::overlay
