// VU0 microprograms the game starts with vcallms(r): they run on the VU interpreter
// (port/ps2/vu.cpp) from the microcode the game uploads through VIF0 at boot.
#include "ps2/ps2_log.h"
#include "ps2/vu.h"

#include <cstdlib>
#include <cstring>

extern "C" int PC_VU0CheckBoundingBoxInterpreted(float vec[][4], float clipMin[4], float clipMax[4], float scissorMin[4], float scissorMax[4],
    float localScreen[][4], int func);

namespace {

void load(ps2::vu::Vec& r, const float v[4])
{
    std::memcpy(r.f, v, sizeof(r.f));
}

} // namespace

// _ccCheckBoundingBoxEx (libcc3d.cpp): the box corners against the clip and scissor
// volumes. Returns VI1: 0 = outside, 1 = crosses the clip volume (draw with clipping),
// 2 = inside (draw without clipping). Register use follows the original lqc2/vcallmsr.
// ---- The bounding-box programs in C++ (docs/modernization.md, milestone 1) ----
//
// ccInitDL.dsm's mc0_CheckBoundingBox and mc0_CheckBoundingBoxShadow, step for step, with the VU's
// float rules as the interpreter has them: operands clamp as read (denormals as zero, infinities
// and NaNs as the largest magnitude), a product clamps before it is accumulated, results clamp
// (overflow to the largest magnitude, underflow to a signed zero), and a sign flag is the result's
// sign bit. The box's corners (min/max from vec[0], vec[1]) are transformed by localScreen, and
// each is tested against the clip volume (VI09) and the scissor volume (VI10), the volumes' x and y
// scaled by the corner's w. The shadow program's second eight corners come from vec[2] and what
// VF21 held from the previous call (it means vec[2] added to min and max but adds the w lane
// only): VF21 is kept here between calls, as the VU keeps it.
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

float rd(float f) // an operand as the VU reads it
{
    uint32_t u = fbits(f), e = u & 0x7f800000u;
    return e == 0 ? fval(u & 0x80000000u) : e == 0x7f800000u ? fval((u & 0x80000000u) | 0x7f7fffffu) : f;
}

float wr(float r) // a result as the VU writes it
{
    uint32_t u = fbits(r), e = u & 0x7f800000u;
    return e == 0x7f800000u ? fval((u & 0x80000000u) | 0x7f7fffffu) : e == 0 ? fval(u & 0x80000000u) : r;
}

bool neg(float r) // its sign flag
{
    return (fbits(r) & 0x80000000u) != 0;
}

float g_vf21[4]; // VF21 during a call (the last corner transformed): loaded from the VU and stored back

int bbox_native(float vec[][4], float clipMin[4], float clipMax[4], float scissorMin[4], float scissorMax[4], float localScreen[][4], bool shadow)
{
    float corners[16][3];
    const float* a = vec[0];
    const float* b = vec[1];
    int n = 8;
    for (int pass = 0; pass < (shadow ? 2 : 1); pass++) {
        if (pass == 1) { // vec[2] and VF21's last value (xyz: the program adds into the w lane only)
            a = vec[2];
            b = g_vf21;
            n = 16;
        }
        for (int c = 0; c < 8; c++) { // x from b with bit 0, y bit 1, z bit 2 (ccInitDL.dsm's stores)
            float* k = corners[pass * 8 + c];
            k[0] = c & 1 ? b[0] : a[0];
            k[1] = c & 2 ? b[1] : a[1];
            k[2] = c & 4 ? b[2] : a[2];
        }
    }
    if (shadow) {
        g_vf21[3] = wr(rd(vec[1][3]) + rd(vec[2][3])); // ADD.w VF21, VF19, VF20
    }
    // ADDx.w: the volumes' w lanes (plus VF00.x, 0)
    float w28 = wr(rd(clipMin[3]) + 0.0f), w29 = wr(rd(clipMax[3]) + 0.0f), w30 = wr(rd(scissorMin[3]) + 0.0f), w31 = wr(rd(scissorMax[3]) + 0.0f);
    unsigned vi09 = 0xd0, vi10 = 0;
    for (int c = 0; c < n; c++) {
        const float* k = corners[c];
        float p[4];
        for (int l = 0; l < 4; l++) {
            float acc = wr(rd(localScreen[0][l]) * rd(k[0]));               // MULAx
            acc = wr(rd(acc) + rd(rd(localScreen[1][l]) * rd(k[1])));       // MADDAy
            acc = wr(rd(acc) + rd(rd(localScreen[2][l]) * rd(k[2])));       // MADDAz
            p[l] = wr(rd(acc) + rd(rd(localScreen[3][l]) * 1.0f));          // MADDw (VF00.w)
        }
        float v28[4] = { wr(rd(clipMin[0]) * rd(p[3])), wr(rd(clipMin[1]) * rd(p[3])), 0, w28 }; // MULw.xy
        float v29[4] = { wr(rd(clipMax[0]) * rd(p[3])), wr(rd(clipMax[1]) * rd(p[3])), 0, w29 };
        float v30[4] = { wr(rd(scissorMin[0]) * rd(p[3])), wr(rd(scissorMin[1]) * rd(p[3])), 0, w30 };
        float v31[4] = { wr(rd(scissorMax[0]) * rd(p[3])), wr(rd(scissorMax[1]) * rd(p[3])), 0, w31 };
        // SUBA.xyw: sign flags x 0x80, y 0x40, w 0x10, read four cycles on by the FMANDs
        auto flags = [](const float* s, const float* t) {
            unsigned f = 0;
            f |= neg(rd(s[0]) - rd(t[0])) ? 0x80 : 0;
            f |= neg(rd(s[1]) - rd(t[1])) ? 0x40 : 0;
            f |= neg(rd(s[3]) - rd(t[3])) ? 0x10 : 0;
            return f;
        };
        vi09 &= flags(v28, p);
        vi09 &= flags(p, v29);
        unsigned vi11 = flags(v30, p) & 0xd0, vi12 = flags(p, v31) & 0xd0;
        vi10 |= vi11 | (vi12 << 4);
        std::memcpy(g_vf21, p, sizeof p);
    }
    return vi10 != 0xdd0 ? 0 : vi09 == 0xd0 ? 1 : 2;
}

} // namespace

