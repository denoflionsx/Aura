#pragma once

// The display list, VU0 program and fonts are DMA sources.
struct alignas(16) ExecutableAssets {
    unsigned char DisplayList[0x3B10];
    unsigned char VU0[0x2F0];
    unsigned char Font12x20[0x3480];
    unsigned char Font8x16[0x1C00];
    unsigned char DefaultColors[48];
    bool JapaneseOnly;
    bool JapaneseArtwork;
    bool PalBase;
    const char* LanguageId;
    int Language;                            // layout, 0 default, 1 French, 2 German, 3 Italian, 4 Spanish
    int Pictures;                            // texture layout, same numbering
    int (*TextLines)(const char* text);      // how many lines one of that language's texts has (0: not one of them)
    const char* (*Word)(const char* key);    // a short text of the code in that language, null when it has none
    struct PcCredits* Credits;
};

ExecutableAssets& PC_Executable_Assets();
