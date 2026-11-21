// VU interpreter. Each 64-bit instruction pair (upper FMAC op, lower op) issues in one
// cycle; the model tracks what microcode relies on:
//   - VF results take 4 cycles; an instruction reading one earlier stalls (hardware
//     interlock), which shifts the timing below. ACC is forwarded and never stalls.
//   - Q (DIV/SQRT/RSQRT) and P (EFU) arrive after their latencies; reads before that see
//     the old value, WAITQ/WAITP stall.
//   - MAC, status and clip flags become visible to flag instructions 4 cycles after the
//     FMAC that produced them (queued with that cycle; landed when a flag instruction
//     reads them, at the end, or when the queue fills).
//   - Branches and the E bit have one delay slot; the I bit makes the lower word a float
//     immediate for I, visible from the next pair on (the same pair's upper op reads the old I).
//   - VU floats have no infinities, NaNs or denormals: operands and results clamp.
// Semantics follow the VU User's Manual (as reproduced by PCSX2's interpreter tables).
// VU1 programs normally run recompiled to x86-64 (vu_jit.inc), with the same model.
#include <atomic>
#include <set>
#include <string>
#include "ps2/vu.h"

#include "ps2/gs.h"
#include "ps2/perf.h"
#include "ps2/ps2_log.h"
#if defined(__x86_64__) && !defined(IMOQ_NO_VU_JIT)
#include "ps2/x86_emit.h"
#define IMOQ_VU_JIT 1
#endif

#include <algorithm>
#if defined(__aarch64__)
#include <sse2neon.h> // (the SSE intrinsics as NEON: third_party/sse2neon)
#else
#include <xmmintrin.h>
#endif
#include <array>
#include <memory>
#include <vector>
#include <chrono>
#include <utility>
#include <cfloat>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#if !defined(__aarch64__)
#include <smmintrin.h>
#endif

namespace ps2::vu {

std::atomic<bool> g_vu_capture_requested { false };

void request_capture()
{
    g_vu_capture_requested = true;
}

namespace {

Vu g_vu0;
Vu g_vu1;

constexpr int kAcc = 32; // index for ACC in the readiness table
constexpr uint8_t kNoReg = 33; // readiness slot that is never written

inline uint32_t fbits(float f)
{
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}

inline float bitsf(uint32_t u)
{
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}

// Operand clamp: denormals read as zero, infinities/NaNs as the largest magnitude.
inline float vf(float f)
{
    uint32_t u = fbits(f);
    uint32_t e = u & 0x7f800000u;
    if (e == 0) {
        return bitsf(u & 0x80000000u);
    }
    if (e == 0x7f800000u) {
        return bitsf((u & 0x80000000u) | 0x7f7fffffu);
    }
    return f;
}

// The same clamp on four lanes.
inline __m128 vf4(__m128 x)
{
    const __m128i u = _mm_castps_si128(x);
    const __m128i exp_mask = _mm_set1_epi32(0x7f800000);
    const __m128i sign = _mm_and_si128(u, _mm_set1_epi32(static_cast<int>(0x80000000u)));
    const __m128i e = _mm_and_si128(u, exp_mask);
    const __m128i den = _mm_cmpeq_epi32(e, _mm_setzero_si128());
    const __m128i inf = _mm_cmpeq_epi32(e, exp_mask);
    __m128i r = _mm_blendv_epi8(u, sign, den);
    r = _mm_blendv_epi8(r, _mm_or_si128(sign, _mm_set1_epi32(0x7f7fffff)), inf);
    return _mm_castsi128_ps(r);
}

inline __m128 load4(const float* f)
{
    return _mm_loadu_ps(f);
}

// Lane masks for a dest field (x = lane 0 = dest bit 3).
struct DestMasks {
    __m128i m[16];
    DestMasks()
    {
        for (int d = 0; d < 16; d++) {
            m[d] = _mm_setr_epi32(d & 8 ? -1 : 0, d & 4 ? -1 : 0, d & 2 ? -1 : 0, d & 1 ? -1 : 0);
        }
    }
};
const DestMasks kDest;

// movemask lane bits (lane i = bit i) to MAC field bits (x = bit 3).
constexpr uint8_t kRev4[16] = { 0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15 };

struct FlagUpdate {
    uint64_t ready;
    bool has_mac;
    uint32_t mac;
    bool has_clip;
    uint32_t clip;
};

// Per-run pipeline state.
struct Pipe {
    uint64_t cyc = 0;
    uint64_t ready[34] = {}; // VF0-31, ACC, and an always-ready slot (kNoReg)
    bool q_pending = false;
    float q_next = 0;
    uint32_t q_status = 0; // D/I bits arriving with Q
    uint64_t q_ready = 0;
    bool p_pending = false;
    float p_next = 0;
    uint64_t p_ready = 0;
    // Flag results are queued with the cycle they become visible and land lazily: when an
    // instruction reads the flags (settle_flags), at the end, or when the queue is full.
    // Readers see exactly the results due by their cycle, applied in order.
    static constexpr int kFlagQueue = 64;
    FlagUpdate flags[kFlagQueue];
    uint64_t next_retire = UINT64_MAX; // earliest cycle a pending Q or P result lands
    int nflags = 0;    // pending flag updates, a FIFO from flags_head (ready times only grow)
    int flags_head = 0;
    // MAC updates the recompiled code has landed without the status register (vu_jit.inc:
    // emit_push_mac): vu.mac is the last of them and mac_landed_or the OR of them all.
    // Status follows when anything may read it (fold_landed_macs), as each landing would
    // have set it: Z/S/U/O from the last MAC, their sticky bits from every one.
    bool macs_landed = false;
    uint32_t mac_landed_or = 0;
    uint32_t clip_now = 0; // clip register as the CLIP instruction sees it (shift chain)
    // XGKICK: the GIF reads the packet while the program runs on, about one quadword
    // every two cycles. Programs rely on it (the clipper kicks a packet, then fills in
    // its last quadwords), so the transfer advances with the cycle count.
    bool kick_pending = false;
    uint64_t kick_credit = 0; // cycles not yet spent on quadwords
    // Recompiled blocks: whether a pair in the block branched, and where to.
    bool jit_taken = false;
    uint32_t jit_target = 0;
};

struct Pair {
    uint32_t upper;
    uint32_t lower;
};

inline int dest_of(uint32_t op)
{
    return (op >> 21) & 15;
}
inline int ft_of(uint32_t op)
{
    return (op >> 16) & 31;
}
inline int fs_of(uint32_t op)
{
    return (op >> 11) & 31;
}
inline int fd_of(uint32_t op)
{
    return (op >> 6) & 31;
}
inline bool has(int dest, int field) // field 0 = x .. 3 = w
{
    return dest & (8 >> field);
}

// Writes FMAC results, computing the MAC flag (Z/S/U/O per field, x in the high bit).
uint32_t write_fmac_slow(Vec& d, int dest, const float r[4])
{
    const __m128i u = _mm_castps_si128(_mm_load_ps(r));
    const __m128i exp_mask = _mm_set1_epi32(0x7f800000);
    const __m128i sign_bit = _mm_set1_epi32(static_cast<int>(0x80000000u));
    const __m128i sign = _mm_and_si128(u, sign_bit);
    const __m128i e = _mm_and_si128(u, exp_mask);
    const __m128i over = _mm_cmpeq_epi32(e, exp_mask);
    const __m128i den = _mm_cmpeq_epi32(e, _mm_setzero_si128());
    const __m128i mant_nz = _mm_xor_si128(_mm_cmpeq_epi32(_mm_and_si128(u, _mm_set1_epi32(0x007fffff)), _mm_setzero_si128()), _mm_set1_epi32(-1));
    const __m128i under = _mm_and_si128(den, mant_nz);
    __m128i v = _mm_blendv_epi8(u, _mm_or_si128(sign, _mm_set1_epi32(0x7f7fffff)), over);
    v = _mm_blendv_epi8(v, sign, under);
    const __m128i zero = _mm_cmpeq_epi32(_mm_andnot_si128(sign_bit, v), _mm_setzero_si128());
    const __m128i lanes = kDest.m[dest & 15];
    // Masked store of the written fields.
    const __m128i old = _mm_loadu_si128(reinterpret_cast<const __m128i*>(d.u));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(d.u), _mm_blendv_epi8(old, v, lanes));
    const int lane_bits = _mm_movemask_ps(_mm_castsi128_ps(lanes));
    const uint32_t z = kRev4[_mm_movemask_ps(_mm_castsi128_ps(zero)) & lane_bits];
    const uint32_t sg = kRev4[_mm_movemask_ps(_mm_castsi128_ps(sign)) & lane_bits];
    const uint32_t un = kRev4[_mm_movemask_ps(_mm_castsi128_ps(under)) & lane_bits];
    const uint32_t ov = kRev4[_mm_movemask_ps(_mm_castsi128_ps(over)) & lane_bits];
    return z | (sg << 4) | (un << 8) | (ov << 12);
}
__attribute__((always_inline)) inline uint32_t write_fmac(Vec& d, int dest, const float r[4])
{
    const __m128i u = _mm_castps_si128(_mm_load_ps(r));
    const __m128i exp_mask = _mm_set1_epi32(0x7f800000);
    const __m128i e = _mm_and_si128(u, exp_mask);
    const __m128i lanes = kDest.m[dest & 15];
    const int lane_bits = _mm_movemask_ps(_mm_castsi128_ps(lanes));
    // Fast path: no written lane is zero, denormal, Inf or NaN (exponent 0 or 255), so the
    // value is stored as it is and only sign flags can be set.
    const __m128i special = _mm_or_si128(_mm_cmpeq_epi32(e, exp_mask), _mm_cmpeq_epi32(e, _mm_setzero_si128()));
    if (__builtin_expect((_mm_movemask_ps(_mm_castsi128_ps(special)) & lane_bits) == 0, 1)) {
        const __m128i old = _mm_loadu_si128(reinterpret_cast<const __m128i*>(d.u));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(d.u), _mm_blendv_epi8(old, u, lanes));
        return static_cast<uint32_t>(kRev4[_mm_movemask_ps(_mm_castsi128_ps(u)) & lane_bits]) << 4;
    }
    return write_fmac_slow(d, dest, r);
}

