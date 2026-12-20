// The game in French, German, Italian or Spanish, from the player's own European discs: their
// programs hold every language's text, the Quarantine disc the pictures with words. The first start in a language copies them into
// languages/<language>.zip; each start reads the text from there (language_tables.inc says where
// it is) and puts it in the game's tables.
#pragma once

#include <array>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

struct PcTextTable; // (port/include/pc_text.h)
struct PcTextField;

namespace assets {

// "french", "german", "italian", "spanish": 0-3; -1 for English or a name that isn't one.
int language_index(const std::string& name);

// Reads the language's text, before mods change the game's (language_apply puts it in after them).
// `pack` is made, or given the volumes it lacks, from the European ones of the disc images `chosen`
// and those in `folders`. False, with why, when there's nothing to read.
bool language_load(const std::string& name, const std::filesystem::path& pack, const std::vector<std::filesystem::path>& folders,
    const std::vector<std::string>& chosen, std::string* why);

// For the window that asks for the discs (host::ask_language_discs): which volumes the pack has,
// the European disc image of each volume among those language_load would look at (or empty), and
// the volume of a European disc by its executable (1 Infection ... 4 Quarantine, 0 none of them).
std::array<bool, 4> language_pack_volumes(const std::filesystem::path& pack);
std::array<std::string, 4> language_find_discs(const std::vector<std::filesystem::path>& folders, const std::vector<std::string>& chosen);
int european_volume_of(const std::string& boot);

// The text into the game's tables, but for what a mod changed.
void language_apply();

// The first scene's translated picture in the Japanese voices' bank too (once that's in the game's tables).
void language_japanese_scenes();

// Its letters past ASCII, made from the game's own font (call it once that's loaded, a mod's over it)
// and the game's letter spacing.
void language_fonts(const short* spacing_large, const short* spacing_small);

bool language_on(); // (language_load succeeded)

// text.cpp's registry
const std::vector<PcTextField>& text_fields(const std::string& type);
size_t text_type_size(const std::string& type);
void text_tables(const std::function<void(const std::string& unit, const PcTextTable&)>& visit);

} // namespace assets
