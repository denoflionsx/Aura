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

struct LocLanguage {
    LocTable game, ui;
    std::vector<unsigned char> font;
};

void PC_LocUse(const LocLanguage& language);
// Where a translation left out at its first use is told (once each).
void PC_LocSetLog(void (*log)(const char* id, const char* why));

// What a translation has to keep of its English: printf's conversions in order and the {n} places.
std::string PC_LocShape(std::string_view s);
