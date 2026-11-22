// CCS files as editable folders and back (docs/modernization.md, milestone 7): a C++ port of the
// decomp's tools/assets (asset-research branch: ccs.py, chunks.py, setup_chunks.py,
// frame_chunks.py, frames.py, model.py, collision.py, animation.py, png.py, wav.py), producing
// the same folders (ccs.json, textures/, palettes/, models/, animations/, collisions/,
// frames.json, audio.wav, other.bin) and packing an unedited folder back byte for byte.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace assets {

// A decompressed CCS file into `dir` (created).
void ccs_unpack(const std::vector<uint8_t>& data, const std::filesystem::path& dir);

// A folder ccs_unpack (or the Python tool) wrote, edited or not, back to a CCS file.
std::vector<uint8_t> ccs_pack(const std::filesystem::path& dir);

// An unpacked tree's DATA.BIN members as plain files in the asset overlay's layout (archive.cpp):
// OUT/DATA/<category>/<name>. The count written.
int pack_data_bin(const std::filesystem::path& src, const std::filesystem::path& out);

// STREAM's cutscene archives into DIR/STREAM/ (stream.cpp), from the disc. The count unpacked.
int unpack_stream(const std::filesystem::path& out);

// SNDDATA.BIN's sound banks into DIR/DATA/SNDDATA/ (sound.cpp), from the disc. The count unpacked.
int unpack_sound(const std::filesystem::path& out);

// The voice banks into DIR/VOICE/ and DIR/VOICE_E/ (voice.cpp), from the disc. The count of banks.
int unpack_voice(const std::filesystem::path& out);

} // namespace assets
