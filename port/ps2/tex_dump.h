// Texture dumping (--dump-textures DIR): see tex_dump.cpp.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace gs::texdump {

bool enabled(); // IMOQ_TEX_DUMP names a folder

// A texture's key: its indices (one byte each), size and depth, not its palette.
uint64_t key(uint32_t bits, uint32_t w, uint32_t h, const uint8_t* indices);

uint64_t Palette_Key(const uint32_t* palette, size_t count);
std::string Pair_Name(uint64_t texture, uint64_t palette);

// Runtime dump in GS upload order. One byte per index.
void note(uint64_t texture, uint64_t tex0, uint32_t w, uint32_t h, const uint8_t* indices, const uint32_t* palette);
void Finish();

// Never overwrite a modder's edits.
bool write_now(const std::filesystem::path& path, uint32_t w, uint32_t h, const std::vector<uint8_t>& indices, const std::vector<uint32_t>& palette);

} // namespace gs::texdump
