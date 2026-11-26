// The render-command layer's executors (port/include/pc_render.h): each does what the VIF
// packets and VU1 microcode it replaces did, on the same float rules (the interpreter's: operands
// and results clamped as the VU does, Q and register reads in program order), and hands the GS
// the same packets. docs/modernization.md, milestone 5, stage 1.
#include "pc_render.h"

#include "ps2/clock.h"
#include "ps2/gs.h"
#include "render/scene_capture.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/vif.h"
#include "ps2/vu.h"

#include <atomic>
#include <cfloat>
#include <chrono>
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <string>
#include <set>
#include <map>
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

// ---- Render records drawn directly (gs::draw_strip) ----
// A program's GIF packet, built in VU1 memory as the microcode builds it, read back into strips
// for the GPU renderer rather than kicked: PACKED tags of FOG, ST, RGBAQ and XYZ2/3 (PRIM from a
// tag's PRE or an A+D write between strips); anything else is kicked as it is. Positions come in
// full precision where the program noted them (side_xyz), else from the packet's fixed point.
float g_side[1024][3];
uint32_t g_side_stamp[1024];
uint32_t g_side_now = 1;
uint64_t g_side_used, g_side_missed; // vertices drawn directly with positions in full precision, without

// The full-precision position (in 1/16 pixel, Z units) of the XYZ quadword at q (in VU1 memory).
void side_xyz(const uint32_t* q, float x, float y, float z)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    size_t i = static_cast<size_t>(reinterpret_cast<const uint8_t*>(q) - vu.data) / 16 & 1023;
    g_side[i][0] = x;
    g_side[i][1] = y;
    g_side[i][2] = z;
    g_side_stamp[i] = g_side_now;
}

// Milestone 4's interpolated frames: a static mesh drawn again at the matrix between two frames,
// its strips captured here instead of sent (and nothing else sent: no material packet, no kick).
thread_local std::vector<gs::AltStrip>* t_cap = nullptr;
thread_local std::vector<gs::DirectVertex>* t_cap_v = nullptr;
thread_local bool t_cap_failed = false;
// Observing: strips sent are copied here too (a lit mesh's colours, for interpolated frames).
thread_local std::vector<gs::AltStrip>* t_obs = nullptr;
thread_local std::vector<gs::DirectVertex>* t_obs_v = nullptr;

void emit_strip(int64_t prim, const gs::DirectVertex* v, size_t n)
{
    if (t_obs) {
        t_obs->push_back({ prim, static_cast<uint32_t>(t_obs_v->size()), static_cast<uint32_t>(n) });
        t_obs_v->insert(t_obs_v->end(), v, v + n);
    }
    if (t_cap) {
        t_cap->push_back({ prim, static_cast<uint32_t>(t_cap_v->size()), static_cast<uint32_t>(n) });
        t_cap_v->insert(t_cap_v->end(), v, v + n);
        return;
    }
    gs::draw_strip(prim, v, n);
}

// XGKICK at addr: drawn directly when the GPU renderer draws alone, else the packet.
// IMOQ_KICK_WHY (debugging): why a packet couldn't be drawn directly (so it went to the GS as a
// packet, which --interp's frames between replay as they were): a register (low byte) or a GIF tag
// mode (FLG << 8: REGLIST, IMAGE), each logged the first few times.
void why_fail(int what)
{
    static const bool on = std::getenv("IMOQ_KICK_WHY") != nullptr;
    static std::map<int, uint64_t> seen;
    if (!on) {
        return;
    }
    uint64_t n = ++seen[what];
    if (n <= 3 || n % 1000 == 0) {
        ps2_log("[native] a packet not drawn directly: %s %d (%llu times)", what >= 0x100 ? "GIF tag mode" : "register", what >= 0x100 ? what >> 8 : what, (unsigned long long)n);
    }
}

void kick(uint32_t addr)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    struct Seg {
        int64_t prim;
        size_t first;
    };
    thread_local std::vector<gs::DirectVertex> verts;
    thread_local std::vector<Seg> segs;
    bool ok = gs::direct_draws();
    if (ok) {
        verts.clear();
        segs.clear();
        segs.push_back({ -1, 0 });
        const uint32_t mask = vu.data_qwc - 1;
        uint32_t a = addr & mask;
        gs::DirectVertex cur {};
        float st_q = 1.0f;
        for (int tags = 0; ok && tags < 64; tags++) {
            const uint32_t* t = vu_qw(a);
            uint32_t nloop = t[0] & 0x7fff;
            bool eop = (t[0] >> 15) & 1;
            uint32_t flg = (t[1] >> 26) & 3, nreg = (t[1] >> 28) & 0xf;
            uint64_t regs = t[2] | static_cast<uint64_t>(t[3]) << 32;
            if (nreg == 0) {
                nreg = 16;
            }
            if (flg != 0) {
                ok = false;
                why_fail(static_cast<int>(flg) << 8);
                break;
            }
            if ((t[1] >> 14) & 1) { // PRE: PRIM
                segs.push_back({ static_cast<int64_t>((t[1] >> 15) & 0x7ff), verts.size() });
            }
            a = (a + 1) & mask;
            for (uint32_t l = 0; ok && l < nloop; l++) {
                for (uint32_t r = 0; r < nreg; r++, a = (a + 1) & mask) {
                    const uint32_t* q = vu_qw(a);
                    switch ((regs >> (4 * r)) & 0xf) {
                    case 0x1: // RGBAQ (Q from the packed ST before it)
                        cur.r = static_cast<uint8_t>(q[0]);
                        cur.g = static_cast<uint8_t>(q[1]);
                        cur.b = static_cast<uint8_t>(q[2]);
                        cur.a = static_cast<uint8_t>(q[3]);
                        cur.q = st_q;
                        cur.given |= 2;
                        break;
                    case 0x2: // ST
                        cur.s = fval(q[0]);
                        cur.t = fval(q[1]);
                        st_q = fval(q[2]);
                        cur.given |= 4;
                        break;
                    case 0xA: // FOG
                        cur.f = static_cast<uint8_t>(q[3] >> 4);
                        cur.given |= 1;
                        break;
                    case 0x5: // XYZ2 (ADC: XYZ3)
                    case 0xD: { // XYZ3
                        size_t i = a & 1023;
                        // (noted for this packet, and what the packet holds is its conversion:
                        // nothing wrote another position there since)
                        if (g_side_stamp[i] == g_side_now && static_cast<uint32_t>(ftoi(g_side[i][0], 1.0f)) == q[0] &&
                            static_cast<uint32_t>(ftoi(g_side[i][1], 1.0f)) == q[1] && static_cast<uint32_t>(ftoi(g_side[i][2], 1.0f)) == q[2]) {
                            g_side_used++;
                            cur.x = g_side[i][0];
                            cur.y = g_side[i][1];
                            cur.z = g_side[i][2];
                        }
                        else {
                            g_side_missed++;
                            cur.x = static_cast<float>(q[0] & 0xffff);
                            cur.y = static_cast<float>(q[1] & 0xffff);
                            cur.z = static_cast<float>(q[2]);
                        }
                        cur.adc = ((regs >> (4 * r)) & 0xf) == 0xD || ((q[3] >> 15) & 1);
                        verts.push_back(cur);
                        break;
                    }
                    case 0xE: // A+D: PRIM only
                        if ((q[2] & 0xff) == 0x00) {
                            segs.push_back({ static_cast<int64_t>(q[0] & 0x7ff), verts.size() });
                        }
                        else {
                            ok = false;
                        }
                        break;
                    case 0xF: // NOP
                        break;
                    default:
                        ok = false;
                        why_fail(static_cast<int>((regs >> (4 * r)) & 0xf));
                        break;
                    }
                    if (!ok) {
                        break;
                    }
                }
            }
            if (eop) {
                break;
            }
        }
    }
    g_side_now++;
    static const bool side_stats = std::getenv("IMOQ_SIDE_STATS") != nullptr;
    static uint64_t next_report = 1000000;
    if (side_stats && g_side_used + g_side_missed >= next_report) {
        next_report += 1000000;
        ps2_log("[native] kicked vertices drawn directly: %llu in full precision, %llu from the packet's fixed point", static_cast<unsigned long long>(g_side_used),
            static_cast<unsigned long long>(g_side_missed));
    }
    if (!ok) {
        if (t_cap) {
            t_cap_failed = true; // (a packet the GS has to parse: no strips between for this record)
            return;
        }
        gs::gif_kick_path1(vu.data, vu.data_qwc, addr & (vu.data_qwc - 1));
        return;
    }
    for (size_t k = 0; k < segs.size(); k++) {
        size_t end = k + 1 < segs.size() ? segs[k + 1].first : verts.size();
        if (segs[k].prim >= 0 || end > segs[k].first) {
            emit_strip(segs[k].prim, verts.data() + segs[k].first, end - segs[k].first);
        }
    }
}

// The material packet: its GS registers (DIRECT) and VU1 qw 8-9.
void send_material(const MeshInputs& in)
{
    alignas(16) uint64_t gif[9][2];
    gif[0][0] = 8 | 0x8000 | (1ull << 60);
    gif[0][1] = 0xE;
    std::memcpy(&gif[1][0], in.m.gsRegs, sizeof in.m.gsRegs);
    if (!t_cap) {
        gs::gif_path(2, gif, 9);
    }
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
    // Drawn directly (gs::direct_draws): the same vertices, positions before FTOI4.
    const bool direct = gs::direct_draws();
    thread_local std::vector<gs::DirectVertex> dv;
    dv.resize(direct ? n : 0);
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
        if (direct) {
            gs::DirectVertex& d = dv[j];
            d.x = mul(pos[0], q) * 16.0f;
            d.y = mul(pos[1], q) * 16.0f;
            d.z = mul(pos[2], q) * 16.0f;
            d.s = fval(o_st[0]);
            d.t = fval(o_st[1]);
            d.q = fval(o_st[2]);
            d.r = static_cast<uint8_t>(o_col[0]);
            d.g = static_cast<uint8_t>(o_col[1]);
            d.b = static_cast<uint8_t>(o_col[2]);
            d.a = static_cast<uint8_t>(o_col[3]);
            d.f = static_cast<uint8_t>(o_fog[3] >> 4);
            d.adc = static_cast<uint8_t>((o_xyz[3] >> 15) & 1);
            d.given = 7;
        }
    }
    if (direct) {
        int64_t prim = (tag[1] >> 14) & 1 ? static_cast<int64_t>((tag[1] >> 15) & 0x7ff) : -1; // (PRE: the first batch)
        emit_strip(prim, dv.data(), n);
        return;
    }
    ps2::vu::Vu& vu = ps2::vu::vu1();
    kick(out & (vu.data_qwc - 1));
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
        kick(129);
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
            side_xyz(o_xyz, p[0] * 16.0f, p[1] * 16.0f, p[2] * 16.0f);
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
        kick(0xc3);
    }
    // Done: the empty packet, then the last two strip vertices again, ADC set, with PRIM.
    kick(129);
    uint32_t at = (vi04 - 9) & 0xffff;
    uint32_t* t2 = vu_qw(at);
    std::memcpy(&t2[2], &vf08[2], 8);
    std::memcpy(&t2[1], &vf17[1], 4);
    t2[0] = 0x8002;
    vu_qw(at + 4)[3] = 0x8002;
    vu_qw(at + 8)[3] = 0x8002;
    kick(at & (vu.data_qwc - 1));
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
        side_xyz(o_xyz, sp[0] * 16.0f, sp[1] * 16.0f, sp[2] * 16.0f);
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
    kick(vi05 & (vu.data_qwc - 1));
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
        side_xyz(o_xyz, sp[0] * 16.0f, sp[1] * 16.0f, sp[2] * 16.0f);
        for (int c = 0; c < 4; c++) {
            o_col[c] = static_cast<uint32_t>(ftoi(col[c], 1.0f));
        }
    }
    kick(out & (vu.data_qwc - 1));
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

