#pragma once

#include <algorithm>
#include <cmath>

namespace render {

inline float Dot3(const float* a, const float* b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

inline float Length3(const float* vector)
{
    return std::sqrt(Dot3(vector, vector));
}

inline void Face_Normal(float normal[3], const float a[3], const float b[3], const float c[3])
{
    float ab[3], ac[3];
    for (int axis = 0; axis < 3; ++axis) {
        ab[axis] = b[axis] - a[axis];
        ac[axis] = c[axis] - a[axis];
    }
    normal[0] = ab[1] * ac[2] - ab[2] * ac[1];
    normal[1] = ab[2] * ac[0] - ab[0] * ac[2];
    normal[2] = ab[0] * ac[1] - ab[1] * ac[0];
}

inline bool Normalize(float vector[3], float minimum)
{
    const float length = Length3(vector);
    if (!(length > minimum)) {
        return false;
    }
    for (int axis = 0; axis < 3; ++axis) {
        vector[axis] /= length;
    }
    return true;
}

inline void Normalize_Or_Up(float vector[3], float minimum = 1e-5f)
{
    if (!Normalize(vector, minimum)) {
        vector[0] = vector[1] = 0.0f;
        vector[2] = 1.0f;
    }
}

inline void Expand_Bounds(float low[3], float high[3], const float point[3])
{
    for (int axis = 0; axis < 3; ++axis) {
        low[axis] = std::min(low[axis], point[axis]);
        high[axis] = std::max(high[axis], point[axis]);
    }
}

struct MeshBounds {
    float Low[3] { 1e30f, 1e30f, 1e30f };
    float High[3] { -1e30f, -1e30f, -1e30f };

    void Add(float x, float y, float z)
    {
        const float position[] { x, y, z };
        Expand_Bounds(Low, High, position);
    }

    void Ellipsoid(float center[3], float inverse[3]) const
    {
        for (int axis = 0; axis < 3; ++axis) {
            center[axis] = 0.5f * (Low[axis] + High[axis]);
            inverse[axis] = 1.0f / std::max(0.5f * (High[axis] - Low[axis]), 1.0f);
        }
    }
};

} // namespace render
