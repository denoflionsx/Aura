#include "render/visibility.h"

#include "render/geometry.h"
#include "render/scene_ir.h"
#include "vk/shaders/lighting_constants.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace render {

struct BuildTriangle {
    float Centroid[3];
    uint32_t First;
    uint32_t SurfelIndex;
};

struct SurfelSums {
    double Position[3] {};
    double Normal[3] {};
    double Albedo[3] {};
    double Area = 0.0;
    uint64_t Key = 0;
};

static Surfel Pack_Surfel(const SurfelSums& sum)
{
    const double inverse_area = 1.0 / std::max(sum.Area, 1e-6);
    Surfel surfel {};
    uint32_t rgb = 0xFF000000u;
    for (int axis = 0; axis < 3; ++axis) {
        surfel.Position[axis] = static_cast<float>(sum.Position[axis] * inverse_area);
        surfel.Normal[axis] = static_cast<float>(sum.Normal[axis]);
        const auto byte = static_cast<uint32_t>(std::clamp(sum.Albedo[axis] * inverse_area * 255.0 + 0.5, 0.0, 255.0));
        rgb |= byte << (axis * 8);
    }
    Normalize_Or_Up(surfel.Normal);
    surfel.Area = static_cast<float>(sum.Area);
    surfel.Albedo = rgb;
    return surfel;
}

// Scrolling fields have one ground patch per 600-unit height quad.
void Build_Field_Surfels(const std::vector<SurfaceVertex>& vertices, const float origin[4], Surfel* output)
{
    std::vector<SurfelSums> cells(kProbeX * kProbeY);
    for (size_t index = 0; index + 2 < vertices.size(); index += 3) {
        const auto* triangle = &vertices[index];
        const auto* a = triangle[0].Position;
        const auto* b = triangle[1].Position;
        const auto* c = triangle[2].Position;
        const float area = 0.5f * std::abs((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]));
        if (area < 1.0f || triangle[0].Normal[2] < 0.35f) {
            continue;
        }
        auto cell = [&](int axis) {
            return static_cast<int>(std::floor(((a[axis] + b[axis] + c[axis]) / 3.0f - origin[axis]) / origin[3]));
        };
        const int x = cell(0), y = cell(1);
        if (x < 0 || x >= kProbeX || y < 0 || y >= kProbeY) {
            continue;
        }
        auto& patch = cells[y * kProbeX + x];
        patch.Area += area;
        for (int corner = 0; corner < 3; ++corner) {
            const auto& vertex = triangle[corner];
            for (int axis = 0; axis < 3; ++axis) {
                patch.Position[axis] += vertex.Position[axis] * (area / 3.0f);
                patch.Normal[axis] += vertex.Normal[axis] * area;
                patch.Albedo[axis] += ((vertex.Albedo >> (axis * 8)) & 255u) * (area / 765.0f);
            }
        }
    }
    std::transform(cells.begin(), cells.end(), output, Pack_Surfel);
}

static uint64_t Surfel_Key(const float* centroid, const float* normal, float inverse_cell)
{
    int face = 4;
    float strongest = 0.0f;
    for (int axis = 0; axis < 3; ++axis) {
        if (std::abs(normal[axis]) > strongest) {
            strongest = std::abs(normal[axis]);
            face = 2 * axis + (normal[axis] < 0.0f);
        }
    }
    uint64_t key = face;
    for (int axis = 0; axis < 3; ++axis) {
        const int cell = static_cast<int>(std::floor(centroid[axis] * inverse_cell)) + 512;
        key = (key << 16) | (cell & 0xffff);
    }
    return key;
}

// Keep the largest patches. Break ties by cell for reproducible cache indices.
static std::vector<uint32_t> Select_Surfels(const std::vector<SurfelSums>& sums, uint32_t limit, std::vector<Surfel>& output)
{
    auto larger = [&](uint32_t left, uint32_t right) {
        const auto& a = sums[left];
        const auto& b = sums[right];
        return a.Area != b.Area ? a.Area > b.Area : a.Key < b.Key;
    };
    std::vector<uint32_t> order(sums.size());
    std::iota(order.begin(), order.end(), 0u);
    if (order.size() > limit) {
        std::nth_element(order.begin(), order.begin() + limit, order.end(), larger);
        order.resize(limit);
    }
    std::sort(order.begin(), order.end(), larger);

    std::vector<uint32_t> remap(sums.size(), 0xffffu);
    output.resize(order.size());
    for (uint32_t slot = 0; slot < order.size(); ++slot) {
        remap[order[slot]] = slot;
        output[slot] = Pack_Surfel(sums[order[slot]]);
    }
    return remap;
}

