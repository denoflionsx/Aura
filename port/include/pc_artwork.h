#pragma once

class ccStream;

// PSMT8 palettes store each group of 16 colors as two rows of eight.
constexpr unsigned int PC_PaletteSlot(unsigned char index)
{
    return (index & 0xe7) | ((index & 8) << 1) | ((index & 16) >> 1);
}

bool PC_ArtActive(const ccStream* stream, const char* name);
bool PC_ArtPatch(const ccStream* stream, const char* name, int slot, void* data, unsigned size, bool capture = false);
const unsigned char* PC_ArtPixels(const ccStream* stream, const char* name, int slot, unsigned& size);
void PC_ForgetArtwork(const ccStream* stream);
void PC_LocalizeArtwork(ccStream* stream, bool refresh);
void PC_RefreshLanguage();
int PC_ArticleHeight(const char* name, int original);
const unsigned char* PC_ArtFile(const char* name, unsigned* size);
