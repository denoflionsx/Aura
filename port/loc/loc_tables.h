// The translation tables (port/loc/loc.cpp), filled by port/ps2/loc_load.cpp at start-up.
#pragma once

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

using LocTable = std::map<std::string, std::string, std::less<>>;

LocTable& PC_LocTable(bool game); // (game: keys and translations as the game's bytes)
void PC_LocSetFont(std::vector<unsigned char> font);

// What a translation has to keep of its English: printf's conversions in order and the {n} places.
std::string PC_LocShape(std::string_view s);
