// Scene capture & double-buffered RenderFrame publication for the native Vulkan renderer.
#pragma once

#include "render/scene_ir.h"

#include <chrono>
#include <cstdint>
#include <memory>

namespace render {

// Enable/disable native Vulkan scene capture (set by host_sdl / backend selection).
void set_vk_active(bool on);
bool vk_active();

// Snapshot pair for display-rate interpolation: prev_frame -> curr_frame at time `curr_time`.
struct FramePair {
    std::shared_ptr<const RenderFrame> prev;
    std::shared_ptr<const RenderFrame> curr;
    std::chrono::steady_clock::time_point prev_time;
    std::chrono::steady_clock::time_point curr_time;
    uint64_t seq = 0;
};

// Called by the Vulkan renderer on the main/display thread to obtain the latest published frame pair.
FramePair acquire_frame_pair();

// Pending invalidation lists drained by VkAssetCache at the start of each render frame.
void drain_invalidations(std::vector<uint64_t>& out_meshes, std::vector<uint64_t>& out_textures);

// Capture raw GS register writes and streaming GIF packets into the active RenderFrame and
// 4 MiB PS2 shadow VRAM (for textures, CLUTs, sprites, fonts, masks, fades, particles, etc.).
void capture_gs_reg(int addr, uint64_t value);
void capture_gif_packet(const void* data, size_t qwc, uint64_t tex_key_hint = 0, uint64_t clut_key_hint = 0);
void capture_gif_path_end();

} // namespace render