void skin_set_param(); // (interpolated frames for skinned models, below)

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
    skin_set_param();
    return true;
}

// ---- Interpolated frames for skinned models (milestone 4) ----
//
// A skinned model's packet starts with mc03_SetParam (its local-screen matrix, its bone count);
// each block after it is a strip. Per block the vertices' positions in clip space are kept (local-
// screen times the bone, or times the blended position, times the vertex: what the program divides
// by w); a model pairs with the frame before's that has the same bone count and the same first
// block (vertex count, texture coordinates), its origin nearest on the screen, and then block k with
// block k. A paired block that moved is handed to the GS with both frames' positions
// (gs::draw_smesh), its own strips tagged: the frames between blend the positions in clip space and
// clip at the near plane, as a static mesh's matrices are blended. Colours are this frame's.
struct SkinBlock {
    uint32_t n;
    uint64_t key;
    std::vector<float> clip; // 4 per vertex
};
struct SkinRec {
    uint32_t obj;
    float cx, cy;
    bool centred;
    bool used = false;
    std::vector<SkinBlock> blocks;
};
std::vector<SkinRec> g_skin_prev, g_skin_cur;
uint32_t g_skin_frame = 0;
int g_skin_partner = -1;   // the current model's partner in g_skin_prev (-1: none, or not looked for)
bool g_skin_looked = false;

struct SkinCapture {
    bool on = false;
    uint32_t n = 0;
    uint64_t key = 0;
    int64_t prim = -1;
    std::vector<float> clip;
    std::vector<float> st; // s, t, qb per vertex
};
SkinCapture g_skc;
const char* g_skc_prog = "";

uint32_t render_frame_count(); // (PC_RenderFrame's count, below)

bool skin_interp()
{
    static const bool off = [] {
        const char* e = std::getenv("IMOQ_SKIN_INTERP");
        return e && *e == '0';
    }(); // (IMOQ_SKIN_INTERP=0: skinned models blend in screen space, as before)
    return !off && gs::interp_records() && gs::direct_draws();
}

void skin_set_param()
{
    if (!skin_interp()) {
        g_skin_cur.clear();
        return;
    }
    uint32_t f = render_frame_count();
    if (f != g_skin_frame) {
        g_skin_frame = f;
        g_skin_prev.swap(g_skin_cur);
        g_skin_cur.clear();
    }
    SkinRec r;
    std::memcpy(&r.obj, &vu_qw(19)[2], 4);
    float m3[4];
    std::memcpy(m3, vu_qw(3), 16);
    r.centred = m3[3] > 1e-6f;
    r.cx = r.centred ? m3[0] / m3[3] : 0.0f;
    r.cy = r.centred ? m3[1] / m3[3] : 0.0f;
    g_skin_cur.push_back(std::move(r));
    g_skin_partner = -1;
    g_skin_looked = false;
}

// Before a block's program draws: its vertices' clip-space positions (the matrix VF01-VF04 as the
// program has it, `pos(k)` the vertex's position) and texture coordinates.
template <typename Pos, typename St>
void skin_begin(uint32_t top, uint32_t n, const float (*matrix)[4], Pos pos, St st)
{
    g_skc.on = false;
    if (g_skin_cur.empty() || n < 3 || !skin_interp()) {
        return;
    }
    g_skc.on = true;
    g_skc.n = n;
    const uint32_t* tag = vu_qw(top);
    g_skc.prim = (tag[1] >> 14) & 1 ? static_cast<int64_t>((tag[1] >> 15) & 0x7ff) : -1;
    if (std::getenv("IMOQ_SKIN_CHECK")) {
        static uint64_t with_pre, without;
        (g_skc.prim >= 0 ? with_pre : without)++;
        if ((with_pre + without) % 5000 == 0) {
            ps2_log("[native] skinned blocks: %llu set PRIM (PRE), %llu continue the strip before", (unsigned long long)with_pre, (unsigned long long)without);
        }
    }
    g_skc.clip.resize(n * 4);
    g_skc.st.resize(n * 3);
    uint64_t key = 1469598103934665603ull ^ n;
    float m[4][4];
    std::memcpy(m, matrix, sizeof m);
    for (uint32_t k = 0; k < n; k++) {
        float p[3];
        pos(k, p);
        for (int c = 0; c < 4; c++) {
            g_skc.clip[k * 4 + c] = m[0][c] * p[0] + m[1][c] * p[1] + m[2][c] * p[2] + m[3][c];
        }
        float* o = &g_skc.st[k * 3];
        uint32_t raw[2];
        st(k, o, raw);
        key = (key ^ raw[0]) * 1099511628211ull;
        key = (key ^ raw[1]) * 1099511628211ull;
    }
    g_skc.key = key;
}

// Where a block's packet keeps each vertex's colour and position: its GIF tag's registers (the
// skinning programs differ: ST, RGBAQ, XYZ in three, or with FOG in four), as kick() reads them.
struct SkinLayout {
    uint32_t step = 3, col = 1, xyz = 2;
    bool xyz3 = false; // the position goes to XYZ3: no drawing kick (ADC) from it, whatever its bit
};
SkinLayout skin_layout(uint32_t top)
{
    SkinLayout l;
    const uint32_t* t = vu_qw(top);
    uint32_t nreg = (t[1] >> 28) & 0xf;
    uint64_t regs = t[2] | static_cast<uint64_t>(t[3]) << 32;
    static const bool log_layouts = std::getenv("IMOQ_SKIN_CHECK") != nullptr;
    if (log_layouts) {
        static std::map<uint64_t, int> seen;
        uint64_t key = (regs & ((nreg ? 1ull << (4 * nreg) : 0ull) - 1)) | static_cast<uint64_t>(nreg) << 60;
        if (seen[key]++ == 0) {
            ps2_log("[native] skinned packet layout: %u registers %llx (prog %s)", nreg ? nreg : 16, (unsigned long long)(regs & ((nreg ? 1ull << (4 * nreg) : 0ull) - 1)), g_skc_prog);
        }
    }
    l.step = nreg ? nreg : 16;
    bool col = false, xyz = false;
    for (uint32_t r = 0; r < l.step; r++) {
        uint32_t reg = (regs >> (4 * r)) & 0xf;
        if (reg == 0x1 && !col) {
            l.col = r;
            col = true;
        }
        else if ((reg == 0x5 || reg == 0xD) && !xyz) {
            l.xyz = r;
            l.xyz3 = reg == 0xD;
            xyz = true;
        }
    }
    if (!col || !xyz) {
        return SkinLayout {}; // (not a layout seen: the three-register one)
    }
    return l;
}

