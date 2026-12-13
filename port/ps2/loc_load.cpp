// Reads the mods' LANG/game.json and LANG/ui.json into the translation tables (port/loc/loc.cpp,
// include/pc_loc.h, docs/translations.md), once the mods are mounted.
#include "include/pc_loc.h"
#include "loc/loc_tables.h"
#include "ps2/loc.h"

#include "ps2/ps2_log.h"

#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#include "assets/json.h"
#endif

#include <algorithm>
#include <fstream>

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

// The game's line ends (NULs) and line breaks, which a translation keeps.
std::string lines(const std::string& s)
{
    std::string out;
    for (char c : s) {
        if (c == '\0' || c == '\n') {
            out += c;
        }
    }
    return out;
}

// UTF-8 as the game's Shift-JIS, NUL by NUL.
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

// One LANG/<which>.json over TABLE. GAME: encoded as the game's Shift-JIS.
int read_table(const std::filesystem::path& file, bool game, Table* table)
{
    std::string text;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec) || !read_file(file, &text)) {
        return 0;
    }
    assets::Json json;
    try {
        json = assets::parse(text);
    }
    catch (const std::exception& e) {
        ps2_log("[lang] %s: %s: left out", file.u8string().c_str(), e.what());
        return 0;
    }
    if (!json.is_object()) {
        ps2_log("[lang] %s isn't a JSON object: left out", file.u8string().c_str());
        return 0;
    }
    int count = 0;
    for (const auto& [english_in, value] : json.members()) {
        if (!value.is_string() || value.str().empty() || value.str() == english_in) {
            continue;
        }
        std::string english = english_in, translation = value.str();
        if (game) {
            if (!encode_lines(english_in, &english) || !encode_lines(value.str(), &translation)) {
                ps2_log("[lang] %s: \"%s\": a character the game's text can't hold: left out", file.u8string().c_str(), english_in.c_str());
                continue;
            }
        }
        if (lines(english) != lines(translation)) {
            ps2_log("[lang] %s: \"%s\": the translation needs the same line ends: left out", file.u8string().c_str(), english_in.c_str());
            continue;
        }
        if (PC_LocShape(english) != PC_LocShape(translation)) {
            ps2_log("[lang] %s: \"%s\": the translation needs the same %%-codes and {n} places: left out", file.u8string().c_str(), english_in.c_str());
            continue;
        }
        (*table)[english] = translation;
        count++;
    }
    return count;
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

void PC_LocLoad(const std::vector<std::filesystem::path>& mod_folders)
{
#ifdef IMOQ_HAVE_ASSETS
    for (const std::filesystem::path& mod : mod_folders) {
        std::filesystem::path lang = mod / "LANG";
        std::error_code ec;
        if (!std::filesystem::is_directory(lang, ec)) {
            lang = mod / "lang";
            if (!std::filesystem::is_directory(lang, ec)) {
                continue;
            }
        }
        int game = read_table(lang / "game.json", true, &PC_LocTable(true));
        int ui = read_table(lang / "ui.json", false, &PC_LocTable(false));
        std::string font;
        if (read_file(lang / "font.ttf", &font) && !font.empty()) {
            PC_LocSetFont(std::vector<unsigned char>(font.begin(), font.end()));
        }
        ps2_log("[lang] %s: %d game strings, %d window strings%s", mod.filename().u8string().c_str(), game, ui, font.empty() ? "" : ", a font");
    }
#else
    (void)mod_folders;
#endif
}