// Split by centroid and refit bounds from the leaves.
static void Build_BVH(const std::vector<SurfaceVertex>& surfaces, std::vector<BuildTriangle>& faces, const std::vector<uint32_t>& remap, VisibilityMesh& mesh)
{
    auto& nodes = mesh.Nodes;
    auto& triangles = mesh.Triangles;
    nodes.reserve(faces.size() * 2);
    triangles.resize(faces.size());
    auto build_node = [&](auto&& self, uint32_t first, uint32_t count, int depth) -> uint32_t {
        const uint32_t node_index = static_cast<uint32_t>(nodes.size());
        nodes.emplace_back();
        MeshBounds bounds;
        if (count <= 4 || depth >= kBvhStackMax) {
            auto& node = nodes[node_index];
            for (uint32_t index = first; index < first + count; ++index) {
                const auto& source = faces[index];
                const auto* vertices = &surfaces[source.First];
                auto& triangle = triangles[index];
                for (int axis = 0; axis < 3; ++axis) {
                    const float base = vertices[0].Position[axis];
                    triangle.V0[axis] = base;
                    triangle.E1[axis] = vertices[1].Position[axis] - base;
                    triangle.E2[axis] = vertices[2].Position[axis] - base;
                    const float b = base + triangle.E1[axis];
                    const float c = base + triangle.E2[axis];
                    bounds.Low[axis] = std::min(std::min(bounds.Low[axis], base), std::min(b, c));
                    bounds.High[axis] = std::max(std::max(bounds.High[axis], base), std::max(b, c));
                }
                triangle.SurfelIndex = remap.empty() ? 0xffffu : remap[source.SurfelIndex];
            }
            for (int axis = 0; axis < 3; ++axis) {
                node.MinBounds[axis] = bounds.Low[axis] - 0.5f;
                node.MaxBounds[axis] = bounds.High[axis] + 0.5f;
            }
            node.FirstOrLeft = first;
            node.CountOrRight = static_cast<int32_t>(count);
            return node_index;
        }

        for (uint32_t index = first; index < first + count; ++index) {
            Expand_Bounds(bounds.Low, bounds.High, faces[index].Centroid);
        }
        int split_axis = 0;
        float best_extent = bounds.High[0] - bounds.Low[0];
        for (int axis = 1; axis < 3; ++axis) {
            if (bounds.High[axis] - bounds.Low[axis] > best_extent) {
                best_extent = bounds.High[axis] - bounds.Low[axis];
                split_axis = axis;
            }
        }
        uint32_t middle = first + count / 2;
        if (best_extent > 1e-3f) {
            const float split_position = 0.5f * (bounds.Low[split_axis] + bounds.High[split_axis]);
            auto split = std::partition(faces.begin() + first, faces.begin() + first + count,
                [&](const BuildTriangle& face) { return face.Centroid[split_axis] < split_position; });
            middle = static_cast<uint32_t>(split - faces.begin());
            if (middle == first || middle == first + count) {
                middle = first + count / 2;
                std::nth_element(faces.begin() + first, faces.begin() + middle, faces.begin() + first + count,
                    [&](const BuildTriangle& a, const BuildTriangle& b) { return a.Centroid[split_axis] < b.Centroid[split_axis]; });
            }
        }

        const uint32_t left = self(self, first, middle - first, depth + 1);
        const uint32_t right = self(self, middle, first + count - middle, depth + 1);
        auto& node = nodes[node_index];
        for (int axis = 0; axis < 3; ++axis) {
            node.MinBounds[axis] = std::min(nodes[left].MinBounds[axis], nodes[right].MinBounds[axis]);
            node.MaxBounds[axis] = std::max(nodes[left].MaxBounds[axis], nodes[right].MaxBounds[axis]);
        }
        node.FirstOrLeft = left;
        node.CountOrRight = -static_cast<int32_t>(right);
        return node_index;
    };
    build_node(build_node, 0u, static_cast<uint32_t>(faces.size()), 0);
}

