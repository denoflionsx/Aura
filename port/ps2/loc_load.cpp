#include "include/pc_loc.h"
#include "loc/loc_tables.h"
#include "ps2/loc.h"

#include "ps2/ps2_log.h"

#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#include "assets/json.h"
#include "assets/language.h"
#endif

#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>

namespace {

using Table = LocTable;

#ifdef IMOQ_HAVE_ASSETS
bool read_file(const std::filesystem::path& p, std::string* out)
{
    std::ifstream f(p, std::ios::binary);
    if (!f) {
        return false;
    }
    out->assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

// Preserve embedded line endings.
bool encode_lines(const std::string& utf8, std::string* out)
{
    out->clear();
    size_t at = 0;
    for (;;) {
        size_t nul = utf8.find('\0', at);
        std::string piece;
        if (!assets::encode_game_text(utf8.substr(at, nul == std::string::npos ? std::string::npos : nul - at), &piece)) {
            return false;
        }
        *out += piece;
        if (nul == std::string::npos) {
            return true;
        }
        *out += '\0';
        at = nul + 1;
    }
}

// A table's JSON over TABLE. GAME: encoded as the game's text. WHERE: its name in the log.
int parse_table(const std::string& text, const std::string& where, bool game, Table* table)
{
    assets::Json json;
    try {
        json = assets::parse(text);
    }
    catch (const std::exception& e) {
        ps2_log("[lang] %s: %s: left out", where.c_str(), e.what());
        return 0;
    }
    if (!json.is_object()) {
        ps2_log("[lang] %s isn't a JSON object: left out", where.c_str());
        return 0;
    }
    int count = 0;
    for (const auto& [id, value] : json.members()) {
        if (!value.is_string() || value.str().empty()) {
            continue;
        }
        std::string translation = value.str();
        if (game && !encode_lines(value.str(), &translation)) {
            ps2_log("[lang] %s: \"%s\": a character the game's text can't hold: left out", where.c_str(), id.c_str());
            continue;
        }
        (*table)[id].text = std::move(translation); // (its shape: checked at its first use, loc.cpp)
        count++;
    }
    return count;
}

// One LANG/<which>.json over TABLE.
int read_table(const std::filesystem::path& file, bool game, Table* table)
{
    std::string text;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec) || !read_file(file, &text)) {
        return 0;
    }
    return parse_table(text, file.u8string(), game, table);
}

void log_misfit(const char* id, const char* why)
{
    ps2_log("[lang] \"%s\": %s: the English is shown", id, why);
}
#endif

} // namespace

std::string PC_LocGameToUi(const std::string& game)
{
#ifdef IMOQ_HAVE_ASSETS
    if (std::any_of(game.begin(), game.end(), [](char c) { return static_cast<unsigned char>(c) >= 0x80; })) {
        return assets::decode_game_text(game);
    }
#endif
    return game;
}

void PC_LocLoadLanguage(const std::string& id, const std::vector<std::filesystem::path>& paths)
{
#ifdef IMOQ_HAVE_ASSETS
    static std::map<std::string, LocLanguage> languages;
    auto [entry, added] = languages.try_emplace(id);
    auto& tables = entry->second;
    if (!added) {
        PC_LocUse(tables);
        return;
    }
    if (languages.size() == 1) {
        PC_LocSetLog(log_misfit);
    }
    if (const auto text = assets::language_text(id, "game"); !text.empty()) {
        parse_table(text, id, true, &tables.game);
    }
    if (const auto text = assets::language_text(id, "ui"); !text.empty()) {
        parse_table(text, id, false, &tables.ui);
    }
    auto add = [&](const std::filesystem::path& dir) {
        read_table(dir / "game.json", true, &tables.game);
        read_table(dir / "ui.json", false, &tables.ui);
        std::string font;
        if (read_file(dir / "font.ttf", &font) && !font.empty()) {
            tables.font.assign(font.begin(), font.end());
        }
    };
    for (const auto& path : paths) {
        add(path);
    }
    // Legacy unscoped translations still override every language.
    for (const auto& mod : assets::mods_folders()) {
        std::error_code error;
        add(mod / (std::filesystem::is_directory(mod / "LANG", error) ? "LANG" : "lang"));
    }
    PC_LocUse(tables);
#else
    (void)id;
    (void)paths;
#endif
}