uint32_t status_from_mac(uint32_t mac)
{
    uint32_t s = 0;
    if (mac & 0x000f) {
        s |= 1;
    }
    if (mac & 0x00f0) {
        s |= 2;
    }
    if (mac & 0x0f00) {
        s |= 4;
    }
    if (mac & 0xf000) {
        s |= 8;
    }
    return s;
}

// Status from MAC updates landed without it (Pipe::macs_landed).
inline void fold_landed_macs(Vu& vu, Pipe& pp)
{
    if (pp.macs_landed) {
        uint32_t s = status_from_mac(vu.mac);
        vu.status = (vu.status & ~0xfu) | s | (status_from_mac(pp.mac_landed_or) << 6);
        pp.mac_landed_or = 0;
        pp.macs_landed = false;
    }
}

// Lands flag results due by the current cycle.
void settle_flags(Vu& vu, Pipe& pp)
{
    fold_landed_macs(vu, pp);
    while (pp.nflags > 0) {
        const FlagUpdate& f = pp.flags[pp.flags_head];
        if (f.ready > pp.cyc) {
            break;
        }
        if (f.has_mac) {
            vu.mac = f.mac;
            uint32_t s = status_from_mac(f.mac);
            vu.status = (vu.status & ~0xfu) | s | (s << 6);
        }
        if (f.has_clip) {
            vu.clip = f.clip;
        }
        pp.flags_head = (pp.flags_head + 1) & (Pipe::kFlagQueue - 1);
        pp.nflags--;
    }
}

// Lands Q and P when their time has come.
void retire_slow(Vu& vu, Pipe& pp)
{
    if (pp.q_pending && pp.cyc >= pp.q_ready) {
        vu.q = pp.q_next;
        vu.status = (vu.status & ~0x30u) | pp.q_status | (pp.q_status << 6);
        pp.q_pending = false;
    }
    if (pp.p_pending && pp.cyc >= pp.p_ready) {
        vu.p = pp.p_next;
        pp.p_pending = false;
    }
    uint64_t next = UINT64_MAX;
    if (pp.q_pending) {
        next = std::min(next, pp.q_ready);
    }
    if (pp.p_pending) {
        next = std::min(next, pp.p_ready);
    }
    pp.next_retire = next;
}

// Lands Q and P when their time has come.
__attribute__((always_inline)) inline void retire(Vu& vu, Pipe& pp)
{
    if (pp.cyc >= pp.next_retire) {
        retire_slow(vu, pp);
    }
}

void push_flags(Vu& vu, Pipe& pp, bool has_mac, uint32_t mac, bool has_clip, uint32_t clip)
{
    if (pp.nflags == Pipe::kFlagQueue) {
        settle_flags(vu, pp);
        if (pp.nflags == Pipe::kFlagQueue) { // can't happen: only a few cycles' results are pending
            pp.flags_head = (pp.flags_head + 1) & (Pipe::kFlagQueue - 1);
            pp.nflags--;
        }
    }
    pp.flags[(pp.flags_head + pp.nflags) & (Pipe::kFlagQueue - 1)] = FlagUpdate { pp.cyc + 4, has_mac, mac, has_clip, clip };
    pp.nflags++;
}

// ---- Upper instructions ----

enum class UOp {
    ADD, SUB, MADD, MSUB, MAX, MINI, MUL, // with fd
    ADDA, SUBA, MADDA, MSUBA, MULA,       // to ACC
    OPMULA, OPMSUB,
    ITOF0, ITOF4, ITOF12, ITOF15, FTOI0, FTOI4, FTOI12, FTOI15,
    ABS, CLIP, NOP, BAD,
};

enum class Src { VEC, BC, I, Q };

struct Upper {
    UOp op;
    Src src;
    int bc;
};

