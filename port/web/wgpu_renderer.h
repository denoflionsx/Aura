// The web build's WebGPU renderer (stage 3, docs/web.md): the native Vulkan renderer's scene pass
// (port/vk/vk_renderer.cpp) on webgpu.h, drawing the same records with the same Slang shaders
// compiled to WGSL. It runs on the runtime's main thread (port/web/boot.js's worker, which owns the
// canvas): boot.js calls frame() each animation frame, apart from the game's thread.
#pragma once

#include <cstdint>

namespace wgr {

// With the device boot.js made (Module.preinitializedWebGPUDevice) and its canvas (registered as
// "#imoq"): false if anything is missing, and the build draws the software frames instead.
bool init(bool canvas_bgra, bool unclipped_depth);
bool ready();

// One canvas frame: the game's newest records, or the host's picture (pixels: a movie's) when given.
void frame(uint32_t canvas_w, uint32_t canvas_h, bool fixed_aspect,
    const uint32_t* pixels, int pixels_w, int pixels_h, float pixels_aspect);

// Where the last frame put the game's picture on the canvas, in fractions of it: left, top, width,
// height (any thread: the mouse maps through it).
void last_picture_rect(float out[4]);

// UI mods' pictures (any thread): the map's (the last frame drew it); the heads' frame count, and
// that count when a slot was last drawn (as vk_renderer.h's).
bool map_drawn();
unsigned long long heads_frame();
unsigned long long head_drawn(int slot);

} // namespace wgr
