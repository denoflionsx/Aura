// Vector units: an interpreter for VU microprograms. The game uploads its VU1 microcode
// (ccInitDL's MPG packets) and runs it per batch of geometry; VU0 runs one bounding-box
// program. Execution is synchronous: a VIF MSCAL runs the program to its E bit.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ps2::vu {

// Clang lowers these four lanes to SSE, NEON or wasm SIMD.
using Float4 = float __attribute__((ext_vector_type(4)));
using Word4 = uint32_t __attribute__((ext_vector_type(4)));

inline Word4 Clamp_Bits(Word4 bits)
{
    Word4 exponent = bits & 0x7f800000u;
    Word4 sign = bits & 0x80000000u;
    return exponent == 0 ? sign : exponent == 0x7f800000u ? sign | 0x7f7fffffu : bits;
}

inline Float4 vf4(Float4 value)
{
    return __builtin_bit_cast(Float4, Clamp_Bits(__builtin_bit_cast(Word4, value)));
}

union Vec {
    float f[4];
    uint32_t u[4];
    int32_t i[4];
};

struct Vu {
    int index;           // 0 or 1
    uint32_t micro_size; // bytes of micro memory: 4 KB (VU0) / 16 KB (VU1)
    uint32_t data_qwc;   // quadwords of data memory: 256 (VU0) / 1024 (VU1)

    Vec vf[32];
    uint16_t vi[16];
    Vec acc;
    float i_reg, q, p;
    uint32_t r;
    uint32_t mac, status, clip; // as visible to flag instructions
    uint32_t tpc;               // where the last program stopped (MSCNT continues here)
    uint32_t micro_gen;         // bumped when micro memory changes (decode cache)

    // VU1's double-buffer registers, set by VIF1 (TOP/ITOP read by XTOP/XITOP).
    uint32_t top, itop;

    alignas(16) uint8_t micro[16384];
    alignas(16) uint8_t data[16384];
};

Vu& vu0();
Vu& vu1();

void reset(Vu& vu);

// Runs from byte address `pc` in micro memory until the E bit (plus its delay slot).
void run(Vu& vu, uint32_t pc);

extern uint64_t g_pairs_run; // instruction pairs executed (benchmarks)

// Captures the next 5000 VU1 program runs to vu_capture_<game frame>.bin (tools/vu_bench).
void request_capture();

// Profiling aid: the JIT's code-address -> (pc, stage) map collected with VU_JIT_MAP set.
void dump_jit_map(const char* path);

// Ahead-of-time compilation (port/ps2/vu_aot.inc): one program to generate.
struct AotRequest {
    std::string name;
    uint32_t entry;                   // byte address
    std::vector<uint32_t> jr_targets; // register-jump targets seen at run time
};
bool aot_generate_file(const Vu& state, const std::vector<AotRequest>& reqs, const char* path);

} // namespace ps2::vu
