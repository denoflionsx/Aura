// The render-command layer's executors (port/include/pc_render.h): each does what the VIF
// packets and VU1 microcode it replaces did, on the same float rules (the interpreter's: operands
// and results clamped as the VU does, Q and register reads in program order), and hands the GS
// the same packets. docs/modernization.md, milestone 5, stage 1.
#include "pc_render.h"

#include "ps2/gs.h"
#include "ps2/ps2_log.h"
#include "ps2/vif.h"
#include "ps2/vu.h"

#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

uint32_t fbits(float f)
{
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}

float fval(uint32_t u)
{
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}

// A value as the VU reads it (an operand) or writes it (a result): denormals become signed zero,
// infinities and NaNs the largest finite value of their sign.
float vf(float f)
{
    uint32_t u = fbits(f), e = u & 0x7f800000u;
    return e == 0 ? fval(u & 0x80000000u) : e == 0x7f800000u ? fval((u & 0x80000000u) | 0x7f7fffffu) : f;
}

float mul(float a, float b)
{
    return vf(vf(a) * vf(b));
}

float madd(float acc, float a, float b) // ACC + a*b, the product clamped before the add
{
    return vf(vf(acc) + vf(vf(a) * vf(b)));
}

float div(float num, float den) // DIV: Q
{
    float n = vf(num), d = vf(den);
    if (d == 0) {
        return fval(((fbits(n) ^ fbits(d)) & 0x80000000u) | 0x7f7fffffu);
    }
    return vf(n / d);
}

float itof(int32_t i, float scale) // ITOF0/4/12/15
{
    return vf(static_cast<float>(i) * scale);
}

int32_t ftoi(float f, float scale) // FTOI0/4/12/15: truncated, saturated
{
    double v = static_cast<double>(vf(f)) * scale;
    if (v >= 2147483647.0) {
        return 0x7fffffff;
    }
    if (v <= -2147483648.0) {
        return static_cast<int32_t>(0x80000000u);
    }
    return static_cast<int32_t>(v);
}

int32_t vu_order(float f) // MAX/MINI compare VU floats as signed integers
{
    int32_t i = static_cast<int32_t>(fbits(vf(f)));
    return i < 0 ? static_cast<int32_t>(0x80000000u - static_cast<uint32_t>(i)) : i;
}

float vu_max(float a, float b)
{
    return vu_order(a) >= vu_order(b) ? vf(a) : vf(b);
}

float vu_min(float a, float b)
{
    return vu_order(a) <= vu_order(b) ? vf(a) : vf(b);
}

constexpr int kBatch = 48; // vertices per VU1 batch (ccModelDmaTag_SetTag)
constexpr uint32_t kRegs = 0x512A; // FOG, ST, RGBAQ, XYZ2
const int kTriOffs[2] = { 0x276, 0xEC }; // the batches' ITOP (libcc3d's triOffsTbl)

// VU1 microprogram entry points (byte addresses; game/src/system/ccInitDL.dsm).
constexpr uint32_t kSetObjParam = 0x110;
constexpr uint32_t kMc01Start00 = 0x130;
constexpr uint32_t kMc01Start01 = 0x170;
constexpr uint32_t kMc02Start00 = 0xa08;
constexpr uint32_t kMc02Start01 = 0xa40;

struct MeshInputs {
    const PcStaticMesh& m;
    bool has_st, default_color, lit;
    uint32_t row[4];
    explicit MeshInputs(const PcStaticMesh& mesh)
        : m(mesh)
        , has_st(!(mesh.type & 0x400))
        , default_color((mesh.type & 0x200) != 0)
        , lit((mesh.type & 1) != 0)
        , row { (mesh.uv >> 4) & 0xff, (mesh.uv >> 20) & 0xff, fbits(1.0f / 16.0f), fbits(1.0f) }
    {
    }
};

uint32_t* vu_qw(uint32_t a)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    return reinterpret_cast<uint32_t*>(vu.data + (a & (vu.data_qwc - 1)) * 16);
}

// The material packet: its GS registers (DIRECT) and VU1 qw 8-9.
void send_material(const MeshInputs& in)
{
    alignas(16) uint64_t gif[9][2];
    gif[0][0] = 8 | 0x8000 | (1ull << 60);
    gif[0][1] = 0xE;
    std::memcpy(&gif[1][0], in.m.gsRegs, sizeof in.m.gsRegs);
    gs::gif_path(2, gif, 9);
    std::memcpy(vu_qw(8), in.m.objParam, 16);
    std::memcpy(vu_qw(9), in.m.objParam + 4, 16);
}

// A batch's unpacks (ccModelDmaTag_Set*), at VIF1's TOPS: the GIF tag header; positions V3-16;
// unlit, the normal's strip flag into the position's w (STMASK) and colors V4-8 unsigned; lit, the
// normals V4-8 signed in their place; ST V2-16 unsigned in offset mode adding ROW (V2 repeats X/Y
// into Z/W).
void write_batch(const MeshInputs& in, uint32_t first, uint32_t n, uint32_t tops)
{
    const PcStaticMesh& m = in.m;
    uint32_t* h = vu_qw(tops);
    h[0] = n | 0x8000;
    h[1] = 0x40000000u;
    h[2] = kRegs;
    h[3] = 0;
    for (uint32_t j = 0; j < n; j++) {
        uint32_t v = first + j;
        uint32_t* pq = vu_qw(tops + 9 + j * 4);
        for (int c = 0; c < 3; c++) {
            pq[c] = static_cast<uint32_t>(static_cast<int32_t>(m.vertex[v * 3 + c]));
        }
        uint32_t* cq = vu_qw(tops + 10 + j * 4);
        if (in.lit) {
            for (int c = 0; c < 4; c++) {
                cq[c] = static_cast<uint32_t>(static_cast<int32_t>(m.normal[v * 4 + c]));
            }
        }
        else {
            pq[3] = static_cast<uint32_t>(static_cast<int32_t>(m.normal[v * 4 + 3]));
            for (int c = 0; c < 4; c++) {
                cq[c] = in.default_color ? 128u : m.color[v * 4 + c];
            }
        }
        if (in.has_st) {
            uint32_t* sq = vu_qw(tops + 11 + j * 4);
            sq[0] = static_cast<uint32_t>(m.st[v * 2 + 0]) + in.row[0];
            sq[1] = static_cast<uint32_t>(m.st[v * 2 + 1]) + in.row[1];
            sq[2] = static_cast<uint32_t>(m.st[v * 2 + 0]) + in.row[2];
            sq[3] = static_cast<uint32_t>(m.st[v * 2 + 1]) + in.row[3];
        }
    }
}

// VIF1's registers as the replaced packets left them.
void vif_after(const MeshInputs& in)
{
    ps2::vif::Vif1After after {};
    after.cl = 4;
    after.wl = 4; // the chain's closing STCYCL
    after.mode = in.has_st ? 1 : 0;
    after.set_mask = !in.lit; // (lit chains set no mask)
    after.mask = 0x3F3F3F3F;
    std::memcpy(after.row, in.row, sizeof in.row);
    ps2::vif::vif1_after_native(after);
}

// mc01_Start00/01 + mc_DrawTriFast on one batch, from the inputs in VU1 memory at tops: each
// vertex transformed by localScreen and divided by w, its ST times Q, its alpha times t, its fog
// fogB + w * fogA clamped to [fogMin, fogMax]; the strip flag's ADC (VI01 + 0x7fff, 16 bits).
void draw_fast_batch(const MeshInputs& in, bool first_batch, uint32_t n, uint32_t tops)
{
    const PcStaticMesh& m = in.m;
    const float(*M)[4] = m.localScreen;
    const float fog_min = m.fog[0], fog_max = m.fog[1], fog_b = m.fog[2], fog_a = m.fog[3];
    // The packet goes where the microcode builds it, TOP + 0xc9, writing only what it writes (the
    // fog quadword's w, ST's xyz, RGBA, XYZ's xyz and the ADC halfword), and is sent from there.
    const uint32_t out = tops + 0xc9;
    uint32_t* tag = vu_qw(out);
    tag[0] = n | 0x8000;                          // NLOOP, EOP
    tag[1] = first_batch ? m.primTag : 0x40000000u; // NREG 4; the first batch sets PRIM
    tag[2] = kRegs;
    tag[3] = 0;
    const float fog_acc = mul(1.0f, fog_b); // ACC.w = VF00.w * fogB
    for (uint32_t j = 0; j < n; j++) {
        const uint32_t* pq = vu_qw(tops + 9 + j * 4);
        const uint32_t* cq = vu_qw(tops + 10 + j * 4);
        const uint32_t* sq = vu_qw(tops + 11 + j * 4);
        float x = itof(static_cast<int32_t>(pq[0]), 1.0f / 4096.0f);
        float y = itof(static_cast<int32_t>(pq[1]), 1.0f / 4096.0f);
        float z = itof(static_cast<int32_t>(pq[2]), 1.0f / 4096.0f);
        float pos[4];
        for (int c = 0; c < 4; c++) {
            float acc = mul(M[0][c], x);
            acc = madd(acc, M[1][c], y);
            acc = madd(acc, M[2][c], z);
            pos[c] = madd(acc, M[3][c], 1.0f);
        }
        float q = div(1.0f, pos[3]);
        float fog = madd(fog_acc, pos[3], fog_a);
        fog = vu_min(vu_max(fog, fog_min), fog_max);
        uint32_t* o_fog = vu_qw(out + 1 + j * 4);
        uint32_t* o_st = vu_qw(out + 2 + j * 4);
        uint32_t* o_col = vu_qw(out + 3 + j * 4);
        uint32_t* o_xyz = vu_qw(out + 4 + j * 4);
        o_fog[3] = static_cast<uint32_t>(ftoi(fog, 16.0f));
        float stv[3] = { itof(static_cast<int32_t>(sq[0]), 1.0f / 4096.0f), itof(static_cast<int32_t>(sq[1]), 1.0f / 4096.0f), fval(sq[2]) };
        for (int c = 0; c < 3; c++) {
            o_st[c] = fbits(mul(stv[c], q));
        }
        for (int c = 0; c < 4; c++) {
            float cf = itof(static_cast<int32_t>(cq[c]), 1.0f);
            if (c == 3) {
                cf = mul(cf, m.t);
            }
            o_col[c] = static_cast<uint32_t>(ftoi(cf, 1.0f));
        }
        o_xyz[0] = static_cast<uint32_t>(ftoi(mul(pos[0], q), 16.0f));
        o_xyz[1] = static_cast<uint32_t>(ftoi(mul(pos[1], q), 16.0f));
        o_xyz[2] = static_cast<uint32_t>(ftoi(mul(pos[2], q), 16.0f));
        o_xyz[3] = ((pq[3] & 0xffff) + 0x7fff) & 0xffff;
    }
    ps2::vu::Vu& vu = ps2::vu::vu1();
    gs::gif_kick_path1(vu.data, vu.data_qwc, out & (vu.data_qwc - 1));
}

// ---- mc_DrawTriSFast and its clipper (mc_ScissorTriPolyXYZ, mc_ScissorTriPoly) ----

using Vec4 = float[4];

float sub(float a, float b)
{
    return vf(vf(a) - vf(b));
}

float add(float a, float b)
{
    return vf(vf(a) + vf(b));
}

bool sub_sign(float a, float b) // the MAC sign flag of a - b (the raw result's sign)
{
    return (fbits(vf(a) - vf(b)) & 0x80000000u) != 0;
}

float msub(float acc, float a, float b) // ACC - a*b
{
    return vf(vf(acc) - vf(vf(a) * vf(b)));
}

