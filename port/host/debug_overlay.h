// Debug overlay & Graphics/HUD settings UI (Dear ImGui over the game picture).
#pragma once

#include <SDL3/SDL.h>

#include <string>

#ifdef IMOQ_VULKAN
#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <volk.h>
namespace vk { class Renderer; }
#endif

namespace host::overlay {

void init(SDL_Window* window, SDL_Renderer* renderer);
#ifdef IMOQ_VULKAN
void init_vulkan(SDL_Window* window, vk::Renderer* renderer);
void render_vulkan(VkCommandBuffer cmd);
#endif
void shutdown();

void on_dpi_changed();
bool wants_pointer();
float ui_scale();
inline float px(float v) { return v * ui_scale(); }

void event(const SDL_Event& e);
void set_busy(const std::string& title);
void frame();

} // namespace host::overlay
