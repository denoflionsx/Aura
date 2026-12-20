#ifndef HOLIDAY_H
#define HOLIDAY_H

#include "libvu0.h"

class ccModel;
class ccStream;

// A root town's holiday decorations (docs/desktop.md): models of Aura's own placed around the town,
// and falling snow. The snow lying on the town's textures is port/ps2/holiday_textures.cpp's.
class HOLIDAY {
public:
    // The town's decorations, or null: none for it, none this season, or turned off.
    // In its crisis they are corrupted as it is.
    static HOLIDAY* Create(int town, bool crisis);
    ~HOLIDAY();
    void Draw();
    // The season's fog colour (R | G << 8 | B << 16), or the town's own where its sky stays as it is.
    unsigned int FogColor(unsigned int own) const;
    // Whether the sky is the season's: overcast, no sun to see.
    bool Overcast() const;

private:
    struct Impl;
    Impl* impl;
    HOLIDAY();
};

// The Christmas hat Monsieur, the spirit of the Springs of Myst, wears in season.
class HOLIDAY_HAT {
public:
    static HOLIDAY_HAT* Create(); // null out of season
    ~HOLIDAY_HAT();
    void Draw(const sceVu0FMATRIX wearer);

private:
    ccStream* ccs;
    ccModel* model;
    HOLIDAY_HAT(ccStream* stream);
};

#endif
