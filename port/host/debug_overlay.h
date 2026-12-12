// Debug overlay & Graphics/HUD settings UI (Dear ImGui over the game picture).
#pragma once

#include <SDL3/SDL.h>

#include <functional>
#include <string>

#ifdef IMOQ_VULKAN
#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <volk.h>
namespace vk { class Renderer; }
#endif

namespace host::overlay {

bool pickup_toasts_update();
void draw_pickup_toasts();
bool auto_attack_marker_wanted();
void draw_auto_attack_marker();

void init(SDL_Window* window, SDL_Renderer* renderer);
#ifdef IMOQ_VULKAN
void init_vulkan(SDL_Window* window, vk::Renderer* renderer);
void shader_progress(VkCommandBuffer cmd, unsigned count, float elapsed_seconds);
void render_vulkan(VkCommandBuffer cmd);
#endif
void shutdown();

void on_dpi_changed();
bool wants_pointer();
// For fingers (port/host/touch.cpp): whether a window is at this place; whether a screen of the
// host's own is up (the first start's setup, a wait); the menu bar opened or closed.
bool window_at(float x, float y);
// Scrolls the window there by a drag of dy (0: only asks). False where nothing scrolls, and on a
// title bar or scrollbar, which are dragged themselves.
bool scroll_at(float x, float y, float dy);
bool screen_up();
void toggle_menu();
void close_menu();
bool Controller_Menu();
void Toggle_Controller_Menu();
float ui_scale();
inline float px(float v) { return v * ui_scale(); }

// Fill the upload buffer with RGBA pixels. Free textures in batches to share the GPU wait.
using TextureWriter = std::function<void(unsigned int*)>;
unsigned long long make_texture(int w, int h, const TextureWriter& write);
void free_textures(const unsigned long long* ids, int n);
// UI mods' map picture (the Vulkan renderer's: the minimap layer drawn alone, a square): asks the
// renderer to keep drawing it (for a second after the last call) and gives its texture id, 0 when
// there's none (another renderer, or not drawn yet).
unsigned long long map_texture();
// UI mods' portraits: the party's heads picture (ImGui texture, 0 without one: another renderer),
// marking that a mod draws portraits (the game draws the heads meanwhile); whether slot `slot` of it
// was drawn lately (its head is there).
unsigned long long heads_texture();
void want_heads();
bool head_ready(int slot);
// The overlay's font atlas is rebuilt when the UI scale changes, dropping fonts added to it (UI
// mods' own): this counts the rebuilds, so they're added again.
unsigned fonts_generation();

void event(const SDL_Event& e);
// The overlay's own use of a key (SDL scancode, SDL_Keymod), "" when none: UI mods' hotkeys don't take it.
std::string key_use(int sc, int mods);
void set_busy(const std::string& title);
// A screen of the host's own drawn in the overlay's frame while set (the first start's setup
// screen, port/host/setup_screen.cpp); null: none.
void set_modal(void (*draw)());
// Asks the player to confirm a restart of the game (from its boot, as a console reset: the game
// starts again with the same command line) or quitting it (issue #12); on Yes it's done.
void ask_restart();
void ask_quit();
void frame();

// Whether the overlay is shown and the mouse is over one of its windows (input.cpp leaves the
// mouse to it then).
bool mouse_wanted();

} // namespace host::overlay