bool msub_sign(float acc, float a, float b)
{
    return (fbits(vf(acc) - vf(vf(a) * vf(b))) & 0x80000000u) != 0;
}

void load(Vec4& v, uint32_t a)
{
    std::memcpy(v, vu_qw(a), 16);
}

void store(const Vec4& v, uint32_t a)
{
    std::memcpy(vu_qw(a), v, 16);
}

long g_clip_meshes, g_fans, g_clippers; // (the checker's summary)

// The registers the clipped path keeps between batches of a mesh (mc01_Start00 clears them): the
// guard-band results of the last two vertices (VI07, VI08) and the count since the last vertex
// wholly inside (VI10). 16-bit, as VI registers are.
struct ClipWindow {
    uint16_t vi07 = 0, vi08 = 0, vi10 = 0;
};

// One vertex polygon's attributes in the clipper's work areas: clip-space position, color (alpha
// times t, as floats), ST (xyz; w the triangle's flag).
struct ClipVertex {
    Vec4 pos, col, st;
};

// mc_ScissorTriPoly: the polygon of n vertices at src clipped against one plane of VF29 (x, y or z
// by `axis`; VF29's w the plane's w weight), into dst; returns the new count.
uint32_t clip_plane(uint32_t src, uint32_t dst, uint32_t n, int axis, const Vec4& plane)
{
    // The first vertex again after the last, closing the polygon.
    uint32_t end = src + 3 * n;
    for (int k = 0; k < 3; k++) {
        std::memcpy(vu_qw(end + k), vu_qw(src + k), 16);
    }
    uint32_t out = 0;
    for (uint32_t a = src; a != end; a += 3) {
        Vec4 v0p, v0c, v0s, v1p, v1c, v1s;
        load(v0p, a);
        load(v0c, a + 1);
        load(v0s, a + 2);
        load(v1p, a + 3);
        load(v1c, a + 4);
        load(v1s, a + 5);
        // d = plane * w - v * plane.w (MULAw/MSUBw), and its sign on the axis: outside.
        float d0[3], d1[3];
        bool out0 = false, out1 = false;
        for (int c = 0; c < 3; c++) {
            float acc0 = mul(plane[c], v0p[3]);
            d0[c] = msub(acc0, v0p[c], plane[3]);
            float acc1 = mul(plane[c], v1p[3]);
            d1[c] = msub(acc1, v1p[c], plane[3]);
            if (c == axis) {
                out0 = msub_sign(acc0, v0p[c], plane[3]);
                out1 = msub_sign(acc1, v1p[c], plane[3]);
            }
        }
        if (!out0) {
            store(v0p, dst + out * 3);
            store(v0c, dst + out * 3 + 1);
            store(v0s, dst + out * 3 + 2);
            out++;
        }
        if (out0 == out1) {
            continue;
        }
        // The crossing: from the inside vertex, along the edge, by Q = d / (plane.w * dx - dw * plane.axis).
        const float* d = out0 ? d1 : d0;
        Vec4 base_p, base_c, base_s, dp, dc, ds;
        if (!out0) {
            std::memcpy(base_p, v0p, 16);
            std::memcpy(base_c, v0c, 16);
            std::memcpy(base_s, v0s, 16);
            for (int c = 0; c < 4; c++) {
                dp[c] = sub(v1p[c], v0p[c]);
                dc[c] = sub(v1c[c], v0c[c]);
            }
            ds[0] = sub(v1s[0], v0s[0]);
            ds[1] = sub(v1s[1], v0s[1]);
            ds[2] = v1s[2]; // (SUB.xyw: Z stays the next vertex's)
            ds[3] = sub(v1s[3], v0s[3]);
        }
        else {
            std::memcpy(base_p, v1p, 16);
            std::memcpy(base_c, v1c, 16);
            std::memcpy(base_s, v1s, 16);
            for (int c = 0; c < 4; c++) {
                dp[c] = sub(v0p[c], v1p[c]);
                dc[c] = sub(v0c[c], v1c[c]);
            }
            ds[0] = sub(v0s[0], v1s[0]);
            ds[1] = sub(v0s[1], v1s[1]);
            ds[2] = v1s[2];
            ds[3] = sub(v0s[3], v1s[3]);
        }
        float acc = mul(plane[3], dp[axis]);
        float den = msub(acc, dp[3], plane[axis]);
        float q = div(d[axis], den);
        Vec4 np, nc, ns;
        for (int c = 0; c < 4; c++) {
            np[c] = madd(add(base_p[c], 0.0f), dp[c], q);
            nc[c] = madd(add(base_c[c], 0.0f), dc[c], q);
        }
        ns[0] = madd(add(base_s[0], 0.0f), ds[0], q);
        ns[1] = madd(add(base_s[1], 0.0f), ds[1], q);
        ns[2] = ds[2];
        ns[3] = madd(add(base_s[3], 0.0f), ds[3], q);
        store(np, dst + out * 3);
        store(nc, dst + out * 3 + 1);
        store(ns, dst + out * 3 + 2);
        out++;
    }
    return out;
}

// mc_ScissorTriPolyXYZ: each triangle flagged in the batch (its last vertex's ST w) clipped
// against the six planes (scissorMin Z, Y, scissorMax Y, scissorMin X, scissorMax X,
// scissorMax Z) and drawn as a fan; then the strip's last two vertices sent again with ADC set
// (and PRIM), so the GS's strip carries on in the next batch.
void clip_batch(const MeshInputs& in, uint32_t tops, uint32_t batch_end, uint32_t& vi04, const ClipWindow& win, uint16_t vi09)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    const float* vf08 = vu.vf[8].f;
    g_clippers++;
    Vec4 vf16, vf17, vf30, vf31, vf15;
    std::memcpy(vf16, in.m.objParam, 16);
    std::memcpy(vf17, vu.vf[17].f, 16);
    std::memcpy(&vf17[1], &in.m.objParam[5], 4);
    std::memcpy(vf30, vu.vf[30].f, 16);
    std::memcpy(vf31, vu.vf[31].f, 16);
    std::memcpy(vf15, vu.vf[15].f, 16);
    // Saved: the window registers, VI04, VF17; an empty GIF packet at 129.
    uint32_t* s130 = vu_qw(130);
    s130[0] = win.vi07;
    s130[1] = win.vi08;
    s130[2] = vi09;
    s130[3] = win.vi10;
    vu_qw(131)[1] = vi04 & 0xffff;
    store(vf17, 132);
    uint32_t* s129 = vu_qw(129);
    std::memcpy(&s129[1], &vf08[1], 12);
    s129[0] = 0x8000;
    for (uint32_t a = tops + 9; a != batch_end;) {
        uint32_t flag = vu_qw(a + 2)[3] & 0xffff;
        a += 4;
        if (!flag) {
            continue;
        }
        // The triangle's three vertices into 0x87.
        for (int k = 0; k < 3; k++) {
            for (int q = 0; q < 3; q++) {
                std::memcpy(vu_qw(0x87 + k * 3 + q), vu_qw(a - 0xc + k * 4 + q), 16);
            }
        }
        Vec4 vf29;
        uint32_t n = 3;
        struct Plane {
            const float* p;
            uint32_t src, dst;
            int axis;
        } planes[6] = {
            { vf30, 0x87, 0xa5, 2 }, { vf30, 0xa5, 0x87, 1 }, { vf31, 0x87, 0xa5, 1 },
            { vf30, 0xa5, 0x87, 0 }, { vf31, 0x87, 0xa5, 0 }, { vf31, 0xa5, 0x87, 2 },
        };
        for (const Plane& pl : planes) {
            for (int c = 0; c < 4; c++) {
                vf29[c] = add(pl.p[c], 0.0f);
            }
            n = clip_plane(pl.src, pl.dst, n, pl.axis, vf29);
            if (n == 0) {
                break;
            }
        }
        if (n == 0) {
            continue;
        }
        g_fans++;
        // The fan: an empty packet first (129), then from 0xc3.
        gs::gif_kick_path1(vu.data, vu.data_qwc, 129);
        uint32_t* tag = vu_qw(0xc3);
        std::memcpy(&tag[2], &vf08[2], 8);
        std::memcpy(&tag[1], &vf16[1], 4);
        const float fog_acc = mul(1.0f, vf15[2]);
        for (uint32_t k = 0; k < n; k++) {
            Vec4 p, st, col;
            load(p, 0x87 + k * 3);
            load(col, 0x87 + k * 3 + 1);
            load(st, 0x87 + k * 3 + 2);
            float fog = madd(fog_acc, p[3], vf15[3]);
            float q = div(1.0f, p[3]);
            fog = vu_max(fog, vf15[0]);
            uint32_t* o = vu_qw(0xc4 + k * 4);
            o[3] = 0; // (stale fields: as the microcode, only these are written)
            for (int c = 0; c < 3; c++) {
                p[c] = mul(p[c], q);
                st[c] = mul(st[c], q);
            }
            fog = vu_min(fog, vf15[1]);
            uint32_t* o_fog = vu_qw(0xc4 + k * 4);
            uint32_t* o_st = vu_qw(0xc5 + k * 4);
            uint32_t* o_col = vu_qw(0xc6 + k * 4);
            uint32_t* o_xyz = vu_qw(0xc7 + k * 4);
            o_xyz[3] = 0;
            for (int c = 0; c < 3; c++) {
                o_xyz[c] = static_cast<uint32_t>(ftoi(p[c], 16.0f));
            }
            for (int c = 0; c < 4; c++) {
                o_col[c] = static_cast<uint32_t>(ftoi(col[c], 1.0f));
            }
            for (int c = 0; c < 3; c++) {
                o_st[c] = fbits(st[c]);
            }
            o_fog[3] = static_cast<uint32_t>(ftoi(fog, 16.0f));
        }
        tag[0] = (n + 0x8000) & 0xffff;
        vu_qw(0xc7)[3] = 0x81;
        vu_qw(0xcb)[3] = 0x81;
        gs::gif_kick_path1(vu.data, vu.data_qwc, 0xc3);
    }
    // Done: the empty packet, then the last two strip vertices again, ADC set, with PRIM.
    gs::gif_kick_path1(vu.data, vu.data_qwc, 129);
    uint32_t at = (vi04 - 9) & 0xffff;
    uint32_t* t2 = vu_qw(at);
    std::memcpy(&t2[2], &vf08[2], 8);
    std::memcpy(&t2[1], &vf17[1], 4);
    t2[0] = 0x8002;
    vu_qw(at + 4)[3] = 0x8002;
    vu_qw(at + 8)[3] = 0x8002;
    gs::gif_kick_path1(vu.data, vu.data_qwc, at & (vu.data_qwc - 1));
}