// The block's strip sent (tagged), then, with a partner block that moved, its frames between.
void skin_kick(uint32_t addr, uint32_t top)
{
    static uint32_t tag = 0x80000000u; // (apart from the static meshes' tags)
    if (!g_skc.on) {
        kick(addr);
        return;
    }
    g_skc.on = false;
    uint32_t my_tag = ++tag;
    gs::set_strip_tag(my_tag);
    kick(addr);
    gs::set_strip_tag(0);
    static const bool check = std::getenv("IMOQ_SKIN_CHECK") != nullptr;
    if (check) {
        // Debugging: the captured positions against what the program wrote (window coordinates x16).
        int bad = 0;
        float worst = 0;
        double z_worst = 0, z_at[2] = {};
        float st_worst = 0, st_at[4] = {};
        for (uint32_t k = 0; k < g_skc.n; k++) {
            const float* c = &g_skc.clip[k * 4];
            const SkinLayout lay = skin_layout(top);
            const int32_t* xyz = reinterpret_cast<const int32_t*>(vu_qw(top + 1 + k * lay.step + lay.xyz));
            if (c[3] <= 1e-6f) {
                continue;
            }
            float dx = c[0] / c[3] * 16.0f - static_cast<float>(xyz[0]);
            float dy = c[1] / c[3] * 16.0f - static_cast<float>(xyz[1]);
            float d = std::sqrt(dx * dx + dy * dy) / 16.0f;
            worst = std::max(worst, d);
            bad += d > 1.0f;
            // Z too (what the frames between draw with: Z/W x16, as X and Y), relative.
            // ST: what the frames between draw with (the capture's s, t over W) against the packet's.
            {
                const uint32_t* tq = reinterpret_cast<const uint32_t*>(vu_qw(top + 1 + k * lay.step + 0)); // (ST first, in every layout seen)
                float ps = fval(tq[0]), pt = fval(tq[1]), pq = fval(tq[2]);
                const float* stc = &g_skc.st[k * 3];
                float qc = 1.0f / c[3];
                float cs = stc[0] * qc, ct = stc[1] * qc, cq = stc[2] * qc;
                // compared as the texel coordinates (S/Q, T/Q)
                if (pq != 0.0f && cq != 0.0f) {
                    float ds = std::fabs(ps / pq - cs / cq), dt = std::fabs(pt / pq - ct / cq);
                    if (ds + dt > st_worst) {
                        st_worst = ds + dt;
                        st_at[0] = ps / pq;
                        st_at[1] = pt / pq;
                        st_at[2] = cs / cq;
                        st_at[3] = ct / cq;
                    }
                }
            }
            double zw = static_cast<double>(static_cast<uint32_t>(xyz[2]));
            double zc = static_cast<double>(c[2] / c[3] * 16.0f);
            double rel = std::fabs(zc - zw); // (absolute: surfaces close together need it exact)
            if (rel > z_worst) {
                z_worst = rel;
                z_at[0] = zc;
                z_at[1] = zw;
            }
        }
        static int logged;
        static int st_logged;
        if (st_worst > 0.01f && st_logged < 20) {
            st_logged++;
            ps2_log("[native] skin check: block of %u vertices (prog %s), texture coordinates off by %.3f (the packet's %.4f,%.4f, the capture's %.4f,%.4f)", g_skc.n, g_skc_prog,
                st_worst, st_at[0], st_at[1], st_at[2], st_at[3]);
        }
        if ((bad || z_worst > 64.0) && logged < 40) {
            logged++;
            ps2_log("[native] skin check: block of %u vertices (prog %s), %d off by over a pixel, worst %.1f px; Z worst off by %.0f (%.0f against the program's %.0f)", g_skc.n,
                g_skc_prog, bad, worst, z_worst, z_at[0], z_at[1]);
        }
    }
    SkinRec& cur = g_skin_cur.back();
    const size_t bi = cur.blocks.size();
    if (bi == 0 && !g_skin_looked) {
        g_skin_looked = true;
        float best_d = 128.0f * 128.0f;
        for (size_t i = 0; i < g_skin_prev.size(); i++) {
            const SkinRec& r = g_skin_prev[i];
            if (r.used || r.obj != cur.obj || r.blocks.empty() || r.blocks[0].n != g_skc.n || r.blocks[0].key != g_skc.key
                || !r.centred || !cur.centred) {
                continue;
            }
            float d = (r.cx - cur.cx) * (r.cx - cur.cx) + (r.cy - cur.cy) * (r.cy - cur.cy);
            if (d <= best_d) {
                best_d = d;
                g_skin_partner = static_cast<int>(i);
            }
        }
        if (g_skin_partner >= 0) {
            g_skin_prev[g_skin_partner].used = true;
        }
    }
    cur.blocks.push_back({ g_skc.n, g_skc.key, g_skc.clip });
    static uint64_t why[4]; // sent, no partner, no matching block, still
    static const bool why_log = std::getenv("IMOQ_HMESH_WHY") != nullptr;
    auto note = [&](int k) {
        why[k]++;
        if (why_log && (why[0] + why[1] + why[2] + why[3]) % 20000 == 0) {
            ps2_log("[native] skinned blocks for frames between: %llu sent, %llu no partner, %llu no matching block, %llu still",
                (unsigned long long)why[0], (unsigned long long)why[1], (unsigned long long)why[2], (unsigned long long)why[3]);
        }
    };
    if (g_skin_partner < 0) {
        note(1);
        return;
    }
    const SkinRec& prev = g_skin_prev[g_skin_partner];
    if (bi >= prev.blocks.size() || prev.blocks[bi].n != g_skc.n || prev.blocks[bi].key != g_skc.key) {
        note(2);
        return;
    }
    const std::vector<float>& pc = prev.blocks[bi].clip;
    if (std::memcmp(pc.data(), g_skc.clip.data(), pc.size() * 4) == 0) {
        note(3);
        return; // (still: between, it's drawn as it is)
    }
    note(0);
    if (why_log) {
        float worst = 0;
        for (uint32_t k = 0; k < g_skc.n; k++) {
            const float* a = &pc[k * 4];
            const float* b = &g_skc.clip[k * 4];
            if (a[3] > 1e-3f && b[3] > 1e-3f) {
                float dx = a[0] / a[3] - b[0] / b[3], dy = a[1] / a[3] - b[1] / b[3];
                worst = std::max(worst, dx * dx + dy * dy);
            }
        }
        if (worst > 48.0f * 48.0f) {
            ps2_log("[native] skinned block jumps %.0f px: frame %u, model %zu (bones %u) block %zu of %zu, %u vertices, partner model %d of %zu",
                std::sqrt(worst), g_skin_frame, g_skin_cur.size() - 1, cur.obj, bi, prev.blocks.size(), g_skc.n, g_skin_partner, g_skin_prev.size());
        }
    }
    static std::vector<gs::SMeshVertex> sv;
    sv.resize(g_skc.n);
    const SkinLayout lay = skin_layout(top);
    for (uint32_t k = 0; k < g_skc.n; k++) {
        gs::SMeshVertex& o = sv[k];
        std::memcpy(o.prev, &pc[k * 4], 16);
        std::memcpy(o.cur, &g_skc.clip[k * 4], 16);
        o.s = g_skc.st[k * 3];
        o.t = g_skc.st[k * 3 + 1];
        o.qb = g_skc.st[k * 3 + 2];
        const uint32_t* col = vu_qw(top + 1 + k * lay.step + lay.col); // (the program's output, as its tag lays it out)
        const uint32_t* xyz = vu_qw(top + 1 + k * lay.step + lay.xyz);
        // (the low byte of each, as the GS takes packed RGBAQ and kick() reads it: a value past 255,
        // which the lighting can leave, isn't clamped)
        o.r = static_cast<uint8_t>(col[0]);
        o.g = static_cast<uint8_t>(col[1]);
        o.b = static_cast<uint8_t>(col[2]);
        o.a = static_cast<uint8_t>(col[3]);
        o.adc = static_cast<uint8_t>(lay.xyz3 || ((xyz[3] >> 15) & 1)); // (culled faces: kicked without drawing)
    }
    gs::HMeshHead head {};
    head.prim = g_skc.prim;
    head.n = g_skc.n;
    gs::draw_smesh(my_tag, head, sv.data());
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
    float ls_bone[4][4]; // (VF01-VF04: local-screen times the bone, as Draw0 left them)
    for (int r = 0; r < 4; r++) {
        std::memcpy(ls_bone[r], VF(1 + r), 16);
    }
    g_skc_prog = pc == kMc03mDraw0 ? "mc03m0" : "mc03m1";
    skin_begin(top, n, ls_bone,
        [&](uint32_t k, float* p) { std::memcpy(p, vu_qw(top + 1 + k * 3), 12); },
        [&](uint32_t k, float* o, uint32_t* raw) {
            const uint32_t* q = vu_qw(top + 1 + k * 3 + 2);
            raw[0] = q[0];
            raw[1] = q[1];
            o[0] = itof(static_cast<int32_t>(q[0]), 1.0f / 4096.0f);
            o[1] = itof(static_cast<int32_t>(q[1]), 1.0f / 4096.0f);
            o[2] = fval(q[2]);
        });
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
        side_xyz(o_xyz, sp[0] * 16.0f, sp[1] * 16.0f, sp[2] * 16.0f);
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
    skin_kick(top & (vu.data_qwc - 1), top);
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
    float pos23[3] = {}; // VF23's position before its FTOI4 (for the GPU renderer: side_xyz)
    auto stq = [&](int r, uint32_t a) {
        std::memcpy(mem(a), vu.vf[r].u, 16);
        if (r == 23) {
            side_xyz(mem(a), pos23[0] * 16.0f, pos23[1] * 16.0f, pos23[2] * 16.0f);
        }
    };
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
    {
        // (pass 1 left each vertex's blended position in its third quadword; its ST is in the table)
        const uint32_t st_at = static_cast<uint16_t>(ilw(top, 3) + top);
        float ls[4][4]; // (pass 2 projects with local-screen, qw 0-3)
        for (int r = 0; r < 4; r++) {
            std::memcpy(ls[r], vu_qw(r), 16);
        }
        g_skc_prog = pc == kMc03bDraw0 ? "mc03b0" : "mc03b1";
        skin_begin(top, ilw(top, 0) & 0x7fff, ls,
            [&](uint32_t k, float* p) { std::memcpy(p, vu_qw(top + 1 + k * 3 + 2), 12); },
            [&](uint32_t k, float* o, uint32_t* raw) {
                const uint32_t* q = vu_qw(st_at + k);
                raw[0] = q[0];
                raw[1] = q[1];
                o[0] = itof(static_cast<int32_t>(q[0]), 1.0f / 4096.0f);
                o[1] = itof(static_cast<int32_t>(q[1]), 1.0f / 4096.0f);
                o[2] = fval(q[2]);
            });
    }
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
        if (d == 23) {
            std::memcpy(pos23, VF(s4), sizeof pos23);
        }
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
    skin_kick(vi02 & (vu.data_qwc - 1), vi02);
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
    if (render::vk_active() && !ps2::deterministic()) {
        const float* m0 = reinterpret_cast<const float*>(vu_qw(0));
        const float* m1 = reinterpret_cast<const float*>(vu_qw(1));
        const float* m2 = reinterpret_cast<const float*>(vu_qw(2));
        const float* m3 = reinterpret_cast<const float*>(vu_qw(3));
        const float* fog_info = reinterpret_cast<const float*>(vu_qw(5));
        float fog = std::clamp(fog_info[2] + fog_info[3] * m3[3], fog_info[0], fog_info[1]);
        uint32_t out_uv[4][2];
        uint32_t out_xyz[4][3];
        for (int k = 0; k < 4; k++) {
            const float* p = reinterpret_cast<const float*>(vu_qw(36 + k));
            float tw = m0[3] * p[0] + m1[3] * p[1] + m2[3] * p[2] + m3[3] * p[3];
            if (tw == 0.0f) return true;
            float q = 1.0f / tw;
            float sx = (m0[0] * p[0] + m1[0] * p[1] + m2[0] * p[2] + m3[0] * p[3]) * q;
            float sy = (m0[1] * p[0] + m1[1] * p[1] + m2[1] * p[2] + m3[1] * p[3]) * q;
            if (!(sx > 0.0f && sx < 4095.0f && sy > 0.0f && sy < 4095.0f)) return true;
            float sz = (m0[2] * p[0] + m1[2] * p[1] + m2[2] * p[2] + m3[2] * p[3]) * q;
            const int32_t* uv = reinterpret_cast<const int32_t*>(vu_qw(32 + k));
            out_uv[k][0] = fbits(static_cast<float>(uv[0]) * (1.0f / 4096.0f));
            out_uv[k][1] = fbits(static_cast<float>(uv[1]) * (1.0f / 4096.0f));
            out_xyz[k][0] = static_cast<uint32_t>(static_cast<int32_t>(sx * 16.0f));
            out_xyz[k][1] = static_cast<uint32_t>(static_cast<int32_t>(sy * 16.0f));
            out_xyz[k][2] = static_cast<uint32_t>(static_cast<int32_t>(std::clamp(static_cast<double>(sz) * 16.0, -2147483648.0, 2147483647.0)));
        }
        vu_qw(18)[3] = static_cast<uint32_t>(static_cast<int32_t>(fog * 16.0f));
        for (int k = 0; k < 4; k++) {
            uint32_t* stq = vu_qw(19 + k * 2);
            stq[0] = out_uv[k][0]; stq[1] = out_uv[k][1];
            uint32_t* xyzq = vu_qw(20 + k * 2);
            xyzq[0] = out_xyz[k][0]; xyzq[1] = out_xyz[k][1]; xyzq[2] = out_xyz[k][2]; xyzq[3] = 0;
        }
        gs::gif_kick_path1(vu.data, vu.data_qwc, 6);
        return true;
    }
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
    float pos14[3] = {}; // VF14's position before its FTOI4 (for the GPU renderer: side_xyz)
    auto ftoi4_14 = [&]() {
        std::memcpy(pos14, VF(13), sizeof pos14);
        for (int c = 0; c < 3; c++) {
            vu.vf[14].u[c] = static_cast<uint32_t>(ftoi(VF(13)[c], 16.0f));
        }
    };
    auto store_xyz = [&](uint16_t a) {
        std::memcpy(vu_qw(a), vu.vf[14].u, 12);
        side_xyz(vu_qw(a), pos14[0] * 16.0f, pos14[1] * 16.0f, pos14[2] * 16.0f);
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
            kick(vi02);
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
        store_xyz(vi04++);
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
        store_xyz(vi04++);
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
        store_xyz(vi04++);
        vu_qw(18)[3] = vu.vf[22].u[3];
    }
    return finish(true);
}

