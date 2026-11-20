// The render-command layer's executors (port/include/pc_render.h): each does what the VIF
// packets and VU1 microcode it replaces did, on the same float rules (the interpreter's: operands
// and results clamped as the VU does, Q and register reads in program order), and hands the GS
// the same packets. docs/modernization.md, milestone 5, stage 1.
#include "pc_render.h"

#include "ps2/gs.h"
#include "ps2/ps2_log.h"
#include "ps2/vif.h"
#include "ps2/vu.h"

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