// mc01_Start + mc_DrawTriSFast on one batch: each vertex transformed, stored back (clip space)
// for the clipper with its color and ST; drawn in the strip unless its triangle leaves the guard
// band (clipMin/clipMax), in which case ADC is set and, if the triangle also crosses the near
// plane (w < divZ), flagged for the clipper.
void draw_clip_batch(const MeshInputs& in, bool first_batch, uint32_t n, uint32_t tops, uint32_t itop, ClipWindow& win)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    const PcStaticMesh& m = in.m;
    Vec4 vf13, vf14, vf15, vf16;
    std::memcpy(vf13, vu.vf[13].f, 16);
    std::memcpy(vf14, vu.vf[14].f, 16);
    std::memcpy(vf15, vu.vf[15].f, 16);
    std::memcpy(vf16, m.objParam, 16);
    const float(*M)[4] = m.localScreen;
    if (first_batch) {
        win = ClipWindow();
        g_clip_meshes++;
    }
    // mc01_sk00: VF08 the batch header; the GIF tag (the first batch's with PRIM) at TOP + 0xc9.
    std::memcpy(vu.vf[8].f, vu_qw(tops), 16);
    uint32_t vi04 = tops + 0xc9;
    {
        uint32_t* tag = vu_qw(vi04);
        std::memcpy(tag, vu_qw(tops), 16);
        if (first_batch) {
            tag[1] = m.objParam[5];
        }
        vi04++;
    }
    const uint32_t vi05 = vi04 - 1;
    uint16_t vi06 = 0, vi09 = 0;
    uint32_t vi02 = tops + 9;
    const float fog_acc = mul(1.0f, vf15[2]);
    for (uint32_t j = 0; j < n; j++, vi02 += 4) {
        // The vertex as loaded: position, ST (x, y scaled; z through ADD +0; w 0), color.
        const uint32_t* raw_p = vu_qw(vi02);
        const uint32_t* raw_c = vu_qw(vi02 + 1);
        const uint32_t* raw_s = vu_qw(vi02 + 2);
        float x = itof(static_cast<int32_t>(raw_p[0]), 1.0f / 4096.0f);
        float y = itof(static_cast<int32_t>(raw_p[1]), 1.0f / 4096.0f);
        float z = itof(static_cast<int32_t>(raw_p[2]), 1.0f / 4096.0f);
        Vec4 pos, col, st;
        for (int c = 0; c < 4; c++) {
            float acc = mul(M[0][c], x);
            acc = madd(acc, M[1][c], y);
            acc = madd(acc, M[2][c], z);
            pos[c] = madd(acc, M[3][c], 1.0f);
        }
        st[0] = itof(static_cast<int32_t>(raw_s[0]), 1.0f / 4096.0f);
        st[1] = itof(static_cast<int32_t>(raw_s[1]), 1.0f / 4096.0f);
        st[2] = add(fval(raw_s[2]), 0.0f);
        st[3] = 0.0f;
        for (int c = 0; c < 4; c++) {
            col[c] = itof(static_cast<int32_t>(raw_c[c]), 1.0f);
        }
        col[3] = mul(col[3], vf16[3]);
        uint16_t vi12 = static_cast<uint16_t>(raw_p[3]);
        float fog = madd(fog_acc, pos[3], vf15[3]);
        float q = div(1.0f, pos[3]);
        store(pos, vi02);
        store(col, vi02 + 1);
        store(st, vi02 + 2);
        fog = vu_max(fog, vf15[0]);
        uint16_t vi11 = static_cast<uint16_t>(vi12 + 0x7fff);
        vi12 = static_cast<uint16_t>(vi12 - 0x7f31);
        Vec4 sp;
        for (int c = 0; c < 3; c++) {
            sp[c] = mul(pos[c], q);
            st[c] = mul(st[c], q);
        }
        sp[3] = pos[3];
        fog = vu_min(fog, vf15[1]);
        // The guard band: inside when clipMin < v < clipMax on x, y (after the divide) and w.
        uint16_t vi01 = 0;
        static const int kField[3] = { 0, 1, 3 };
        static const uint16_t kBit[3] = { 0x80, 0x40, 0x10 };
        for (int f = 0; f < 3; f++) {
            int c = kField[f];
            if (sub_sign(vf13[c], sp[c]) && sub_sign(sp[c], vf14[c])) {
                vi01 |= kBit[f];
            }
        }
        vi04 += 4;
        uint32_t* o_st = vu_qw(vi04 - 3);
        uint32_t* o_col = vu_qw(vi04 - 2);
        uint32_t* o_xyz = vu_qw(vi04 - 1);
        uint32_t* o_fog = vu_qw(vi04 - 4);
        for (int c = 0; c < 3; c++) {
            o_st[c] = fbits(st[c]);
        }
        for (int c = 0; c < 4; c++) {
            o_col[c] = static_cast<uint32_t>(ftoi(col[c], 1.0f));
        }
        for (int c = 0; c < 3; c++) {
            o_xyz[c] = static_cast<uint32_t>(ftoi(sp[c], 16.0f));
        }
        win.vi10 = static_cast<uint16_t>(win.vi10 - 1);
        if (vi01 == 0xd0) {
            win.vi10 = 2;
        }
        vi11 = static_cast<uint16_t>(vi11 | win.vi10);
        vi09 = static_cast<uint16_t>(win.vi08 & vi01);
        win.vi08 = static_cast<uint16_t>(win.vi07 & vi01);
        win.vi07 = vi01;
        bool near_side = sub_sign(pos[3], vf16[0]); // SUBx.w VF00, VF20, VF16x: w - divZ
        o_xyz[3] = static_cast<uint16_t>(vi12 - vi09);
        if (vi09 != 0xd0 && !(vi11 & 0x8000)) {
            uint16_t flag = near_side ? 2 : 0;
            vu_qw(vi02 + 2)[3] = flag;
            vi06 = static_cast<uint16_t>(vi06 | flag);
        }
        o_fog[3] = static_cast<uint32_t>(ftoi(fog, 16.0f));
    }
    // The last two vertices (as stored) to ITOP, for the next batch's clipper.
    for (int k = 0; k < 2; k++) {
        for (int q = 0; q < 3; q++) {
            std::memcpy(vu_qw(itop + 1 + k * 4 + q), vu_qw(vi02 - 8 + k * 4 + q), 16);
        }
    }
    gs::gif_kick_path1(vu.data, vu.data_qwc, vi05 & (vu.data_qwc - 1));
    if (vi06) {
        clip_batch(in, tops, vi02, vi04, win, vi09);
    }
}

// mc02_Start + mc_DrawTriL (wholly inside) or mc_DrawTriLC (clipped) on one batch: the normal
// through the light directions (VF05-VF07, normalized by mc_SetMatrix) and clamped at 0; the color
// the light colors (VF09-VF11) times it plus the ambient (VF12, its w t) times 128, clamped at
// 128; the rest as mc_DrawTriFast. Clipped: the guard-band window sets ADC on triangles that leave
// it (no clipper: they are dropped).
void draw_lit_batch(const MeshInputs& in, bool first_batch, uint32_t n, uint32_t tops, ClipWindow& win)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    const PcStaticMesh& m = in.m;
    const float(*M)[4] = m.localScreen;
    // Entry: VF12.w = t (ADDx.w VF12, VF16, VF00x), I = 128.
    vu.vf[12].f[3] = add(fval(m.objParam[3]), 0.0f);
    vu.i_reg = 128.0f;
    Vec4 L[3], C[4], vf13, vf14, vf15;
    for (int r = 0; r < 3; r++) {
        std::memcpy(L[r], vu.vf[5 + r].f, 16);
    }
    for (int r = 0; r < 4; r++) {
        std::memcpy(C[r], vu.vf[9 + r].f, 16);
    }
    std::memcpy(vf13, vu.vf[13].f, 16);
    std::memcpy(vf14, vu.vf[14].f, 16);
    std::memcpy(vf15, vu.vf[15].f, 16);
    if (first_batch) {
        win.vi07 = win.vi08 = 0; // (mc02_Start00 leaves VI10)
    }
    // mc02_sk00: VF08 the header; the GIF tag (VF18; the first batch's with PRIM) at TOP + 0xc9.
    std::memcpy(vu.vf[8].f, vu_qw(tops), 16);
    uint32_t vf18[4];
    std::memcpy(vf18, vu_qw(tops), 16);
    if (first_batch) {
        vf18[1] = m.objParam[5];
    }
    const uint32_t out = tops + 0xc9;
    std::memcpy(vu_qw(out), vf18, 16);
    const float fog_acc = mul(1.0f, vf15[2]);
    for (uint32_t j = 0; j < n; j++) {
        const uint32_t* pq = vu_qw(tops + 9 + j * 4);
        const uint32_t* nq = vu_qw(tops + 10 + j * 4);
        const uint32_t* sq = vu_qw(tops + 11 + j * 4);
        float nv[3], pos[4];
        for (int c = 0; c < 3; c++) {
            nv[c] = itof(static_cast<int32_t>(nq[c]), 1.0f);
        }
        float x = itof(static_cast<int32_t>(pq[0]), 1.0f / 4096.0f);
        float y = itof(static_cast<int32_t>(pq[1]), 1.0f / 4096.0f);
        float z = itof(static_cast<int32_t>(pq[2]), 1.0f / 4096.0f);
        float ln[3];
        for (int c = 0; c < 3; c++) {
            float acc = mul(L[0][c], nv[0]);
            acc = madd(acc, L[1][c], nv[1]);
            ln[c] = madd(acc, L[2][c], nv[2]);
        }
        for (int c = 0; c < 4; c++) {
            float acc = mul(M[0][c], x);
            acc = madd(acc, M[1][c], y);
            acc = madd(acc, M[2][c], z);
            pos[c] = madd(acc, M[3][c], 1.0f);
        }
        for (int c = 0; c < 3; c++) {
            ln[c] = vu_max(ln[c], 0.0f);
        }
        float fog = madd(fog_acc, pos[3], vf15[3]);
        float q = div(1.0f, pos[3]);
        float col[4];
        for (int c = 0; c < 4; c++) {
            float acc = mul(C[0][c], ln[0]);
            acc = madd(acc, C[1][c], ln[1]);
            acc = madd(acc, C[2][c], ln[2]);
            col[c] = madd(acc, vu.vf[12].f[c], 128.0f);
        }
        fog = vu_max(fog, vf15[0]);
        float sp[4] = { mul(pos[0], q), mul(pos[1], q), mul(pos[2], q), pos[3] };
        for (int c = 0; c < 3; c++) {
            col[c] = vu_min(col[c], 128.0f);
        }
        fog = vu_min(fog, vf15[1]);
        float stv[3] = { itof(static_cast<int32_t>(sq[0]), 1.0f / 4096.0f), itof(static_cast<int32_t>(sq[1]), 1.0f / 4096.0f), fval(sq[2]) };
        uint32_t* o_fog = vu_qw(out + 1 + j * 4);
        uint32_t* o_st = vu_qw(out + 2 + j * 4);
        uint32_t* o_col = vu_qw(out + 3 + j * 4);
        uint32_t* o_xyz = vu_qw(out + 4 + j * 4);
        uint16_t flag = static_cast<uint16_t>(nq[3]);
        if (m.clip) {
            uint16_t vi01 = 0;
            static const int kField[3] = { 0, 1, 3 };
            static const uint16_t kBit[3] = { 0x80, 0x40, 0x10 };
            for (int f = 0; f < 3; f++) {
                int c = kField[f];
                if (sub_sign(vf13[c], sp[c]) && sub_sign(sp[c], vf14[c])) {
                    vi01 |= kBit[f];
                }
            }
            uint16_t vi09 = static_cast<uint16_t>(win.vi08 & vi01);
            win.vi08 = static_cast<uint16_t>(win.vi07 & vi01);
            win.vi07 = vi01;
            o_xyz[3] = static_cast<uint16_t>(flag - 0x7f31 - vi09);
            o_fog[3] = static_cast<uint32_t>(ftoi(fog, 16.0f)); // (SQ.w)
        }
        else {
            o_xyz[3] = static_cast<uint16_t>(flag + 0x7fff);
            o_fog[0] = vf18[0]; // (SQ.xyzw VF18: the tag's words with the fog)
            o_fog[1] = vf18[1];
            o_fog[2] = vf18[2];
            o_fog[3] = static_cast<uint32_t>(ftoi(fog, 16.0f));
        }
        for (int c = 0; c < 3; c++) {
            o_st[c] = fbits(mul(stv[c], q));
        }
        for (int c = 0; c < 3; c++) {
            o_xyz[c] = static_cast<uint32_t>(ftoi(sp[c], 16.0f));
        }
        for (int c = 0; c < 4; c++) {
            o_col[c] = static_cast<uint32_t>(ftoi(col[c], 1.0f));
        }
    }
    gs::gif_kick_path1(vu.data, vu.data_qwc, out & (vu.data_qwc - 1));
}

