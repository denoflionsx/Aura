#pragma once

#include <cstdint>

// The addresses in sound commands are IOP and SPU offsets.
struct SoundBankLoad {
    uint32_t iopAddr;
    uint32_t ofs;
    uint32_t hdSize;
    uint32_t bdSize;
    uint32_t sqSize;
    uint32_t spuAddr;
    char fileName[40];
};

struct SoundBankAddress {
    uint32_t hdAddr;
    uint32_t spuAddr;
};

struct VoiceBank {
    uint32_t ofs;
    uint32_t siz;
    uint32_t mode;
    uint32_t vol; // left << 16 | right, 0..0x7FFF
    char fName[48];
};

static_assert(sizeof(SoundBankLoad) == 64);
static_assert(sizeof(SoundBankAddress) == 8);
static_assert(sizeof(VoiceBank) == 64);