// ---- Shadows: mc_DrawShadow1/2/3, mc_DrawShadowClip, mc_ScissorShadowPolyXY ----
//
// A shadow model (ccShadowModel, shadow.cpp) is a prebuilt volume: Shadow1 takes the parameters
// (qw 388-404: clip box, local-screen, colors, the light and shadow vectors) and, continued
// (MSCNT) once the volume's normals are in, marks each normal facing away from the light;
// Shadow2 draws its polygons and Shadow3 its side quads (each extruded along the shadow vector
// where its normal faces away), culling back faces, queueing for mc_DrawShadowClip those that
// leave the clip box. The culling and the queueing read the VU's flags: the MAC (FMAND) four
// cycles after the op, the sticky sign (FSAND) after FSSET 0, which results still in flight land
// on, as the interpreter has them.

constexpr uint32_t kShadow1 = 0x2e90;
constexpr uint32_t kShadow1Cont = 0x2f20;
constexpr uint32_t kShadow2 = 0x2f78;
constexpr uint32_t kShadow3 = 0x3208;

// The flags of the ops a program runs: the last MAC, and the sticky bits accumulated.
struct Flags {
    uint32_t mac = 0, sticky = 0;
    bool any = false, cleared = false; // cleared: an FSSET 0 ran (the sticky bits from before go)
    uint32_t op(uint32_t m)
    {
        mac = m;
        sticky |= status_bits(m);
        any = true;
        return m;
    }
    static uint32_t status_bits(uint32_t m) // Z, S, U, O from a MAC
    {
        return ((m & 0xf) ? 1u : 0u) | ((m & 0xf0) ? 2u : 0u) | ((m & 0xf00) ? 4u : 0u) | ((m & 0xf000) ? 8u : 0u);
    }
    uint32_t q_last = 0, q_sticky = 0; // DIV's I and D (a zero divisor), as Q lands
    bool any_q = false;
    float q(float num, float den)
    {
        float n = vf(num), d = vf(den);
        uint32_t st = d == 0 ? (n == 0 ? 0x10u : 0x20u) : 0u;
        q_last = st;
        q_sticky |= st;
        any_q = true;
        return div(num, den);
    }
    void fsset(uint32_t landed_after) // FSSET 0, then the results landing after it
    {
        cleared = true;
        sticky = landed_after;
        q_sticky = 0;
    }
    void leave(ps2::vu::Vu& vu) const
    {
        uint32_t st = vu.status & 0xfffu;
        if (any) {
            vu.mac = mac;
            st = (st & ~0x3cfu) | status_bits(mac) | (cleared ? 0 : (st & 0x3c0u)) | (sticky << 6);
        }
        if (any_q || cleared) {
            st = (st & ~0xc30u) | (any_q ? q_last : (st & 0x30u)) | (cleared ? 0 : (st & 0xc00u)) | (q_sticky << 6);
        }
        vu.status = st;
    }
};

// An FMAC op's MAC flags for the fields written (dest: x = 8): sign from the raw result, zero.
uint32_t mac_of(const float raw[4], int dest)
{
    uint32_t m = 0;
    for (int c = 0; c < 4; c++) {
        if (!(dest & (8 >> c))) {
            continue;
        }
        uint32_t u = fbits(raw[c]);
        uint32_t e = u & 0x7f800000u;
        if (u & 0x80000000u) {
            m |= 0x80u >> c;
        }
        if ((fbits(vf(raw[c])) & 0x7fffffffu) == 0) {
            m |= 0x8u >> c;
        }
        if (e == 0 && (u & 0x7fffffu)) {
            m |= 0x800u >> c; // underflow
        }
        if (e == 0x7f800000u) {
            m |= 0x8000u >> c; // overflow
        }
    }
    return m;
}

// Writes an FMAC result into VF d (VF0 discarded) or ACC (d < 0); returns its MAC.
uint32_t put(int d, int dest, const float raw[4])
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    float* dst = d < 0 ? vu.acc.f : (d == 0 ? nullptr : VF(d));
    for (int c = 0; c < 4; c++) {
        if ((dest & (8 >> c)) && dst) {
            dst[c] = vf(raw[c]);
        }
    }
    return mac_of(raw, dest);
}

// The VU ops as the shadow programs use them; t < 0 a broadcast field of -t-1 of VF tr.
struct V4 {
    float f[4];
};
V4 reg(int r)
{
    V4 v;
    std::memcpy(v.f, VF(r), 16);
    return v;
}
V4 bcast(float x)
{
    return V4 { { x, x, x, x } };
}
V4 accv()
{
    V4 v;
    std::memcpy(v.f, ps2::vu::vu1().acc.f, 16);
    return v;
}
uint32_t op_add(int d, int dest, V4 a, V4 b)
{
    float r[4];
    for (int c = 0; c < 4; c++) {
        r[c] = vf(a.f[c]) + vf(b.f[c]);
    }
    return put(d, dest, r);
}
uint32_t op_sub(int d, int dest, V4 a, V4 b)
{
    float r[4];
    for (int c = 0; c < 4; c++) {
        r[c] = vf(a.f[c]) - vf(b.f[c]);
    }
    return put(d, dest, r);
}
uint32_t op_mul(int d, int dest, V4 a, V4 b)
{
    float r[4];
    for (int c = 0; c < 4; c++) {
        r[c] = vf(a.f[c]) * vf(b.f[c]);
    }
    return put(d, dest, r);
}
uint32_t op_madd(int d, int dest, V4 a, V4 b) // ACC + a*b
{
    V4 acc = accv();
    float r[4];
    for (int c = 0; c < 4; c++) {
        r[c] = vf(acc.f[c]) + vf(vf(a.f[c]) * vf(b.f[c]));
    }
    return put(d, dest, r);
}
uint32_t op_msub(int d, int dest, V4 a, V4 b) // ACC - a*b
{
    V4 acc = accv();
    float r[4];
    for (int c = 0; c < 4; c++) {
        r[c] = vf(acc.f[c]) - vf(vf(a.f[c]) * vf(b.f[c]));
    }
    return put(d, dest, r);
}
void op_itof12(int d, int dest, int s)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    uint32_t src[4];
    std::memcpy(src, vu.vf[s].u, 16);
    for (int c = 0; c < 4; c++) {
        if (dest & (8 >> c)) {
            VF(d)[c] = itof(static_cast<int32_t>(src[c]), 1.0f / 4096.0f);
        }
    }
}
// The position a register's FTOI4 converted (the shadows' XYZ, for the GPU renderer: st passes it
// on with side_xyz while the register still holds exactly its conversion).
float g_ftoi4_pos[32][3];
void op_ftoi4(int d, int dest, int s)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    float src[4];
    std::memcpy(src, VF(s), 16);
    for (int c = 0; c < 4; c++) {
        if (dest & (8 >> c)) {
            vu.vf[d].u[c] = static_cast<uint32_t>(ftoi(src[c], 16.0f));
        }
    }
    if ((dest & 0xe) == 0xe) {
        std::memcpy(g_ftoi4_pos[d], src, sizeof g_ftoi4_pos[d]);
    }
}
void ld(int r, uint32_t a, int dest = 0xf)
{
    const uint32_t* m = vu_qw(a);
    for (int c = 0; c < 4; c++) {
        if (dest & (8 >> c)) {
            ps2::vu::vu1().vf[r].u[c] = m[c];
        }
    }
}
void st(int r, uint32_t a, int dest = 0xf)
{
    uint32_t* m = vu_qw(a);
    for (int c = 0; c < 4; c++) {
        if (dest & (8 >> c)) {
            m[c] = ps2::vu::vu1().vf[r].u[c];
        }
    }
    const float* p = g_ftoi4_pos[r];
    if ((dest & 0xe) == 0xe && static_cast<uint32_t>(ftoi(p[0], 16.0f)) == m[0] && static_cast<uint32_t>(ftoi(p[1], 16.0f)) == m[1] &&
        static_cast<uint32_t>(ftoi(p[2], 16.0f)) == m[2]) {
        side_xyz(m, p[0] * 16.0f, p[1] * 16.0f, p[2] * 16.0f);
    }
}
uint16_t ilw(uint32_t a, int c)
{
    return static_cast<uint16_t>(vu_qw(a)[c]);
}
void isw(uint32_t a, int c, uint16_t v)
{
    vu_qw(a)[c] = v;
}
float fx(int r, int c)
{
    return VF(r)[c];
}
V4 vec1(float x, float y, float z, float w)
{
    return V4 { { x, y, z, w } };
}
constexpr int X = 8, Y = 4, Z = 2, W = 1, XYZ = 14, XYZW = 15, XY = 12, XYW = 13;

// VF(d) = VF01-VF04 times VF(s) (MULAx, MADDAy, MADDAz, MADDw); the flags of each.
void xform(int d, int s, Flags& fl)
{
    V4 v = reg(s);
    fl.op(op_mul(-1, XYZW, reg(1), bcast(v.f[0])));
    fl.op(op_madd(-1, XYZW, reg(2), bcast(v.f[1])));
    fl.op(op_madd(-1, XYZW, reg(3), bcast(v.f[2])));
    fl.op(op_madd(d, XYZW, reg(4), bcast(v.f[3])));
}

bool prog_shadow1(uint32_t)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    ld(9, 399);
    ld(10, 400);
    ld(11, 401);
    ld(12, 402);
    ld(5, 403);
    ld(6, 404);
    ld(1, 393);
    ld(2, 394);
    ld(3, 395);
    ld(4, 396);
    ld(16, 397);
    ld(17, 398);
    vu.vi[2] = ilw(398, 0);
    st(16, 515);
    st(16, 516);
    st(17, 519);
    ld(7, 391);
    ld(8, 392);
    vu.tpc = kShadow1Cont;
    return true;
}

