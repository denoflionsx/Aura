#pragma once

#include <cstdint>
#include <vector>

namespace render {

struct SurfaceVertex;

// Layouts match lighting_compute.slang and the visibility cache.
struct BvhNode {
    float MinBounds[3];
    uint32_t FirstOrLeft;
    float MaxBounds[3];
    int32_t CountOrRight; // Negative right child, positive triangle count.
};
static_assert(sizeof(BvhNode) == 32);

struct BvhTriangle {
    float V0[3];
    uint32_t SurfelIndex;
    float E1[4], E2[4];
};
static_assert(sizeof(BvhTriangle) == 48);

struct Surfel {
    float Position[3], Area;
    float Normal[3];
    uint32_t Albedo;
};
static_assert(sizeof(Surfel) == 32);

struct VisibilityMesh {
    std::vector<Surfel> Surfels;
    std::vector<BvhNode> Nodes;
    std::vector<BvhTriangle> Triangles;

    float Roof_Shelter(const float center[3], float floor_z, float probe_radius) const;
    uint32_t Order_Probes(const float origin[4], float floor_z, float max_height, uint32_t* order) const;
};

VisibilityMesh Build_Visibility(const std::vector<SurfaceVertex>& surfaces, float spacing, uint32_t max_surfels);
void Build_Field_Surfels(const std::vector<SurfaceVertex>& vertices, const float origin[4], Surfel* output);

} // namespace render
