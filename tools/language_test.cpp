#include "assets/ccs.h"
#include "assets/language.h"
#include "include/pc_language.h"
#include "include/pc_loc.h"
#include "include/pc_text.h"

#include <cassert>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>

namespace fs = std::filesystem;

static void Check_Catalogs()
{
    std::set<unsigned> characters;
    for (const char* id : {"pal", "french", "german", "italian", "spanish", "japanese", "korean"}) {
        for (const char* table : {"retail", "game", "ui"}) {
            const auto text = assets::language_text(id, table);
            assert(!text.empty() || std::strcmp(table, "retail"));
            for (const char* at = text.c_str(); *at;) {
                if (static_cast<unsigned char>(*at) < 0x80) {
                    ++at;
                    continue;
                }
                int bytes = PC_Utf8Length(at);
                assert(bytes);
                characters.insert(PC_Codepoint(at, bytes));
                at += bytes;
            }
        }
    }
    for (bool large : {false, true}) {
        const auto& missing = PC_FontGlyph(0xFFFD, large);
        for (unsigned character : characters) {
            const auto& glyph = PC_FontGlyph(character, large);
            assert(std::memcmp(&glyph, &missing, sizeof glyph));
        }
    }
}

int main()
{
    Check_Catalogs();
    const auto root = fs::temp_directory_path() / ("aura-lang-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto dir = root / "mod/LANG/sample";
    assert(fs::create_directories(dir));
    std::ofstream(dir / "language.json") << R"({"name":"Sample","textures":"french"})";
    std::ofstream(dir / "retail.json") << R"({"test.labels":{"0":"One\u0000Two","1":"Translated"},"words":{"Word":"New\u0000Line"}})";
    std::ofstream(dir / "ui.json") << R"({"test.menu":"Translated"})";

    const char* labels[] = {"Original", "Second"};
    const PcTextTable table = {"labels", labels, sizeof labels, "s"};
    PC_TextRegister("test", &table, 1);
    assets::language_prepare({});
    labels[1] = "Mod edit";
    assert(assets::mods_mount(root) == 1);
    assets::language_start("sample", nullptr);
    assert(assets::language_name() == "Sample" && assets::language_pictures() == "english");
    assert(!std::memcmp(labels[0], "One\0Two", 8) && PC_TextLines(labels[0], 1) == 2);
    assert(!std::strcmp(labels[1], "Mod edit") && !std::strcmp(PC_Tr("Word"), "New"));
    assert(PC_TextLines(PC_Tr("Word"), 1) == 2);
    const char* previous = TR("test.menu", "Menu##item");
    assert(!std::strcmp(previous, "Translated##item"));
    assert(assets::language_step(1) == "english");
    assert(!std::strcmp(labels[0], "Original") && !std::strcmp(labels[1], "Mod edit"));
    assert(!std::strcmp(PC_Tr("Word"), "Word") && !std::strcmp(TR("test.menu", "Menu##item"), "Menu##item"));
    assert(assets::language_step(-1) == "sample" && !std::strcmp(previous, TR("test.menu", "Menu##item")));
    fs::remove_all(root);
}
