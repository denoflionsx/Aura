// Start-up side of the port's translations (include/pc_loc.h; the loading: port/ps2/loc_load.cpp, the lookups: port/loc/loc.cpp).
#pragma once

#include <filesystem>
#include <vector>

// The port's own text in French, German, Italian or Spanish (0-3, assets::language_index), built into
// the game from lang/<language>/. Before PC_LocLoad, whose mods go over it. GAME: the game's
// strings, once assets::language_load has made their accented letters known; else the windows', any
// time. -1: English again, both.
void PC_LocLoadLanguage(int language, bool game);

// Reads every mounted mod's LANG/ (later mods over earlier), at start-up once the mods are mounted.
void PC_LocLoad(const std::vector<std::filesystem::path>& mod_folders);

// The last mod's LANG/font.ttf, for the ImGui windows' letters the built-in font lacks (empty: none).
const std::vector<unsigned char>& PC_LocFont();