bool native_supported(const PcStaticMesh& m)
{
    static const bool clip = !std::getenv("IMOQ_NATIVE_NO_CLIP"); // (the clipped path by the microcode)
    return !m.clip || clip;
}

// The mesh drawn natively; or, for what isn't ported yet, by the VU1 microcode it replaces,
// on the inputs written as the unpacks would.
void draw_mesh(const MeshInputs& in, bool native)
{
    send_material(in);
    ps2::vif::vif1_program_call(-1);
    if (!native) {
        ps2::vu::run(ps2::vu::vu1(), kSetObjParam);
    }
    else {
        // mc_SetObjParam's loads: VF16, VF17.y.
        std::memcpy(ps2::vu::vu1().vf[16].f, in.m.objParam, 16);
        std::memcpy(&ps2::vu::vu1().vf[17].f[1], &in.m.objParam[5], 4);
    }
    ps2::vif::vif1_base_offset(0xEC, 0x18A); // the chain's first tag: the batches alternate 0xEC / 0x276
    ClipWindow win;
    int batch = 0;
    for (uint32_t first = 0; first < in.m.vertexNum; first += kBatch, batch++) {
        uint32_t n = in.m.vertexNum - first < static_cast<uint32_t>(kBatch) ? in.m.vertexNum - first : kBatch;
        const uint32_t tops = ps2::vif::vif1_tops();
        write_batch(in, first, n, tops);
        ps2::vif::vif1_program_call(kTriOffs[batch & 1]);
        if (native && in.lit) {
            draw_lit_batch(in, batch == 0, n, tops, win);
        }
        else if (native && in.m.clip) {
            draw_clip_batch(in, batch == 0, n, tops, static_cast<uint32_t>(kTriOffs[batch & 1]), win);
        }
        else if (native) {
            draw_fast_batch(in, batch == 0, n, tops);
        }
        else {
            ps2::vu::run(ps2::vu::vu1(), in.lit ? (batch == 0 ? kMc02Start00 : kMc02Start01) : (batch == 0 ? kMc01Start00 : kMc01Start01));
        }
    }
    vif_after(in);
}

// ---- IMOQ_NATIVE_CHECK: each native mesh also through the microcode, from the same state ----

bool checking()
{
    static const bool on = std::getenv("IMOQ_NATIVE_CHECK") != nullptr;
    return on;
}

struct Collector : gs::GifSink {
    std::vector<uint64_t> kicks; // PATH1 packets, back to back
    const uint64_t* mem = nullptr;
    uint32_t mem_qwc = 0, addr = 0, sent = 0, left = 0;
    bool eop = false, in_tag = true;
    void kick_begin(const void* vu_mem, uint32_t qwc, uint32_t a) override
    {
        mem = static_cast<const uint64_t*>(vu_mem);
        mem_qwc = qwc;
        addr = a;
        sent = 0;
        left = 0;
        eop = false;
        in_tag = true;
    }
    bool kick_step(uint32_t qwc) override
    {
        for (uint32_t k = 0; k < qwc && sent < mem_qwc; k++) {
            const uint64_t* q = mem + ((addr + sent) % mem_qwc) * 2;
            sent++;
            kicks.push_back(q[0]);
            kicks.push_back(q[1]);
            if (left == 0) { // a tag
                uint32_t nloop = q[0] & 0x7fff;
                uint32_t flg = (q[0] >> 58) & 3;
                uint32_t nreg = (q[0] >> 60) & 15;
                nreg = nreg ? nreg : 16;
                eop = (q[0] >> 15) & 1;
                left = flg == 0 ? nloop * nreg : flg == 1 ? (nloop * nreg + 1) / 2 : nloop;
            }
            else {
                left--;
            }
            if (left == 0 && eop) {
                return true;
            }
        }
        return sent >= mem_qwc;
    }
    void path(int, const void*, size_t) override
    {
    }
};

// Compares two PATH1 streams by what the GS reads of each register. Returns a description of the
// first difference, or empty.
std::string compare_kicks(const std::vector<uint64_t>& a, const std::vector<uint64_t>& b)
{
    char buf[256];
    size_t i = 0, j = 0;
    int packet = 0;
    while (i < a.size() && j < b.size()) {
        uint64_t ta0 = a[i], ta1 = a[i + 1], tb0 = b[j], tb1 = b[j + 1];
        uint64_t tag_mask = 0x7fffull | (1ull << 15) | (1ull << 46) | (3ull << 58) | (15ull << 60) | ((ta0 >> 46) & 1 ? 0x7ffull << 47 : 0);
        if ((ta0 & tag_mask) != (tb0 & tag_mask) || ta1 != tb1) {
            std::snprintf(buf, sizeof buf, "packet %d: tag %016llx %016llx vs %016llx %016llx", packet, (unsigned long long)ta1, (unsigned long long)ta0,
                (unsigned long long)tb1, (unsigned long long)tb0);
            return buf;
        }
        uint32_t nloop = ta0 & 0x7fff, flg = (ta0 >> 58) & 3, nreg = (ta0 >> 60) & 15;
        nreg = nreg ? nreg : 16;
        i += 2;
        j += 2;
        if (flg != 0) {
            size_t n = (flg == 1 ? (nloop * nreg + 1) / 2 : nloop) * 2;
            for (size_t k = 0; k < n && i + k < a.size() && j + k < b.size(); k++) {
                if (a[i + k] != b[j + k]) {
                    std::snprintf(buf, sizeof buf, "packet %d: data qword %zu", packet, k / 2);
                    return buf;
                }
            }
            i += n;
            j += n;
            packet++;
            continue;
        }
        for (uint32_t l = 0; l < nloop; l++) {
            for (uint32_t r = 0; r < nreg; r++, i += 2, j += 2) {
                if (i + 1 >= a.size() || j + 1 >= b.size()) {
                    return "a stream ends early";
                }
                uint32_t reg = (ta1 >> (4 * r)) & 15;
                uint32_t wa[4], wb[4];
                std::memcpy(wa, &a[i], 16);
                std::memcpy(wb, &b[j], 16);
                uint32_t mask[4] = { ~0u, ~0u, ~0u, ~0u };
                switch (reg) {
                case 0x0: mask[0] = 0x7ff; mask[1] = mask[2] = mask[3] = 0; break;              // PRIM
                case 0x1: mask[0] = mask[1] = mask[2] = mask[3] = 0xff; break;                    // RGBAQ
                case 0x2: mask[3] = 0; break;                                                     // ST
                case 0x3: mask[0] = mask[1] = 0x3fff; mask[2] = mask[3] = 0; break;               // UV
                case 0x4: mask[0] = mask[1] = 0xffff; mask[2] = 0xffffff0; mask[3] = 0x8ff0; break; // XYZF2
                case 0x5: mask[0] = mask[1] = 0xffff; mask[3] = 0x8000; break;                    // XYZ2
                case 0xA: mask[0] = mask[1] = mask[2] = 0; mask[3] = 0xff0; break;               // FOG
                case 0xE: mask[2] = 0xff; mask[3] = 0; break;                                     // A+D
                case 0xF: mask[0] = mask[1] = mask[2] = mask[3] = 0; break;                       // NOP
                default: break;
                }
                for (int c = 0; c < 4; c++) {
                    if ((wa[c] & mask[c]) != (wb[c] & mask[c])) {
                        std::snprintf(buf, sizeof buf, "packet %d loop %u reg %x word %d: %08x vs %08x", packet, l, reg, c, wa[c] & mask[c], wb[c] & mask[c]);
                        return buf;
                    }
                }
            }
        }
        packet++;
    }
    if (i < a.size() || j < b.size()) {
        std::snprintf(buf, sizeof buf, "after %d packets: %zu vs %zu quadwords left", packet, (a.size() - i) / 2, (b.size() - j) / 2);
        return buf;
    }
    return std::string();
}

void check_mesh(const MeshInputs& in)
{
    static long meshes, bad_packets, bad_memory;
    static ps2::vu::Vu before, reference;
    ps2::vif::Vif1Saved vif_before;
    before = ps2::vu::vu1();
    ps2::vif::vif1_save(vif_before);
    Collector ref, nat;
    gs::set_gif_sink(&ref);
    draw_mesh(in, false);
    gs::set_gif_sink(nullptr);
    reference = ps2::vu::vu1();
    ps2::vu::vu1() = before;
    ps2::vif::vif1_restore(vif_before);
    gs::set_gif_sink(&nat);
    draw_mesh(in, true);
    gs::set_gif_sink(nullptr);
    meshes++;
    std::string diff = compare_kicks(ref.kicks, nat.kicks);
    if (!diff.empty() && bad_packets++ < 20) {
        ps2_log("[native] mesh %ld (%u vertices, clip %d, type %x): packets differ: %s", meshes, in.m.vertexNum, in.m.clip, in.m.type, diff.c_str());
    }
    int first_qw = -1, qws = 0;
    for (uint32_t a = 0; a < reference.data_qwc; a++) {
        if (std::memcmp(reference.data + a * 16, ps2::vu::vu1().data + a * 16, 16) != 0) {
            first_qw = first_qw < 0 ? static_cast<int>(a) : first_qw;
            qws++;
        }
    }
    if (qws && bad_memory++ < 20) {
        ps2_log("[native] mesh %ld (clip %d): VU1 memory differs in %d quadwords from %#x (TOPS %#x)", meshes, in.m.clip, qws, first_qw, ps2::vif::vif1_tops());
    }
    if (meshes % 20000 == 0) {
        ps2_log("[native] checked %ld meshes (%ld clipped, %ld clipper runs, %ld fans): %ld packet differences, %ld memory differences", meshes,
            g_clip_meshes / 2, g_clippers / 2, g_fans / 2,
            bad_packets, bad_memory);
    }
    // The real drawing: as the switch says, from the state before.
    ps2::vu::vu1() = reference; // (VU1 left as the microcode left it)
}

// ---- Skinned models: native VU1 programs (an MSCAL calls them; VIF1 places their inputs) ----
//
// ccModel::DrawBoneType's packet: the parameters at qw 0-19 (local-screen, world-clip, the light
// directions and colors, clipMin/clipMax, {0, boneFlag, objNum, t}) and the bone matrices from qw
// 20, for mc03_SetParam; per mesh its prebuilt stream (ccStream::Decode_Mmat*): blocks of a GIF
// tag (its w the bone matrix's address), and per vertex a position (floats; w 1.0 from ROW), a
// normal (V4-8, its w the strip flag) and ST (V2-16 plus ROW's UV offset; z and w ROW's 1.0),
// each ending in mc03m_DrawModel0/1 (one matrix) or mc03b_DrawModel0/1 (blended).

constexpr uint32_t kMc03SetParam = 0x2078;
constexpr uint32_t kMc03bDraw0 = 0x20c8;
constexpr uint32_t kMc03bDraw1 = 0x2198;
constexpr uint32_t kMc03mDraw0 = 0x26f0;
constexpr uint32_t kMc03mDraw1 = 0x27d0;

float ersqrt(float v) // the EFU's ERSQRT (P, as MFP copies it)
{
    float d = std::sqrt(std::fabs(vf(v)));
    return d != 0 ? 1.0f / d : FLT_MAX;
}

