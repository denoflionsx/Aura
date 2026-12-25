#include "assets/language_text.h"
#include "assets/elf.h"
#include "assets/json.h"
#include "assets/language.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace assets {
namespace {

using Banks = std::map<std::string, std::string>;

std::vector<std::string> Split(const std::string& text, char separator = '\0')
{
    std::vector<std::string> parts;
    size_t start = 0;
    for (;;) {
        const size_t end = text.find(separator, start);
        parts.push_back(text.substr(start, end - start));
        if (end == std::string::npos) {
            return parts;
        }
        start = end + 1;
    }
}

void Replace(std::string& text, const std::string& from, const std::string& to)
{
    for (size_t at = 0; (at = text.find(from, at)) != std::string::npos; at += to.size()) {
        text.replace(at, from.size(), to);
    }
}

// The port indexes these rows in 16-byte cells, even on the Japanese and Korean discs.
std::string Menu_Cells(const std::string& name, const std::string& base, std::string raw, bool japanese)
{
    if (!japanese && name == "dialogPgRace") {
        std::string first = raw.substr(0, 18);
        first.erase(std::remove(first.begin(), first.end(), ' '), first.end());
        first.resize(18, ' ');
        raw.replace(0, 18, first);
    }
    const auto rows = Split(raw);
    const auto originals = Split(base);
    const size_t width = name == "gtHackStr" ? 12 : 18;
    const char* space = japanese ? "\x81\x40" : "\xA1\xA1";
    std::string result;
    for (size_t index = 0; index < std::min(rows.size(), originals.size()); ++index) {
        const auto& row = rows[index];
        const auto& original = originals[index];
        if (index) {
            result += '\0';
        }
        if (original.empty() || original.size() % 16 || row.size() < width) {
            result += row;
            continue;
        }
        for (size_t column = 0; column < original.size() / 16; ++column) {
            size_t start = column * width, end = start + width;
            if (japanese && name == "equipChangeStr") {
                constexpr size_t boundaries[] = { 0, 12, 36, 46, 72 };
                start = boundaries[column];
                end = boundaries[column + 1];
            }
            std::string cell = start < row.size() ? row.substr(start, end - start) : original.substr(column * 16, 16);
            while (!cell.empty()) {
                if (cell.back() == ' ') {
                    cell.pop_back();
                }
                else if (cell.size() >= 2 && !cell.compare(cell.size() - 2, 2, space)) {
                    cell.resize(cell.size() - 2);
                }
                else {
                    break;
                }
            }
            if (cell.size() > 16) {
                if (name == "statusMenuStr" && original.size() == 16) {
                    return raw;
                }
                throw std::runtime_error("Invalid menu cell in " + name);
            }
            cell.resize(16, ' ');
            result += cell;
        }
    }
    return result;
}

std::string Extract(const Banks& banks, const std::string& language, const std::string& table, const Json& entry)
{
    const auto& reference = entry.is_array() ? entry[0].str() : entry.str();
    if (reference.front() == '!') {
        return reference.substr(1);
    }
    std::string raw;
    // volume + bank + hex offset, optionally followed by a decimal length or another line.
    for (const auto& part : Split(reference, '+')) {
        const auto& bank = banks.at(part.substr(0, 2));
        const size_t start = std::stoul(part.substr(2), nullptr, 16);
        const size_t colon = part.find(':');
        const size_t end = colon == std::string::npos ? bank.find('\0', start) : start + std::stoul(part.substr(colon + 1));
        if (end >= bank.size() || bank[end]) {
            throw std::runtime_error("Unterminated text at " + part);
        }
        raw.append(bank, start, end - start);
        raw += '\0';
    }
    raw.pop_back();
    if (entry.is_array()) {
        // The US star icons are Japanese emoticon escapes.
        if (entry[1].str() == "tradeMenuStr") {
            return entry[2].str().substr(0, 24) + Decode_Language_Text(raw.substr(18, 16), language);
        }
        raw = Menu_Cells(entry[1].str(), entry[2].str(), raw, language == "jp");
    }
    else if (table == "menumsg.statusBeffStr" && (language == "jp" || language == "kr")) {
        raw.insert(raw.rfind('\0'), 1, '\0');
    }
    else if (table == "msgtbl.pcMsg25_26" && language == "jp") {
        std::replace(raw.begin(), raw.end(), '0', '\0');
    }
    else if (table == "menumsg.dialogContinue" && language == "italian") {
        raw.insert(8, 8, ' ');
        raw.resize(32, ' ');
    }
    std::string text = Decode_Language_Text(raw, language);
    if (table.rfind("sdmng.saveSysMsg", 0) == 0) {
        Replace(text, "683", "701");
        Replace(text, "６８３", "７０１");
    }
    return text;
}

// The original game builds prompts from fragments. Aura expects format strings.
void Menu_Formats(Json& catalog, const std::string& language)
{
    auto* items = catalog.find("menumsg.getItemMenuStr");
    if (!items || !items->has("0")) {
        return;
    }
    auto& words = *catalog.find("words");
    auto parts = Split(items->at("0").str());
    if (language != "jp" && language != "kr") {
        words.set("Execute/1", "#Y" + parts.at(6) + "%s" + (language == "spanish" ? "!" : ""));
        return;
    }
    words.set("Execute/0", "#Y%s" + parts.at(6));
    words.set("Execute/1", parts.at(0));
    std::string reordered;
    for (int index : { 0, 1, 2, 3, 4, 5, 6, 7, 8, 0, 9, 5, 10 }) {
        reordered += parts.at(index) + '\0';
    }
    reordered.pop_back();
    items->set("0", reordered);
    parts = Split(reordered);
    words.set("GetItemMenu/0", "#G%s" + parts.at(4));
    words.set("GetItemMenu/2", "#G%s" + parts.at(0));
    words.set("GetItemMenu/3", "#G%s" + parts.at(1));
    int slot = 0;
    for (int index : { 11, 12, 5, 9, 10, 4 }) {
        words.set("ReplaceItemMenu/" + std::to_string(slot++), "#G%s" + parts.at(index));
    }
    const auto join = "%s" + catalog.at("menumsg.partyInMenuInfo").at("0").str();
    words.set("PartyInMenu/0", join);
    words.set("PartyInMenuT/0", join);
    words.set("PartyOutMenu/0", "%s" + catalog.at("menumsg.partyOutMenuInfo").at("0").str());
    words.set("SymbolMenu/0", "#Y%s" + catalog.at("menumsg.getSkillMenuStr").at("0").str());
    const auto& help = catalog.at("menumsg.registMenuHelp");
    for (int index : { 1, 2 }) {
        const auto lines = Split(help.at(std::to_string(index)).str());
        words.set("RegistMenu/" + std::to_string(2 * index - 2), lines.at(0) + "%i" + lines.at(1));
        words.set("RegistMenu/" + std::to_string(2 * index - 1), lines.at(2));
    }
    const auto lines = Split(help.at("3").str());
    words.set("RegistMenu/4", lines.at(0) + "%i");
    words.set("RegistMenu/5", lines.at(1) + "%i");
    words.set("RegistMenu/6", lines.at(2));
}

Json Credits(const Banks& banks, const std::string& language, const Json& offsets)
{
    Json credits;
    for (const auto& [bank, record] : offsets.members()) {
        const auto& data = banks.at(bank);
        const size_t start = record[0].as_int(), base = record[1].as_int(), ending = record[2].as_int();
        auto number = [&](size_t at) {
            int32_t value;
            if (at >= data.size() || data.size() - at < sizeof(value)) {
                throw std::runtime_error("Invalid credit offset");
            }
            std::memcpy(&value, &data[at], sizeof(value));
            return value;
        };
        auto string_at = [&](size_t pointer) {
            return std::string(&data.at(pointer - base));
        };
        auto text = [&](size_t pointer, size_t width) {
            std::string line = string_at(pointer);
            Replace(line, "\x81@", "  ");
            line.erase(line.find_last_not_of(' ') + 1);
            while (line.size() > width) {
                size_t best = 0, longest = 0;
                for (size_t at = line.find(' '); at != std::string::npos;) {
                    const size_t end = line.find_first_not_of(' ', at);
                    if (end - at > longest) {
                        best = at;
                        longest = end - at;
                    }
                    at = line.find(' ', end);
                }
                if (!longest || (longest == 1 && best)) {
                    throw std::runtime_error("Overlong credit");
                }
                line.erase(best, 1);
            }
            return Decode_Language_Text(line.empty() ? " " : line, language);
        };
        if (ending) {
            for (size_t first : { start, ending }) {
                auto& lines = credits.set(first == start ? "4" : "end", Json::array());
                for (size_t at = first; number(at + 8); at += 12) {
                    float x;
                    std::memcpy(&x, &data.at(at), sizeof(x));
                    auto& line = lines.push(Json::array());
                    line.push(x);
                    line.push(text(number(at + 8), 50));
                }
            }
            continue;
        }
        auto& pages = credits.set(bank.substr(0, 1), Json::array());
        for (size_t at = start; number(at + 8); at += 12) {
            auto& page = pages.push(Json::array());
            page.push(string_at(number(at + 8)));
            auto& lines = page.push(Json::array());
            if (number(at)) {
                for (int index = 0; index < number(at + 4); ++index) {
                    const size_t entry = number(at) - base + index * 12;
                    auto& line = lines.push(Json::array());
                    line.push(number(entry));
                    line.push(number(entry + 4));
                    line.push(text(number(entry + 8), 41));
                }
            }
        }
    }
    return credits;
}

} // namespace