Upper decode_upper(uint32_t w)
{
    uint32_t op = w & 0x3f;
    if (op < 0x1c) {
        static const UOp kind[7] = { UOp::ADD, UOp::SUB, UOp::MADD, UOp::MSUB, UOp::MAX, UOp::MINI, UOp::MUL };
        return { kind[op >> 2], Src::BC, static_cast<int>(op & 3) };
    }
    switch (op) {
    case 0x1c: return { UOp::MUL, Src::Q, 0 };
    case 0x1d: return { UOp::MAX, Src::I, 0 };
    case 0x1e: return { UOp::MUL, Src::I, 0 };
    case 0x1f: return { UOp::MINI, Src::I, 0 };
    case 0x20: return { UOp::ADD, Src::Q, 0 };
    case 0x21: return { UOp::MADD, Src::Q, 0 };
    case 0x22: return { UOp::ADD, Src::I, 0 };
    case 0x23: return { UOp::MADD, Src::I, 0 };
    case 0x24: return { UOp::SUB, Src::Q, 0 };
    case 0x25: return { UOp::MSUB, Src::Q, 0 };
    case 0x26: return { UOp::SUB, Src::I, 0 };
    case 0x27: return { UOp::MSUB, Src::I, 0 };
    case 0x28: return { UOp::ADD, Src::VEC, 0 };
    case 0x29: return { UOp::MADD, Src::VEC, 0 };
    case 0x2a: return { UOp::MUL, Src::VEC, 0 };
    case 0x2b: return { UOp::MAX, Src::VEC, 0 };
    case 0x2c: return { UOp::SUB, Src::VEC, 0 };
    case 0x2d: return { UOp::MSUB, Src::VEC, 0 };
    case 0x2e: return { UOp::OPMSUB, Src::VEC, 0 };
    case 0x2f: return { UOp::MINI, Src::VEC, 0 };
    default:
        break;
    }
    if (op < 0x3c) {
        return { UOp::BAD, Src::VEC, 0 };
    }
    uint32_t idx = (((w >> 6) & 31) << 2) | (op & 3);
    if (idx < 16) {
        static const UOp kind[4] = { UOp::ADDA, UOp::SUBA, UOp::MADDA, UOp::MSUBA };
        return { kind[idx >> 2], Src::BC, static_cast<int>(idx & 3) };
    }
    switch (idx) {
    case 16: return { UOp::ITOF0, Src::VEC, 0 };
    case 17: return { UOp::ITOF4, Src::VEC, 0 };
    case 18: return { UOp::ITOF12, Src::VEC, 0 };
    case 19: return { UOp::ITOF15, Src::VEC, 0 };
    case 20: return { UOp::FTOI0, Src::VEC, 0 };
    case 21: return { UOp::FTOI4, Src::VEC, 0 };
    case 22: return { UOp::FTOI12, Src::VEC, 0 };
    case 23: return { UOp::FTOI15, Src::VEC, 0 };
    case 24: case 25: case 26: case 27: return { UOp::MULA, Src::BC, static_cast<int>(idx & 3) };
    case 28: return { UOp::MULA, Src::Q, 0 };
    case 29: return { UOp::ABS, Src::VEC, 0 };
    case 30: return { UOp::MULA, Src::I, 0 };
    case 31: return { UOp::CLIP, Src::VEC, 0 };
    case 32: return { UOp::ADDA, Src::Q, 0 };
    case 33: return { UOp::MADDA, Src::Q, 0 };
    case 34: return { UOp::ADDA, Src::I, 0 };
    case 35: return { UOp::MADDA, Src::I, 0 };
    case 36: return { UOp::SUBA, Src::Q, 0 };
    case 37: return { UOp::MSUBA, Src::Q, 0 };
    case 38: return { UOp::SUBA, Src::I, 0 };
    case 39: return { UOp::MSUBA, Src::I, 0 };
    case 40: return { UOp::ADDA, Src::VEC, 0 };
    case 41: return { UOp::MADDA, Src::VEC, 0 };
    case 42: return { UOp::MULA, Src::VEC, 0 };
    case 44: return { UOp::SUBA, Src::VEC, 0 };
    case 45: return { UOp::MSUBA, Src::VEC, 0 };
    case 46: return { UOp::OPMULA, Src::VEC, 0 };
    case 47: return { UOp::NOP, Src::VEC, 0 };
    default: return { UOp::BAD, Src::VEC, 0 };
    }
}

// Result of an upper op, applied after the lower op of the same pair has read its sources.
struct UpperResult {
    enum Kind { NONE, VF, ACC } kind = NONE;
    int reg = 0;
    int dest = 0;
    alignas(16) float r[4]; // set by every op that produces a result
    bool raw = false; // integer results (FTOI): no flags, stored as bits
    uint32_t ru[4];
    bool flags = false;
    bool clip = false;
};

// Specialized per operation and operand source (the switches below fold away).
template <int OP, int SRC>
__attribute__((always_inline)) inline void exec_upper_t(Vu& vu, Pipe& pp, uint32_t w, Upper u, UpperResult& out)
{
    u.op = static_cast<UOp>(OP);
    u.src = static_cast<Src>(SRC);
    int dest = dest_of(w);
    int ft = ft_of(w), fs = fs_of(w), fd = fd_of(w);
    const Vec& S = vu.vf[fs];
    const Vec& T = vu.vf[ft];
    if (u.op == UOp::NOP) {
        return;
    }
    // Operands, clamped as the VU reads them; only what the instruction uses.
    bool uses_t = u.op <= UOp::OPMSUB;
    bool uses_acc = u.op == UOp::MADD || u.op == UOp::MSUB || u.op == UOp::MADDA || u.op == UOp::MSUBA || u.op == UOp::OPMSUB;
    __m128 tv = _mm_setzero_ps(), av = _mm_setzero_ps();
    if (uses_t) {
        switch (u.src) {
        case Src::VEC: tv = vf4(load4(T.f)); break;
        case Src::BC: tv = _mm_set1_ps(vf(T.f[u.bc])); break;
        case Src::I: tv = _mm_set1_ps(vf(vu.i_reg)); break;
        case Src::Q: tv = _mm_set1_ps(vf(vu.q)); break;
        }
    }
    const __m128 sv = vf4(load4(S.f));
    if (uses_acc) {
        av = vf4(load4(vu.acc.f));
    }
    alignas(16) float s[4], t[4], a[4];
    _mm_store_ps(s, sv);
    _mm_store_ps(t, tv);
    _mm_store_ps(a, av);
    out.dest = dest;
    auto to_fd = [&](bool flags) {
        out.kind = UpperResult::VF;
        out.reg = fd;
        out.flags = flags;
    };
    auto to_acc = [&]() {
        out.kind = UpperResult::ACC;
        out.flags = true;
    };
    switch (u.op) {
    case UOp::ADD:
    case UOp::ADDA:
        _mm_store_ps(out.r, _mm_add_ps(sv, tv));
        u.op == UOp::ADD ? to_fd(true) : to_acc();
        break;
    case UOp::SUB:
    case UOp::SUBA:
        _mm_store_ps(out.r, _mm_sub_ps(sv, tv));
        u.op == UOp::SUB ? to_fd(true) : to_acc();
        break;
    case UOp::MUL:
    case UOp::MULA:
        _mm_store_ps(out.r, _mm_mul_ps(sv, tv));
        u.op == UOp::MUL ? to_fd(true) : to_acc();
        break;
    case UOp::MADD:
    case UOp::MADDA:
        _mm_store_ps(out.r, _mm_add_ps(av, vf4(_mm_mul_ps(sv, tv))));
        u.op == UOp::MADD ? to_fd(true) : to_acc();
        break;
    case UOp::MSUB:
    case UOp::MSUBA:
        _mm_store_ps(out.r, _mm_sub_ps(av, vf4(_mm_mul_ps(sv, tv))));
        u.op == UOp::MSUB ? to_fd(true) : to_acc();
        break;
    case UOp::MAX:
    case UOp::MINI:
        for (int i = 0; i < 4; i++) {
            // Compares as signed integers, which orders VU floats correctly.
            int32_t si = static_cast<int32_t>(fbits(s[i]));
            int32_t ti = static_cast<int32_t>(fbits(t[i]));
            int32_t ks = si < 0 ? static_cast<int32_t>(0x80000000u - static_cast<uint32_t>(si)) : si;
            int32_t kt = ti < 0 ? static_cast<int32_t>(0x80000000u - static_cast<uint32_t>(ti)) : ti;
            bool pick_s = u.op == UOp::MAX ? ks >= kt : ks <= kt;
            out.r[i] = pick_s ? s[i] : t[i];
        }
        to_fd(false);
        break;
    case UOp::OPMULA:
        out.r[0] = s[1] * t[2];
        out.r[1] = s[2] * t[0];
        out.r[2] = s[0] * t[1];
        out.r[3] = 0;
        out.dest = 0xe;
        to_acc();
        break;
    case UOp::OPMSUB:
        out.r[0] = a[0] - vf(s[1] * t[2]);
        out.r[1] = a[1] - vf(s[2] * t[0]);
        out.r[2] = a[2] - vf(s[0] * t[1]);
        out.r[3] = 0;
        out.dest = 0xe;
        to_fd(true);
        break;
    case UOp::ITOF0:
    case UOp::ITOF4:
    case UOp::ITOF12:
    case UOp::ITOF15: {
        static const float scale[4] = { 1.0f, 1.0f / 16.0f, 1.0f / 4096.0f, 1.0f / 32768.0f };
        float k = scale[static_cast<int>(u.op) - static_cast<int>(UOp::ITOF0)];
        for (int i = 0; i < 4; i++) {
            out.r[i] = static_cast<float>(S.i[i]) * k;
        }
        out.kind = UpperResult::VF;
        out.reg = ft;
        break;
    }
    case UOp::FTOI0:
    case UOp::FTOI4:
    case UOp::FTOI12:
    case UOp::FTOI15: {
        static const float scale[4] = { 1.0f, 16.0f, 4096.0f, 32768.0f };
        float k = scale[static_cast<int>(u.op) - static_cast<int>(UOp::FTOI0)];
        for (int i = 0; i < 4; i++) {
            double v = static_cast<double>(s[i]) * k;
            int32_t r;
            if (v >= 2147483647.0) {
                r = 0x7fffffff;
            }
            else if (v <= -2147483648.0) {
                r = static_cast<int32_t>(0x80000000u);
            }
            else {
                r = static_cast<int32_t>(v); // truncates toward zero
            }
            out.ru[i] = static_cast<uint32_t>(r);
        }
        out.raw = true;
        out.kind = UpperResult::VF;
        out.reg = ft;
        break;
    }
    case UOp::ABS:
        for (int i = 0; i < 4; i++) {
            out.r[i] = std::fabs(s[i]);
        }
        out.kind = UpperResult::VF;
        out.reg = ft;
        break;
    case UOp::CLIP: {
        float wv = std::fabs(vf(T.f[3]));
        uint32_t c = (pp.clip_now << 6) & 0xffffff;
        if (s[0] > wv) c |= 0x01;
        if (s[0] < -wv) c |= 0x02;
        if (s[1] > wv) c |= 0x04;
        if (s[1] < -wv) c |= 0x08;
        if (s[2] > wv) c |= 0x10;
        if (s[2] < -wv) c |= 0x20;
        pp.clip_now = c;
        out.clip = true;
        break;
    }
    case UOp::NOP:
        break;
    case UOp::BAD:
        PS2_UNIMPLEMENTED("VU upper instruction outside the documented set");
        break;
    }
}