// Continued: each normal's facing (the light vector VF05 dot it, its sign) into its w, three
// normals behind the loads (the loop's pipeline: the first three go below the list, from
// whatever the flags and VF18 held).
bool prog_shadow1_cont(uint32_t)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    Flags fl;
    uint16_t vi03 = 0x212, vi04 = 0x80;
    uint16_t vi02 = static_cast<uint16_t>(vu.vi[2] + 3);
    uint32_t visible = vu.mac; // the MAC an FMAND sees: the loop's ADDy.x VF19 one pass back
    uint16_t vi01 = 0;
    do {
        fl.op(op_mul(17, XYZ, reg(5), reg(16)));
        vi02 = static_cast<uint16_t>(vi02 - 1);
        vi01 = static_cast<uint16_t>(visible & vi04);
        ld(16, vi03++);
        uint32_t m19 = fl.op(op_add(19, X, reg(18), bcast(fx(18, 1))));
        fl.op(op_add(18, X, reg(17), bcast(fx(17, 2))));
        fl.op(op_add(18, Y, bcast(0.0f), bcast(fx(17, 1))));
        isw(static_cast<uint16_t>(vi03 - 4), 3, vi01);
        visible = m19;
    } while (vi02 != 0);
    vu.vi[1] = vi01;
    vu.vi[2] = vi02;
    vu.vi[3] = vi03;
    vu.vi[4] = vi04;
    fl.leave(vu);
    return true;
}

void draw_shadow_clip(uint16_t vi11, uint16_t vi12, Flags& fl);

// Shadow2: up to 24 polygons (three positions and their normal's address each) from TOP; per
// polygon, extruded where its normal faces away, transformed; drawn unless back-facing (the cross
// product's sign), with ADC set and queued for the clipper where it leaves the clip box.
bool prog_shadow2(uint32_t)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    Flags fl;
    uint16_t vi02 = static_cast<uint16_t>(vu.top);
    uint16_t vi03 = ilw(vi02, 0);
    uint16_t vi01 = 0x7fff;
    const uint16_t vi10 = static_cast<uint16_t>(vi02 + 0x49);
    ld(31, vi02++);
    uint16_t vi04 = ilw(vi02, 3);
    vi03 &= vi01;
    uint16_t vi06 = static_cast<uint16_t>(vi10 + 1);
    const uint16_t vi07 = 0x80;
    const uint16_t vi08 = static_cast<uint16_t>(vi01 + 1);
    uint16_t vi12 = 0x18d;
    vi04 = ilw(vi04, 3);
    ld(16, vi02++, XYZ);
    ld(17, vi02++);
    ld(18, vi02++);
    st(31, vi10);
    op_itof12(16, XYZ, 16);
    op_itof12(17, XYZ, 17);
    bool facing = vi04 != 0;
    op_itof12(18, XYZ, 18);
    VF(16)[3] = 1.0f; // MOVE.w VF16, VF00
    if (!facing) {
        fl.op(op_add(16, XYZ, reg(16), reg(6)));
        fl.op(op_add(17, XYZ, reg(17), reg(6)));
        fl.op(op_add(18, XYZ, reg(18), reg(6)));
    }
    xform(20, 16, fl);
    fl.op(op_mul(-1, XYZW, reg(1), bcast(fx(17, 0))));
    fl.op(op_madd(-1, XYZW, reg(2), bcast(fx(17, 1))));
    fl.op(op_madd(-1, XYZW, reg(3), bcast(fx(17, 2))));
    fl.op(op_madd(21, XYZW, reg(4), bcast(fx(17, 3))));
    vu.q = fl.q(1.0f, fx(20, 3));
    fl.op(op_mul(-1, XYZW, reg(1), bcast(fx(18, 0))));
    VF(24)[3] = fx(20, 3);
    fl.op(op_madd(-1, XYZW, reg(2), bcast(fx(18, 1))));
    vi04 = ilw(vi02, 3);
    fl.op(op_madd(-1, XYZW, reg(3), bcast(fx(18, 2))));
    ld(16, vi02++, XYZ);
    fl.op(op_madd(22, XYZW, reg(4), bcast(fx(18, 3))));
    ld(17, vi02++);
    uint16_t vi09 = 0, vi13 = 0;
    do { // mcds2_lp10
        fl.op(op_mul(24, XYZ, reg(20), bcast(vu.q)));
        vu.q = fl.q(1.0f, fx(21, 3));
        ld(18, vi02++);
        vi04 = ilw(vi04, 3);
        op_itof12(16, XYZ, 16);
        VF(25)[3] = fx(21, 3);
        op_itof12(17, XYZ, 17);
        VF(16)[3] = 1.0f;
        op_itof12(18, XYZ, 18);
        VF(26)[3] = fx(22, 3);
        op_ftoi4(28, XYZW, 24);
        facing = vi04 != 0;
        fl.op(op_mul(25, XYZ, reg(21), bcast(vu.q)));
        vu.q = fl.q(1.0f, fx(22, 3));
        if (!facing) {
            fl.op(op_add(16, XYZ, reg(16), reg(6)));
            fl.op(op_add(17, XYZ, reg(17), reg(6)));
            fl.op(op_add(18, XYZ, reg(18), reg(6)));
        }
        // mcds2_sk01
        op_ftoi4(29, XYZW, 25);
        st(20, vi12);
        fl.op(op_mul(-1, XYZW, reg(1), bcast(fx(16, 0))));
        st(21, vi12 + 1);
        fl.op(op_madd(-1, XYZW, reg(2), bcast(fx(16, 1))));
        st(22, vi12 + 2);
        fl.op(op_mul(26, XYZ, reg(22), bcast(vu.q)));
        st(9, vi06++);
        fl.op(op_madd(-1, XYZW, reg(3), bcast(fx(16, 2))));
        st(11, vi06++);
        uint32_t s1 = fl.op(op_madd(20, XYZW, reg(4), bcast(fx(16, 3))));
        st(28, vi06++);
        uint32_t s2 = fl.op(op_sub(14, XY, reg(25), reg(24)));
        st(29, vi06++);
        uint32_t s3 = fl.op(op_sub(15, XY, reg(26), reg(24)));
        vi03 = static_cast<uint16_t>(vi03 - 1);
        op_ftoi4(30, XYZW, 26);
        // FSSET 0: the sticky bits cleared; MADDw VF20 and the two SUBs land after it.
        uint32_t sticky = Flags::status_bits(s1) | Flags::status_bits(s2) | Flags::status_bits(s3);
        fl.fsset(sticky);
        auto suba = [&](V4 a, V4 b) { sticky |= Flags::status_bits(fl.op(op_sub(-1, XYW, a, b))); };
        suba(reg(24), reg(7));
        vu.q = fl.q(1.0f, fx(20, 3));
        suba(reg(8), reg(24));
        VF(24)[3] = fx(20, 3);
        suba(reg(25), reg(7));
        vi04 = ilw(vi02, 3);
        suba(reg(8), reg(25));
        ld(16, vi02++, XYZ);
        suba(reg(26), reg(7));
        suba(reg(8), reg(26));
        fl.op(op_mul(-1, X, reg(14), bcast(fx(15, 1))));
        st(30, vi06++);
        uint32_t cross = fl.op(op_msub(15, X, reg(15), bcast(fx(14, 1))));
        isw(static_cast<uint16_t>(vi06 - 3), 3, 0);
        fl.op(op_mul(-1, XYZW, reg(1), bcast(fx(17, 0))));
        isw(static_cast<uint16_t>(vi06 - 2), 3, 0);
        fl.op(op_madd(-1, XYZW, reg(2), bcast(fx(17, 1))));
        vi01 = static_cast<uint16_t>((sticky << 6) & 0x80);
        fl.op(op_madd(-1, XYZW, reg(3), bcast(fx(17, 2))));
        vi13 = static_cast<uint16_t>(vi01 + 0x7f80);
        fl.op(op_madd(21, XYZW, reg(4), bcast(fx(17, 3))));
        vi09 = static_cast<uint16_t>(cross & vi07);
        fl.op(op_mul(-1, XYZW, reg(1), bcast(fx(18, 0))));
        fl.op(op_madd(-1, XYZW, reg(2), bcast(fx(18, 1))));
        isw(static_cast<uint16_t>(vi06 - 1), 3, vi13);
        if (vi09 == 0) {
            st(10, static_cast<uint16_t>(vi06 - 5));
            st(12, static_cast<uint16_t>(vi06 - 4));
        }
        // mcds2_sk12
        fl.op(op_madd(-1, XYZW, reg(3), bcast(fx(18, 2))));
        fl.op(op_madd(22, XYZW, reg(4), bcast(fx(18, 3))));
        ld(17, vi02++);
        if (vi01 != 0) {
            vi12 = static_cast<uint16_t>(vi12 + 3);
        }
    } while (vi03 != 0);
    kick(vi10 & (vu.data_qwc - 1));
    vu.vi[1] = vi01;
    vu.vi[2] = vi02;
    vu.vi[3] = vi03;
    vu.vi[4] = vi04;
    vu.vi[6] = vi06;
    vu.vi[7] = vi07;
    vu.vi[8] = vi08;
    vu.vi[9] = vi09;
    vu.vi[10] = vi10;
    vu.vi[12] = vi12;
    vu.vi[13] = 0x18d;
    vu.vi[11] = 3;
    if (vi12 != 0x18d) {
        draw_shadow_clip(3, vi12, fl);
    }
    else {
        vu.vi[13] = 0x18d;
    }
    fl.leave(vu);
    return true;
}

