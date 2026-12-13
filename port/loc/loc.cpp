// The port's own text, translated by mods' LANG/game.json and LANG/ui.json (include/pc_loc.h,
// docs/translations.md): the lookups, a library of its own so port/net (imoq_net, built alone for
// net_test) has them. port/ps2/loc_load.cpp reads the files at start-up; after that, lookups only
// read, from any thread.
#include "include/pc_loc.h"
#include "loc/loc_tables.h"

#include <cstring>
#include <mutex>
#include <set>
#include <string_view>
#include <unordered_map>

namespace {

LocTable g_game; // (keys and translations as the game's bytes, NULs included)
LocTable g_ui;
std::vector<unsigned char> g_font;

// TR("Join##lobby"): the "##..." part, ImGui's id, stays as it is; translated once, kept here
std::mutex g_ids_mutex;
std::unordered_map<std::string, std::string> g_ids;

const char* look_up(const LocTable& table, const char* english, size_t length)
{
    if (table.empty()) {
        return english;
    }
    auto it = table.find(std::string_view(english, length));
    return it == table.end() ? english : it->second.c_str();
}

} // namespace

// What a translation has to keep: printf's conversions in order and the {n} places (any order).
std::string PC_LocShape(std::string_view s)
{
    std::string conversions;
    std::multiset<std::string_view> places;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%') {
            size_t j = i + 1;
            while (j < s.size() && std::string_view("-+ #0123456789.*hlLzjt").find(s[j]) != std::string_view::npos) {
                j++;
            }
            if (j < s.size()) {
                conversions.append(s.substr(i, j + 1 - i));
                conversions += '|';
            }
            i = j;
        }
        else if (s[i] == '{') {
            size_t close = s.find('}', i);
            if (close != std::string_view::npos && close > i + 1 && s.substr(i + 1, close - i - 1).find_first_not_of("0123456789") == std::string_view::npos) {
                places.insert(s.substr(i, close + 1 - i));
                i = close;
            }
        }
    }
    for (std::string_view p : places) {
        conversions += p;
    }
    return conversions;
}

extern "C" const char* PC_LocGame(const char* english, size_t length)
{
    return look_up(g_game, english, length);
}

extern "C" const char* PC_LocUi(const char* english, size_t length)
{
    if (g_ui.empty()) {
        return english;
    }
    std::string_view text(english, length);
    size_t id = text.find("##");
    if (id == std::string_view::npos) {
        return look_up(g_ui, english, length);
    }
    auto it = g_ui.find(text.substr(0, id));
    if (it == g_ui.end()) {
        return english;
    }
    std::lock_guard<std::mutex> lock(g_ids_mutex);
    auto [kept, added] = g_ids.try_emplace(std::string(text));
    if (added) {
        kept->second = it->second + std::string(text.substr(id));
    }
    return kept->second.c_str(); // (unordered_map's values stay where they are)
}

extern "C" const char* PC_LocUiText(const char* english)
{
    return english ? PC_LocUi(english, std::strlen(english)) : english;
}

extern "C" const char* PC_LocGameText(const char* english)
{
    return english ? PC_LocGame(english, std::strlen(english)) : english;
}

std::string PC_LocFormat(const char* text, std::initializer_list<std::string> args)
{
    std::string out;
    for (const char* p = text; *p; p++) {
        if (*p == '{') {
            const char* q = p + 1;
            size_t n = 0;
            while (*q >= '0' && *q <= '9') {
                n = n * 10 + static_cast<size_t>(*q - '0');
                q++;
            }
            if (q > p + 1 && *q == '}' && n < args.size()) {
                out += *(args.begin() + n);
                p = q;
                continue;
            }
        }
        out += *p;
    }
    return out;
}

LocTable& PC_LocTable(bool game)
{
    return game ? g_game : g_ui;
}

void PC_LocSetFont(std::vector<unsigned char> font)
{
    g_font = std::move(font);
}

const std::vector<unsigned char>& PC_LocFont()
{
    return g_font;
}
