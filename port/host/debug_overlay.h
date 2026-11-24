// Debug overlay & Graphics/HUD settings UI (Dear ImGui over the game picture).
#pragma once

#include <SDL3/SDL.h>

#include <string>

#ifdef IMOQ_VULKAN
#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <volk.h>
namespace vk {
class Renderer;
}
#endif

namespace host::overlay {

void init(SDL_Window* window, SDL_Renderer* renderer);
void init_gpu(SDL_Window* window, SDL_GPUDevice* device, SDL_GPUTextureFormat format);
void render_gpu(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* target);
#ifdef IMOQ_VULKAN
void init_vulkan(SDL_Window* window, vk::Renderer* renderer);
void render_vulkan(VkCommandBuffer cmd);
#endif
void shutdown();

// Notify overlay of OS DPI / display scale change.
void on_dpi_changed();

// A window, the menu, or HUD layout edit mode is open: mouse pointer belongs to overlay.
bool wants_pointer();

// Current effective UI scale (OS DPI * user ImGui scale). Sizes given in logical pixels go through px().
float ui_scale();
inline float px(float v)
{
    return v * ui_scale();
}

// Feeds an SDL event to the overlay (` toggles menu, F2 toggles Graphics & Display).
void event(const SDL_Event& e);

// A long job's status box (host::set_busy).
void set_busy(const std::string& title);

// Samples counters and builds ImGui draw data for this frame.
void frame();

} // namespace host::overlay