// Shadow3: up to 24 side quads (an edge's two positions and its two normals' addresses each);
// drawn where the edge is a silhouette (one normal facing away, one not): the edge and its copy
// along the shadow vector, wound by which side faces away, culled and queued as in Shadow2.
bool prog_shadow3(uint32_t)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    Flags fl;
    uint16_t vi02 = static_cast<uint16_t>(vu.top);
    uint16_t vi03 = ilw(vi02, 0);
    uint16_t vi01 = 0x7fff;
    const uint16_t vi10 = static_cast<uint16_t>(vi02 + 0x49);
    ld(31, vi02++);
    uint16_t vi11 = vi03;
    vi03 &= vi01;
    vi11 = static_cast<uint16_t>(vi11 - vi03);
    uint16_t vi06 = static_cast<uint16_t>(vi10 + 1);
    const uint16_t vi07 = 0x80;
    const uint16_t vi08 = static_cast<uint16_t>(vi01 + 1);
    st(31, vi10);
    isw(vi10, 0, vi11);
    uint16_t vi12 = 0x18d;
    fl.op(op_add(16, W, bcast(1.0f), bcast(0.0f)));
    uint16_t vi04 = ilw(vi02, 3);
    fl.op(op_add(17, W, bcast(1.0f), bcast(0.0f)));
    uint16_t vi05 = ilw(vi02 + 1, 3);
    uint16_t vi09 = vu.vi[9], vi14 = 0, vi15 = 0;
    do { // mcds3_lp00
        fl.op(op_add(18, W, bcast(1.0f), bcast(0.0f)));
        ld(16, vi02++, XYZ);
        fl.op(op_add(19, W, bcast(1.0f), bcast(0.0f)));
        ld(17, vi02++, XYZ);
        fl.op(op_add(16, W, bcast(1.0f), bcast(0.0f)));
        vi14 = ilw(vi04, 3);
        fl.op(op_add(17, W, bcast(1.0f), bcast(0.0f)));
        vi15 = ilw(vi05, 3);
        op_itof12(16, XYZ, 16);
        vi03 = static_cast<uint16_t>(vi03 - 1);
        op_itof12(17, XYZ, 17);
        vi04 = ilw(vi02, 3);
        bool silhouette = vi14 != vi15;
        vi05 = ilw(vi02 + 1, 3);
        if (!silhouette) {
            continue; // mcds3_sk02
        }
        // mcds3_sk00: the copies along the shadow vector; swapped when the first normal faces.
        fl.op(op_add(18, XYZ, reg(16), reg(6)));
        bool keep = vi14 != 0;
        fl.op(op_add(19, XYZ, reg(17), reg(6)));
        std::memcpy(VF(14), VF(16), 12);
        if (!keep) {
            fl.op(op_add(15, XYZ, reg(17), reg(6)));
            std::memcpy(VF(16), VF(17), 12);
            std::memcpy(VF(19), VF(18), 12);
            std::memcpy(VF(17), VF(14), 12);
            std::memcpy(VF(18), VF(15), 12);
        }
        // mcds3_sk01
        xform(20, 16, fl);
        fl.op(op_mul(-1, XYZW, reg(1), bcast(fx(17, 0))));
        fl.op(op_madd(-1, XYZW, reg(2), bcast(fx(17, 1))));
        fl.op(op_madd(-1, XYZW, reg(3), bcast(fx(17, 2))));
        fl.op(op_madd(21, XYZW, reg(4), bcast(fx(17, 3))));
        vu.q = fl.q(1.0f, fx(20, 3));
        fl.op(op_mul(-1, XYZW, reg(1), bcast(fx(18, 0))));
        st(20, vi12);
        fl.op(op_madd(-1, XYZW, reg(2), bcast(fx(18, 1))));
        fl.op(op_madd(-1, XYZW, reg(3), bcast(fx(18, 2))));
        fl.op(op_madd(22, XYZW, reg(4), bcast(fx(18, 3))));
        fl.op(op_mul(-1, XYZW, reg(1), bcast(fx(19, 0))));
        fl.op(op_madd(-1, XYZW, reg(2), bcast(fx(19, 1))));
        fl.op(op_mul(20, XYZ, reg(20), bcast(vu.q)));
        vu.q = fl.q(1.0f, fx(21, 3));
        fl.op(op_madd(-1, XYZW, reg(3), bcast(fx(19, 2))));
        fl.op(op_madd(23, XYZW, reg(4), bcast(fx(19, 3))));
        st(21, vi12 + 1);
        st(22, vi12 + 3);
        op_ftoi4(28, XYZW, 20);
        st(23, vi12 + 2);
        fl.op(op_mul(21, XYZ, reg(21), bcast(vu.q)));
        vu.q = fl.q(1.0f, fx(22, 3));
        fl.op(op_sub(14, XY, reg(21), reg(20)));
        op_ftoi4(29, XYZW, 21);
        fl.op(op_mul(22, XYZ, reg(22), bcast(vu.q)));
        vu.q = fl.q(1.0f, fx(23, 3));
        fl.op(op_sub(15, XY, reg(22), reg(20)));
        op_ftoi4(30, XYZW, 22);
        fl.op(op_mul(23, XYZ, reg(23), bcast(vu.q)));
        vi11 = static_cast<uint16_t>(vi11 + 1);
        uint32_t c1 = fl.op(op_mul(-1, X, reg(14), bcast(fx(15, 1))));
        uint32_t cross = fl.op(op_msub(15, X, reg(15), bcast(fx(14, 1))));
        isw(vi10, 0, vi11);
        op_ftoi4(31, XYZW, 23);
        // FSSET 0 (a cycle late: FTOI4 waits for VF23): the cross product's two ops land after it.
        uint32_t sticky = Flags::status_bits(c1) | Flags::status_bits(cross);
        fl.fsset(sticky);
        auto suba = [&](V4 a, V4 b) { sticky |= Flags::status_bits(fl.op(op_sub(-1, XYW, a, b))); };
        suba(reg(20), reg(7));
        suba(reg(8), reg(20));
        suba(reg(21), reg(7));
        vi09 = static_cast<uint16_t>(cross & vi07);
        suba(reg(8), reg(21));
        st(9, vi06++);
        suba(reg(22), reg(7));
        st(11, vi06++);
        suba(reg(8), reg(22));
        st(28, vi06++);
        suba(reg(23), reg(7));
        st(29, vi06++);
        suba(reg(8), reg(23));
        st(30, vi06++);
        st(31, vi06++);
        isw(static_cast<uint16_t>(vi06 - 4), 3, vi08);
        isw(static_cast<uint16_t>(vi06 - 3), 3, vi08);
        vi01 = static_cast<uint16_t>((sticky << 6) & 0x80);
        bool clip = vi01 != 0;
        vi01 = static_cast<uint16_t>(vi01 + 0x7f80);
        if (clip) {
            vi12 = static_cast<uint16_t>(vi12 + 4);
        }
        // mcds3_sk03
        isw(static_cast<uint16_t>(vi06 - 2), 3, vi01);
        isw(static_cast<uint16_t>(vi06 - 1), 3, vi01);
        if (vi09 == 0) {
            st(10, static_cast<uint16_t>(vi06 - 6));
            st(12, static_cast<uint16_t>(vi06 - 5));
        }
    } while (vi03 != 0);
    kick(vi10 & (vu.data_qwc - 1));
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
    vu.vi[12] = vi12;
    vu.vi[13] = 0x18d;
    vu.vi[14] = vi14;
    vu.vi[15] = vi15;
    vu.vi[11] = 4;
    if (vi12 != 0x18d) {
        draw_shadow_clip(4, vi12, fl);
    }
    fl.leave(vu);
    return true;
}

// mc_ScissorShadowPoly: the polygon of n vertices at src clipped against the plane VF29 on one
// axis (mask 0x80 x, 0x40 y), into dst; returns the count.
uint16_t scissor_plane(uint16_t src, uint16_t dst, uint16_t n, uint16_t mask, bool clip_y, Flags& fl)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    const int axis = clip_y ? 1 : 0;
    vu.vi[14] = clip_y ? 0x74a : 0x74d; // mcssp_clipY / mcssp_clipX
    ld(16, src);
    const uint16_t start = dst;
    const uint16_t end = static_cast<uint16_t>(n + src);
    st(16, end);
    ld(16, src);
    ld(17, src + 1);
    uint16_t vi02 = src, vi03 = dst, vi06 = 0, vi07 = 0;
    do {
        vi02 = static_cast<uint16_t>(vi02 + 1);
        fl.op(op_mul(-1, XYZ, reg(29), bcast(fx(16, 3))));
        uint32_t m0 = fl.op(op_msub(18, XYZ, reg(16), bcast(fx(29, 3))));
        fl.op(op_mul(-1, XYZ, reg(29), bcast(fx(17, 3))));
        uint32_t m1 = fl.op(op_msub(19, XYZ, reg(17), bcast(fx(29, 3))));
        vi06 = static_cast<uint16_t>(m0 & mask);
        vi07 = static_cast<uint16_t>(m1 & mask);
        bool cross = false;
        if (vi06 == 0) { // inside
            st(16, vi03++);
            fl.op(op_add(30, XYZ, reg(18), bcast(0.0f)));
            cross = vi06 != vi07;
            fl.op(op_sub(19, XYZW, reg(17), reg(16)));
            if (cross) {
                fl.op(op_add(18, XYZW, reg(16), bcast(0.0f)));
            }
        }
        else { // mcssp_Out
            fl.op(op_add(30, XYZ, reg(19), bcast(0.0f)));
            cross = vi06 != vi07;
            fl.op(op_sub(19, XYZW, reg(16), reg(17)));
            if (cross) {
                fl.op(op_add(18, XYZW, reg(17), bcast(0.0f)));
            }
        }
        if (cross) { // mcssp_clipX/Y, mcssp_sk01
            fl.op(op_mul(-1, W, reg(29), bcast(fx(19, axis))));
            fl.op(op_msub(30, W, reg(19), bcast(fx(29, axis))));
            vu.q = fl.q(fx(30, axis), fx(30, 3));
            fl.op(op_add(-1, XYZW, reg(18), bcast(0.0f)));
            fl.op(op_madd(19, XYZW, reg(19), bcast(vu.q)));
            st(19, vi03++);
        }
        // mcssp_sk00
        fl.op(op_add(16, XYZW, reg(17), bcast(0.0f)));
        ld(17, vi02 + 1);
    } while (vi02 != end);
    vu.vi[2] = vi02;
    vu.vi[3] = vi03;
    vu.vi[5] = start;
    vu.vi[6] = vi06;
    vu.vi[7] = vi07;
    return static_cast<uint16_t>(vi03 - start);
}