float* VF(int r)
{
    return ps2::vu::vu1().vf[r].f;
}

// MulMatrix: VF28-VF31 the matrix at qw a, VF01-VF04 the one at qw b, each VF01-VF04 replaced by
// (VF28..VF31) times it.
void mul_matrix(uint32_t a, uint32_t b)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    for (int k = 0; k < 4; k++) {
        std::memcpy(VF(28 + k), vu_qw(a + k), 16);
        std::memcpy(VF(1 + k), vu_qw(b + k), 16);
    }
    for (int k = 1; k <= 4; k++) {
        float r[4], acc = 0;
        for (int c = 0; c < 4; c++) {
            acc = mul(VF(28)[c], VF(k)[0]);
            acc = madd(acc, VF(29)[c], VF(k)[1]);
            acc = madd(acc, VF(30)[c], VF(k)[2]);
            vu.acc.f[c] = acc;
            r[c] = madd(acc, VF(31)[c], VF(k)[3]);
        }
        std::memcpy(VF(k), r, 16);
    }
}

// mc03_SetParam: the light colors times 2, the ambient and t times 128, clipMin/clipMax and the
// fog row into VF13-VF15.
bool prog_set_param(uint32_t)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    std::memcpy(&VF(16)[1], &vu_qw(19)[1], 12);
    std::memcpy(VF(12), vu_qw(15), 16);
    std::memcpy(VF(9), vu_qw(12), 16);
    std::memcpy(VF(10), vu_qw(13), 16);
    std::memcpy(VF(11), vu_qw(14), 16);
    std::memcpy(VF(15), vu_qw(18), 16);
    std::memcpy(VF(14), vu_qw(17), 16);
    std::memcpy(VF(13), vu_qw(16), 16);
    VF(16)[3] = mul(VF(16)[3], 128.0f);
    for (int c = 0; c < 4; c++) {
        VF(12)[c] = mul(VF(12)[c], 128.0f);
        VF(9)[c] = mul(VF(9)[c], 2.0f);
        VF(10)[c] = mul(VF(10)[c], 2.0f);
        VF(11)[c] = mul(VF(11)[c], 2.0f);
    }
    vu.i_reg = 2.0f;
    return true;
}

bool bone_flag() // MTIR VI01, VF16y: the mc04 programs' case (not ported: the microcode runs)
{
    uint32_t u;
    std::memcpy(&u, &VF(16)[1], 4);
    if ((u & 0xffff) != 0) {
        static bool said;
        if (!said) {
            said = true;
            ps2_log("[native] a skinned model with its bone flag set: the mc04 microcode runs");
        }
        return true;
    }
    return false;
}

// mc03m_DrawModel0/1, one matrix: Draw0 sets up the mesh (the light directions times the bone,
// each component normalized across the three; local-screen times the bone; alpha t * 128 times the
// material's transparency); then per vertex the position transformed and divided by w, the normal
// through the light directions clamped at 0, the color the light colors times it plus the ambient
// clamped at 255, ST times Q, and the guard-band window setting ADC. The output replaces each
// vertex's input (ST, RGBA, XYZ); the block is sent from TOP.
bool prog_mc03m(uint32_t pc)
{
    if (bone_flag()) {
        return false;
    }
    ps2::vu::Vu& vu = ps2::vu::vu1();
    const uint32_t top = vu.top;
    uint16_t vi02;
    if (pc == kMc03mDraw0) {
        uint16_t mat = static_cast<uint16_t>(vu_qw(top)[3]);
        VF(5)[3] = VF(6)[3] = VF(7)[3] = 0.0f;
        VF(8)[0] = VF(8)[1] = VF(8)[2] = 0.0f;
        VF(8)[3] = 1.0f;
        mul_matrix(8, mat);
        std::memcpy(&VF(21)[0], &vu_qw(19)[0], 4);
        vu.vi[7] = vu.vi[8] = 0xd0;
        for (int c = 0; c < 3; c++) {
            VF(5)[c] = add(VF(1)[c], 0.0f);
            VF(6)[c] = add(VF(2)[c], 0.0f);
            VF(7)[c] = add(VF(3)[c], 0.0f);
        }
        for (int c = 0; c < 3; c++) {
            float acc = mul(VF(5)[c], VF(5)[c]);
            acc = madd(acc, VF(6)[c], VF(6)[c]);
            vu.acc.f[c] = acc;
            VF(31)[c] = madd(acc, VF(7)[c], VF(7)[c]);
        }
        for (int c = 0; c < 3; c++) {
            vu.p = ersqrt(VF(31)[c]);
            VF(31)[c] = vu.p;
        }
        for (int c = 0; c < 3; c++) {
            VF(5)[c] = mul(VF(5)[c], VF(31)[c]);
            VF(6)[c] = mul(VF(6)[c], VF(31)[c]);
            VF(7)[c] = mul(VF(7)[c], VF(31)[c]);
        }
        mul_matrix(0, mat);
        VF(21)[3] = mul(VF(16)[3], VF(21)[0]);
    }
    vi02 = static_cast<uint16_t>(vu_qw(top)[0]);
    const uint32_t n = vi02 & 0x7fff;
    vu.i_reg = 255.0f;
    uint16_t vi07 = vu.vi[7], vi08 = vu.vi[8], vi09 = vu.vi[9], vi01 = 0, vi06 = 0, flag = 0;
    float last_acc[4] = {};
    for (uint32_t k = 0; k < n; k++) {
        const uint32_t slot = top + 1 + k * 3;
        float p[4], st[4];
        std::memcpy(p, vu_qw(slot), 16);
        std::memcpy(st, vu_qw(slot + 2), 16);
        const uint32_t* nq = vu_qw(slot + 1);
        flag = static_cast<uint16_t>(nq[3]);
        // (the pipeline's leftovers: the vertex as loaded)
        std::memcpy(VF(20), p, 16);
        std::memcpy(VF(27), nq, 12);
        float nv[3];
        for (int c = 0; c < 3; c++) {
            nv[c] = itof(static_cast<int32_t>(nq[c]), 1.0f);
        }
        float* n28 = VF(28);
        for (int c = 0; c < 3; c++) {
            float acc = mul(VF(5)[c], nv[0]);
            acc = madd(acc, VF(6)[c], nv[1]);
            n28[c] = madd(acc, VF(7)[c], nv[2]);
        }
        for (int c = 0; c < 4; c++) {
            n28[c] = vu_max(n28[c], 0.0f);
        }
        float pos[4];
        for (int c = 0; c < 4; c++) {
            float acc = mul(VF(1)[c], p[0]);
            acc = madd(acc, VF(2)[c], p[1]);
            acc = madd(acc, VF(3)[c], p[2]);
            last_acc[c] = acc;
            pos[c] = madd(acc, VF(4)[c], p[3]);
        }
        float q = div(1.0f, pos[3]);
        vu.q = q;
        for (int c = 0; c < 3; c++) {
            float acc = mul(VF(9)[c], n28[0]);
            acc = madd(acc, VF(10)[c], n28[1]);
            acc = madd(acc, VF(11)[c], n28[2]);
            last_acc[c] = acc;
            VF(21)[c] = madd(acc, VF(12)[c], 1.0f);
        }
        float sp[4] = { mul(pos[0], q), mul(pos[1], q), mul(pos[2], q), pos[3] };
        st[0] = itof(static_cast<int32_t>(fbits(st[0])), 1.0f / 4096.0f);
        st[1] = itof(static_cast<int32_t>(fbits(st[1])), 1.0f / 4096.0f);
        float* v29 = VF(29);
        for (int c = 0; c < 3; c++) {
            v29[c] = mul(st[c], q);
        }
        float col[4];
        for (int c = 0; c < 4; c++) {
            col[c] = vu_min(VF(21)[c], 255.0f);
        }
        vi01 = 0;
        static const int kField[3] = { 0, 1, 3 };
        static const uint16_t kBit[3] = { 0x80, 0x40, 0x10 };
        for (int f = 0; f < 3; f++) {
            int c = kField[f];
            if (sub_sign(VF(13)[c], sp[c]) && sub_sign(sp[c], VF(14)[c])) {
                vi01 |= kBit[f];
            }
        }
        // (leftovers: the last vertex's values in their registers)
        std::memcpy(VF(24), pos, 16);
        std::memcpy(VF(22), st, 16);
        std::memcpy(VF(23), col, 16);
        for (int c = 0; c < 4; c++) {
            if (c != 2) {
                VF(31)[c] = sub(sp[c], VF(14)[c]);
            }
            vu.vf[26].u[c] = static_cast<uint32_t>(ftoi(sp[c], 16.0f));
            vu.vf[30].u[c] = static_cast<uint32_t>(ftoi(col[c], 1.0f));
        }
        vi09 = static_cast<uint16_t>(vi08 & vi01);
        vi08 = static_cast<uint16_t>(vi07 & vi01);
        vi07 = vi01;
        uint32_t* o_st = vu_qw(slot);
        uint32_t* o_col = vu_qw(slot + 1);
        uint32_t* o_xyz = vu_qw(slot + 2);
        std::memcpy(o_st, v29, 16);
        for (int c = 0; c < 4; c++) {
            o_col[c] = static_cast<uint32_t>(ftoi(col[c], 1.0f));
        }
        for (int c = 0; c < 3; c++) {
            o_xyz[c] = static_cast<uint32_t>(ftoi(sp[c], 16.0f));
        }
        vi06 = static_cast<uint16_t>(static_cast<uint16_t>(flag - 0x7f31) - vi09);
        o_xyz[3] = vi06;
    }
    // The pipeline's leftovers: VF28 the last normal unconverted again (the tail's ITOF0), VF25
    // the position before the divide (the tail's MOVE); the integer registers as the loop ends.
    for (int c = 0; c < 3; c++) {
        VF(28)[c] = itof(static_cast<int32_t>(vu.vf[27].u[c]), 1.0f);
    }
    std::memcpy(VF(25), VF(24), 16);
    std::memcpy(vu.acc.f, last_acc, 16);
    vu.vi[1] = vi01;
    vu.vi[2] = static_cast<uint16_t>(top + 1 + (n - 1) * 3);
    vu.vi[3] = static_cast<uint16_t>(top);
    vu.vi[5] = static_cast<uint16_t>(top + 1 + (n + 1) * 3);
    vu.vi[6] = vi06;
    vu.vi[7] = vi07;
    vu.vi[8] = vi08;
    vu.vi[9] = vi09;
    vu.vi[12] = flag;
    vu.vi[13] = 0xd0;
    if (pc == kMc03mDraw0) {
        vu.vi[15] = static_cast<uint16_t>((kMc03mDraw0 + 26 * 8) / 8); // the second BAL's return
    }
    gs::gif_kick_path1(vu.data, vu.data_qwc, top & (vu.data_qwc - 1));
    return true;
}