static std::vector<uint32_t> Gather_Surfels(
    const std::vector<SurfaceVertex>& surfaces, float spacing, uint32_t max_surfels, std::vector<BuildTriangle>& faces, std::vector<Surfel>& surfels
)
{
    const size_t triangle_count = surfaces.size() / 3;
    const float inverse_cell = 1.0f / std::clamp(spacing * 0.75f, 75.0f, 320.0f);

    // At most one bin per triangle. Store indices here and the full keys in sums.
    size_t capacity = 256;
    while (capacity < triangle_count * 2) {
        capacity *= 2;
    }
    std::vector<uint32_t> bins(max_surfels ? capacity : 0, UINT32_MAX);

    std::vector<SurfelSums> sums;
    sums.reserve(std::min<size_t>(triangle_count, max_surfels * 2));

    faces.reserve(triangle_count);

    for (size_t index = 0; index + 2 < surfaces.size(); index += 3) {
        const auto& a = surfaces[index];
        const auto& b = surfaces[index + 1];
        const auto& c = surfaces[index + 2];

        float cross[3];
        Face_Normal(cross, a.Position, b.Position, c.Position);
        const float double_area = Length3(cross);
        if (!(double_area > 1e-3f)) {
            continue;
        }
        auto& triangle = faces.emplace_back();
        triangle.First = static_cast<uint32_t>(index);
        for (int axis = 0; axis < 3; ++axis) {
            triangle.Centroid[axis] = (a.Position[axis] + b.Position[axis] + c.Position[axis]) * (1.0f / 3.0f);
        }
        // A cached bake needs only ray intersections for local lights.
        if (!max_surfels) {
            continue;
        }
        const float area = 0.5f * double_area;

        float normal[3];
        for (int axis = 0; axis < 3; ++axis) {
            normal[axis] = a.Normal[axis] + b.Normal[axis] + c.Normal[axis];
        }
        if (!Normalize(normal, 1e-4f)) {
            for (int axis = 0; axis < 3; ++axis) {
                normal[axis] = cross[axis] / double_area;
            }
        }
        const uint64_t key = Surfel_Key(triangle.Centroid, normal, inverse_cell);

        // Fold the face and all three coordinates into the low bits.
        const uint64_t hash = (key ^ (key >> 33)) * 0xff51afd7ed558ccdull;
        size_t slot = (hash ^ (hash >> 32)) & (capacity - 1);
        while (bins[slot] != UINT32_MAX && sums[bins[slot]].Key != key) {
            slot = (slot + 1) & (capacity - 1);
        }
        if (bins[slot] == UINT32_MAX) {
            bins[slot] = static_cast<uint32_t>(sums.size());
            sums.emplace_back().Key = key;
        }
        triangle.SurfelIndex = bins[slot];
        auto& patch = sums[triangle.SurfelIndex];
        for (int axis = 0; axis < 3; ++axis) {
            patch.Position[axis] += static_cast<double>(triangle.Centroid[axis]) * area;
            patch.Normal[axis] += static_cast<double>(normal[axis]) * area;
            const auto channel = [axis](uint32_t color) { return (color >> (8 * axis)) & 255u; };
            const float sum = static_cast<float>(channel(a.Albedo) + channel(b.Albedo) + channel(c.Albedo));
            patch.Albedo[axis] += static_cast<double>(sum * (1.0f / 765.0f)) * area;
        }
        patch.Area += area;
    }
    return Select_Surfels(sums, max_surfels, surfels);
}

VisibilityMesh Build_Visibility(const std::vector<SurfaceVertex>& surfaces, float spacing, uint32_t max_surfels)
{
    VisibilityMesh mesh;
    std::vector<BuildTriangle> faces;
    const auto remap = Gather_Surfels(surfaces, spacing, max_surfels, faces, mesh.Surfels);
    if (!faces.empty()) {
        Build_BVH(surfaces, faces, remap, mesh);
    }
    return mesh;
}