// mc_ScissorShadowPolyXY: a polygon at src (n vertices, past the near plane already) drawn
// clipped to the screen's XY box: its A+D settings by facing first (as the GIF reads them while
// the program stores: always the back face's), then the clipped polygon from 0x204.
void scissor_xy(uint16_t src, uint16_t n, uint16_t ret, Flags& fl)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    vu.vi[13] = ret;
    ld(16, src);
    ld(17, src + 1);
    ld(18, src + 2);
    vu.q = fl.q(1.0f, fx(16, 3));
    fl.op(op_mul(16, XYZ, reg(16), bcast(vu.q)));
    vu.q = fl.q(1.0f, fx(17, 3));
    fl.op(op_mul(17, XYZ, reg(17), bcast(vu.q)));
    vu.q = fl.q(1.0f, fx(18, 3));
    fl.op(op_mul(18, XYZ, reg(18), bcast(vu.q)));
    fl.op(op_sub(17, XYZW, reg(17), reg(16)));
    fl.op(op_sub(18, XYZW, reg(18), reg(16)));
    fl.op(op_mul(-1, X, reg(17), bcast(fx(18, 1))));
    uint32_t cross = fl.op(op_msub(18, X, reg(18), bcast(fx(17, 1))));
    st(9, 517);
    st(11, 518);
    kick(0x203);
    vu.vi[1] = static_cast<uint16_t>(cross & 0x80);
    if (vu.vi[1] == 0) {
        st(10, 517);
        st(12, 518);
    }
    uint16_t count = n;
    struct Pass {
        int plane; // 20 or 21
        uint16_t src, dst, mask, ret;
        bool y;
    } passes[4] = {
        { 20, src, 0x208, 0x80, 0x6fe, false },
        { 21, 0x208, 0x1f9, 0x80, 0x706, false },
        { 20, 0x1f9, 0x208, 0x40, 0x70e, true },
        { 21, 0x208, 0x1f9, 0x40, 0x716, true },
    };
    for (const Pass& ps : passes) {
        fl.op(op_add(29, XYZW, reg(ps.plane), bcast(0.0f)));
        vu.vi[1] = ps.mask;
        vu.vi[15] = ps.ret;
        count = scissor_plane(ps.src, ps.dst, count, ps.mask, ps.y, fl);
        vu.vi[4] = count;
        if (count == 0) {
            return; // mcssp_sk10
        }
    }
    // Out: the vertices divided by w, ADC on the first two, from 0x208 behind the A+D at 0x204.
    uint16_t vi02 = 0x1f9, vi03 = 0x208;
    ld(16, vi02++);
    const uint16_t vi05 = static_cast<uint16_t>(count + vi02);
    uint16_t vi04 = static_cast<uint16_t>(count + 0x8000);
    vu.q = fl.q(1.0f, fx(16, 3));
    std::memcpy(VF(17), VF(16), 16);
    isw(vi03 - 1, 0, vi04);
    isw(vi03 - 4, 0, 2);
    uint16_t vi01 = static_cast<uint16_t>(0 - 0x7fff);
    do {
        fl.op(op_mul(18, XYZ, reg(17), bcast(vu.q)));
        ld(16, vi02++);
        isw(vi03, 3, vi01);
        op_ftoi4(18, XYZ, 18);
        vu.q = fl.q(1.0f, fx(16, 3));
        std::memcpy(VF(17), VF(16), 16);
        vi01 = static_cast<uint16_t>(vi01 - 1);
        st(18, vi03++, XYZ);
    } while (vi05 != vi02);
    kick(0x204);
    vu.vi[1] = vi01;
    vu.vi[2] = vi02;
    vu.vi[3] = 0x204;
    vu.vi[4] = vi04;
    vu.vi[5] = vi05;
}

// mc_DrawShadowClip: each queued polygon (vi11 vertices) split at the clip box's near plane
// (clipZ's w): the part in front (0x1ed) and the part behind flattened onto the plane (0x1f3),
// each scissored and drawn.
void draw_shadow_clip(uint16_t vi11, uint16_t vi12, Flags& fl)
{
    ps2::vu::Vu& vu = ps2::vu::vu1();
    ld(20, 388);
    ld(21, 389);
    ld(15, 390);
    uint16_t vi10 = 0x18d;
    do { // mcdsc_lp11
        uint16_t vi03 = 0x1f9;
        uint16_t vi04 = static_cast<uint16_t>(vi11 + vi10);
        do {
            ld(16, vi10++);
            st(16, vi03++);
        } while (vi04 != vi10);
        ld(16, 505);
        st(16, vi03++);
        uint16_t vi02 = 0x1f9;
        vi03 = 0x1ed;
        vi04 = 0x1f3;
        const uint16_t vi05 = static_cast<uint16_t>(vi11 + vi02);
        uint16_t vi06 = 0, vi07 = 0;
        do { // mcdsc_lp10
            ld(16, vi02++);
            ld(17, vi02);
            uint32_t m0 = fl.op(op_sub(-1, W, reg(16), reg(15)));
            uint32_t m1 = fl.op(op_sub(-1, W, reg(17), reg(15)));
            vi06 = static_cast<uint16_t>(m0 & 0x10);
            vi07 = static_cast<uint16_t>(m1 & 0x10);
            bool cross = vi06 != vi07;
            if (vi06 == 0) {
                fl.op(op_add(18, XYZW, reg(16), bcast(0.0f)));
                fl.op(op_add(19, XYZW, reg(17), bcast(0.0f)));
                st(16, vi03++);
            }
            else { // mcdsc_sk1_Out
                fl.op(op_add(18, XYZW, reg(17), bcast(0.0f)));
                st(16, vi04, XY);
                fl.op(op_add(19, XYZW, reg(16), bcast(0.0f)));
                st(15, vi04++, Z | W);
            }
            if (cross) { // mcdsc_div
                fl.op(op_sub(19, XYZW, reg(19), reg(18)));
                fl.op(op_sub(29, W, reg(15), reg(18)));
                vu.q = fl.q(fx(29, 3), fx(19, 3));
                fl.op(op_add(-1, XYZW, reg(18), bcast(0.0f)));
                fl.op(op_madd(18, XYZW, reg(19), bcast(vu.q)));
                st(18, vi03++);
                st(18, vi04++);
            }
        } while (vi05 != vi02);
        uint16_t vi09 = static_cast<uint16_t>(vi04 - 0x1f3);
        vi04 = static_cast<uint16_t>(vi03 - 0x1ed);
        vu.vi[1] = 0x10;
        vu.vi[3] = vi03;
        vu.vi[4] = vi04;
        vu.vi[5] = vi05;
        vu.vi[6] = vi06;
        vu.vi[7] = vi07;
        vu.vi[9] = vi09;
        vu.vi[10] = vi10;
        vu.vi[2] = 0x1ed; // (IBEQ's delay slot)
        if (vi04 != 0) {
            scissor_xy(0x1ed, vi04, 0x6d8, fl);
        }
        vu.vi[2] = 0x1f3;
        if (vi09 != 0) {
            vu.vi[4] = vi09;
            scissor_xy(0x1f3, vi09, 0x6dd, fl);
        }
        vu.vi[9] = vi09;
        vu.vi[10] = vi10;
    } while (vi10 != vi12);
    vu.vi[11] = vi11;
    vu.vi[12] = vi12;
}

// IMOQ_NATIVE_CHECK: a native program checked against the microcode from the same state (its
// packets, VU1 memory, the registers later programs read), then run for real.
struct ProgramCheck {
    uint32_t pc;
    ps2::vif::NativeProgram fn;
    bool flags; // compare MAC and status too
};
ProgramCheck g_checked[16];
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
    for (int i = 0; i < g_nchecked; i++) {
        if (g_checked[i].pc == pc && g_checked[i].flags) {
            if ((reference.mac & 0xffff) != (native.mac & 0xffff)) {
                regs += " MAC";
            }
            if ((reference.status & 0xfcf) != (native.status & 0xfcf)) {
                char b[64];
                std::snprintf(b, sizeof b, " STATUS(%03x vs %03x, was %03x)", reference.status & 0xfff, native.status & 0xfff, before.status & 0xfff);
                regs += b;
            }
        }
    }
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

void register_program(uint32_t pc, ps2::vif::NativeProgram fn, bool flags = false)
{
    if (checking()) {
        g_checked[g_nchecked++] = ProgramCheck { pc, fn, flags };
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
        register_program(kShadow1, prog_shadow1);
        register_program(kShadow1Cont, prog_shadow1_cont, true);
        register_program(kShadow2, prog_shadow2, true);
        register_program(kShadow3, prog_shadow3, true);
        register_program(kMc03SetParam, prog_set_param);
        register_program(kMc03mDraw0, prog_mc03m);
        register_program(kMc03mDraw1, prog_mc03m);
        register_program(kMc03bDraw0, prog_mc03b);
        register_program(kMc03bDraw1, prog_mc03b);
    }
} g_register_programs;

} // namespace

// A sprite batch (pc_render.h): its state and its quads, as its two VIF DIRECTs sent them.
extern "C" void PC_RenderSpriteBatch(void* p)
{
    const PcSpriteBatch& b = *static_cast<const PcSpriteBatch*>(p);
    gs::gif_path(2, b.state, b.stateQwc);
    if (b.quads) {
        gs::gif_path(2, b.quads, b.quadsQwc);
    }
}

// An upload by identity: one copy of each source's data, kept while its content stays the same
// (compared each time: a palette animation rewrites its data in place), so the copy's pointer
// names the content for the GS's texture cache. `key` names the source (a ccBltData, or the data
// itself for sceGsExecLoadImage). The DMA thread's records and the game thread's immediate loads
// both come here.
void gs_upload_by_identity(const void* key, const void* data, unsigned int qwc, uint64_t bitbltbuf, uint64_t trxreg)
{
    struct Copy {
        std::shared_ptr<const std::vector<uint32_t>> data;
        uint64_t last = 0;
    };
    static std::mutex mutex;
    static std::unordered_map<const void*, Copy> copies;
    static uint64_t clock = 0;
    static uint64_t bytes = 0;
    std::lock_guard<std::mutex> lock(mutex);
    clock++;
    size_t words = static_cast<size_t>(qwc) * 4;
    Copy& c = copies[key];
    if (!c.data || c.data->size() != words || std::memcmp(c.data->data(), data, words * 4) != 0) {
        ps2::HostAllocScope host_alloc;
        if (c.data) {
            bytes -= c.data->size() * 4;
        }
        auto v = std::make_shared<std::vector<uint32_t>>(words);
        std::memcpy(v->data(), data, words * 4);
        c.data = std::move(v);
        bytes += words * 4;
        if (bytes > (64u << 20)) {
            // Over 64 MB of copies: the half not used for longest goes (a chunk unloaded keeps its
            // copy until then; its address reused by another source is caught by the compare).
            std::vector<uint64_t> lasts;
            for (auto& [k, e] : copies) {
                lasts.push_back(e.last);
            }
            std::nth_element(lasts.begin(), lasts.begin() + lasts.size() / 2, lasts.end());
            uint64_t cut = lasts[lasts.size() / 2];
            for (auto it = copies.begin(); it != copies.end();) {
                if (it->second.last < cut && &it->second != &c) {
                    bytes -= it->second.data ? it->second.data->size() * 4 : 0;
                    it = copies.erase(it);
                }
                else {
                    ++it;
                }
            }
        }
    }
    c.last = clock;
    gs::upload_identity(bitbltbuf, trxreg, c.data);
}