extern "C" int PC_VU0CheckBoundingBox(float vec[][4], float clipMin[4], float clipMax[4], float scissorMin[4], float scissorMax[4],
    float localScreen[][4], int func)
{
    ps2::vu::Vu& vu = ps2::vu::vu0();
    // Which program: the shadow one opens with an FMAC (ADD.w), the other with an upper NOP.
    static int normal_func = -1, shadow_func = -1;
    uint32_t pc0 = static_cast<uint32_t>(func) * 8;
    if (func != normal_func && func != shadow_func && pc0 + 8 <= vu.micro_size) {
        uint32_t upper;
        std::memcpy(&upper, vu.micro + pc0 + 4, 4);
        ((upper & 0x7ff) == 0x2ff ? normal_func : shadow_func) = func;
        ps2_log("[vu0] bounding box program at %d: %s (in C++)", func, (upper & 0x7ff) == 0x2ff ? "the normal one" : "the shadow one");
    }
    static int check = -1; // IMOQ_VU0_CHECK=1: the interpreter too, and any difference logged
    if (check < 0) {
        const char* e = std::getenv("IMOQ_VU0_CHECK");
        check = e && *e && *e != '0' ? 1 : 0;
    }
    if (func == normal_func || func == shadow_func) {
        // VF21 as the VU holds it, and back after: the interpreted program (another func, the
        // check) and any other microcode see what this left there.
        float vf21_before[4];
        std::memcpy(vf21_before, vu.vf[21].f, sizeof vf21_before);
        std::memcpy(g_vf21, vf21_before, sizeof g_vf21);
        int native = bbox_native(vec, clipMin, clipMax, scissorMin, scissorMax, localScreen, func == shadow_func);
        std::memcpy(vu.vf[21].f, g_vf21, sizeof g_vf21);
        if (!check) {
            return native;
        }
        std::memcpy(vu.vf[21].f, vf21_before, sizeof vf21_before); // the interpreter from the same state
        int interp = PC_VU0CheckBoundingBoxInterpreted(vec, clipMin, clipMax, scissorMin, scissorMax, localScreen, func);
        static int logged;
        if ((interp != native || std::memcmp(vu.vf[21].f, g_vf21, sizeof g_vf21) != 0) && logged++ < 20) {
            ps2_log("[vu0] bounding box (%s): native %d, interpreter %d%s", func == shadow_func ? "shadow" : "normal", native, interp,
                std::memcmp(vu.vf[21].f, g_vf21, sizeof g_vf21) ? ", VF21 differs" : "");
        }
        return interp;
    }
    return PC_VU0CheckBoundingBoxInterpreted(vec, clipMin, clipMax, scissorMin, scissorMax, localScreen, func);
}

// The interpreter's way: the microcode the game uploaded (IMOQ_VU0_CHECK compares with it).
extern "C" int PC_VU0CheckBoundingBoxInterpreted(float vec[][4], float clipMin[4], float clipMax[4], float scissorMin[4], float scissorMax[4],
    float localScreen[][4], int func)
{
    ps2::vu::Vu& vu = ps2::vu::vu0();
    uint32_t pc = static_cast<uint32_t>(func) * 8;
    static const uint8_t zero[16] = {};
    if (pc + 16 > vu.micro_size || std::memcmp(vu.micro + pc, zero, sizeof(zero)) == 0) {
        PS2_UNIMPLEMENTED("VU0 bounding box before its microcode was uploaded (box treated as crossing the view)");
        return 1;
    }
    load(vu.vf[13], clipMin);
    load(vu.vf[14], clipMax);
    load(vu.vf[15], scissorMin);
    load(vu.vf[16], scissorMax);
    for (int i = 0; i < 4; i++) {
        load(vu.vf[1 + i], localScreen[i]);
    }
    for (int i = 0; i < 3; i++) {
        load(vu.vf[18 + i], vec[i]);
    }
    ps2::vu::run(vu, pc);
    return static_cast<int16_t>(vu.vi[1]);
}
