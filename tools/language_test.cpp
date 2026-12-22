#include "assets/ccs.h"
#include "assets/language.h"
#include "assets/language_art.h"
#include "assets/language_text.h"
#include "include/pc_language.h"
#include "include/pc_loc.h"
#include "include/pc_text.h"
#include "ps2/cdvd.h"

#include <cassert>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>

namespace fs = std::filesystem;

static void Check_Catalogs(bool imported)
{
    std::set<unsigned> characters;
    for (const char* id : {"pal", "french", "german", "italian", "spanish", "japanese", "korean"}) {
        assert(assets::language_text(id, "retail").empty());
        const char* language = !std::strcmp(id, "japanese") ? "jp" : !std::strcmp(id, "korean") ? "kr" : id;
        for (const char* table : {"index", "game", "ui"}) {
            const bool index = !std::strcmp(table, "index");
            const auto text = index && imported ? assets::Retail_Catalog(id) : assets::language_text(index ? language : id, table);
            assert(!text.empty() || !index);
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

int main(int argc, char** argv)
{
    assert(assets::Decode_Language_Text("\x81\xad%5", "jp") == "．(^^)");
    assert(assets::Decode_Language_Text("\xb0\xa1", "kr") == "가");
    assert(assets::Decode_Language_Text("\xe9\\0\x83\xa2", "french") == std::string("é") + '\0' + "«83A2»");
    if (argc == 2) {
        std::vector<std::string> paths;
        for (const auto& file : fs::directory_iterator(fs::u8path(argv[1]))) {
            if (file.path().extension() == ".iso") {
                paths.push_back(file.path().u8string());
            }
        }
        assert(assets::language_prepare(paths));
        Check_Catalogs(true);
        return 0;
    }
    Check_Catalogs(false);
    const auto root = fs::temp_directory_path() / ("aura-lang-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto dir = root / "mods/mod/LANG/sample";
    assert(fs::create_directories(dir));
    assert(fs::create_directories(root / "base/LANG/french"));
    std::ofstream(root / "base/LANG/french/retail.json") << R"({"test.labels":{"0":"From disc"}})";
    assert(ps2::cdvd_overlay_open((root / "base").u8string()));
    std::ofstream(dir / "language.json") << R"({"name":"Sample","textures":"french"})";
    std::ofstream(dir / "retail.json") << R"({"test.labels":{"0":"One\u0000Two","1":"Translated"},"words":{"Word":"New\u0000Line"}})";
    std::ofstream(dir / "ui.json") << R"({"test.menu":"Translated"})";

    const char* labels[] = {"Original", "Second"};
    const PcTextTable table = {"labels", labels, sizeof labels, "s"};
    PC_TextRegister("test", &table, 1);
    assert(assets::language_prepare({}));
    labels[1] = "Mod edit";
    assert(assets::mods_mount(root / "mods") == 1);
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
    size_t steps = 1;
    while (assets::language_step(1) != "french") {
        ++steps;
        assert(steps < assets::language_count());
    }
    assert(!std::strcmp(labels[0], "From disc"));
    assert(assets::language_step(-static_cast<int>(steps)) == "english" && !std::strcmp(labels[0], "Original"));
    assert(assets::language_step(-1) == "sample" && !std::strcmp(previous, TR("test.menu", "Menu##item")));
    fs::remove_all(root);
}
