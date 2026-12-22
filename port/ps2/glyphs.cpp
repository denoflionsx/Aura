#include "include/pc_language.h"
#include "include/pc_unifont.h"
#include "ps2/memory.h"

#include <unordered_map>

#define STB_TRUETYPE_IMPLEMENTATION
#include <imstb_truetype.h>

// Cache the game renderer's two cell sizes. The source font has a 16-pixel em and a 14-pixel ascent.
const PcFontGlyph& PC_FontGlyph(unsigned codepoint, bool large)
{
    static const stbtt_fontinfo font = [] {
        stbtt_fontinfo info{};
        stbtt_InitFont(&info, imoq_unifont, 0);
        return info;
    }();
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