using UpperFn = void (*)(Vu&, Pipe&, uint32_t, Upper, UpperResult&);
constexpr int kUOps = static_cast<int>(UOp::BAD) + 1;

template <size_t... I>
constexpr std::array<UpperFn, sizeof...(I)> make_upper_table(std::index_sequence<I...>)
{
    return { { &exec_upper_t<static_cast<int>(I / 4), static_cast<int>(I % 4)>... } };
}
constexpr auto kUpperFns = make_upper_table(std::make_index_sequence<kUOps * 4>());

UpperFn upper_fn(Upper u)
{
    return kUpperFns[static_cast<int>(u.op) * 4 + static_cast<int>(u.src)];
}

// Source registers an upper op reads (for interlocks). Returns a bitmask over VF0-31 and ACC.
uint64_t upper_reads(uint32_t w)
{
    Upper u = decode_upper(w);
    if (u.op == UOp::NOP || u.op == UOp::BAD) {
        return 0;
    }
    uint64_t m = 1ull << fs_of(w);
    if (u.src == Src::VEC || u.src == Src::BC) {
        bool unary = u.op >= UOp::ITOF0 && u.op <= UOp::ABS;
        if (!unary) {
            m |= 1ull << ft_of(w);
        }
    }
    // ACC doesn't interlock: MULA/MADDA/MADD chains issue back to back with ACC forwarded,
    // and microcode times its flag reads (FMAND 4 cycles after a test) on that.
    return m & ~1ull; // VF0 is constant
}

// ---- Lower instructions ----

inline int16_t imm11(uint32_t w)
{
    return static_cast<int16_t>(static_cast<int32_t>(w << 21) >> 21);
}

inline uint32_t addr_qw(const Vu& vu, uint32_t a)
{
    return a & (vu.data_qwc - 1);
}

inline Vec& mem_vec(Vu& vu, uint32_t qw)
{
    return *reinterpret_cast<Vec*>(vu.data + addr_qw(vu, qw) * 16);
}

struct LowerResult {
    bool vf_write = false;
    int reg = 0;
    int dest = 0;
    Vec value; // set with vf_write
    bool vi_write = false;
    int vi_reg = 0;
    uint16_t vi_value = 0;
    bool branch = false;
    uint32_t target = 0;
};

uint32_t lfsr_next(uint32_t r)
{
    // VU random: 23-bit LFSR on the mantissa (taps as documented for RNEXT).
    uint32_t x = (r >> 4) & 1;
    uint32_t y = (r >> 22) & 1;
    r <<= 1;
    r ^= x ^ y;
    return (r & 0x7fffff) | 0x3f800000;
}

uint64_t lower_reads(uint32_t w)
{
    if (w & 0x80000000u) {
        uint32_t op = w & 0x3f;
        if (op < 0x3c) {
            return 0; // integer ALU
        }
        uint32_t idx = (((w >> 6) & 31) << 2) | (op & 3);
        int fs = fs_of(w), ft = ft_of(w);
        switch (idx) {
        case 0x30: // MOVE
        case 0x31: // MR32
        case 0x35: // SQI
        case 0x37: // SQD
        case 0x3c: // MTIR
        case 0x42: // RINIT
        case 0x43: // RXOR
            return (1ull << fs) & ~1ull;
        case 0x38: // DIV
        case 0x3a: // RSQRT
            return ((1ull << fs) | (1ull << ft)) & ~1ull;
        case 0x39: // SQRT
            return (1ull << ft) & ~1ull;
        default:
            if (idx >= 0x70 && idx != 0x7b) { // EFU
                return (1ull << fs) & ~1ull;
            }
            return 0;
        }
    }
    uint32_t major = w >> 25;
    if (major == 0x01) { // SQ
        return (1ull << fs_of(w)) & ~1ull;
    }
    return 0;
}

float efu(uint32_t idx, const Vec& s, int fsf)
{
    float x = vf(s.f[0]), y = vf(s.f[1]), z = vf(s.f[2]), w = vf(s.f[3]);
    float v = vf(s.f[fsf]);
    switch (idx) {
    case 0x70: return x * x + y * y + z * z;                         // ESADD
    case 0x71: { float d = x * x + y * y + z * z; return d != 0 ? 1.0f / d : FLT_MAX; } // ERSADD
    case 0x72: return std::sqrt(x * x + y * y + z * z);              // ELENG
    case 0x73: { float d = std::sqrt(x * x + y * y + z * z); return d != 0 ? 1.0f / d : FLT_MAX; } // ERLENG
    case 0x74: return std::atan2(y, x);                              // EATANxy
    case 0x75: return std::atan2(z, x);                              // EATANxz
    case 0x76: return x + y + z + w;                                 // ESUM
    case 0x78: return std::sqrt(std::fabs(v));                       // ESQRT
    case 0x79: { float d = std::sqrt(std::fabs(v)); return d != 0 ? 1.0f / d : FLT_MAX; } // ERSQRT
    case 0x7a: return v != 0 ? 1.0f / v : FLT_MAX;                   // ERCPR
    case 0x7e: return std::exp(-v);                                  // EEXP
    case 0x7c: return std::sin(v);                                   // ESIN
    case 0x7d: return std::atan(v);                                  // EATAN
    default: return 0;
    }
}

int efu_latency(uint32_t idx)
{
    switch (idx) {
    case 0x70: return 11;
    case 0x71: return 18;
    case 0x72: return 18;
    case 0x73: return 24;
    case 0x74: case 0x75: case 0x7d: return 54;
    case 0x76: return 12;
    case 0x78: return 12;
    case 0x79: return 18;
    case 0x7a: return 12;
    case 0x7e: return 44;
    case 0x7c: return 29;
    default: return 1;
    }
}

