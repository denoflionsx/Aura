// The port's own text, translated by mods' LANG/game.json and LANG/ui.json (include/pc_loc.h,
// docs/translations.md): the lookups, a library of its own so port/net (imoq_net, built alone for
// net_test) has them. port/ps2/loc_load.cpp reads the files at start-up; after that, lookups only
// read (and mark a translation checked, atomically), from any thread.
#include "include/pc_loc.h"
#include "loc/loc_tables.h"

#include <cstring>
#include <mutex>
#include <set>
#include <string_view>
#include <unordered_map>

namespace {

LocTable g_game; // (translations as the game's bytes, NULs included)
LocTable g_ui;
std::vector<unsigned char> g_font;
void (*g_log)(const char* id, const char* why) = nullptr;

// TR("lobby.join", "Join##lobby"): the "##..." part, ImGui's id, stays as it is; kept here
std::mutex g_ids_mutex;
std::unordered_map<std::string, std::string> g_ids;

// The game's line ends (NULs) and line breaks, which a translation keeps.
std::string lines(std::string_view s)
{
    std::string out;
    for (char c : s) {
        if (c == '\0' || c == '\n') {
            out += c;
        }
    }
    return out;
}

// ID's entry in TABLE when its translation fits ENGLISH (checked the first time), or none.
const LocEntry* find(const LocTable& table, const char* id, std::string_view english)
{
    if (!id || table.empty()) {
        return nullptr;
    }
    auto it = table.find(std::string_view(id));
    if (it == table.end()) {
        return nullptr;
    }
    const LocEntry& entry = it->second;
    signed char state = entry.state.load(std::memory_order_acquire);
    if (state == 0) {
        const char* why = lines(english) != lines(entry.text) ? "the translation needs the same line ends"
            : PC_LocShape(english) != PC_LocShape(entry.text) ? "the translation needs the same %-codes and {n} places"
                                                              : nullptr;
        signed char expected = 0;
        state = why ? -1 : 1;
        if (entry.state.compare_exchange_strong(expected, state) && why && g_log) {
            g_log(id, why);
        }
    }
    return state > 0 ? &entry : nullptr;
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

extern "C" const char* PC_LocGame(const char* id, const char* english, size_t length)
{
    const LocEntry* entry = find(g_game, id, std::string_view(english, length));
    return entry ? entry->text.c_str() : english;
}

extern "C" const char* PC_LocUi(const char* id, const char* english, size_t length)
{
    std::string_view text(english, length);
    size_t mark = text.find("##");
    const LocEntry* entry = find(g_ui, id, text.substr(0, mark));
    if (!entry) {
        return english;
    }
    if (mark == std::string_view::npos) {
        return entry->text.c_str();
    }
    std::string key = std::string(id) + '\1' + std::string(text.substr(mark));
    std::lock_guard<std::mutex> lock(g_ids_mutex);
    auto [kept, added] = g_ids.try_emplace(std::move(key));
    if (added) {
        kept->second = entry->text + std::string(text.substr(mark));
    }
    return kept->second.c_str(); // (unordered_map's values stay where they are)
}

extern "C" const char* PC_LocUiText(PC_LocText text)
{
    return text.id && text.text ? PC_LocUi(text.id, text.text, std::strlen(text.text)) : text.text;
}

extern "C" const char* PC_LocGameText(PC_LocText text)
{
    return text.id && text.text ? PC_LocGame(text.id, text.text, std::strlen(text.text)) : text.text;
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

void PC_LocSetLog(void (*log)(const char* id, const char* why))
{
    g_log = log;
}

void PC_LocSetFont(std::vector<unsigned char> font)
{
    g_font = std::move(font);
}

const std::vector<unsigned char>& PC_LocFont()
{
    return g_font;
}
