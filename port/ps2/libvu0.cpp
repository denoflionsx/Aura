// libvu0 in portable C++. Semantics follow the retail library as reconstructed
// in IMOQ_Decomp/src/sdk/sceVu0ApplyMatrix.c: matrices are four column vectors
// (m[3] is the translation), and each operation's w handling matches the VU code.
// VU arithmetic is not IEEE (no NaN/Inf/denormals); results can differ in the last bits.
#include "libvu0.h"

#include <cmath>
#include <cstring>

namespace {

typedef float Vec[4];
typedef float Mat[4][4];

// m * v with m stored as columns.
inline void apply(Vec out, const Mat m, const Vec v)
{
    float r[4];
    for (int i = 0; i < 4; i++) {
        r[i] = m[0][i] * v[0] + m[1][i] * v[1] + m[2][i] * v[2] + m[3][i] * v[3];
    }
    std::memcpy(out, r, sizeof(r));
}

// m0 = r * m1, column by column. Safe when m0 aliases m1.
inline void premultiply(Mat m0, const Mat r, Mat m1)
{
    float out[4][4];
    for (int i = 0; i < 4; i++) {
        apply(out[i], r, m1[i]);
    }
    std::memcpy(m0, out, sizeof(out));
}

// VU float-to-int conversion: truncate toward zero and saturate.
inline int ftoi(float f)
{
    if (!(f == f)) {
        return 0;
    }
    if (f >= 2147483647.0f) {
        return 0x7fffffff;
    }
    if (f <= -2147483648.0f) {
        return static_cast<int>(0x80000000u);
    }
    return static_cast<int>(f);
}

} // namespace

void sceVu0UnitMatrix(float m[4][4])
{
    std::memset(m, 0, sizeof(float) * 16);
    m[0][0] = m[1][1] = m[2][2] = m[3][3] = 1.0f;
}

void sceVu0CopyMatrix(float m0[4][4], float m1[4][4])
{
    std::memmove(m0, m1, sizeof(float) * 16);
}

void sceVu0TransposeMatrix(float m0[4][4], float m1[4][4])
{
    float t[4][4];
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            t[i][j] = m1[j][i];
        }
    }
    std::memcpy(m0, t, sizeof(t));
}

void sceVu0MulMatrix(float m0[4][4], float m1[4][4], float m2[4][4])
{
    premultiply(m0, m1, m2);
}

void sceVu0ApplyMatrix(float v0[4], float m0[4][4], float v1[4])
{
    apply(v0, m0, v1);
}

void sceVu0CopyVector(float v0[4], float v1[4])
{
    std::memmove(v0, v1, sizeof(float) * 4);
}

void sceVu0AddVector(float v0[4], float v1[4], float v2[4])
{
    for (int i = 0; i < 4; i++) {
        v0[i] = v1[i] + v2[i];
    }
}

void sceVu0SubVector(float v0[4], float v1[4], float v2[4])
{
    for (int i = 0; i < 4; i++) {
        v0[i] = v1[i] - v2[i];
    }
}

void sceVu0MulVector(float v0[4], float v1[4], float v2[4])
{
    for (int i = 0; i < 4; i++) {
        v0[i] = v1[i] * v2[i];
    }
}

void sceVu0ScaleVector(float v0[4], float v1[4], float t)
{
    for (int i = 0; i < 4; i++) {
        v0[i] = v1[i] * t;
    }
}

void sceVu0ScaleVectorXYZ(float v0[4], float v1[4], float t)
{
    float w = v1[3];
    for (int i = 0; i < 3; i++) {
        v0[i] = v1[i] * t;
    }
    v0[3] = w;
}

void sceVu0DivVector(float v0[4], float v1[4], float q)
{
    float inv = 1.0f / q;
    for (int i = 0; i < 4; i++) {
        v0[i] = v1[i] * inv;
    }
}

float sceVu0InnerProduct(float v0[4], float v1[4])
{
    return v0[0] * v1[0] + v0[1] * v1[1] + v0[2] * v1[2];
}

void sceVu0OuterProduct(float v0[4], float v1[4], float v2[4])
{
    float x = v1[1] * v2[2] - v1[2] * v2[1];
    float y = v1[2] * v2[0] - v1[0] * v2[2];
    float z = v1[0] * v2[1] - v1[1] * v2[0];
    v0[0] = x;
    v0[1] = y;
    v0[2] = z;
    v0[3] = 0.0f;
}

void sceVu0Normalize(float v0[4], float v1[4])
{
    float len = std::sqrt(v1[0] * v1[0] + v1[1] * v1[1] + v1[2] * v1[2]);
    // VU0's divide gives the largest float, not infinity, for a zero length: a zero vector
    // normalizes to zero there instead of NaN (Kite's attack on an enemy at his own spot)
    float q = len > 0.0f ? 1.0f / len : 3.40282347e38f;
    if (q > 3.40282347e38f) {
        q = 3.40282347e38f;
    }
    float x = v1[0] * q;
    float y = v1[1] * q;
    float z = v1[2] * q;
    v0[0] = x;
    v0[1] = y;
    v0[2] = z;
    v0[3] = 0.0f;
}

void sceVu0FTOI0Vector(int v0[4], float v1[4])
{
    for (int i = 0; i < 4; i++) {
        v0[i] = ftoi(v1[i]);
    }
}

