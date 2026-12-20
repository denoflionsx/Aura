// The translation tables (port/loc/loc.cpp), filled by port/ps2/loc_load.cpp at start-up.
#pragma once

#include <atomic>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

// A translation; whether it keeps its English's shape is checked at its first use, where the
// English is known.
struct LocEntry {
    std::string text;
    mutable std::atomic<signed char> state { 0 }; // (0: not checked yet, 1: used, -1: left out)
};

using LocTable = std::map<std::string, LocEntry, std::less<>>; // (from the id)

LocTable& PC_LocTable(bool game); // (game: translations as the game's bytes)
void PC_LocSetFont(std::vector<unsigned char> font);
// Where a translation left out at its first use is told (once each).
void PC_LocSetLog(void (*log)(const char* id, const char* why));

// What a translation has to keep of its English: printf's conversions in order and the {n} places.
std::string PC_LocShape(std::string_view s);
