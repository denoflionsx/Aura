// The text of a European language (port/assets/language.cpp) holds its letters past ASCII as the
// European discs do: a byte each, Windows-1252. The English text has only Shift-JIS symbols there
// (the servers' letters, the pad's buttons), which those languages keep.
#pragma once

#include "pc_exec_assets.h"

// A short text inside the game's code in the language in use: `english` itself when that's English
// or the language has no other. The texts are those tools/gen_language_tables.py finds.
inline const char* PC_Tr(const char* english)
{
    const auto& a = PC_Executable_Assets();
    const char* word = a.Language && a.Word ? a.Word(english) : nullptr;
    return word ? word : english;
}

// A sentence only some languages have, for their own word order ("Function/n" in the European
// code); null in the others.
inline const char* PC_Text(const char* place)
{
    const auto& a = PC_Executable_Assets();
    return a.Language && a.Word ? a.Word(place) : nullptr;
}

inline int PC_Language() // 0 English, 1 French, 2 German, 3 Italian, 4 Spanish
{
    return PC_Executable_Assets().Language;
}

// The lines a text of the game's tables has (each ends in a NUL): `english` of them in English.
inline int PC_TextLines(const char* text, int english)
{
    const auto& a = PC_Executable_Assets();
    const int lines = a.Language && a.TextLines ? a.TextLines(text) : 0;
    return lines > 0 ? lines : english;
}

// Such a sentence with its %s and %i filled in, in order (a number as text too), cut to fit.
template <int N, class... T>
void PC_Fill(char (&out)[N], const char* sentence, T... values)
{
    const char* with[] = { values..., "" };
    int n = 0, used = 0;
    for (const char* p = sentence; *p && n < N - 1; p++) {
        if (p[0] == '%' && (p[1] == 's' || p[1] == 'i') && used < (int)sizeof...(values)) {
            for (const char* v = with[used++]; *v && n < N - 1; v++) {
                out[n++] = *v;
            }
            p++;
        }
        else {
            out[n++] = *p;
        }
    }
    out[n] = 0;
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

// Whether a byte at m is such a letter: a language is on, and it doesn't start one of the symbols
// font.cpp draws (ccGetExtendedCode).
inline bool PC_IsAccent(const char* m)
{
    const unsigned char hi = (unsigned char)m[0];
    if (hi < 0x80 || !PC_Executable_Assets().HasAccents) {
        return false;
    }
    switch (hi << 8 | (unsigned char)m[1]) {
    case 0x83A2: case 0x83A9: case 0x83B0: case 0x83B6: case 0x83A6:
    case 0x819B: case 0x81A2: case 0x81A0: case 0x817E: case 0x8165:
        return false;
    }
    return true;
}

// Windows-1252's 0x80-0x9F in Unicode (0: not a character); 0xA0 on are Unicode's own.
inline unsigned PC_AccentCodepoint(unsigned char c)
{
    static const unsigned short low[32] = { 0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
        0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178 };
    return c >= 0xA0 ? c : c >= 0x80 ? low[c - 0x80] : c;
}

// ... and the other way: its byte, 0 when Windows-1252 has none.
inline unsigned char PC_AccentByte(unsigned cp)
{
    if (cp >= 0xA0 && cp <= 0xFF) {
        return (unsigned char)cp;
    }
    for (int c = 0x80; c < 0xA0; c++) {
        if (PC_AccentCodepoint((unsigned char)c) == cp) {
            return (unsigned char)c;
        }
    }
    return 0;
}

// A byte of the game's text as UTF-8 for the UI (not ended by a NUL): its length, 0 when it isn't
// a letter past ASCII of the language in use.
inline int PC_AccentUtf8(const char* m, char out[3])
{
    const unsigned cp = PC_IsAccent(m) ? PC_AccentCodepoint((unsigned char)*m) : 0;
    if (!cp) {
        return 0;
    }
    if (cp < 0x800) {
        out[0] = (char)(0xC0 | cp >> 6);
        out[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    }
    out[0] = (char)(0xE0 | cp >> 12);
    out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[2] = (char)(0x80 | (cp & 0x3F));
    return 3;
}
