// Debug overlay (Dear ImGui over the game picture, toggled with F1): frame times, game
// frame rate, and how busy the game, DMA, VU1 and rasterizer threads are, from the
// counters in port/ps2/perf.h. "Copy report" puts a text summary on the clipboard.
#pragma once

#include <SDL3/SDL.h>

#include <string>

namespace host::overlay {

void init(SDL_Window* window, SDL_Renderer* renderer);
// Drawn with SDL_GPU instead (the window presented through the GPU renderer's device): frame()
// builds the windows, render_gpu draws them into `target` (the swapchain texture, in `format`).
void init_gpu(SDL_Window* window, SDL_GPUDevice* device, SDL_GPUTextureFormat format);
void render_gpu(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* target);
void shutdown();

// A window or the menu is open: the mouse pointer is the overlay's (not the game camera's).
bool wants_pointer();

// The windows' scale: the window's height in pixels over 720 (1080p 1.5, 1440p 2) or the screen's
// own scale (display scaling, high DPI), the larger, in quarters, 1 at least; IMOQ_UI_SCALE (--ui-scale) instead. Fonts and the style follow it; sizes code gives in
// pixels go through px().
float ui_scale();
inline float px(float v)
{
    return v * ui_scale();
}

// Textures for drawing in the overlay (UI mods' images): w x h pixels of R, G, B, A bytes. The id
// is ImGui's texture id; 0 when there's no overlay to make one in. Free them together (the GPU
// is waited for first).
unsigned long long make_texture(const unsigned int* rgba, int w, int h);
void free_textures(const unsigned long long* ids, int n);

// Feeds an SDL event to the overlay (F1 toggles it).
void event(const SDL_Event& e);

// A long job's status box (host::set_busy): the title, what it's doing (ps2::status_get) and the
// time so far; an empty title hides it.
void set_busy(const std::string& title);

// Samples the counters and, when the overlay is shown, draws it. Call once per presented
// frame, after the game picture is drawn and before SDL_RenderPresent (or render_gpu).
void frame();

} // namespace host::overlay
