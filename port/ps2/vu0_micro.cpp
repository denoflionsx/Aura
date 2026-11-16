// VU0 microprograms the game starts with vcallms(r): they run on the VU interpreter
// (port/ps2/vu.cpp) from the microcode the game uploads through VIF0 at boot.
#include "ps2/ps2_log.h"
#include "ps2/vu.h"

#include <cstring>

namespace {

void load(ps2::vu::Vec& r, const float v[4])
{
    std::memcpy(r.f, v, sizeof(r.f));
}

} // namespace

// _ccCheckBoundingBoxEx (libcc3d.cpp): the box corners against the clip and scissor
// volumes. Returns VI1: 0 = outside, 1 = crosses the clip volume (draw with clipping),
// 2 = inside (draw without clipping). Register use follows the original lqc2/vcallmsr.
extern "C" int PC_VU0CheckBoundingBox(float vec[][4], float clipMin[4], float clipMax[4], float scissorMin[4], float scissorMax[4],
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
