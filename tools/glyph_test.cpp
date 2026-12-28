#include "include/pc_language.h"
#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#endif

#include <cassert>
#include <cstring>
#include <initializer_list>

int main()
{
    for (const char* invalid : {"\x80", "\xC0\xBF", "\xE0\x80\x80", "\xED\xA0\x80", "\xF0\x90", "\xF4\x90\x80\x80"}) {
        assert(!PC_Utf8Length(invalid));
    }
    const char* text = u8"é日한🌏";
    for (unsigned codepoint : {0xE9, 0x65E5, 0xD55C, 0x1F30F}) {
        int bytes = PC_Utf8Length(text);
        assert(bytes && PC_Codepoint(text, bytes) == codepoint);
        assert(PC_GlyphCells(codepoint) == (codepoint == 0xE9 ? 1 : 2));
        text += bytes;
    }
    assert(!*text);

    char rendered[9];
    PC_Fill(rendered, u8"%s%i한", u8"日", "123");
    assert(std::strcmp(rendered, u8"日123") == 0);
    PC_Fill(rendered, u8"한%s", u8"日한");
    assert(std::strcmp(rendered, u8"한日") == 0);
    // What a player writes, as the board and mail show it.
    assert(PC_ShownText(u8"So cute \u2665 \u00e9t\u00e9", 99, false) == u8"So cute \u2665 \u00e9t\u00e9");
    assert(PC_ShownText(u8"\u2764\uFE0F!", 99, false) == u8"\u2764!");
    assert(PC_ShownText(u8"x\u200Fy", 99, false) == "x?y");
    assert(PC_ShownText("a\nb\tc\x80", 99, true) == "a\nb?c?");
    assert(PC_ShownText("a\nb", 99, false) == "a?b");
    assert(PC_ShownText(u8"ab\u2665", 4, false) == "ab");
    assert(PC_FontShows(0x2665) && PC_FontShows('~') && !PC_FontShows('\n') && !PC_FontShows(0xFFFD) && !PC_FontShows(0xE000));
    assert(PC_LineBytes("one two three", 13, 8) == 7);
    assert(PC_LineBytes("one two", 7, 7) == 7);
    assert(PC_LineBytes("abcdefghij", 10, 4) == 4);
    assert(PC_LineBytes(u8"\u65e5\u65e5\u65e5", 9, 5) == 6);
    for (bool large : {false, true}) {
        const auto& blank = PC_FontGlyph(0x3000, large);
        const auto& missing = PC_FontGlyph(0xFFFD, large);
        for (unsigned codepoint : {0xE9, 0x65E5, 0xD55C, 0x416}) {
            const auto& glyph = PC_FontGlyph(codepoint, large);
            assert(std::memcmp(&glyph, &blank, sizeof glyph));
            assert(std::memcmp(&glyph, &missing, sizeof glyph));
        }
    }
#ifdef IMOQ_HAVE_ASSETS
    std::string lines = std::string(u8"日%5한") + '\0' + u8"éЖ";
    std::string game;
    assert(assets::encode_game_text(lines, &game));
    assert(assets::decode_game_text(game) == lines);
    assert(!assets::encode_game_text("\xED\xA0\x80", &game));
    assert(assets::encode_game_text(u8"«83A2»", &game));
    assert(game == "\x83\xA2" && assets::decode_game_text(game) == u8"Δ");
#endif
}
