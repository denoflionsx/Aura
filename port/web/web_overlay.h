// The web build's ImGui (docs/web.md): UI mods (port/host/ui_mods*.cpp) and a small window for
// them, in place of the native overlay (port/host/debug_overlay.cpp, SDL and Vulkan). The frame is
// built on the game's thread, as natively (UI mods read the game there); a copy of what it draws
// goes to the canvas's thread, where the WebGPU renderer draws it over the picture.
#pragma once

#include <cstdint>

#include <webgpu/webgpu.h>

namespace ps2 {
struct PadState;
}

namespace webui {

// The game's thread.
void init();
void key(int scancode, int mods, bool down, bool repeat); // (SDL scancodes: the page sends them)
void text(uint32_t codepoint);
void mouse_move(float x, float y);                        // (canvas pixels)
void mouse_button(int button, bool down);                 // (0 left, 1 middle, 2 right)
void wheel(float steps);
void gamepad(bool connected, bool used);
void Filter_Pad(ps2::PadState& pad, uint16_t physical);
bool wants_mouse(); // a window under the pointer: the game's pointer leaves it alone
bool typing();      // a text box or the game's name entry has the keys: the page's pad leaves them
void frame(uint32_t canvas_w, uint32_t canvas_h, float pixel_ratio);

// The canvas's thread, in a render pass over the picture.
bool has_frame();
// map, heads: the renderer's pictures for UI mods (null until made).
void render(WGPUDevice device, WGPUQueue queue, WGPURenderPassEncoder pass, WGPUTextureFormat format,
    WGPUTextureView map, WGPUTextureView heads, uint32_t canvas_w, uint32_t canvas_h);

} // namespace webui
