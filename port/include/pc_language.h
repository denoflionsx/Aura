#pragma once

#include "pc_exec_assets.h"

#include <cstddef>
#include <string>

// Literal keys fall back to their English text.
inline const char* PC_Tr(const char* english)
{
    const auto& a = PC_Executable_Assets();
    const char* word = a.Word ? a.Word(english) : nullptr;
    return word ? word : english;
}

// Optional templates have a separate key for each call site.
inline const char* PC_Text(const char* place)
{
    const auto& a = PC_Executable_Assets();
    return a.Word ? a.Word(place) : nullptr;
}

inline int PC_Language() // Layout only. 0 default, 1 French, 2 German, 3 Italian, 4 Spanish
{
    return PC_Executable_Assets().Language;
}

// The lines a text of the game's tables has (each ends in a NUL): `english` of them in English.
inline int PC_TextLines(const char* text, int english)
{
    const auto& a = PC_Executable_Assets();
    const int lines = a.TextLines ? a.TextLines(text) : 0;
    return lines > 0 ? lines : english;
}

// What the European discs place or size differently per language (their LOCALIZED).
template <class T>
struct PC_Same { // (so the English value alone says the type)
    using type = T;
};
template <class T>
inline T PC_Loc(T english, typename PC_Same<T>::type french, typename PC_Same<T>::type german, typename PC_Same<T>::type italian, typename PC_Same<T>::type spanish)
{
    const T each[] = { english, french, german, italian, spanish };
    return each[PC_Executable_Assets().Language];
}

// The same for what goes with the translated pictures: where a word is in its texture, its size.
template <class T>
inline T PC_LocPicture(T english, typename PC_Same<T>::type french, typename PC_Same<T>::type german, typename PC_Same<T>::type italian, typename PC_Same<T>::type spanish)
{
    const T each[] = { english, french, german, italian, spanish };
    return each[PC_Executable_Assets().Pictures];
}

// Only valid multibyte UTF-8. Legacy two-byte controller and server codes start with 0x81 or 0x83.
inline int PC_Utf8Length(const char* text)
{
    const auto* bytes = reinterpret_cast<const unsigned char*>(text);
    if (bytes[0] < 0xC2 || bytes[0] > 0xF4 || (bytes[1] & 0xC0) != 0x80) {
        return 0;
    }
    if (bytes[0] < 0xE0) {
        return 2;
    }
    if ((bytes[2] & 0xC0) != 0x80 || (bytes[0] == 0xE0 && bytes[1] < 0xA0) || (bytes[0] == 0xED && bytes[1] >= 0xA0)) {
        return 0;
    }
    if (bytes[0] < 0xF0) {
        return 3;
    }
    if ((bytes[3] & 0xC0) != 0x80 || (bytes[0] == 0xF0 && bytes[1] < 0x90) || (bytes[0] == 0xF4 && bytes[1] >= 0x90)) {
        return 0;
    }
    return 4;
}

// Replace %s and %i in order. Never split a UTF-8 letter at the buffer limit.
template <int N, class... T>
void PC_Fill(char (&out)[N], const char* sentence, T... values)
{
    const char* with[] = { values..., "" };
    int used = 0;
    int length = 0;
    const char* value = "";
    while (*value || *sentence) {
        if (!*value && *sentence == '%' && (sentence[1] == 's' || sentence[1] == 'i') && used < static_cast<int>(sizeof...(values))) {
            value = with[used++];
            sentence += 2;
            continue;
        }
        const char*& source = *value ? value : sentence;
        int bytes = PC_Utf8Length(source);
        if (!bytes) {
            bytes = 1;
        }
        if (length + bytes >= N) {
            break;
        }
        while (bytes-- > 0) {
            out[length++] = *source++;
        }
    }
    out[length] = 0;
}

inline unsigned PC_Codepoint(const char* text, int bytes)
{
    unsigned codepoint = text[0] & (0x7F >> bytes);
    for (int index = 1; index < bytes; index++) {
        codepoint = (codepoint << 6) | (text[index] & 0x3F);
    }
    return codepoint;
}

// The fixed-width menus and the dialogue typewriter count CJK letters as two cells.
inline int PC_GlyphCells(unsigned codepoint)
{
    return ((codepoint >= 0x1100 && codepoint <= 0x115F) || (codepoint >= 0x2E80 && codepoint <= 0xA4CF)
        || (codepoint >= 0xAC00 && codepoint <= 0xD7A3) || (codepoint >= 0xF900 && codepoint <= 0xFAFF)
        || (codepoint >= 0xFE10 && codepoint <= 0xFE6F) || (codepoint >= 0xFF01 && codepoint <= 0xFF60)
        || (codepoint >= 0xFFE0 && codepoint <= 0xFFE6) || codepoint >= 0x1F000) ? 2 : 1;
}

// Original embedded messages and unconverted saves may still contain Shift-JIS.
unsigned PC_LegacyPair(const char* text);

// Text as displayed, with names expanded and colour codes removed.
void PC_KanjiText(char* output, int capacity, const char* text, int cells = -1);

struct PcFontGlyph {
    unsigned char pixels[20][20];
};

const PcFontGlyph& PC_FontGlyph(unsigned codepoint, bool large);

// Whether the game's font has a letter.
bool PC_FontShows(unsigned codepoint);

// What a player wrote (UTF-8), as the game can show it: '?' for a letter its font hasn't, '\n' kept
// for text of several lines. At most `most` bytes, never part of a letter.
std::string PC_ShownText(const std::string& text, size_t most, bool lines);

// How many bytes of text (length of them) go on a line this many cells wide: up to a space where
// there is one in the line's second half.
inline int PC_LineBytes(const char* text, int length, int width)
{
    int cells = 0;
    int space = 0;
    for (int at = 0; at < length;) {
        int bytes = PC_Utf8Length(text + at);
        const int wide = bytes ? PC_GlyphCells(PC_Codepoint(text + at, bytes)) : 1;
        if (text[at] == ' ' && cells > width / 2) {
            space = at;
        }
        if (cells + wide > width) {
            return space ? space : at;
        }
        cells += wide;
        at += bytes ? bytes : 1;
    }
    return length;
}
