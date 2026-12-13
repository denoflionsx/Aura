#pragma once

// The display list, VU0 program and fonts are DMA sources.
struct alignas(16) ExecutableAssets {
    unsigned char DisplayList[0x3B10];
    unsigned char VU0[0x2F0];
    unsigned char Font12x20[0x3480];
    unsigned char Font8x16[0x1C00];
    unsigned char DefaultColors[48];
};

ExecutableAssets& PC_Executable_Assets();
