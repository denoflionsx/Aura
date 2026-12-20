#ifndef HOLIDAY_H
#define HOLIDAY_H

// A root town's holiday decorations (docs/desktop.md): models of Aura's own placed around the town,
// and falling snow. The snow lying on the town's textures is port/ps2/holiday_textures.cpp's.
class HOLIDAY {
public:
    // The town's decorations, or null: none for it, none this season, or turned off.
    static HOLIDAY* Create(int town);
    ~HOLIDAY();
    void Draw();
    // The season's fog colour (R | G << 8 | B << 16), or the town's own where its sky stays as it is.
    unsigned int FogColor(unsigned int own) const;

private:
    struct Impl;
    Impl* impl;
    HOLIDAY();
};

#endif