__attribute__((always_inline)) inline void exec_lower(Vu& vu, Pipe& pp, uint32_t w, uint32_t pc, LowerResult& out)
{
    int dest = dest_of(w);
    int it = ft_of(w), is = fs_of(w), id = fd_of(w);
    uint16_t* vi = vu.vi;
    auto set_vi = [&](int r, uint32_t v) {
        out.vi_write = true;
        out.vi_reg = r;
        out.vi_value = static_cast<uint16_t>(v);
    };
    auto set_vf = [&](int r, const Vec& v, int d) {
        out.vf_write = true;
        out.reg = r;
        out.value = v;
        out.dest = d;
    };
    auto branch_to = [&](int32_t off) {
        out.branch = true;
        out.target = (pc + 8 + static_cast<uint32_t>(off) * 8) & (vu.micro_size - 1);
    };

    if (w & 0x80000000u) {
        uint32_t op = w & 0x3f;
        switch (op) {
        case 0x30: set_vi(id, vi[is] + vi[it]); return;  // IADD
        case 0x31: set_vi(id, vi[is] - vi[it]); return;  // ISUB
        case 0x32: set_vi(it, vi[is] + (static_cast<int32_t>(w << 21) >> 27)); return; // IADDI (imm5 in bits 6-10)
        case 0x34: set_vi(id, vi[is] & vi[it]); return;  // IAND
        case 0x35: set_vi(id, vi[is] | vi[it]); return;  // IOR
        default:
            break;
        }
        if (op < 0x3c) {
            PS2_UNIMPLEMENTED("VU lower instruction outside the documented set");
            return;
        }
        uint32_t idx = (((w >> 6) & 31) << 2) | (op & 3);
        const Vec& S = vu.vf[is];
        const Vec& T = vu.vf[it];
        int fsf = (w >> 21) & 3;
        int ftf = (w >> 23) & 3;
        switch (idx) {
        case 0x30: set_vf(it, S, dest); return; // MOVE
        case 0x31: { // MR32
            Vec v;
            v.u[0] = S.u[1];
            v.u[1] = S.u[2];
            v.u[2] = S.u[3];
            v.u[3] = S.u[0];
            set_vf(it, v, dest);
            return;
        }
        case 0x34: { // LQI
            set_vf(it, mem_vec(vu, vi[is]), dest);
            if (is) {
                vi[is] = static_cast<uint16_t>(vi[is] + 1);
            }
            return;
        }
        case 0x35: // SQI
            for (int i = 0; i < 4; i++) {
                if (has(dest, i)) {
                    mem_vec(vu, vi[it]).u[i] = S.u[i];
                }
            }
            if (it) {
                vi[it] = static_cast<uint16_t>(vi[it] + 1);
            }
            return;
        case 0x36: // LQD
            if (is) {
                vi[is] = static_cast<uint16_t>(vi[is] - 1);
            }
            set_vf(it, mem_vec(vu, vi[is]), dest);
            return;
        case 0x37: // SQD
            if (it) {
                vi[it] = static_cast<uint16_t>(vi[it] - 1);
            }
            for (int i = 0; i < 4; i++) {
                if (has(dest, i)) {
                    mem_vec(vu, vi[it]).u[i] = S.u[i];
                }
            }
            return;
        case 0x38: // DIV
        case 0x39: // SQRT
        case 0x3a: { // RSQRT
            float num = vf(S.f[fsf]);
            float den = vf(T.f[ftf]);
            float r;
            uint32_t st = 0;
            if (idx == 0x39) {
                if (den < 0) {
                    st |= 0x10; // I
                }
                r = std::sqrt(std::fabs(den));
            }
            else {
                float d = idx == 0x3a ? std::sqrt(std::fabs(den)) : den;
                if (idx == 0x3a && den < 0) {
                    st |= 0x10;
                }
                if (d == 0) {
                    if (num == 0 && idx == 0x38) {
                        st |= 0x10;
                    }
                    else {
                        st |= 0x20; // D
                    }
                    uint32_t sign = (fbits(num) ^ fbits(den)) & 0x80000000u;
                    r = bitsf(sign | 0x7f7fffffu);
                }
                else {
                    r = vf(num / d);
                }
            }
            pp.q_pending = true;
            pp.q_next = r;
            pp.q_status = st;
            pp.q_ready = pp.cyc + (idx == 0x3a ? 13 : 7);
            pp.next_retire = std::min(pp.next_retire, pp.q_ready);
            return;
        }
        case 0x3b: break; // reserved
        case 0x3c: set_vi(it, S.u[fsf]); return;   // MTIR
        case 0x3d: { // MFIR
            Vec v;
            int32_t x = static_cast<int16_t>(vi[is]);
            v.i[0] = v.i[1] = v.i[2] = v.i[3] = x;
            set_vf(it, v, dest);
            return;
        }
        case 0x3e: // ILWR
            set_vi(it, mem_vec(vu, vi[is]).u[dest & 8 ? 0 : dest & 4 ? 1 : dest & 2 ? 2 : 3]);
            return;
        case 0x3f: // ISWR
            for (int i = 0; i < 4; i++) {
                if (has(dest, i)) {
                    mem_vec(vu, vi[is]).u[i] = vi[it];
                }
            }
            return;
        case 0x40: { // RNEXT
            vu.r = lfsr_next(vu.r);
            Vec v;
            v.u[0] = v.u[1] = v.u[2] = v.u[3] = vu.r;
            set_vf(it, v, dest);
            return;
        }
        case 0x41: { // RGET
            Vec v;
            v.u[0] = v.u[1] = v.u[2] = v.u[3] = vu.r;
            set_vf(it, v, dest);
            return;
        }
        case 0x42: vu.r = 0x3f800000u | (S.u[fsf] & 0x7fffff); return; // RINIT
        case 0x43: vu.r = 0x3f800000u | ((vu.r ^ S.u[fsf]) & 0x7fffff); return; // RXOR
        case 0x64: { // MFP
            Vec v;
            v.f[0] = v.f[1] = v.f[2] = v.f[3] = vu.p;
            set_vf(it, v, dest);
            return;
        }
        case 0x68: set_vi(it, vu.top); return;  // XTOP
        case 0x69: set_vi(it, vu.itop); return; // XITOP
        case 0x6c: // XGKICK
            if (vu.index == 1) {
                if (pp.kick_pending) {
                    gs::gif_kick_step(UINT32_MAX); // the VU stalls until the previous packet is out
                }
                gs::gif_kick_begin(vu.data, vu.data_qwc, vi[is] & (vu.data_qwc - 1));
                pp.kick_pending = true;
                pp.kick_credit = 0;
            }
            return;
        default:
            break;
        }
        if (idx == 0x3b || idx == 0x7b) { // WAITQ / WAITP: the stall happens before issue
            return;
        }
        if (idx >= 0x70 && idx <= 0x7e && idx != 0x77) { // EFU ops write P after a latency
            pp.p_pending = true;
            pp.p_next = efu(idx, S, fsf);
            pp.p_ready = pp.cyc + static_cast<uint64_t>(efu_latency(idx));
            pp.next_retire = std::min(pp.next_retire, pp.p_ready);
            return;
        }
        PS2_UNIMPLEMENTED("VU lower special instruction outside the documented set");
        return;
    }

    uint32_t major = w >> 25;
    if (major >= 0x10 && major <= 0x1c) {
        settle_flags(vu, pp); // flag instructions see every result due by now
    }
    uint32_t imm15 = ((w >> 10) & 0x7800) | (w & 0x7ff);
    uint32_t imm24 = w & 0xffffff;
    uint32_t imm12 = ((w >> 10) & 0x800) | (w & 0x7ff);
    switch (major) {
    case 0x00: // LQ
        set_vf(it, mem_vec(vu, static_cast<uint32_t>(vi[is] + imm11(w))), dest);
        return;
    case 0x01: { // SQ
        Vec& m = mem_vec(vu, static_cast<uint32_t>(vi[it] + imm11(w)));
        for (int i = 0; i < 4; i++) {
            if (has(dest, i)) {
                m.u[i] = vu.vf[is].u[i];
            }
        }
        return;
    }
    case 0x04: { // ILW
        const Vec& m = mem_vec(vu, static_cast<uint32_t>(vi[is] + imm11(w)));
        set_vi(it, m.u[dest & 8 ? 0 : dest & 4 ? 1 : dest & 2 ? 2 : 3]);
        return;
    }
    case 0x05: { // ISW
        Vec& m = mem_vec(vu, static_cast<uint32_t>(vi[is] + imm11(w)));
        for (int i = 0; i < 4; i++) {
            if (has(dest, i)) {
                m.u[i] = vi[it];
            }
        }
        return;
    }
    case 0x08: set_vi(it, vi[is] + imm15); return; // IADDIU
    case 0x09: set_vi(it, vi[is] - imm15); return; // ISUBIU
    case 0x10: set_vi(1, (vu.clip & 0xffffff) == imm24); return;                 // FCEQ
    case 0x11: vu.clip = pp.clip_now = imm24; return;                              // FCSET
    case 0x12: set_vi(1, (vu.clip & imm24) != 0); return;                          // FCAND
    case 0x13: set_vi(1, ((vu.clip | imm24) & 0xffffff) == 0xffffff); return;      // FCOR
    case 0x14: set_vi(it, (vu.status & 0xfff) == imm12); return;                   // FSEQ
    case 0x15: vu.status = (vu.status & 0x3f) | (imm12 & 0xfc0); return;           // FSSET
    case 0x16: set_vi(it, vu.status & imm12); return;                              // FSAND
    case 0x17: set_vi(it, vu.status | imm12); return;                              // FSOR
    case 0x18: set_vi(it, (vu.mac & 0xffff) == vi[is]); return;                    // FMEQ
    case 0x1a: set_vi(it, vu.mac & vi[is]); return;                                // FMAND
    case 0x1b: set_vi(it, (vu.mac | vi[is]) & 0xffff); return;                     // FMOR
    case 0x1c: set_vi(it, vu.clip & 0xfff); return;                                // FCGET
    case 0x20: branch_to(imm11(w)); return;                                        // B
    case 0x21: set_vi(it, (pc + 16) / 8); branch_to(imm11(w)); return;             // BAL
    case 0x24: out.branch = true; out.target = (vi[is] * 8u) & (vu.micro_size - 1); return; // JR
    case 0x25: // JALR
        out.branch = true;
        out.target = (vi[is] * 8u) & (vu.micro_size - 1);
        set_vi(it, (pc + 16) / 8);
        return;
    case 0x28: if (vi[it] == vi[is]) branch_to(imm11(w)); return;                  // IBEQ
    case 0x29: if (vi[it] != vi[is]) branch_to(imm11(w)); return;                  // IBNE
    case 0x2c: if (static_cast<int16_t>(vi[is]) < 0) branch_to(imm11(w)); return;  // IBLTZ
    case 0x2d: if (static_cast<int16_t>(vi[is]) > 0) branch_to(imm11(w)); return;  // IBGTZ
    case 0x2e: if (static_cast<int16_t>(vi[is]) <= 0) branch_to(imm11(w)); return; // IBLEZ
    case 0x2f: if (static_cast<int16_t>(vi[is]) >= 0) branch_to(imm11(w)); return; // IBGEZ
    default:
        PS2_UNIMPLEMENTED("VU lower instruction outside the documented set");
        return;
    }
}