// mc03b_DrawModel0/1, blended. Draw0: VF01-VF04 local-screen, VF05-VF07 the light directions
// normalized per component, the window inside. Pass 1, per vertex: each of its influences (weight,
// bone matrix address, count in the first; offset; normal) transformed by its bone and weighted,
// summed into the position (written to the vertex's third quadword) and the normal (the second,
// normalized times 64 one vertex behind, through P). Pass 2 as mc03m, ST from the table after the
// influences. Retail's single-vertex block (sk01) doesn't convert its ST, clamps its color at I
// (64 then) and stores the color unconverted; its window registers stay.
bool prog_mc03b(uint32_t pc)
{
    if (bone_flag()) {
        return false;
    }
    ps2::vu::Vu& vu = ps2::vu::vu1();
    auto mem = [&](uint32_t a) { return vu_qw(a); };
    auto ldq = [&](int r, uint32_t a, int dest) { // LQ with a field mask (x = 8)
        const uint32_t* m = mem(a);
        for (int c = 0; c < 4; c++) {
            if (dest & (8 >> c)) {
                vu.vf[r].u[c] = m[c];
            }
        }
    };
    auto stq = [&](int r, uint32_t a) { std::memcpy(mem(a), vu.vf[r].u, 16); };
    auto ilw = [&](uint32_t a, int c) { return static_cast<uint16_t>(mem(a)[c]); };
    float* acc = vu.acc.f;
    if (pc == kMc03bDraw0) {
        VF(5)[3] = VF(6)[3] = VF(7)[3] = 0.0f;
        for (int c = 0; c < 4; c++) {
            VF(8)[c] = 0.0f;
        }
        for (int k = 0; k < 4; k++) {
            ldq(1 + k, k, 0xf);
        }
        ldq(5, 8, 0xf);
        ldq(6, 9, 0xf);
        ldq(7, 10, 0xf);
        vu.vi[7] = vu.vi[8] = 0xd0;
        for (int c = 0; c < 3; c++) {
            acc[c] = mul(VF(5)[c], VF(5)[c]);
            acc[c] = madd(acc[c], VF(6)[c], VF(6)[c]);
            VF(17)[c] = madd(acc[c], VF(7)[c], VF(7)[c]);
        }
        for (int c = 0; c < 3; c++) {
            vu.p = ersqrt(VF(17)[c]);
            VF(17)[c] = vu.p;
        }
        for (int c = 0; c < 3; c++) {
            VF(5)[c] = mul(VF(5)[c], VF(17)[c]);
            VF(6)[c] = mul(VF(6)[c], VF(17)[c]);
            VF(7)[c] = mul(VF(7)[c], VF(17)[c]);
        }
    }
    // ---- pass 1 ----
    const uint32_t top = vu.top;
    uint16_t vi10 = static_cast<uint16_t>(ilw(top, 3) + top);
    uint16_t vi03 = static_cast<uint16_t>(ilw(top, 0) & 0x7fff);
    uint16_t vi04 = static_cast<uint16_t>(top + 1);
    uint16_t vi11 = static_cast<uint16_t>(top + 1);
    ldq(24, vi11 + 2, 0x1);
    uint16_t vi05 = ilw(vi11, 2);
    uint16_t vi01 = ilw(vi11, 1);
    ldq(21, vi11, 0x8);
    ldq(23, vi11 + 2, 0xe);
    ldq(20, vi11 + 1, 0xf);
    while (true) {
        VF(22)[0] = VF(22)[1] = VF(22)[2] = add(0.0f, 0.0f);
        VF(22)[3] = add(1.0f, 0.0f);
        ldq(28, vi01, 0xf);
        for (int c = 0; c < 3; c++) {
            VF(24)[c] = add(0.0f, 0.0f);
        }
        ldq(29, vi01 + 1, 0xf);
        for (int c = 0; c < 3; c++) {
            VF(25)[c] = itof(static_cast<int32_t>(vu.vf[23].u[c]), 1.0f);
        }
        ldq(30, vi01 + 2, 0xf);
        VF(21)[0] = itof(static_cast<int32_t>(vu.vf[21].u[0]), 1.0f / 4096.0f);
        ldq(31, vi01 + 3, 0xf);
        do { // each influence
            float a[4];
            for (int c = 0; c < 4; c++) {
                a[c] = mul(VF(28)[c], VF(20)[0]);
                a[c] = madd(a[c], VF(29)[c], VF(20)[1]);
                a[c] = madd(a[c], VF(30)[c], VF(20)[2]);
            }
            vi11 = static_cast<uint16_t>(vi11 + 3);
            vi05 = static_cast<uint16_t>(vi05 - 1);
            vi01 = ilw(vi11, 1);
            for (int c = 0; c < 4; c++) {
                VF(26)[c] = madd(a[c], VF(31)[c], 1.0f);
            }
            VF(27)[0] = VF(21)[0];
            for (int c = 0; c < 3; c++) {
                a[c] = mul(VF(28)[c], VF(25)[0]);
                a[c] = madd(a[c], VF(29)[c], VF(25)[1]);
                VF(19)[c] = madd(a[c], VF(30)[c], VF(25)[2]);
            }
            std::memcpy(acc, a, 16); // (xyz the normal's, w still the position's)
            ldq(21, vi11, 0x8);
            ldq(23, vi11 + 2, 0xe);
            ldq(20, vi11 + 1, 0xf);
            for (int c = 0; c < 3; c++) {
                VF(26)[c] = mul(VF(26)[c], VF(27)[0]);
            }
            ldq(28, vi01, 0xf);
            for (int c = 0; c < 3; c++) {
                acc[c] = add(VF(24)[c], 0.0f);
            }
            ldq(29, vi01 + 1, 0xf);
            for (int c = 0; c < 3; c++) {
                VF(25)[c] = itof(static_cast<int32_t>(vu.vf[23].u[c]), 1.0f);
            }
            ldq(30, vi01 + 2, 0xf);
            VF(21)[0] = itof(static_cast<int32_t>(vu.vf[21].u[0]), 1.0f / 4096.0f);
            ldq(31, vi01 + 3, 0xf);
            for (int c = 0; c < 3; c++) {
                VF(22)[c] = add(VF(22)[c], VF(26)[c]);
            }
            for (int c = 0; c < 3; c++) {
                VF(24)[c] = madd(acc[c], VF(19)[c], VF(27)[0]);
            }
            vu.i_reg = 64.0f;
        } while (vi05 != 0);
        // The previous vertex's normal finished (P), this one's length started.
        VF(30)[0] = vu.p;
        vi01 = ilw(vi11, 1);
        VF(29)[0] = add(0.0f, 1.0f);
        ldq(21, vi11, 0x8);
        for (int c = 0; c < 3; c++) {
            VF(28)[c] = mul(VF(24)[c], VF(24)[c]);
        }
        ldq(23, vi11 + 2, 0xe);
        for (int c = 0; c < 3; c++) {
            VF(17)[c] = mul(VF(18)[c], VF(30)[0]);
        }
        ldq(20, vi11 + 1, 0xf);
        vu.vf[17].u[3] = vu.vf[18].u[3];
        std::memcpy(VF(18), VF(24), 16);
        acc[0] = add(VF(28)[0], VF(28)[1]);
        ldq(24, vi11 + 2, 0x1);
        VF(28)[0] = madd(acc[0], VF(29)[0], VF(28)[2]);
        vi05 = ilw(vi11, 2);
        for (int c = 0; c < 3; c++) {
            VF(17)[c] = mul(VF(17)[c], vu.i_reg);
        }
        stq(22, vi04 + 2);
        vi03 = static_cast<uint16_t>(vi03 - 1);
        vi04 = static_cast<uint16_t>(vi04 + 3);
        vu.p = ersqrt(VF(28)[0]);
        stq(17, static_cast<uint16_t>(vi04 - 5));
        if (vi03 == 0) {
            break;
        }
    }
    VF(30)[0] = vu.p;
    for (int c = 0; c < 3; c++) {
        VF(18)[c] = mul(VF(18)[c], VF(30)[0]);
    }
    for (int c = 0; c < 3; c++) {
        VF(18)[c] = mul(VF(18)[c], vu.i_reg);
    }
    stq(18, static_cast<uint16_t>(vi04 - 2));
    // ---- pass 2 ----
    const uint16_t vi02 = static_cast<uint16_t>(top);
    uint16_t vi07 = vu.vi[7], vi08 = vu.vi[8], vi09 = vu.vi[9], vi06 = vu.vi[6], vi13 = vu.vi[13];
    ldq(24, vi02 + 2, 0xe);
    ldq(20, vi02 + 3, 0xf);
    uint16_t vi12 = ilw(vi02, 0);
    for (int k = 0; k < 4; k++) {
        ldq(1 + k, k, 0xf);
    }
    auto light_dir = [&]() { // VF24.xyz = the light directions times VF24
        float nv[3] = { VF(24)[0], VF(24)[1], VF(24)[2] };
        for (int c = 0; c < 3; c++) {
            acc[c] = mul(VF(5)[c], nv[0]);
            acc[c] = madd(acc[c], VF(6)[c], nv[1]);
            VF(24)[c] = madd(acc[c], VF(7)[c], nv[2]);
        }
    };
    auto pos_acc = [&]() { // ACC = VF01-VF03 times VF20 (MULAx, MADDAy, MADDAz)
        for (int c = 0; c < 4; c++) {
            acc[c] = mul(VF(1)[c], VF(20)[0]);
            acc[c] = madd(acc[c], VF(2)[c], VF(20)[1]);
            acc[c] = madd(acc[c], VF(3)[c], VF(20)[2]);
        }
    };
    auto color = [&]() { // VF26.xyz = the light colors times VF25 plus the ambient
        for (int c = 0; c < 3; c++) {
            acc[c] = mul(VF(9)[c], VF(25)[0]);
            acc[c] = madd(acc[c], VF(10)[c], VF(25)[1]);
            acc[c] = madd(acc[c], VF(11)[c], VF(25)[2]);
            VF(26)[c] = madd(acc[c], VF(12)[c], 1.0f);
        }
    };
    auto guard = [&]() -> uint16_t { // SUB.xyw VF31 = VF13 - VF22, then VF22 - VF14; FMAND x2
        uint16_t f = 0;
        static const int kField[3] = { 0, 1, 3 };
        static const uint16_t kBit[3] = { 0x80, 0x40, 0x10 };
        for (int i = 0; i < 3; i++) {
            int c = kField[i];
            if (sub_sign(VF(13)[c], VF(22)[c]) && sub_sign(VF(22)[c], VF(14)[c])) {
                f |= kBit[i];
            }
            VF(31)[c] = sub(VF(22)[c], VF(14)[c]);
        }
        return static_cast<uint16_t>(f & vi13);
    };
    auto ftoi4 = [&](int d, int s4) {
        for (int c = 0; c < 4; c++) {
            vu.vf[d].u[c] = static_cast<uint32_t>(ftoi(VF(s4)[c], 16.0f));
        }
    };
    auto ftoi0 = [&](int d) {
        for (int c = 0; c < 4; c++) {
            vu.vf[d].u[c] = static_cast<uint32_t>(ftoi(VF(d)[c], 1.0f));
        }
    };
    auto itof12_28 = [&]() {
        VF(28)[0] = itof(static_cast<int32_t>(vu.vf[28].u[0]), 1.0f / 4096.0f);
        VF(28)[1] = itof(static_cast<int32_t>(vu.vf[28].u[1]), 1.0f / 4096.0f);
    };
    light_dir();
    pos_acc();
    vi12 = static_cast<uint16_t>(((vi12 & 0x7fff) + vi10 - 1));
    for (int c = 0; c < 4; c++) {
        VF(25)[c] = vu_max(VF(24)[c], 0.0f);
    }
    uint16_t vi11b = static_cast<uint16_t>(vi02 + 1);
    ldq(26, 19, 0x8);
    if (vi12 == vi10) { // one vertex: sk01
        for (int c = 0; c < 4; c++) {
            VF(21)[c] = madd(acc[c], VF(4)[c], VF(20)[3]);
        }
        ldq(28, vi10, 0xf);
        vi10 = static_cast<uint16_t>(vi10 + 1);
        uint16_t vi05b = ilw(vi11b + 1, 3);
        vi11b = static_cast<uint16_t>(vi11b + 3);
        vi13 = 0xd0;
        vu.q = div(1.0f, VF(21)[3]);
        VF(26)[3] = mul(VF(16)[3], VF(26)[0]);
        std::memcpy(VF(22), VF(21), 16);
        color();
        for (int c = 0; c < 3; c++) {
            VF(22)[c] = mul(VF(22)[c], vu.q);
        }
        vi06 = static_cast<uint16_t>(vi05b - 0x7f31);
        for (int c = 0; c < 3; c++) {
            VF(29)[c] = mul(fval(vu.vf[28].u[c]), vu.q); // (unconverted ST)
        }
        for (int c = 0; c < 4; c++) {
            VF(27)[c] = vu_min(VF(26)[c], vu.i_reg);
        }
        ftoi4(23, 22);
        uint16_t f = guard();
        vi11b = static_cast<uint16_t>(vi11b + 3);
        stq(29, static_cast<uint16_t>(vi11b - 6));
        stq(27, static_cast<uint16_t>(vi11b - 5)); // (the color before its conversion)
        ftoi0(27);
        stq(23, static_cast<uint16_t>(vi11b - 4));
        vi01 = f;
        vi09 = static_cast<uint16_t>(vi08 & vi01);
        vi01 = static_cast<uint16_t>(vi06 - vi09);
        mem(static_cast<uint16_t>(vi11b - 4))[3] = vi01;
        vi05 = vi05b;
    }
    else {
        for (int c = 0; c < 4; c++) {
            VF(21)[c] = madd(acc[c], VF(4)[c], VF(20)[3]);
        }
        ldq(28, vi10, 0xf);
        vi10 = static_cast<uint16_t>(vi10 + 1);
        uint16_t vi05b = ilw(vi11b + 1, 3);
        vi11b = static_cast<uint16_t>(vi11b + 3);
        VF(26)[3] = mul(VF(16)[3], VF(26)[0]);
        vi13 = 0xd0;
        itof12_28();
        vu.q = div(1.0f, VF(21)[3]);
        ldq(24, vi11b + 1, 0xe);
        color();
        ldq(20, vi11b + 2, 0xf);
        std::memcpy(VF(22), VF(21), 16);
        light_dir();
        pos_acc();
        vi06 = static_cast<uint16_t>(vi05b - 0x7f31);
        vu.i_reg = 255.0f;
        for (int c = 0; c < 4; c++) {
            VF(25)[c] = vu_max(VF(24)[c], 0.0f);
        }
        for (int c = 0; c < 3; c++) {
            VF(22)[c] = mul(VF(22)[c], vu.q);
            VF(29)[c] = mul(VF(28)[c], vu.q);
        }
        bool more = vi12 != vi10;
        for (int c = 0; c < 4; c++) {
            VF(27)[c] = vu_min(VF(26)[c], 255.0f);
        }
        while (more) { // mc03b_loop
            for (int c = 0; c < 4; c++) {
                VF(21)[c] = madd(acc[c], VF(4)[c], VF(20)[3]);
            }
            ldq(28, vi10, 0xf);
            vi10 = static_cast<uint16_t>(vi10 + 1);
            ftoi4(23, 22);
            vi05b = ilw(vi11b + 1, 3);
            uint16_t f = guard();
            vi11b = static_cast<uint16_t>(vi11b + 3);
            itof12_28();
            vu.q = div(1.0f, VF(21)[3]);
            ftoi0(27);
            ldq(24, vi11b + 1, 0xe);
            vi01 = f;
            color();
            ldq(20, vi11b + 2, 0xf);
            std::memcpy(VF(22), VF(21), 16);
            vi09 = static_cast<uint16_t>(vi08 & vi01);
            vi08 = static_cast<uint16_t>(vi07 & vi01);
            vi07 = vi01;
            light_dir();
            vi01 = static_cast<uint16_t>(vi06 - vi09);
            vi06 = static_cast<uint16_t>(vi05b - 0x7f31);
            pos_acc();
            stq(23, static_cast<uint16_t>(vi11b - 4));
            for (int c = 0; c < 4; c++) {
                VF(25)[c] = vu_max(VF(24)[c], 0.0f);
            }
            stq(27, static_cast<uint16_t>(vi11b - 5));
            for (int c = 0; c < 3; c++) {
                VF(22)[c] = mul(VF(22)[c], vu.q);
            }
            stq(29, static_cast<uint16_t>(vi11b - 6));
            for (int c = 0; c < 3; c++) {
                VF(29)[c] = mul(VF(28)[c], vu.q);
            }
            more = vi12 != vi10;
            for (int c = 0; c < 4; c++) {
                VF(27)[c] = vu_min(VF(26)[c], 255.0f);
            }
            mem(static_cast<uint16_t>(vi11b - 4))[3] = vi01;
        }
        // sk02: the last vertex, and the one before it out.
        for (int c = 0; c < 4; c++) {
            VF(21)[c] = madd(acc[c], VF(4)[c], VF(20)[3]);
        }
        ldq(28, vi10, 0xf);
        vi10 = static_cast<uint16_t>(vi10 + 1);
        ftoi4(23, 22);
        vi05b = ilw(vi11b + 1, 3);
        uint16_t f = guard();
        vi11b = static_cast<uint16_t>(vi11b + 3);
        itof12_28();
        vu.q = div(1.0f, VF(21)[3]);
        ftoi0(27);
        vi01 = f;
        color();
        std::memcpy(VF(22), VF(21), 16);
        vi09 = static_cast<uint16_t>(vi08 & vi01);
        vi08 = static_cast<uint16_t>(vi07 & vi01);
        vi07 = vi01;
        for (int c = 0; c < 3; c++) {
            VF(22)[c] = mul(VF(22)[c], vu.q);
        }
        vi01 = static_cast<uint16_t>(vi06 - vi09);
        vi06 = static_cast<uint16_t>(vi05b - 0x7f31);
        stq(29, static_cast<uint16_t>(vi11b - 6));
        for (int c = 0; c < 3; c++) {
            VF(29)[c] = mul(VF(28)[c], vu.q);
        }
        stq(27, static_cast<uint16_t>(vi11b - 5));
        for (int c = 0; c < 4; c++) {
            VF(27)[c] = vu_min(VF(26)[c], 255.0f);
        }
        stq(23, static_cast<uint16_t>(vi11b - 4));
        ftoi4(23, 22);
        mem(static_cast<uint16_t>(vi11b - 4))[3] = vi01;
        f = guard();
        vi11b = static_cast<uint16_t>(vi11b + 3);
        ftoi0(27);
        stq(29, static_cast<uint16_t>(vi11b - 6));
        stq(23, static_cast<uint16_t>(vi11b - 4));
        vi01 = f;
        vi09 = static_cast<uint16_t>(vi08 & vi01);
        vi08 = static_cast<uint16_t>(vi07 & vi01);
        vi07 = vi01;
        vi01 = static_cast<uint16_t>(vi06 - vi09);
        stq(27, static_cast<uint16_t>(vi11b - 5));
        mem(static_cast<uint16_t>(vi11b - 4))[3] = vi01;
        vi05 = vi05b;
    }
    vu.vi[1] = vi01;
    vu.vi[2] = vi02;
    vu.vi[3] = vi03;
    vu.vi[4] = vi04;
    vu.vi[5] = vi05;
    vu.vi[6] = vi06;
    vu.vi[7] = vi07;
    vu.vi[8] = vi08;
    vu.vi[9] = vi09;
    vu.vi[10] = vi10;
    vu.vi[11] = vi11b;
    vu.vi[12] = vi12;
    vu.vi[13] = vi13;
    gs::gif_kick_path1(vu.data, vu.data_qwc, vi02 & (vu.data_qwc - 1));
    return true;
}

