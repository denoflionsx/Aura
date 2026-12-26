// Native VU0 bounds checks with an interpreter fallback.
#include "ps2/ps2_log.h"
#include "ps2/vu.h"
#include "system/vucode.h"

#include <cstdlib>
#include <cstring>

namespace {

using ps2::vu::Float4;
using ps2::vu::Word4;
using ps2::vu::vf4;

Float4 Read_Vector(const float* source)
{
    Float4 value;
    std::memcpy(&value, source, sizeof(value));
    return vf4(value);
}

Float4 Read_Limit(const float* source)
{
    Float4 limit = Read_Vector(source);
    limit.w += 0.0f; // VU ADDx.w clears negative zero.
    return limit;
}

// mc0_CheckBoundingBox and mc0_CheckBoundingBoxShadow. Clamp each product before accumulating.
int Check_Bounds(
    const float bounds[][4], const float* clip_min, const float* clip_max, const float* scissor_min, const float* scissor_max,
    const float screen[][4], bool shadow, Float4& vf21
)
{
    const Float4 clip_low = Read_Limit(clip_min);
    const Float4 clip_high = Read_Limit(clip_max);
    const Float4 scissor_low = Read_Limit(scissor_min);
    const Float4 scissor_high = Read_Limit(scissor_max);
    const Float4 x = Read_Vector(screen[0]);
    const Float4 y = Read_Vector(screen[1]);
    const Float4 z = Read_Vector(screen[2]);
    const Float4 offset = Read_Vector(screen[3]);
    Word4 clip = ~Word4 {};
    Word4 low {};
    Word4 high {};

    // The shadow program's ADD.w leaves the previous VF21.xyz as its second maximum.
    const Float4 previous = vf4(vf21);
    const int passes = shadow ? 2 : 1;
    for (int pass = 0; pass < passes; ++pass) {
        const Float4 minimum = Read_Vector(bounds[pass * 2]);
        const Float4 maximum = pass ? previous : Read_Vector(bounds[1]);
        const Float4 left = vf4(x * minimum.x);
        const Float4 right = vf4(x * maximum.x);
        const Float4 bottom = vf4(y * minimum.y);
        const Float4 top = vf4(y * maximum.y);
        const Float4 depth[] = { vf4(z * minimum.z), vf4(z * maximum.z) };
        const Float4 plane[] = { vf4(left + bottom), vf4(right + bottom), vf4(left + top), vf4(right + top) };
        for (int corner = 0; corner < 8; ++corner) {
            vf21 = vf4(vf4(plane[corner & 3] + depth[corner >> 2]) + offset);
            const Float4 scale = { vf21.w, vf21.w, 0.0f, 1.0f };
            clip &= __builtin_bit_cast(Word4, vf4(clip_low * scale) - vf21);
            clip &= __builtin_bit_cast(Word4, vf21 - vf4(clip_high * scale));
            low |= __builtin_bit_cast(Word4, vf4(scissor_low * scale) - vf21);
            high |= __builtin_bit_cast(Word4, vf21 - vf4(scissor_high * scale));
        }
    }
    // Only the sign bits of x, y and w contribute to the VU flags.
    auto all = [](Word4 flags) {
        return (flags.x & flags.y & flags.w) >> 31;
    };
    return !all(low & high) ? 0 : all(clip) ? 1 : 2;
}

} // namespace

extern "C" int PC_VU0CheckBoundingBoxInterpreted(
    float bounds[][4], float clip_min[4], float clip_max[4], float scissor_min[4], float scissor_max[4], float screen[][4], int program
)
{
    auto& vu = ps2::vu::vu0();
    static constexpr uint8_t empty[16] {};
    const uint64_t address = static_cast<uint32_t>(program) * 8ull;
    if (address > vu.micro_size - sizeof(empty) || std::memcmp(vu.micro + address, empty, sizeof(empty)) == 0) {
        PS2_UNIMPLEMENTED("VU0 bounding box before its microcode was uploaded (box treated as crossing the view)");
        return 1;
    }
    std::memcpy(vu.vf + 1, screen, 4 * sizeof(*screen));
    std::memcpy(vu.vf[13].f, clip_min, sizeof(vu.vf[13]));
    std::memcpy(vu.vf[14].f, clip_max, sizeof(vu.vf[14]));
    std::memcpy(vu.vf[15].f, scissor_min, sizeof(vu.vf[15]));
    std::memcpy(vu.vf[16].f, scissor_max, sizeof(vu.vf[16]));
    std::memcpy(vu.vf + 18, bounds, 3 * sizeof(*bounds));
    ps2::vu::run(vu, static_cast<uint32_t>(address));
    return static_cast<int16_t>(vu.vi[1]);
}

extern "C" int PC_VU0CheckBoundingBox(
    float bounds[][4], float clip_min[4], float clip_max[4], float scissor_min[4], float scissor_max[4], float screen[][4], int program
)
{
    const bool shadow = program == (mc0_CheckBoundingBoxShadow >> 3);
    if (!shadow && program != (mc0_CheckBoundingBox >> 3)) {
        return PC_VU0CheckBoundingBoxInterpreted(bounds, clip_min, clip_max, scissor_min, scissor_max, screen, program);
    }
    auto& previous = ps2::vu::vu0().vf[21];
    Float4 vf21 = __builtin_bit_cast(Float4, previous);
    const int result = Check_Bounds(bounds, clip_min, clip_max, scissor_min, scissor_max, screen, shadow, vf21);
    static const bool check = [] {
        const char* value = std::getenv("IMOQ_VU0_CHECK");
        return value && *value && *value != '0';
    }();
    if (!check) {
        previous = __builtin_bit_cast(ps2::vu::Vec, vf21);
        return result;
    }
    const int reference = PC_VU0CheckBoundingBoxInterpreted(bounds, clip_min, clip_max, scissor_min, scissor_max, screen, program);
    const bool different = std::memcmp(&previous, &vf21, sizeof(vf21)) != 0;
    static int logged;
    if ((reference != result || different) && logged++ < 20) {
        ps2_log("[vu0] bounding box (%s): native %d, interpreter %d%s", shadow ? "shadow" : "normal", result, reference, different ? ", VF21 differs" : "");
    }
    return reference;
}