bool is_waitq(uint32_t w)
{
    return (w & 0x800007ffu) == 0x800003bfu;
}

bool is_waitp(uint32_t w)
{
    return (w & 0x800007ffu) == 0x800007bfu;
}

bool uses_q(uint32_t lower, uint32_t upper)
{
    (void)upper;
    // DIV/SQRT/RSQRT wait for a pending Q op to finish before starting another.
    if (!(lower & 0x80000000u) || (lower & 0x3c) != 0x3c) {
        return false;
    }
    uint32_t idx = (((lower >> 6) & 31) << 2) | (lower & 3);
    return idx >= 0x38 && idx <= 0x3a;
}

bool uses_p(uint32_t lower)
{
    if (!(lower & 0x80000000u) || (lower & 0x3c) != 0x3c) {
        return false;
    }
    uint32_t idx = (((lower >> 6) & 31) << 2) | (lower & 3);
    return idx >= 0x70 && idx <= 0x7e && idx != 0x77 && idx != 0x7b;
}

} // namespace

namespace {

struct InitVus {
    InitVus()
    {
        reset(g_vu0);
        reset(g_vu1);
    }
};

} // namespace

// One initializer for both units: resetting them again later would wipe uploaded microcode.
void init_vus()
{
    static InitVus init;
}

Vu& vu0()
{
    init_vus();
    return g_vu0;
}

Vu& vu1()
{
    init_vus();
    return g_vu1;
}

void reset(Vu& vu)
{
    int index = &vu == &g_vu1 ? 1 : 0;
    std::memset(&vu, 0, sizeof(vu));
    vu.index = index;
    vu.micro_size = index ? 16384 : 4096;
    vu.data_qwc = index ? 1024 : 256;
    vu.vf[0].f[3] = 1.0f;
    vu.r = 0x3f800000u;
}

// Per-pair decode results, cached by micro address; MPG uploads invalidate them (micro_gen).
struct Decoded {
    uint32_t gen = 0;
    uint64_t words = 0; // lower | upper << 32
    uint32_t upper = 0, lower = 0;
    Upper up {};
    uint64_t reads = 0;
    UpperFn upper_fn = nullptr;
    uint8_t rd[4] = { kNoReg, kNoReg, kNoReg, kNoReg }; // VF registers read (interlocks)
    bool ibit = false, ebit = false, waits_q = false, waits_p = false;
};
Decoded g_decoded[2][2048];

const Decoded& decoded(Vu& vu, uint32_t pc)
{
    Decoded& d = g_decoded[vu.index][(pc >> 3) & 2047];
    uint64_t words;
    std::memcpy(&words, vu.micro + pc, 8);
    if (__builtin_expect(d.gen == vu.micro_gen + 1 && d.words == words, 1)) {
        return d;
    }
    uint32_t lower = static_cast<uint32_t>(words);
    uint32_t upper = static_cast<uint32_t>(words >> 32);
    d.words = words;
    d.gen = vu.micro_gen + 1;
    d.upper = upper;
    d.lower = lower;
    d.up = decode_upper(upper);
    d.ibit = upper & 0x80000000u;
    d.ebit = upper & 0x40000000u;
    d.reads = upper_reads(upper) | (d.ibit ? 0 : lower_reads(lower));
    d.upper_fn = upper_fn(d.up);
    {
        uint64_t r = d.reads;
        for (int k = 0; k < 4; k++) {
            d.rd[k] = kNoReg;
            if (r) {
                d.rd[k] = static_cast<uint8_t>(__builtin_ctzll(r));
                r &= r - 1;
            }
        }
    }
    d.waits_q = !d.ibit && (is_waitq(lower) || uses_q(lower, upper));
    d.waits_p = !d.ibit && (is_waitp(lower) || uses_p(lower));
    return d;
}

// IMOQ_TRACE_VU=N logs the first N VU1 instruction pairs (debugging).
long g_trace_left = [] {
    const char* e = std::getenv("IMOQ_TRACE_VU");
    return e ? std::atol(e) : 0L;
}();

