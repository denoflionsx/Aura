#include "include/pc_language.h"
#include "include/pc_unifont.h"
#include "ps2/memory.h"

#include <unordered_map>

#define STB_TRUETYPE_IMPLEMENTATION
#include <imstb_truetype.h>

static const stbtt_fontinfo& Font()
{
    static const stbtt_fontinfo font = [] {
        stbtt_fontinfo info{};
        stbtt_InitFont(&info, imoq_unifont, 0);
        return info;
    }();
    return font;
}

bool PC_FontShows(unsigned codepoint)
{
    if (codepoint < 0x80) {
        return codepoint >= 32 && codepoint < 127;
    }
    // Controls, marks that only steer how others are drawn, and the picture for a letter there isn't.
    if (codepoint < 0xA0 || codepoint == 0xAD || (codepoint >= 0x200B && codepoint <= 0x200F) || (codepoint >= 0x2028 && codepoint <= 0x202E)
        || (codepoint >= 0x2060 && codepoint <= 0x206F) || (codepoint >= 0xE000 && codepoint <= 0xF8FF) || (codepoint >= 0xFE00 && codepoint <= 0xFE0F)
        || codepoint == 0xFEFF || (codepoint >= 0xFFF0 && codepoint <= 0xFFFF)) {
        return false;
    }
    return stbtt_FindGlyphIndex(&Font(), static_cast<int>(codepoint)) != 0;
}

std::string PC_ShownText(const std::string& text, size_t most, bool lines)
{
    std::string out;
    for (size_t at = 0; at < text.size();) {
        const char* letter = text.c_str() + at;
        int bytes = PC_Utf8Length(letter);
        if (bytes) {
            unsigned codepoint = PC_Codepoint(letter, bytes);
            at += bytes;
            if (codepoint < 0xA0 || codepoint == 0x200D || (codepoint >= 0xFE00 && codepoint <= 0xFE0F)) {
                continue; // (nothing of its own to see: the end of a heart typed as an emoji)
            }
            if (!PC_FontShows(codepoint)) {
                letter = "?";
                bytes = 1;
            }
        }
        else {
            at++;
            bytes = 1;
            if (!PC_FontShows(static_cast<unsigned char>(*letter)) && !(lines && *letter == '\n')) {
                letter = "?";
            }
        }
        if (out.size() + bytes > most) {
            break;
        }
        out.append(letter, bytes);
    }
    return out;
}

// Cache the game renderer's two cell sizes. The source font has a 16-pixel em and a 14-pixel ascent.
const PcFontGlyph& PC_FontGlyph(unsigned codepoint, bool large)
{
    const stbtt_fontinfo& font = Font();
    ps2::HostAllocScope host;
    static std::unordered_map<unsigned, PcFontGlyph> glyphs;
    auto [entry, added] = glyphs.try_emplace(codepoint * 2 + large);
    PcFontGlyph& glyph = entry->second;
    if (added) {
        int index = stbtt_FindGlyphIndex(&font, codepoint);
        if (!index) {
            index = stbtt_FindGlyphIndex(&font, 0xFFFD);
        }
        const int height = large ? 20 : 16;
        const int width = (large ? 10 : 7) * PC_GlyphCells(codepoint);
        int advance, bearing;
        stbtt_GetGlyphHMetrics(&font, index, &advance, &bearing);
        if (!advance) {
            advance = bearing < 0 ? -bearing : 32;
        }
        const float scale_x = static_cast<float>(width) / advance;
        const float scale_y = stbtt_ScaleForPixelHeight(&font, height);
        int left, top;
        stbtt_GetGlyphBitmapBox(&font, index, scale_x, scale_y, &left, &top, nullptr, nullptr);
        top += (height * 14 + 8) / 16;
        if (left < 0) {
            left = 0;
        }
        if (top < 0) {
            top = 0;
        }
        if (left < width && top < height) {
            stbtt_MakeGlyphBitmap(&font, &glyph.pixels[top][left], width - left, height - top, 20, scale_x, scale_y, index);
        }
    }
    return glyph;
}
