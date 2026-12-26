#pragma once

#include "render/scene_ir.h"

struct PcVkGround;

namespace render {

enum class Ground { Bare, Tufts, Meadow, Mushroom, Moss, Shrub, Desert, Woods, Bank, Pen, Ruins, Fence, Verge, Shore, Sand, Beach, Gravel, Snow, Path, Bloom, Waxcap };

struct GrassClearing {
    float X, Y, Radius;
};

bool Grass_Surface(const PcVkGround& ground);

class GrassLayer {
public:
    explicit GrassLayer(const PcVkGround& source);
    void Plant(
        std::vector<GrassRoot>& roots, const SurfaceVertex* triangle, unsigned index, const uint8_t* colors, int density,
        const std::vector<GrassPatch>& patches, const std::vector<GrassClearing>& clearings = {}
    );

private:
    const PcVkGround& ground;
    Ground surface;
    uint64_t palette[256];
    std::vector<GrassPatch> nearby;
};

} // namespace render