void trace_pair(Vu& vu, const Pipe& pp, uint32_t pc, uint32_t upper, uint32_t lower, uint64_t n)
{
    long& trace_left = g_trace_left;
    // IMOQ_TRACE_VU_PROG=hex: start tracing at the Kth run (IMOQ_TRACE_VU_SKIP) of that program.
    static const uint32_t trace_prog = std::getenv("IMOQ_TRACE_VU_PROG") ? std::strtoul(std::getenv("IMOQ_TRACE_VU_PROG"), nullptr, 16) : 0xffffffffu;
    static long trace_skip = std::getenv("IMOQ_TRACE_VU_SKIP") ? std::atol(std::getenv("IMOQ_TRACE_VU_SKIP")) : 0;
    static bool armed = trace_prog == 0xffffffffu;
    if (!armed && vu.index == 1 && n == 0 && pc == trace_prog && trace_skip-- <= 0) {
        armed = true;
    }
    if (armed && trace_left > 0 && vu.index == 1) {
        trace_left--;
        ps2_log("[vu1] %04x %08x %08x vi1-8 %04x %04x %04x %04x %04x %04x %04x %04x vi15 %04x mac %04x nfl %d cyc %llu", pc, upper, lower, vu.vi[1], vu.vi[2], vu.vi[3], vu.vi[4], vu.vi[5],
            vu.vi[6], vu.vi[7], vu.vi[8], vu.vi[15], vu.mac, pp.nflags, static_cast<unsigned long long>(pp.cyc));
        // IMOQ_TRACE_VU_VF=a,b,...: also print those VF registers.
        static const char* vf_list = std::getenv("IMOQ_TRACE_VU_VF");
        if (vf_list) {
            const char* q = vf_list;
            while (*q) {
                int r = std::atoi(q);
                if (r >= 0 && r < 32) {
                    ps2_log("[vu1]      vf%d = %g %g %g %g", r, vu.vf[r].f[0], vu.vf[r].f[1], vu.vf[r].f[2], vu.vf[r].f[3]);
                }
                while (*q && *q != ',') {
                    q++;
                }
                if (*q == ',') {
                    q++;
                }
            }
        }
    }
}

uint32_t g_vu1_program; // start address of the running VU1 program (debug traces)
uint64_t g_pairs_run;   // instruction pairs executed (tools/vu_bench)

// Program control between pairs: the branch delay slot and the E bit's delay slot.
struct RunState {
    uint32_t pc = 0;
    bool branch_pending = false;
    uint32_t branch_target = 0;
    bool end_after_next = false;
    bool done = false; // the E bit's delay slot has run
};

// Executes the pair at st.pc and advances st.
// Executes one decoded pair (everything but program control). Returns whether its lower
// op branches, with the target in *target.
bool exec_pair(Vu& vu, Pipe& pp, const Decoded& dec, uint32_t pc, bool tracing, uint64_t n, uint32_t* target)
{
    uint32_t lower = dec.lower;
    uint32_t upper = dec.upper;
    bool ibit = dec.ibit;
    // Interlocks: wait for sources, and for Q/P when the pair needs them.
    uint64_t reads = dec.reads;
    uint64_t cyc_before_pair = pp.cyc;
    (void)reads;
    uint64_t t = std::max(std::max(pp.cyc, pp.ready[dec.rd[0]]), std::max(std::max(pp.ready[dec.rd[1]], pp.ready[dec.rd[2]]), pp.ready[dec.rd[3]]));
    if (dec.waits_q && pp.q_pending) {
        t = std::max(t, pp.q_ready);
    }
    if (dec.waits_p && pp.p_pending) {
        t = std::max(t, pp.p_ready);
    }
    pp.cyc = t;
    retire(vu, pp);
    if (__builtin_expect(tracing, 0)) {
        trace_pair(vu, pp, pc, upper, lower, n);
    }

    // With the I bit, the upper op still reads the previous I (the character init
    // program does `MULi vf12 | LOI 2` expecting I = 128 from the pair before).
    UpperResult ur;
    dec.upper_fn(vu, pp, upper, dec.up, ur);
    if (ibit) {
        std::memcpy(&vu.i_reg, &lower, 4);
    }
    LowerResult lr;
    if (!ibit) {
        exec_lower(vu, pp, lower, pc, lr);
    }

    // Writeback: lower first, so an upper op writing the same register wins.
    if (lr.vf_write && lr.reg) {
        for (int i = 0; i < 4; i++) {
            if (has(lr.dest, i)) {
                vu.vf[lr.reg].u[i] = lr.value.u[i];
            }
        }
        pp.ready[lr.reg] = pp.cyc + 4;
    }
    if (lr.vi_write && lr.vi_reg) {
        vu.vi[lr.vi_reg] = lr.vi_value;
    }
    if (ur.kind != UpperResult::NONE) {
        Vec* d = ur.kind == UpperResult::ACC ? &vu.acc : &vu.vf[ur.reg];
        int idx = ur.kind == UpperResult::ACC ? kAcc : ur.reg;
        if (idx != 0) {
            uint32_t mac;
            if (ur.raw) {
                for (int i = 0; i < 4; i++) {
                    if (has(ur.dest, i)) {
                        d->u[i] = ur.ru[i];
                    }
                }
                mac = 0;
            }
            else {
                mac = write_fmac(*d, ur.dest, ur.r);
            }
            pp.ready[idx] = pp.cyc + 4;
            if (ur.flags) {
                push_flags(vu, pp, true, mac, false, 0);
            }
        }
        else if (ur.flags) {
            // Writes to VF0 are discarded but still set flags.
            Vec scratch {};
            push_flags(vu, pp, true, write_fmac(scratch, ur.dest, ur.r), false, 0);
        }
    }
    if (ur.clip) {
        push_flags(vu, pp, false, 0, true, pp.clip_now);
    }
    uint64_t before = cyc_before_pair;
    pp.cyc++;
    g_pairs_run++;
    if (pp.kick_pending) {
        pp.kick_credit += pp.cyc - before;
        if (pp.kick_credit >= 2) {
            uint32_t qwc = static_cast<uint32_t>(pp.kick_credit / 2);
            pp.kick_credit &= 1;
            pp.kick_pending = !gs::gif_kick_step(qwc);
        }
    }

    *target = lr.target;
    return lr.branch;
}

void step(Vu& vu, Pipe& pp, RunState& st, bool tracing, uint64_t n)
{
    uint32_t pc = st.pc;
    const Decoded& dec = decoded(vu, pc);
    uint32_t target = 0;
    bool branch = exec_pair(vu, pp, dec, pc, tracing, n, &target);
    bool ebit = dec.ebit;
    bool stop = st.end_after_next;
    uint32_t next = (pc + 8) & (vu.micro_size - 1);
    if (st.branch_pending) {
        next = st.branch_target;
        st.branch_pending = false;
    }
    else if (branch) {
        st.branch_pending = true;
        st.branch_target = target;
    }
    if (ebit) {
        st.end_after_next = true;
    }
    st.pc = next;
    st.done = stop;
}

// After the E bit's delay slot: let the packet and pending results land.
void finish(Vu& vu, Pipe& pp, const RunState& st)
{
    if (pp.kick_pending) {
    gs::gif_kick_step(UINT32_MAX);
    }
    pp.cyc += 64; // pending results land so the next program sees them
    retire(vu, pp);
    settle_flags(vu, pp);
    vu.tpc = st.pc;
}

#if IMOQ_VU_JIT
#include "ps2/vu_jit.inc"
#include "ps2/vu_aot.inc"
#else
#include "ps2/vu_jit_none.inc"
#endif

extern "C" int g_swap_count; // libgraph.cpp