// ---- mc_SetMatrix and mc_DrawEff ----

constexpr uint32_t kSetMatrix = 0x0000;
constexpr uint32_t kDrawEff = 0x2ca8;

// mc_SetMatrix (the static models' matrix packet): local-screen into VF01-VF04, the light colors
// (w cleared, times 2) into VF09-VF12, the light directions into VF05-VF08 normalized per
// component, clipMin/clipMax, the fog row and the scissor vectors into VF13-VF15, VF30, VF31.
bool prog_set_matrix(uint32_t)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    for (int k = 0; k < 4; k++) {
        std::memcpy(VF(1 + k), vu_qw(8 + k), 16);
        std::memcpy(VF(9 + k), vu_qw(12 + k), 16);
        std::memcpy(VF(5 + k), vu_qw(16 + k), 16);
    }
    for (int r = 9; r <= 11; r++) {
        VF(r)[3] = sub(VF(r)[3], VF(r)[3]);
    }
    std::memcpy(VF(13), vu_qw(20), 16);
    std::memcpy(VF(14), vu_qw(21), 16);
    std::memcpy(VF(15), vu_qw(22), 16);
    std::memcpy(VF(30), vu_qw(23), 16);
    std::memcpy(VF(31), vu_qw(24), 16);
    float* acc = vu.acc.f;
    for (int c = 0; c < 3; c++) {
        acc[c] = mul(VF(5)[c], VF(5)[c]);
        acc[c] = madd(acc[c], VF(6)[c], VF(6)[c]);
        VF(17)[c] = madd(acc[c], VF(7)[c], VF(7)[c]);
    }
    vu.i_reg = 2.0f;
    for (int r = 9; r <= 11; r++) {
        for (int c = 0; c < 3; c++) {
            VF(r)[c] = mul(VF(r)[c], 2.0f);
        }
    }
    for (int c = 0; c < 3; c++) {
        vu.p = ersqrt(VF(17)[c]);
        VF(17)[c] = vu.p;
    }
    for (int r = 5; r <= 7; r++) {
        for (int c = 0; c < 3; c++) {
            VF(r)[c] = mul(VF(r)[c], VF(17)[c]);
        }
    }
    return true;
}