std::map<std::string, std::string> Extract_Language_Text(const std::string& region, std::array<IsoImage, 4>& discs)
{
    std::map<std::string, std::string> result;
    for (const std::string language : { "pal", "french", "german", "italian", "spanish", "jp", "kr" }) {
        if (region != (language == "jp" || language == "kr" ? language : "pal")) {
            continue;
        }
        Json catalog = parse(language_text(language, "index"));
        Banks banks;
        for (const auto& [bank, file] : catalog.at("files").members()) {
            auto bytes = discs.at(bank[0] - '1').read_file(file[0].str());
            if (sha1_hex(bytes.data(), bytes.size()) != file[1].str()) {
                throw std::runtime_error("Unsupported " + language + " file " + file[0].str());
            }
            banks[bank].assign(bytes.begin(), bytes.end());
        }
        catalog.erase("files");
        Json translated;
        for (const auto& [table, entries] : catalog.members()) {
            if (table == "credits") {
                translated.set(table, Credits(banks, language, entries));
                continue;
            }
            auto& strings = translated.set(table, Json::object());
            for (const auto& [slot, entry] : entries.members()) {
                strings.set(slot, Extract(banks, language, table, entry));
            }
        }
        Menu_Formats(translated, language);
        result[language == "jp" ? "japanese" : language == "kr" ? "korean" : language] = translated.dump(",", ":");
    }
    return result;
}

} // namespace assets