void run(Vu& vu, uint32_t pc)
{
    // Denormals-are-zero while VU code runs: the generated arithmetic relies on it to read
    // denormal operands as signed zero, as the VU does (emit_clamp_arith). Results are
    // unaffected (no flush-to-zero), so the underflow flags still see them.
#if defined(__aarch64__)
    // (arm64: FPCR.FZ, which flushes results as well as operands; the interpreter clamps its
    // results itself)
    struct DazScope {
        uint64_t saved;
        DazScope()
        {
            asm volatile("mrs %0, fpcr" : "=r"(saved));
            asm volatile("msr fpcr, %0" : : "r"(saved | (1ull << 24)));
        }
        ~DazScope() { asm volatile("msr fpcr, %0" : : "r"(saved)); }
    } daz;
#else
    struct DazScope {
        unsigned saved = _mm_getcsr();
        DazScope() { _mm_setcsr(saved | 0x40); }
        ~DazScope() { _mm_setcsr(saved); }
    } daz;
#endif
    if (vu.index == 1) {
        g_vu1_program = pc;
        // IMOQ_VU_CAPTURE=file: writes the VU1 state at the start of IMOQ_VU_CAPTURE_COUNT
        // program runs from game frame IMOQ_VU_CAPTURE_FROM on, for tools/vu_bench.
        static std::FILE* capture = nullptr;
        static long capture_left = -1;
        static const long capture_from = std::getenv("IMOQ_VU_CAPTURE_FROM") ? std::atol(std::getenv("IMOQ_VU_CAPTURE_FROM")) : 0;
        // vu::request_capture() (F9, with the GS capture) starts one into vu_capture_<frame>.bin.
        if (g_vu_capture_requested.exchange(false) && !capture) {
            std::string name = "vu_capture_" + std::to_string(g_swap_count) + ".bin";
            capture = std::fopen(name.c_str(), "wb");
            capture_left = 5000;
            ps2_log("[vu1] capture to %s started at game frame %d", name.c_str(), g_swap_count);
        }
        if (capture_left < 0) {
            const char* path = std::getenv("IMOQ_VU_CAPTURE");
            capture_left = path ? (std::getenv("IMOQ_VU_CAPTURE_COUNT") ? std::atol(std::getenv("IMOQ_VU_CAPTURE_COUNT")) : 5000) : 0;
            capture = path ? std::fopen(path, "wb") : nullptr;
        }
        if (capture && capture_left > 0 && (g_swap_count >= capture_from || !std::getenv("IMOQ_VU_CAPTURE"))) {
            std::fwrite(&pc, 4, 1, capture);
            std::fwrite(&vu, sizeof(Vu), 1, capture);
            if (--capture_left == 0) {
                std::fclose(capture);
                capture = nullptr;
                ps2_log("[vu1] capture complete");
            }
        }
        // IMOQ_TRACE_LIGHT=N logs VU1 lighting registers at the first N runs of 0x0a08/0x0a40.
        static long light_left = std::getenv("IMOQ_TRACE_LIGHT") ? std::atol(std::getenv("IMOQ_TRACE_LIGHT")) : 0;
        if (light_left > 0 && (pc == 0x0a08 || pc == 0x0a40)) {
            light_left--;
            for (int r : { 5, 6, 7, 9, 10, 11, 12, 16 }) {
                ps2_log("[vu1] light vf%d = %g %g %g %g", r, vu.vf[r].f[0], vu.vf[r].f[1], vu.vf[r].f[2], vu.vf[r].f[3]);
            }
            const Vec* mem = reinterpret_cast<const Vec*>(vu.data);
            uint32_t top = vu.top & (vu.data_qwc - 1);
            for (int k = 0; k < 3; k++) {
                const Vec& n = mem[(top + 9 + k * 4 + 1) & (vu.data_qwc - 1)];
                ps2_log("[vu1] light vertex %d normal %d %d %d %d", k, n.i[0], n.i[1], n.i[2], n.i[3]);
            }
        }
    }
    // VU1 time and instruction pairs for the debug overlay, recorded however the run ends.
    struct RunStats {
        bool on;
        uint64_t pairs0;
        std::chrono::steady_clock::time_point t0;
        ~RunStats()
        {
            if (on) {
                auto& c = perf::counters();
                perf::add(c.vu1_programs, 1);
                perf::add(c.vu1_pairs, g_pairs_run - pairs0);
                perf::add(c.vu1_ns, static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count()));
            }
        }
    } run_stats { vu.index == 1, g_pairs_run, std::chrono::steady_clock::now() };
    Pipe pp;
    pp.clip_now = vu.clip;
    RunState st;
    st.pc = pc & (vu.micro_size - 1);
    const bool tracing = g_trace_left > 0 && vu.index == 1;
    const bool use_jit = jit_enabled() && !tracing && vu.index == 1;
    // A program compiled ahead of time runs as a whole (it hands over to the JIT if it
    // meets a jump target it wasn't generated for).
    if (use_jit && aot_enabled()) {
        if (AotFn fn = aot_lookup(vu, st.pc)) {
            uint32_t exit_pc = 0;
            bool ended = fn(vu, pp, &exit_pc);
            st.pc = exit_pc & (vu.micro_size - 1);
            if (ended) {
                finish(vu, pp, st);
                return;
            }
        }
    }
    for (uint64_t n = 0; n < 4000000 && !st.done; n++) {
        if (use_jit && !st.branch_pending && !st.end_after_next) {
            if (JitBlock* blk = jit_block(vu, st.pc)) {
                jit_run(vu, pp, st, *blk);
                n += blk->npairs;
                continue;
            }
        }
        step(vu, pp, st, tracing, n);
    }
    if (st.done) {
        finish(vu, pp, st);
        return;
    }
    if (pp.kick_pending) {
        gs::gif_kick_step(UINT32_MAX);
    }
    ps2_log("[vu%d] program did not reach its E bit; stopped at 0x%x", vu.index, st.pc);
    vu.tpc = st.pc;
}

// Writes the JIT's stage map (VU_JIT_MAP): "code-address pc stage" per line.
void dump_jit_map(const char* path)
{
    if (std::FILE* f = std::fopen(path, "w")) {
        for (const JitMapEntry& m : g_jit_map) {
            std::fprintf(f, "%llx %x %d\n", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(m.code)), m.pc, m.stage);
        }
        std::fclose(f);
    }
}

// tools/vu_bench --aot-gen: writes port/ps2/vu_aot_generated.inc for programs at `entries`
// in the micro memory of `state` (one capture record), with the JR targets seen for each.
bool aot_generate_file(const Vu& state, const std::vector<AotRequest>& reqs, const char* path)
{
    static Vu vu;
    vu = state;
    vu.micro_gen += 0x10000; // fresh decode cache
    std::FILE* out = std::fopen(path, "w");
    if (!out) {
        return false;
    }
    std::fprintf(out, "// Generated by tools/vu_bench --aot-gen (see port/ps2/vu_aot.inc). Do not edit.\n// clang-format off\n#pragma clang diagnostic ignored \"-Wunused-label\"\n#pragma clang diagnostic ignored \"-Wunused-variable\"\n\n");
    bool ok = true;
    for (const AotRequest& r : reqs) {
        ok = aot_generate(vu, r.entry, r.jr_targets, r.name.c_str(), out) && ok;
    }
    std::fprintf(out, "const AotProgram kAotPrograms[] = {\n");
    for (const AotRequest& r : reqs) {
        std::fprintf(out, "    { \"%s\", 0x%04xu, kAotWords_%s, sizeof(kAotWords_%s) / 12, &aot_%s },\n", r.name.c_str(), r.entry, r.name.c_str(), r.name.c_str(), r.name.c_str());
    }
    std::fprintf(out, "};\n");
    std::fclose(out);
    return ok;
}

} // namespace ps2::vu
