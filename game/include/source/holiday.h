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

// The Christmas hats some wear in season: the spirits of the Springs of Myst (Monsieur's is red,
// Grandpa's green), and Aura in her cutscenes.
class HOLIDAY_HAT {
public:
    enum Wearer { Monsieur, Grandpa, Aura };
    static HOLIDAY_HAT* Create(Wearer wearer); // null out of season
    ~HOLIDAY_HAT();
    void Draw(const sceVu0FMATRIX wearer, float transparency = 1.0f);

    float edge[3]; // the middle of its lower edge, in the wearer's own space
    float size = 1.0f;

private:
    ccStream* ccs;
    ccModel* model;
    HOLIDAY_HAT(ccStream* stream, const char* model);
};

// A cutscene's part is about to play (null: the cutscene is over): Aura's hat is ready if she is in it.
void PC_SceneHat(ccStream* part);

#endif