void sceVu0FTOI4Vector(int v0[4], float v1[4])
{
    for (int i = 0; i < 4; i++) {
        v0[i] = ftoi(v1[i] * 16.0f);
    }
}

void sceVu0ITOF0Vector(float v0[4], int v1[4])
{
    for (int i = 0; i < 4; i++) {
        v0[i] = static_cast<float>(v1[i]);
    }
}

void sceVu0RotMatrixX(float m0[4][4], float m1[4][4], float rx)
{
    float c = std::cos(rx);
    float s = std::sin(rx);
    const float r[4][4] = {
        { 1, 0, 0, 0 },
        { 0, c, s, 0 },
        { 0, -s, c, 0 },
        { 0, 0, 0, 1 },
    };
    premultiply(m0, r, m1);
}

void sceVu0RotMatrixY(float m0[4][4], float m1[4][4], float ry)
{
    float c = std::cos(ry);
    float s = std::sin(ry);
    const float r[4][4] = {
        { c, 0, -s, 0 },
        { 0, 1, 0, 0 },
        { s, 0, c, 0 },
        { 0, 0, 0, 1 },
    };
    premultiply(m0, r, m1);
}

void sceVu0RotMatrixZ(float m0[4][4], float m1[4][4], float rz)
{
    float c = std::cos(rz);
    float s = std::sin(rz);
    const float r[4][4] = {
        { c, s, 0, 0 },
        { -s, c, 0, 0 },
        { 0, 0, 1, 0 },
        { 0, 0, 0, 1 },
    };
    premultiply(m0, r, m1);
}

void sceVu0RotMatrix(float m0[4][4], float m1[4][4], float rot[4])
{
    sceVu0RotMatrixZ(m0, m1, rot[2]);
    sceVu0RotMatrixY(m0, m0, rot[1]);
    sceVu0RotMatrixX(m0, m0, rot[0]);
}

void sceVu0TransMatrix(float m0[4][4], float m1[4][4], float tv[4])
{
    float t[4] = { m1[3][0] + tv[0], m1[3][1] + tv[1], m1[3][2] + tv[2], m1[3][3] };
    if (m0 != m1) {
        std::memcpy(m0, m1, sizeof(float) * 12);
    }
    std::memcpy(m0[3], t, sizeof(t));
}

// Inverse of a rigid transform: transpose the rotation, rotate the negated translation.
void sceVu0InversMatrix(float m0[4][4], float m1[4][4])
{
    float r[4][4];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            r[i][j] = m1[j][i];
        }
        r[i][3] = 0.0f;
    }
    for (int i = 0; i < 3; i++) {
        r[3][i] = -(r[0][i] * m1[3][0] + r[1][i] * m1[3][1] + r[2][i] * m1[3][2]);
    }
    r[3][3] = m1[3][3];
    std::memcpy(m0, r, sizeof(r));
}

void sceVu0RotTransPers(int v0[4], float m0[4][4], float v1[4], int mode)
{
    float p[4];
    apply(p, m0, v1);
    float q = 1.0f / p[3];
    p[0] *= q;
    p[1] *= q;
    p[2] *= q;
    for (int i = 0; i < 4; i++) {
        v0[i] = ftoi(p[i] * 16.0f);
    }
    if (mode) {
        v0[2] = ftoi(p[2]);
        v0[3] = ftoi(p[3]);
    }
}

void sceVu0NormalLightMatrix(float m[4][4], float l0[4], float l1[4], float l2[4])
{
    sceVu0FVECTOR work;

    sceVu0ScaleVector(work, l0, -1.0f);
    sceVu0Normalize(m[0], work);
    sceVu0ScaleVector(work, l1, -1.0f);
    sceVu0Normalize(m[1], work);
    sceVu0ScaleVector(work, l2, -1.0f);
    sceVu0Normalize(m[2], work);
    m[3][0] = m[3][1] = m[3][2] = 0.0f;
    m[3][3] = 1.0f;
    sceVu0TransposeMatrix(m, m);
}

void sceVu0LightColorMatrix(float m[4][4], float c0[4], float c1[4], float c2[4], float a[4])
{
    sceVu0CopyVector(m[0], c0);
    sceVu0CopyVector(m[1], c1);
    sceVu0CopyVector(m[2], c2);
    sceVu0CopyVector(m[3], a);
}

// Not declared in libvu0.h; the game declares them where it uses them.
extern "C" {

void sceVu0ITOF4Vector(float v0[4], int v1[4])
{
    for (int i = 0; i < 4; i++) {
        v0[i] = static_cast<float>(v1[i]) / 16.0f;
    }
}

// World-to-camera matrix from the camera position p, view direction zd, and up vector yd.
void sceVu0CameraMatrix(float m[4][4], float p[4], float zd[4], float yd[4])
{
    sceVu0FMATRIX camera;
    sceVu0FVECTOR right;

    sceVu0UnitMatrix(camera);
    sceVu0OuterProduct(right, yd, zd);
    sceVu0Normalize(camera[0], right);
    sceVu0Normalize(camera[2], zd);
    sceVu0OuterProduct(camera[1], camera[2], camera[0]);
    sceVu0TransMatrix(camera, camera, p);
    sceVu0InversMatrix(m, camera);
}

} // extern "C"