// mc_DrawEff, one effect sprite (libcc3d's ccEffPac0): its four corners (qw 36-39) through
// local-screen (qw 0-3) and divided by w; each wholly on the screen (0 < x, y < 4095) or the
// sprite isn't drawn; its UVs (from qw 32, as 12.4) and XYZ into the packet from qw 0x13, the fog
// (qw 5: min, max, fogB, fogA, of qw 3's w) into qw 18's w; the packet sent from qw 6.
bool prog_draw_eff(uint32_t)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    float* acc = vu.acc.f;
    auto ldq = [&](int r, uint32_t a) { std::memcpy(vu.vf[r].u, vu_qw(a), 16); };
    auto transform = [&](int d) { // VF(d) = VF01-VF04 times VF10
        float r[4];
        for (int c = 0; c < 4; c++) {
            acc[c] = mul(VF(1)[c], VF(10)[0]);
            acc[c] = madd(acc[c], VF(2)[c], VF(10)[1]);
            acc[c] = madd(acc[c], VF(3)[c], VF(10)[2]);
            r[c] = madd(acc[c], VF(4)[c], VF(10)[3]);
        }
        std::memcpy(VF(d), r, 16);
    };
    auto itof12_09 = [&]() {
        VF(9)[0] = itof(static_cast<int32_t>(vu.vf[9].u[0]), 1.0f / 4096.0f);
        VF(9)[1] = itof(static_cast<int32_t>(vu.vf[9].u[1]), 1.0f / 4096.0f);
    };
    auto ftoi4_14 = [&]() {
        for (int c = 0; c < 3; c++) {
            vu.vf[14].u[c] = static_cast<uint32_t>(ftoi(VF(13)[c], 16.0f));
        }
    };
    auto on_screen = [&]() -> uint16_t { // SUB.xy VF00, VF00, VF13; SUB.xy VF00, VF13, VF19; FMAND x2
        uint16_t f = 0;
        for (int c = 0; c < 2; c++) {
            if (sub_sign(0.0f, VF(13)[c]) && sub_sign(VF(13)[c], VF(19)[c])) {
                f |= c == 0 ? 0x80 : 0x40;
            }
        }
        return f;
    };
    auto mulq_13 = [&]() {
        for (int c = 0; c < 3; c++) {
            VF(13)[c] = mul(VF(12)[c], vu.q);
        }
    };
    ldq(20, 5);
    ldq(4, 3);
    ldq(10, 36);
    ldq(1, 0);
    acc[3] = mul(1.0f, VF(20)[2]);
    ldq(2, 1);
    VF(22)[3] = madd(acc[3], VF(20)[3], VF(4)[3]);
    ldq(3, 2);
    for (int c = 0; c < 4; c++) {
        VF(19)[c] = mul(c == 3 ? 1.0f : 0.0f, 0.0f);
    }
    uint16_t vi01 = 0xfff, vi03 = 0x25, vi04 = 0x13;
    const uint16_t vi02 = 6, vi06 = static_cast<uint16_t>(vi03 + 3);
    transform(11);
    vu.vf[19].u[0] = vu.vf[19].u[1] = vi01; // MFIR (sign-extended)
    VF(22)[3] = vu_min(VF(22)[3], VF(20)[1]);
    ldq(10, vi03++);
    vu.q = div(1.0f, VF(11)[3]);
    std::memcpy(VF(12), VF(11), 16);
    VF(19)[0] = itof(static_cast<int32_t>(vu.vf[19].u[0]), 1.0f);
    VF(19)[1] = itof(static_cast<int32_t>(vu.vf[19].u[1]), 1.0f);
    const uint16_t vi13 = 0xc0;
    VF(22)[3] = vu_max(VF(22)[3], VF(20)[0]);
    ldq(9, static_cast<uint16_t>(vi03 - 6));
    transform(11);
    mulq_13();
    itof12_09();
    vu.vf[22].u[3] = static_cast<uint32_t>(ftoi(VF(22)[3], 16.0f));
    auto finish = [&](bool kicked) {
        vu.vi[1] = vi01;
        vu.vi[2] = vi02;
        vu.vi[3] = vi03;
        vu.vi[4] = vi04;
        vu.vi[6] = vi06;
        vu.vi[13] = vi13;
        if (kicked) {
            gs::gif_kick_path1(vu.data, vu.data_qwc, vi02);
        }
        return true;
    };
    // mcde_lp00: each pass tests the vertex before, stores its UV and XYZ, and transforms the next.
    do {
        ldq(10, vi03++);
        uint16_t f = on_screen();
        vu.q = div(1.0f, VF(11)[3]);
        std::memcpy(VF(12), VF(11), 16);
        ftoi4_14();
        std::memcpy(vu_qw(vi04++), vu.vf[9].u, 8);
        ldq(9, static_cast<uint16_t>(vi03 - 6));
        vi01 = f & vi13;
        float a[4];
        for (int c = 0; c < 4; c++) {
            a[c] = mul(VF(1)[c], VF(10)[0]);
            a[c] = madd(a[c], VF(2)[c], VF(10)[1]);
            a[c] = madd(a[c], VF(3)[c], VF(10)[2]);
        }
        std::memcpy(acc, a, 16);
        bool abort = vi01 != vi13;
        mulq_13();
        vu_qw(vi04)[3] = 0;
        if (abort) {
            return finish(false);
        }
        for (int c = 0; c < 4; c++) {
            VF(11)[c] = madd(acc[c], VF(4)[c], VF(10)[3]);
        }
        bool more = vi06 != vi03;
        itof12_09();
        std::memcpy(vu_qw(vi04++), vu.vf[14].u, 12);
        if (!more) {
            break;
        }
    } while (true);
    // The third vertex (no next to transform), then the fourth.
    {
        ldq(10, vi03++);
        uint16_t f = on_screen();
        vu.q = div(1.0f, VF(11)[3]);
        std::memcpy(VF(12), VF(11), 16);
        ftoi4_14();
        std::memcpy(vu_qw(vi04++), vu.vf[9].u, 8);
        ldq(9, static_cast<uint16_t>(vi03 - 6));
        vi01 = f & vi13;
        bool abort = vi01 != vi13;
        mulq_13();
        vu_qw(vi04)[3] = 0;
        if (abort) {
            return finish(false);
        }
        itof12_09();
        std::memcpy(vu_qw(vi04++), vu.vf[14].u, 12);
    }
    {
        uint16_t f = on_screen();
        ftoi4_14();
        std::memcpy(vu_qw(vi04++), vu.vf[9].u, 8);
        vi01 = f & vi13;
        bool abort = vi01 != vi13;
        vu_qw(vi04)[3] = 0;
        if (abort) {
            return finish(false);
        }
        std::memcpy(vu_qw(vi04++), vu.vf[14].u, 12);
        vu_qw(18)[3] = vu.vf[22].u[3];
    }
    return finish(true);
}

// IMOQ_NATIVE_CHECK: a native program checked against the microcode from the same state (its
// packets, VU1 memory, the registers later programs read), then run for real.
struct ProgramCheck {
    uint32_t pc;
    ps2::vif::NativeProgram fn;
};
ProgramCheck g_checked[8];
int g_nchecked;

std::string compare_regs(const ps2::vu::Vu& a, const ps2::vu::Vu& b)
{
    std::string out;
    char buf[64];
    for (int r = 1; r < 32; r++) {
        if (std::memcmp(a.vf[r].u, b.vf[r].u, 16) != 0) {
            std::snprintf(buf, sizeof buf, " VF%02d", r);
            out += buf;
        }
    }
    for (int r = 1; r < 16; r++) {
        if (a.vi[r] != b.vi[r]) {
            std::snprintf(buf, sizeof buf, " VI%02d", r);
            out += buf;
        }
    }
    if (std::memcmp(a.acc.u, b.acc.u, 16) != 0) {
        out += " ACC";
    }
    if (fbits(a.q) != fbits(b.q)) {
        out += " Q";
    }
    if (fbits(a.i_reg) != fbits(b.i_reg)) {
        out += " I";
    }
    if (fbits(a.p) != fbits(b.p)) {
        out += " P";
    }
    return out;
}

bool checked_program(uint32_t pc)
{
    ps2::vif::NativeProgram fn = nullptr;
    for (int i = 0; i < g_nchecked; i++) {
        if (g_checked[i].pc == pc) {
            fn = g_checked[i].fn;
        }
    }
    static ps2::vu::Vu before, reference, native;
    static long runs, bad_packets, bad_memory;
    static long reg_diffs[64];
    before = ps2::vu::vu1();
    Collector ref, nat;
    gs::set_gif_sink(&ref);
    ps2::vu::run(ps2::vu::vu1(), pc);
    gs::set_gif_sink(nullptr);
    reference = ps2::vu::vu1();
    ps2::vu::vu1() = before;
    gs::set_gif_sink(&nat);
    bool ok = fn(pc);
    gs::set_gif_sink(nullptr);
    native = ps2::vu::vu1();
    ps2::vu::vu1() = before;
    if (!ok) {
        return false; // the microcode runs
    }
    runs++;
    std::string diff = compare_kicks(ref.kicks, nat.kicks);
    if (!diff.empty() && bad_packets++ < 20) {
        ps2_log("[native] program %#x run %ld: packets differ: %s", pc, runs, diff.c_str());
    }
    int qws = 0, first_qw = -1;
    for (uint32_t a = 0; a < reference.data_qwc; a++) {
        if (std::memcmp(reference.data + a * 16, native.data + a * 16, 16) != 0) {
            first_qw = first_qw < 0 ? static_cast<int>(a) : first_qw;
            qws++;
        }
    }
    if (qws && bad_memory++ < 20) {
        const uint32_t* r = reinterpret_cast<const uint32_t*>(reference.data + first_qw * 16);
        const uint32_t* n = reinterpret_cast<const uint32_t*>(native.data + first_qw * 16);
        const uint32_t* b = reinterpret_cast<const uint32_t*>(before.data + first_qw * 16);
        ps2_log("[native] program %#x run %ld: VU1 memory differs in %d quadwords from %#x (TOP %#x): %08x %08x %08x %08x vs %08x %08x %08x %08x (was %08x %08x %08x %08x)", pc,
            runs, qws, first_qw, before.top, r[0], r[1], r[2], r[3], n[0], n[1], n[2], n[3], b[0], b[1], b[2], b[3]);
    }
    std::string regs = compare_regs(reference, native);
    if (!regs.empty()) {
        static int logged;
        if (logged++ < 20) {
            ps2_log("[native] program %#x run %ld: registers differ:%s", pc, runs, regs.c_str());
            for (int r = 1; r < 32; r++) {
                if (std::memcmp(reference.vf[r].u, native.vf[r].u, 16) != 0) {
                    const uint32_t* x = reference.vf[r].u;
                    const uint32_t* y = native.vf[r].u;
                    ps2_log("[native]   VF%02d %08x %08x %08x %08x vs %08x %08x %08x %08x", r, x[0], x[1], x[2], x[3], y[0], y[1], y[2], y[3]);
                }
            }
        }
    }
    if (runs % 20000 == 0) {
        ps2_log("[native] checked %ld program runs: %ld packet differences, %ld memory differences", runs, bad_packets, bad_memory);
    }
    (void)reg_diffs;
    return fn(pc); // for real
}

void register_program(uint32_t pc, ps2::vif::NativeProgram fn)
{
    if (checking()) {
        g_checked[g_nchecked++] = ProgramCheck { pc, fn };
        ps2::vif::set_native_program(pc, checked_program);
    }
    else {
        ps2::vif::set_native_program(pc, fn);
    }
}

struct RegisterPrograms {
    RegisterPrograms()
    {
        const char* e = std::getenv("IMOQ_NATIVE_RENDER");
        if (e && *e == '0') {
            return;
        }
        register_program(kSetMatrix, prog_set_matrix);
        register_program(kDrawEff, prog_draw_eff);
        register_program(kMc03SetParam, prog_set_param);
        register_program(kMc03mDraw0, prog_mc03m);
        register_program(kMc03mDraw1, prog_mc03m);
        register_program(kMc03bDraw0, prog_mc03b);
        register_program(kMc03bDraw1, prog_mc03b);
    }
} g_register_programs;

} // namespace

extern "C" int PC_NativeRender(void)
{
    static const int on = [] {
        const char* e = std::getenv("IMOQ_NATIVE_RENDER");
        return e && *e == '0' ? 0 : 1;
    }();
    return on;
}

// A static mesh (pc_render.h): mc_SetObjParam, then per batch of 48 vertices the unpacks and
// mc01_Start00/01 with mc_DrawTriFast (wholly inside) or mc_DrawTriSFast (clipped).
extern "C" void PC_RenderStaticMesh(void* p)
{
    const MeshInputs in(*static_cast<const PcStaticMesh*>(p));
    bool native = native_supported(in.m);
    if (native && checking()) {
        // Both ways from the same state; the GS gets the native packets.
        static ps2::vu::Vu before;
        ps2::vif::Vif1Saved vif_before;
        before = ps2::vu::vu1();
        ps2::vif::vif1_save(vif_before);
        check_mesh(in);
        ps2::vu::vu1() = before;
        ps2::vif::vif1_restore(vif_before);
    }
    draw_mesh(in, native);
}