// A texture or CLUT upload (pc_render.h): by identity, or the packets the game sent.
extern "C" void PC_RenderTexUpload(void* p)
{
    const PcTexUpload& u = *static_cast<const PcTexUpload*>(p);
    if (render::vk_active()) {
        render::capture_tex_upload(u.blt, u.data, u.qwc, u.bitbltbuf, 0, u.trxreg, u.pad);
        return;
    }
    if (!gs::identity_uploads()) {
        alignas(16) uint64_t head[12] = {
            4ull | 1ull << 15 | 1ull << 60, 0xE, // GIF tag: 4 A+D, EOP
            u.bitbltbuf, 0x50,                     // BITBLTBUF
            0, 0x51,                               // TRXPOS
            u.trxreg, 0x52,                        // TRXREG
            0, 0x53,                               // TRXDIR: host -> local
            static_cast<uint64_t>(u.qwc) | 1ull << 15 | 2ull << 58, 0, // GIF tag: IMAGE, EOP
        };
        gs::gif_path(2, head, 6);
        if (u.qwc) {
            gs::gif_path(2, u.data, u.qwc);
        }
        return;
    }
    gs_upload_by_identity(u.blt, u.data, u.qwc, u.bitbltbuf, u.trxreg);
}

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
// The static mesh records of the frame drawn before and of this one (the DMA thread's), for
// interpolated frames; a frame is a chain the game sent (PC_RenderFrame).
struct RecSeen {
    const void* vertex;
    unsigned int n;
    float mat[4][4];
    bool used = false;
    unsigned int clip = 0;
    unsigned int ord = 0; // the how-manyth draw of these vertices in its frame
    bool camera = false;  // what mat is made of (PcStaticMesh::camera):
    float lw[4][4], wv[4][4], vs[4][4];
};
std::vector<RecSeen> g_rec_prev, g_rec_cur;
std::unordered_map<const void*, unsigned int> g_rec_count; // this frame's draws so far, by vertices
std::atomic<uint32_t> g_render_frame { 0 };
namespace {
uint32_t render_frame_count()
{
    return g_render_frame.load(std::memory_order_acquire);
}
} // namespace
uint32_t g_rec_frame = 0;

void interp_frame_check()
{
    uint32_t f = g_render_frame.load(std::memory_order_acquire);
    if (f != g_rec_frame) {
        g_rec_frame = f;
        g_rec_prev.swap(g_rec_cur);
        g_rec_cur.clear();
        g_rec_count.clear();
        for (RecSeen& r : g_rec_prev) {
            r.used = false;
        }
    }
}

extern "C" void PC_RenderFrame(void)
{
    g_render_frame.fetch_add(1, std::memory_order_release);
}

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
    // Interpolated frames (milestone 4): the record's strips tagged, and, when it has a partner in
    // the frame before (the same mesh data, the origin nearest on the screen) and moved, the mesh
    // handed to the GS to draw at any fraction between the two matrices (gs::draw_hmesh). A lit
    // mesh's colours are the executor's (one vertex out per vertex in: its guard band only drops).
    static uint32_t tag = 0;
    bool interp = native && gs::interp_records();
    static std::vector<gs::AltStrip> seen_strips;
    static std::vector<gs::DirectVertex> seen_verts;
    if (interp) {
        interp_frame_check();
        gs::set_strip_tag(++tag);
        seen_strips.clear();
        seen_verts.clear();
        if (in.lit) {
            t_obs = &seen_strips;
            t_obs_v = &seen_verts;
        }
    }
    draw_mesh(in, native);
    t_obs = nullptr;
    t_obs_v = nullptr;
    if (!interp) {
        return;
    }
    gs::set_strip_tag(0);
    static uint64_t why[6];
    static const bool why_log = std::getenv("IMOQ_HMESH_WHY") != nullptr;
    auto note = [&](int k) {
        why[k]++;
        uint64_t total = why[0] + why[1] + why[2] + why[3] + why[4] + why[5];
        if (why_log && total % 20000 == 0) {
            ps2_log("[native] meshes for frames between: %llu sent, %llu no partner, %llu still, %llu lit without its vertices, %llu behind the eye, %llu other",
                (unsigned long long)why[0], (unsigned long long)why[1], (unsigned long long)why[2], (unsigned long long)why[3], (unsigned long long)why[4], (unsigned long long)why[5]);
        }
    };
    const PcStaticMesh& m = in.m;
    RecSeen seen { m.vertex, m.vertexNum, {}, false, m.clip };
    std::memcpy(seen.mat, m.localScreen, sizeof seen.mat);
    seen.ord = g_rec_count[m.vertex]++;
    seen.camera = m.camera != 0;
    if (seen.camera) {
        std::memcpy(seen.lw, m.localWorld, sizeof seen.lw);
        std::memcpy(seen.wv, m.worldView, sizeof seen.wv);
        std::memcpy(seen.vs, m.viewScreen, sizeof seen.vs);
    }
    g_rec_cur.push_back(seen);
    // Its partner in the frame before. The game draws the same models in the same order each
    // frame, so first the draw of the same vertices that came as many draws in (copies of one
    // model, a town's banners or walls, kept apart: matched by where they lay, the nearest copy
    // could be another, and the frame between drew it halfway between the two: ghosts, or a wall
    // passing through the view). It must lie within 256 pixels on screen of where this one does.
    // Else, when the draws don't line up (a copy came into view or left), the nearest copy within
    // 64 pixels.
    const RecSeen* best = nullptr;
    // How far a partner's matrix puts the mesh from where this one does: the most any vertex in
    // front of the eye under both moved on screen, in pixels; negative when none is. A mesh beside
    // a turning camera moves far (its points swing across the view, and the matrices blended put
    // them halfway, in the middle of it: a wall passing through the frame between), as does
    // another copy of the model; a floor walked over doesn't.
    auto apart = [&](const float (&a)[4][4], const float (&b)[4][4]) {
        float most = -1.0f;
        for (uint32_t v = 0; v < m.vertexNum; v++) {
            float x = m.vertex[v * 3] / 4096.0f, y = m.vertex[v * 3 + 1] / 4096.0f, z = m.vertex[v * 3 + 2] / 4096.0f;
            float wa = x * a[0][3] + y * a[1][3] + z * a[2][3] + a[3][3];
            float wb = x * b[0][3] + y * b[1][3] + z * b[2][3] + b[3][3];
            if (!(wa > 1e-6f) || !(wb > 1e-6f)) {
                continue;
            }
            float ax = (x * a[0][0] + y * a[1][0] + z * a[2][0] + a[3][0]) / wa, ay = (x * a[0][1] + y * a[1][1] + z * a[2][1] + a[3][1]) / wa;
            float bx = (x * b[0][0] + y * b[1][0] + z * b[2][0] + b[3][0]) / wb, by = (x * b[0][1] + y * b[1][1] + z * b[2][1] + b[3][1]) / wb;
            most = std::max(most, std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by)));
        }
        return most;
    };
    // A mesh that stayed where it was in the world (a town's walls and floors, near or far): the
    // draw of the same vertices with the same placement, exactly. The frames between then move the
    // camera (gs.cpp: hmesh_draw), so a near wall turns with it instead of swinging across the view.
    if (seen.camera) {
        for (RecSeen& r : g_rec_prev) {
            if (r.vertex == m.vertex && r.n == m.vertexNum && !r.used && r.camera && std::memcmp(r.lw, seen.lw, sizeof r.lw) == 0) {
                best = &r;
                if (r.ord == seen.ord) {
                    break; // (the same draw, of copies placed alike)
                }
            }
        }
    }
    for (RecSeen& r : g_rec_prev) {
        if (best) {
            break;
        }
        if (r.vertex != m.vertex || r.n != m.vertexNum || r.used || r.ord != seen.ord) {
            continue;
        }
        float d = apart(seen.mat, r.mat);
        if (d >= 0.0f && d <= 256.0f) {
            best = &r;
        }
        break;
    }
    if (!best) {
        float best_d = 64.0f;
        for (RecSeen& r : g_rec_prev) {
            if (r.vertex != m.vertex || r.n != m.vertexNum || r.used) {
                continue;
            }
            float d = apart(seen.mat, r.mat);
            if (d >= 0.0f && d <= best_d) {
                best_d = d;
                best = &r;
            }
        }
    }
    if (!best) {
        note(1);
        return;
    }
    const_cast<RecSeen*>(best)->used = true;
    if (std::memcmp(best->mat, m.localScreen, sizeof best->mat) == 0) {
        note(2);
        return; // (it didn't move: between, it's drawn as it is)
    }
    if (in.lit && seen_verts.size() != m.vertexNum) {
        note(3);
        return; // (not one vertex out per vertex in: no colours to keep)
    }
    static std::vector<gs::HMeshVertex> hv;
    hv.resize(m.vertexNum);
    for (uint32_t v = 0; v < m.vertexNum; v++) {
        gs::HMeshVertex& o = hv[v];
        o.x = itof(static_cast<int32_t>(m.vertex[v * 3 + 0]), 1.0f / 4096.0f);
        o.y = itof(static_cast<int32_t>(m.vertex[v * 3 + 1]), 1.0f / 4096.0f);
        o.z = itof(static_cast<int32_t>(m.vertex[v * 3 + 2]), 1.0f / 4096.0f);
        if (in.has_st) {
            o.s = itof(static_cast<int32_t>(static_cast<uint32_t>(m.st[v * 2 + 0]) + in.row[0]), 1.0f / 4096.0f);
            o.t = itof(static_cast<int32_t>(static_cast<uint32_t>(m.st[v * 2 + 1]) + in.row[1]), 1.0f / 4096.0f);
            o.qb = fval(static_cast<uint32_t>(m.st[v * 2 + 0]) + in.row[2]);
        }
        else {
            o.s = o.t = 0.0f;
            o.qb = 1.0f;
        }
        if (in.lit) {
            const gs::DirectVertex& d = seen_verts[v];
            o.r = d.r;
            o.g = d.g;
            o.b = d.b;
            o.a = d.a;
            o.adc = d.adc;
        }
        else {
            uint8_t c[4];
            for (int k = 0; k < 4; k++) {
                c[k] = in.default_color ? 128 : m.color[v * 4 + k];
            }
            o.r = c[0];
            o.g = c[1];
            o.b = c[2];
            o.a = static_cast<uint8_t>(ftoi(mul(static_cast<float>(c[3]), m.t), 1.0f));
            uint32_t flag = static_cast<uint32_t>(static_cast<int32_t>(m.normal[v * 4 + 3]));
            o.adc = static_cast<uint8_t>(((((flag & 0xffff) + 0x7fff) & 0xffff) >> 15) & 1);
        }
    }
    gs::HMeshHead head {};
    std::memcpy(head.prev, best->mat, sizeof head.prev);
    std::memcpy(head.cur, m.localScreen, sizeof head.cur);
    if (best->camera && seen.camera) {
        head.camera = 1;
        std::memcpy(head.lw[0], best->lw, sizeof head.lw[0]);
        std::memcpy(head.lw[1], seen.lw, sizeof head.lw[1]);
        std::memcpy(head.wv[0], best->wv, sizeof head.wv[0]);
        std::memcpy(head.wv[1], seen.wv, sizeof head.wv[1]);
        std::memcpy(head.vs[0], best->vs, sizeof head.vs[0]);
        std::memcpy(head.vs[1], seen.vs, sizeof head.vs[1]);
    }
    std::memcpy(head.fog, m.fog, sizeof head.fog);
    head.prim = static_cast<int64_t>((m.primTag >> 15) & 0x7ff);
    head.n = m.vertexNum;
    note(0);
    gs::draw_hmesh(tag, head, hv.data());
}
