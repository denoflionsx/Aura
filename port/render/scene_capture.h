// Scene capture & double-buffered RenderFrame publication for the native Vulkan renderer.
#pragma once

#include "render/scene_ir.h"

#include <string>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>

struct PcFontRun;

namespace render {

// Shared by scene signatures and the bake cache. Mix whole words, then the remaining bytes.
constexpr uint64_t kHashSeed = 14695981039346656037ull;

inline uint64_t Hash_Bytes(uint64_t hash, const void* data, size_t size)
{
    const auto* bytes = static_cast<const uint8_t*>(data);
    while (size >= sizeof(uint64_t)) {
        uint64_t word;
        std::memcpy(&word, bytes, sizeof(word));
        hash = (hash ^ word) * 1099511628211ull;
        bytes += sizeof(word);
        size -= sizeof(word);
    }
    for (size_t index = 0; index < size; ++index) {
        hash = (hash ^ bytes[index]) * 1099511628211ull;
    }
    return hash;
}

std::filesystem::path Lighting_Cache_Directory();
void Write_Lighting_Cache(const std::filesystem::path& path, const void* header, size_t header_bytes, const void* data, size_t bytes);

void set_vk_active(bool on);
bool vk_active();
void Load_Fonts(bool custom);
// UI mods' map picture: a mod drew it this frame (the host); whether one did in the last second.
void want_map();
bool map_wanted();
// UI mods' portraits (the party's heads): a mod drew one this frame (the host); whether one did in
// the last second.
void want_heads();
bool heads_wanted();
// Tests (IMOQ_TEST_WEAPON_VIEW, port/game/heads.cpp): the file to save the heads picture to, once ("": none).
std::string take_heads_save();
// Holding the picture (seamless room changes, port/game/room_carry.cpp): while on, the renderer shows
// the last picture it drew again instead of the game's frames (a door change's fade and setup); it
// lets go by itself after 90 of the game's frames or 3 seconds. Only the Vulkan renderer holds one.
void hold_picture(bool on);
// Let go once the game draws a scene again (a frame with a room's meshes), not before.
// let_go (or null) is told when it does, with the static meshes of the frame that let it go: the
// runtime calls no game code itself (it builds without the game, IMOQ_BUILD_GAME off).
void hold_picture_until_drawn(void (*let_go)(int static_meshes));
bool picture_held();
// (the capture's) the heads slot a camera is, between the heads layers' tags; -1 otherwise.
int8_t head_slot_of(const void* camera_id);

struct FramePair {
    std::shared_ptr<const RenderFrame> prev, curr;
    std::chrono::steady_clock::time_point prev_time, curr_time;
    uint64_t seq = 0;
};

FramePair acquire_frame_pair();

void capture_gs_reg(int addr, uint64_t value);
void capture_gif_packet(const void* data, size_t qwc, const PcFontRun* text = nullptr);
void capture_gif_path_end();
void capture_tex_upload(const void* key, const void* data, uint32_t qwc, uint64_t bitbltbuf, uint64_t trxpos, uint64_t trxreg, uint32_t upload_epoch = 0);

// Shared PS2 static-mesh strip decoder (used for both dynamic snapshots and GPU VBO cache).
bool build_static_tris(const int16_t* vertex, const int8_t* normal, const uint8_t* color,
    const uint16_t* st, uint32_t vertex_num, uint32_t model_type, float vertex_scale,
    std::vector<StaticVertex>& out, bool& uv_unit_u, bool& uv_unit_v,
    std::vector<int8_t>* out_tri_signs = nullptr);

} // namespace render
