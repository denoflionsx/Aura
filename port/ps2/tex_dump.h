// Texture dumping (--dump-textures DIR): see tex_dump.cpp.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace gs::texdump {

bool enabled(); // IMOQ_TEX_DUMP names a folder

// A texture's key: its indices (one byte each), size and depth, not its palette.
uint64_t key(uint32_t bits, uint32_t w, uint32_t h, const uint8_t* indices);

// A paletted texture the game drew with (psm T8, T4, T8H, T4HL, T4HH; where it was in GS memory):
// raw, its w x h indices (one per element, as an identity palette decodes them); palette, the
// 256 (or 16) A8B8G8R8 colours it was drawn with. Written once per key, by another thread.
void note(uint32_t psm, uint32_t tbp, uint32_t cbp, uint32_t w, uint32_t h, const uint32_t* raw, const uint32_t* palette);

// One texture written now (--dump-all-textures): DIR/<key>.png as note() writes them, unless
// there already; a line in DIR/index.tsv saying where it's from. Whether it was written.
bool write_now(const std::filesystem::path& dir, uint64_t key, uint32_t w, uint32_t h, uint32_t bits, const uint8_t* indices, const uint32_t* palette,
    const std::string& where);

} // namespace gs::texdump
