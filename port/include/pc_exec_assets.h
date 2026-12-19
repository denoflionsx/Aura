#pragma once

// The display list, VU0 program and fonts are DMA sources.
struct alignas(16) ExecutableAssets {
    unsigned char DisplayList[0x3B10];
    unsigned char VU0[0x2F0];
    unsigned char Font12x20[0x3480];
    unsigned char Font8x16[0x1C00];
    unsigned char DefaultColors[48];
    // A European language's letters past ASCII (port/assets/language.cpp), one byte each as on its
    // disc (Windows-1252): the bytes 0x80-0xFF, 16 cells a row as the sheets above, and their spacing.
    unsigned char Accents12x20[0x3C00];
    unsigned char Accents8x16[0x2000];
    short AccentsOfsL[128];
    short AccentsOfsS[128];
    bool HasAccents;
    int Language;                            // 0 English, 1 French, 2 German, 3 Italian, 4 Spanish
    int Pictures;                            // the pictures' language, the same numbers (0: the pack has only the text)
    int (*TextLines)(const char* text);      // how many lines one of that language's texts has (0: not one of them)
    const char* (*Word)(const char* key);    // a short text of the code in that language, null when it has none
};

ExecutableAssets& PC_Executable_Assets();