float VisibilityMesh::Roof_Shelter(const float center[3], float floor_z, float probe_radius) const
{
    if (Nodes.empty()) {
        return 0.0f;
    }
    auto trace_up = [&](float x, float y, float z) -> bool {
        uint32_t stack[kBvhStackMax + 1];
        int top = 1;
        stack[0] = 0;
        constexpr float min_distance = 90.0f, max_distance = 4500.0f;
        while (top > 0) {
            const auto& node = Nodes[stack[--top]];
            if (x < node.MinBounds[0] || x > node.MaxBounds[0] || y < node.MinBounds[1] || y > node.MaxBounds[1]) {
                continue;
            }
            if (node.MaxBounds[2] < z + min_distance || node.MinBounds[2] > z + max_distance) {
                continue;
            }
            if (node.CountOrRight < 0) {
                stack[top++] = node.FirstOrLeft;
                stack[top++] = static_cast<uint32_t>(-node.CountOrRight);
                continue;
            }
            const uint32_t end = node.FirstOrLeft + static_cast<uint32_t>(node.CountOrRight);
            for (uint32_t index = node.FirstOrLeft; index < end; ++index) {
                const auto& triangle = Triangles[index];
                // Vertical ray intersection reduces to XY barycentrics.
                const float determinant = triangle.E1[0] * triangle.E2[1] - triangle.E1[1] * triangle.E2[0];
                if (std::fabs(determinant) < 1e-6f) {
                    continue;
                }
                const float inverse = 1.0f / determinant;
                const float dx = x - triangle.V0[0];
                const float dy = y - triangle.V0[1];
                const float u = (dx * triangle.E2[1] - dy * triangle.E2[0]) * inverse;
                if (u < 0.0f || u > 1.0f) {
                    continue;
                }
                const float v = (triangle.E1[0] * dy - triangle.E1[1] * dx) * inverse;
                if (v < 0.0f || u + v > 1.0f) {
                    continue;
                }
                const float hit_z = triangle.V0[2] + u * triangle.E1[2] + v * triangle.E2[2];
                const float distance = hit_z - z;
                if (distance >= min_distance && distance <= max_distance) {
                    return true;
                }
            }
        }
        return false;
    };
    const float step = std::clamp(probe_radius * 0.35f, 120.0f, 700.0f);
    int hits = 0;
    const float z = floor_z + 120.0f;
    for (int row = -1; row <= 2; ++row) {
        for (int column = -1; column <= 2; ++column) {
            const float x = center[0] + (static_cast<float>(column) - 0.5f) * step;
            const float y = center[1] + (static_cast<float>(row) - 0.5f) * step;
            if (trace_up(x, y, z) && ++hits == 11) {
                return 1.0f;
            }
        }
    }
    return 0.0f;
}

uint32_t VisibilityMesh::Order_Probes(const float origin[4], float floor_z, float max_height, uint32_t* order) const
{
    const float spacing = origin[3];
    const float inverse = 1.0f / std::max(spacing, 1.0f);
    const float edge[] = { origin[0] + spacing * kProbeX, origin[1] + spacing * kProbeY, origin[2] + spacing * kProbeZ };
    auto cell = [&](float value, int axis, int size) {
        return std::clamp(static_cast<int>(std::floor((value - origin[axis]) * inverse)), 0, size - 1);
    };

    // Keep columns occupied down to the floor, even under overhangs.
    struct Column {
        int8_t Low = kProbeZ, High = -1;

        void Expand(int8_t low, int8_t high)
        {
            Low = std::min(Low, low);
            High = std::max(High, high);
        }
    };
    static_assert(kProbeZ <= INT8_MAX);
    Column grid[kProbeY + 2][kProbeX + 2];
    const int floor = std::max(0, cell(floor_z, 2, kProbeZ) - 1);
    for (const auto& node : Nodes) {
        const auto* low = node.MinBounds;
        const auto* high = node.MaxBounds;
        if (node.CountOrRight <= 0 || high[0] < origin[0] || low[0] > edge[0] || high[1] < origin[1] || low[1] > edge[1] || high[2] < origin[2] || low[2] > edge[2]) {
            continue;
        }
        const int x0 = cell(low[0], 0, kProbeX), x1 = cell(high[0], 0, kProbeX);
        const int y0 = cell(low[1], 1, kProbeY), y1 = cell(high[1], 1, kProbeY);
        const auto z0 = static_cast<int8_t>(std::min(floor, cell(low[2], 2, kProbeZ)));
        const auto z1 = static_cast<int8_t>(cell(high[2], 2, kProbeZ));
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                grid[y + 1][x + 1].Expand(z0, z1);
            }
        }
    }
    const int above = spacing < 150.0f ? 3 : 2;
    const float ceiling = max_height + 2.0f * spacing;
    int max_z = -1;
    for (int z = 0; z < kProbeZ; ++z) {
        if (origin[2] + (z + 0.5f) * spacing <= ceiling) {
            max_z = z;
        }
    }
    uint32_t active_count = 0;
    uint32_t inactive = kProbeCount;
    for (int y = 0; y < kProbeY; ++y) {
        for (int x = 0; x < kProbeX; ++x) {
            // Expand coverage by one cell in XY.
            Column range;
            for (int row = y; row <= y + 2; ++row) {
                for (int column = x; column <= x + 2; ++column) {
                    const auto& neighbor = grid[row][column];
                    range.Expand(neighbor.Low, neighbor.High);
                }
            }
            // Only the prefix needs rays and links. The suffix gathers open sky.
            const int z0 = range.High < 0 ? kProbeZ : std::max(0, range.Low - 1);
            const int z1 = std::min(max_z, range.High + above);
            for (int z = 0; z < kProbeZ; ++z) {
                const uint32_t slot = z >= z0 && z <= z1 ? active_count++ : --inactive;
                order[slot] = static_cast<uint32_t>((z * kProbeY + y) * kProbeX + x);
            }
        }
    }
    return active_count;
}

} // namespace render
