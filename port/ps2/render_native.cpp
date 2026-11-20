// The render-command layer's executors (port/include/pc_render.h): each does what the VIF
// packets and VU1 microcode it replaces did, on the same float rules (the interpreter's: operands
// and results clamped as the VU does, Q and register reads in program order), and hands the GS
// the same packets. docs/modernization.md, milestone 5, stage 1.
#include "pc_render.h"

#include "ps2/gs.h"
#include "ps2/vif.h"
#include "ps2/vu.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>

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

alignas(16) uint32_t g_out[1024 * 4]; // one batch's GIF packet (as VU1 data memory would hold it)

} // namespace

extern "C" int PC_NativeRender(void)
{
    static const int on = [] {
        const char* e = std::getenv("IMOQ_NATIVE_RENDER");
        return e && *e == '0' ? 0 : 1;
    }();
    return on;
}

// mc_SetObjParam, then per batch of 48 vertices the VIF unpacks of ccModelDmaTag_Set* (positions
// V3-16, the normal's strip flag into the position's w through STMASK, colors V4-8 unsigned, ST
// V2-16 unsigned in offset mode adding the material's UV offset from ROW), mc01_Start00/01 and
// mc_DrawTriFast: each vertex transformed by localScreen and divided by w, its ST times Q, its
// alpha times t, its fog fogB + w * fogA clamped to [fogMin, fogMax].
extern "C" void PC_RenderStaticMesh(void* p)
{
    const PcStaticMesh& m = *static_cast<const PcStaticMesh*>(p);
    // The material packet's GS registers (DIRECT).
    {
        alignas(16) uint64_t gif[9][2];
        gif[0][0] = 8 | 0x8000 | (1ull << 60);
        gif[0][1] = 0xE;
        std::memcpy(&gif[1][0], m.gsRegs, sizeof m.gsRegs);
        gs::gif_path(2, gif, 9);
    }
    const bool has_st = !(m.type & 0x400);
    const bool default_color = (m.type & 0x200) != 0;
    const uint32_t row[4] = { (m.uv >> 4) & 0xff, (m.uv >> 20) & 0xff, fbits(1.0f / 16.0f), fbits(1.0f) };
    const float t = m.t;
    const float fog_min = m.fog[0], fog_max = m.fog[1], fog_b = m.fog[2], fog_a = m.fog[3];
    const float(*M)[4] = m.localScreen;
    // VU1 memory and VIF1's double buffer as the packets left them: the object parameters at qw 8,
    // mc_SetObjParam's call, then each batch's unpacks and call.
    ps2::vu::Vu& vu = ps2::vu::vu1();
    auto qw = [&](uint32_t a) { return reinterpret_cast<uint32_t*>(vu.data + (a & (vu.data_qwc - 1)) * 16); };
    std::memcpy(qw(8), m.objParam, 16);
    std::memcpy(qw(9), m.objParam + 4, 16);
    ps2::vif::vif1_program_call(-1);
    int batches = 0;
    for (uint32_t first = 0; first < m.vertexNum; first += kBatch, batches++) {
        uint32_t n = m.vertexNum - first < static_cast<uint32_t>(kBatch) ? m.vertexNum - first : kBatch;
        const uint32_t tops = ps2::vif::vif1_tops();
        {
            uint32_t* h = qw(tops);
            h[0] = n | 0x8000;
            h[1] = 0x40000000u;
            h[2] = kRegs;
            h[3] = 0;
        }
        for (uint32_t j = 0; j < n; j++) {
            uint32_t v = first + j;
            uint32_t* pq = qw(tops + 9 + j * 4);
            for (int c = 0; c < 3; c++) {
                pq[c] = static_cast<uint32_t>(static_cast<int32_t>(m.vertex[v * 3 + c]));
            }
            pq[3] = static_cast<uint32_t>(static_cast<int32_t>(m.normal[v * 4 + 3]));
            uint32_t* cq = qw(tops + 10 + j * 4);
            for (int c = 0; c < 4; c++) {
                cq[c] = default_color ? 128u : m.color[v * 4 + c];
            }
            if (has_st) {
                uint32_t* sq = qw(tops + 11 + j * 4);
                sq[0] = static_cast<uint32_t>(m.st[v * 2 + 0]) + row[0];
                sq[1] = static_cast<uint32_t>(m.st[v * 2 + 1]) + row[1];
                sq[2] = static_cast<uint32_t>(m.st[v * 2 + 0]) + row[2];
                sq[3] = static_cast<uint32_t>(m.st[v * 2 + 1]) + row[3];
            }
        }
        uint32_t* o = g_out;
        o[0] = n | 0x8000;                         // NLOOP, EOP
        o[1] = first == 0 ? m.primTag : 0x40000000u; // NREG 4; the first batch sets PRIM
        o[2] = kRegs;
        o[3] = 0;
        o += 4;
        // The ACC.w the fog starts from: VF00.w * fogB.
        const float fog_acc = mul(1.0f, fog_b);
        for (uint32_t j = 0; j < n; j++, o += 16) {
            uint32_t v = first + j;
            float x = itof(m.vertex[v * 3 + 0], 1.0f / 4096.0f);
            float y = itof(m.vertex[v * 3 + 1], 1.0f / 4096.0f);
            float z = itof(m.vertex[v * 3 + 2], 1.0f / 4096.0f);
            float pos[4];
            for (int c = 0; c < 4; c++) {
                float acc = mul(M[0][c], x);
                acc = madd(acc, M[1][c], y);
                acc = madd(acc, M[2][c], z);
                pos[c] = madd(acc, M[3][c], 1.0f);
            }
            float q = div(1.0f, pos[3]);
            // Fog, from w before the divide.
            float fog = madd(fog_acc, pos[3], fog_a);
            fog = vu_min(vu_max(fog, fog_min), fog_max);
            std::memset(o, 0, 64);
            o[3] = static_cast<uint32_t>(ftoi(fog, 16.0f));
            // ST: S and T scaled by 1/4096, the third component (Z from the V2 unpack plus ROW's
            // 1/16) as stored; all times Q.
            if (has_st) {
                uint32_t s = static_cast<uint32_t>(m.st[v * 2 + 0]) + row[0];
                uint32_t tt = static_cast<uint32_t>(m.st[v * 2 + 1]) + row[1];
                uint32_t sz = static_cast<uint32_t>(m.st[v * 2 + 0]) + row[2];
                float stv[3] = { itof(static_cast<int32_t>(s), 1.0f / 4096.0f), itof(static_cast<int32_t>(tt), 1.0f / 4096.0f), fval(sz) };
                for (int c = 0; c < 3; c++) {
                    float r = mul(stv[c], q);
                    std::memcpy(&o[4 + c], &r, 4);
                }
            }
            // RGBA: alpha times t.
            for (int c = 0; c < 4; c++) {
                int32_t ci = default_color ? 128 : m.color[v * 4 + c];
                float cf = itof(ci, 1.0f);
                if (c == 3) {
                    cf = mul(cf, t);
                }
                o[8 + c] = static_cast<uint32_t>(ftoi(cf, 1.0f));
            }
            // XYZ, and the strip flag's ADC (VI01 + 0x7fff into the 16-bit w).
            o[12] = static_cast<uint32_t>(ftoi(mul(pos[0], q), 16.0f));
            o[13] = static_cast<uint32_t>(ftoi(mul(pos[1], q), 16.0f));
            o[14] = static_cast<uint32_t>(ftoi(mul(pos[2], q), 16.0f));
            int32_t flag = m.normal[v * 4 + 3];
            o[15] = ((static_cast<uint32_t>(flag) & 0xffff) + 0x7fff) & 0xffff;
        }
        gs::gif_kick_path1(g_out, 1024, 0);
        ps2::vif::vif1_program_call(kTriOffs[batches & 1]);
    }
    // VIF1's registers as the replaced packets left them.
    ps2::vif::Vif1After after {};
    after.cl = 4;
    after.wl = 4; // the chain's closing STCYCL
    after.mode = has_st ? 1 : 0;
    after.mask = 0x3F3F3F3F;
    std::memcpy(after.row, row, sizeof row);
    ps2::vif::vif1_after_native(after);
}
