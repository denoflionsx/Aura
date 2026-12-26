#include "assets/language.h"

#include "assets/ccs.h"
#include "assets/iso.h"
#include "assets/json.h"
#include "assets/language_art.h"
#include "assets/language_text.h"
#include "host/config_file.h"
#include "pc_credits.h"
#include "pc_exec_assets.h"
#include "pc_text.h"
#include "ps2/cdvd.h"
#include "ps2/loc.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <cstring>
#include <fstream>
#include <map>
#include <unordered_map>

namespace fs = std::filesystem;

namespace assets {

namespace {

struct Slot {
    const char** address;
    const char* original;
    int* lines;
    int original_lines;
};

struct Language {
    std::string id, name, pictures;
    int layout = 0;
    std::vector<fs::path> paths;
    std::map<const Slot*, std::string> text;
    std::map<std::string, std::string, std::less<>> words;
    PcCredits credits;
    bool loaded = false;

    Language(std::string id, std::string name, int layout = 0)
        : id(std::move(id)), name(std::move(name)), layout(layout) {}
};

std::vector<Language> sLanguages;
std::map<std::string, std::string> sCatalogs;
std::map<std::string, std::vector<Slot>> sTables;
std::unordered_map<const char*, int> sLines;
std::string sBase;
std::atomic<size_t> sActive { 0 };
std::atomic<Language*> sRequested { nullptr };
void (*sRefresh)();

// Slot numbers follow the game's text registry, including null pointers.
void slots(std::vector<Slot>& out, uint8_t* row, const std::string& type)
{
    int* lines = nullptr;
    for (const PcTextField& field : text_fields(type)) {
        uint8_t* at = row + field.offset;
        if (field.kind == 'i' && field.name && (!std::strcmp(field.name, "line") || !std::strcmp(field.name, "maxLines"))) {
            lines = reinterpret_cast<int*>(at);
        }
        else if (field.kind == 's') {
            auto** strings = reinterpret_cast<const char**>(at);
            for (int index = 0; index < field.count; ++index) {
                out.push_back({ &strings[index], strings[index], lines, lines ? *lines : 0 });
                lines = nullptr;
            }
        }
        else if (field.kind == 't') {
            for (int index = 0; index < field.count; ++index) {
                slots(out, at + index * text_type_size(field.type), field.type);
            }
        }
    }
}

std::string canonical(std::string id)
{
    if (id == "us") {
        return "english";
    }
    if (id == "jp") {
        return "japanese";
    }
    if (id == "kr") {
        return "korean";
    }
    return id;
}

Language* find_language(const std::string& id)
{
    for (auto& language : sLanguages) {
        if (language.id == id) {
            return &language;
        }
    }
    return nullptr;
}

std::string read(const fs::path& path)
{
    std::ifstream input(path, std::ios::binary);
    return { std::istreambuf_iterator<char>(input), {} };
}

void discover(const fs::path& path)
{
    const std::string id = canonical(path.filename().u8string());
    if (id.empty() || id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos) {
        return;
    }
    std::error_code error;
    if (!fs::is_directory(path, error)) {
        return;
    }
    std::string name, pictures;
    if (const auto data = read(path / "language.json"); !data.empty()) {
        const Json manifest = parse(data);
        if (const Json* value = manifest.find("name")) {
            encode_game_text(value->str(), &name);
        }
        if (const Json* value = manifest.find("textures")) {
            pictures = canonical(value->str());
        }
    }
    else if (!fs::exists(path / "retail.json", error) && !fs::exists(path / "ui.json", error) &&
             !fs::exists(path / "game.json", error) && !fs::is_directory(path / "textures", error)) {
        return;
    }
    Language* language = find_language(id);
    if (!language) {
        language = &sLanguages.emplace_back(id, id);
    }
    if (!name.empty()) {
        language->name = std::move(name);
    }
    if (!pictures.empty()) {
        language->pictures = std::move(pictures);
    }
    language->paths.push_back(path);
}

void load_text(Language& language, const std::string& data)
{
    if (data.empty()) {
        return;
    }
    const Json catalog = parse(data);
    for (const auto& [table, strings] : catalog.members()) {
        if (table == "credits") {
            language.credits.Load(strings);
            continue;
        }
        const auto found = sTables.find(table);
        if (found == sTables.end() && table != "words") {
            ps2_log("[language] Unknown table %s in %s", table.c_str(), language.id.c_str());
            continue;
        }
        for (const auto& [key, value] : strings.members()) {
            std::string text;
            if (!value.is_string() || !encode_game_text(value.str(), &text)) {
                ps2_log("[language] Invalid translation %s/%s", table.c_str(), key.c_str());
                continue;
            }
            // Older Japanese installations expanded the trade stars into emoticons.
            if (table == "menumsg.tradeMenuStr" && language.id == "japanese") {
                constexpr auto stars = "%9%A%9%A%9%A%9%A";
                const auto old = Decode_Language_Text(stars, "jp");
                if (text.compare(0, old.size(), old) == 0) {
                    text.replace(0, old.size(), stars);
                }
            }
            // Readers of multi-line messages expect additional terminating NULs.
            text.append(4, '\0');
            if (table == "words") {
                language.words[key] = std::move(text);
                continue;
            }
            size_t index;
            auto end = key.data() + key.size();
            auto parsed = std::from_chars(key.data(), end, index);
            if (parsed.ec != std::errc() || parsed.ptr != end || index >= found->second.size()) {
                ps2_log("[language] Unknown slot %s/%s", table.c_str(), key.c_str());
                continue;
            }
            const Slot& slot = found->second[index];
            if (slot.original) {
                language.text[&slot] = std::move(text);
            }
        }
    }
}

void select_language(size_t index)
{
    ps2::HostAllocScope host;
    auto& language = sLanguages[index];
    if (!language.loaded) {
        if (auto catalog = sCatalogs.extract(language.id)) {
            try {
                load_text(language, catalog.mapped());
            }
            catch (const std::exception& ex) {
                ps2_log("[language] %s catalog: %s", language.id.c_str(), ex.what());
            }
        }
        for (const fs::path& path : language.paths) {
            try {
                load_text(language, read(path / "retail.json"));
            }
            catch (const std::exception& ex) {
                ps2_log("[language] %s: %s", path.u8string().c_str(), ex.what());
            }
        }
        auto index_lines = [](const auto& entries) {
            for (const auto& [key, value] : entries) {
                sLines[value.c_str()] = 1 + static_cast<int>(std::count(value.begin(), value.end() - 4, '\0'));
            }
        };
        index_lines(language.text);
        index_lines(language.words);
        language.loaded = true;
    }

    // Never undo a TEXT mod or a pointer replaced by gameplay.
    for (const auto& [slot, value] : sLanguages[sActive].text) {
        if (*slot->address == value.c_str()) {
            *slot->address = slot->original;
            if (slot->lines) {
                *slot->lines = slot->original_lines;
            }
        }
    }
    sActive = index;
    for (const auto& [slot, value] : language.text) {
        if (*slot->address == slot->original) {
            *slot->address = value.c_str();
            if (slot->lines) {
                *slot->lines = sLines.at(value.c_str());
            }
        }
    }
    auto& game = PC_Executable_Assets();
    game.LanguageId = language.id.c_str();
    game.Language = language.layout;
    game.Credits = &language.credits;
    game.Word = [](const char* key) -> const char* {
        const auto& words = sLanguages[sActive].words;
        auto it = words.find(key);
        return it == words.end() ? nullptr : it->second.c_str();
    };
    game.TextLines = [](const char* text) {
        auto it = sLines.find(text);
        return it == sLines.end() ? 0 : it->second;
    };
    PC_LocLoadLanguage(language.id, language.paths);
    const std::string& pictures = language.pictures.empty() ? language.id : language.pictures;
    auto* source = find_language(pictures);
    const auto& actual = select_artwork(pictures, source ? source->paths : language.paths, language.paths);
    const auto* layout = find_language(actual);
    game.Pictures = layout ? layout->layout : 0;
    game.JapaneseArtwork = actual == "japanese";
    if (sRefresh) {
        sRefresh();
    }
    ps2_log("[language] %s: %zu texts, %zu words, artwork %s", language.id.c_str(), language.text.size(), language.words.size(), actual.c_str());
}

} // namespace

const std::string& language_disc()
{
    return sBase;
}

bool language_prepare(const std::vector<std::string>& discs)
{
    ps2::HostAllocScope host;
    sBase = canonical(region_of_boot_file(ps2::cdvd_boot_file()));
    if (sBase.empty()) {
        sBase = "english";
    }
    const bool imported = Import_Languages(sBase, discs);
    // Read the base before mod archives are mounted.
    for (const char* id : { "pal", "french", "german", "italian", "spanish", "japanese", "korean" }) {
        auto catalog = Retail_Catalog(id);
        if (!catalog.empty()) {
            sCatalogs.emplace(id, std::move(catalog));
        }
    }
    text_tables([](const std::string& unit, const PcTextTable& table) {
        const std::string type = table.type ? table.type : "";
        auto& entries = sTables[unit + "." + table.name];
        if (type == "s") {
            auto** strings = static_cast<const char**>(table.address);
            for (size_t index = 0; index < table.bytes / sizeof(*strings); ++index) {
                entries.push_back({ &strings[index], strings[index], nullptr, 0 });
            }
        }
        else if (type.compare(0, 2, "T:") == 0) {
            const auto name = type.substr(2);
            const size_t size = text_type_size(name);
            for (size_t offset = 0; size && offset + size <= table.bytes; offset += size) {
                slots(entries, static_cast<uint8_t*>(table.address) + offset, name);
            }
        }
    });
    return imported;
}

void language_start(const std::string& name, void (*refresh)())
{
    ps2::HostAllocScope host;
    sLanguages = { { "english", "English (US)" }, { "pal", "English (PAL)" }, { "french", "French", 1 }, { "german", "German", 2 },
                   { "italian", "Italian", 3 }, { "spanish", "Spanish", 4 }, { "japanese", "Japanese" }, { "korean", "Korean" } };
    sRefresh = refresh;
    for (const fs::path& mod : mods_folders()) {
        std::error_code error;
        fs::path root = mod / "LANG";
        if (!fs::is_directory(root, error)) {
            root = mod / "lang";
        }
        std::vector<fs::path> paths;
        for (const auto& entry : fs::directory_iterator(root, error)) {
            paths.push_back(entry.path());
        }
        std::sort(paths.begin(), paths.end());
        for (const auto& path : paths) {
            try {
                discover(path);
            }
            catch (const std::exception& ex) {
                ps2_log("[language] %s: %s", path.u8string().c_str(), ex.what());
            }
        }
    }
    sLanguages.erase(std::remove_if(sLanguages.begin(), sLanguages.end(), [](const Language& language) {
        return language.id != "english" && !sCatalogs.count(language.id) && language.paths.empty();
    }), sLanguages.end());
    Language* language = find_language(name.empty() ? sBase : canonical(name));
    if (!language) {
        language = find_language(sBase);
        if (!language) {
            language = &sLanguages.front();
        }
        ps2_log("[language] Language unavailable, using %s. Import regional discs in Aura Settings.", language->id.c_str());
    }
    select_language(static_cast<size_t>(language - sLanguages.data()));
}

size_t language_count()
{
    return sLanguages.size();
}

LanguageOption language_option(size_t index)
{
    const auto& language = sLanguages[index];
    return { language.id, language.name, index == sActive };
}

// The overlay runs on the host thread. Only swap game pointers between frames.
void language_request(const std::string& id)
{
    sRequested = find_language(canonical(id));
}

void language_poll()
{
    if (const auto* language = sRequested.exchange(nullptr)) {
        ps2::HostAllocScope host;
        select_language(static_cast<size_t>(language - sLanguages.data()));
        host::config::set("language", language->id);
    }
}

const std::string& language_name()
{
    static const std::string english = "English (US)";
    return sLanguages.empty() ? english : sLanguages[sActive].name;
}

const std::string& language_step(int direction)
{
    static const std::string empty;
    if (sLanguages.empty()) {
        return empty;
    }
    select_language((sActive + sLanguages.size() + direction) % sLanguages.size());
    return sLanguages[sActive].id;
}

const std::string& language_pictures()
{
    return artwork_language();
}

} // namespace assets
