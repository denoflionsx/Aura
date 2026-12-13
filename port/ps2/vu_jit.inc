// VU recompiler (included by vu.cpp, inside its anonymous namespace).
//
// A block is a straight run of instruction pairs starting at some address: up to a branch
// and its delay slot, the E bit and its delay slot, or a length limit. It is translated
// once into x86-64 code that performs exactly what step() would for each pair, keeping the
// same pipeline model (Pipe) so blocks and interpreted pairs can follow each other at any
// pair. run() enters a block whenever no branch or end is pending.
//
// IMOQ_VU_JIT=0 turns it off (interpreter only).

struct JitScratch;

struct JitPair {
    Decoded dec;
    uint32_t pc;
};

struct JitBlock {
    uint32_t (*fn)(Vu*, Pipe*, JitScratch*) = nullptr; // returns the next pc, with kJitEnd set after the E bit
    uint32_t npairs = 0;
    std::vector<JitPair> pairs; // referenced by the generated code
    std::vector<JitPair> deps;  // pairs after the block its code relies on (dead_mac_updates)
};

constexpr uint32_t kJitEnd = 0x80000000u;

bool jit_enabled()
{
    static const bool on = [] {
        const char* e = std::getenv("IMOQ_VU_JIT");
        return !(e && e[0] == '0');
    }();
    return on;
}

// Scratch for generated code (per thread: VU0 runs on the game thread, VU1 on the DMA thread).
struct JitScratch {
    UpperResult ur;
    uint32_t mac_or = 0; // OR of the MAC values of dropped flag updates (see dead_mac)
};
thread_local JitScratch t_jit_scratch;

// Constants the generated code loads (16-byte aligned rows).
struct alignas(16) JitConsts {
    uint32_t sign[4], exp[4], max[4], mant[4], zero[4], abs[4], top[4];
    float itof[4][4]; // ITOF0/4/12/15 scales
    float ftoi[4][4]; // FTOI0/4/12/15 scales
    uint32_t big[4], imax[4]; // 0x4effffff (largest float below 2^31), 0x7fffffff
    uint32_t lane[16][4];    // dest field -> lane mask
    uint32_t notlane[16][4]; // its complement
    JitConsts()
    {
        for (int i = 0; i < 4; i++) {
            sign[i] = 0x80000000u;
            exp[i] = 0x7f800000u;
            max[i] = 0x7f7fffffu;
            mant[i] = 0x007fffffu;
            zero[i] = 0;
            abs[i] = 0x7fffffffu;
            top[i] = 0x80000000u;
            itof[0][i] = 1.0f;
            itof[1][i] = 1.0f / 16.0f;
            itof[2][i] = 1.0f / 4096.0f;
            itof[3][i] = 1.0f / 32768.0f;
            ftoi[0][i] = 1.0f;
            ftoi[1][i] = 16.0f;
            ftoi[2][i] = 4096.0f;
            ftoi[3][i] = 32768.0f;
            big[i] = 0x4effffffu;
            imax[i] = 0x7fffffffu;
        }
        for (int d = 0; d < 16; d++) {
            for (int i = 0; i < 4; i++) {
                lane[d][i] = (d >> (3 - i)) & 1 ? 0xffffffffu : 0;
                notlane[d][i] = ~lane[d][i];
            }
        }
    }
};
const JitConsts kJit;

// ---- helpers called from generated code ----

// Upper ops without inline code: compute into the scratch result.
void jit_upper(Vu* vu, Pipe* pp, const JitPair* jp, JitScratch* js)
{
    js->ur = UpperResult {};
    jp->dec.upper_fn(*vu, *pp, jp->dec.upper, jp->dec.up, js->ur);
}

// Their writeback, as in exec_pair.
void jit_upper_wb(Vu* vu, Pipe* pp, JitScratch* js)
{
    UpperResult& ur = js->ur;
    if (ur.kind != UpperResult::NONE) {
        Vec* d = ur.kind == UpperResult::ACC ? &vu->acc : &vu->vf[ur.reg];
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
            pp->ready[idx] = pp->cyc + 4;
            if (ur.flags) {
                push_flags(*vu, *pp, true, mac, false, 0);
            }
        }
        else if (ur.flags) {
            Vec scratch {};
            push_flags(*vu, *pp, true, write_fmac(scratch, ur.dest, ur.r), false, 0);
        }
    }
    if (ur.clip) {
        push_flags(*vu, *pp, false, 0, true, pp->clip_now);
    }
}

// Lower op: execute and write back (before the upper writeback), noting a branch.
void jit_lower(Vu* vu, Pipe* pp, const JitPair* jp)
{
    LowerResult lr;
    exec_lower(*vu, *pp, jp->dec.lower, jp->pc, lr);
    if (lr.vf_write && lr.reg) {
        for (int i = 0; i < 4; i++) {
            if (has(lr.dest, i)) {
                vu->vf[lr.reg].u[i] = lr.value.u[i];
            }
        }
        pp->ready[lr.reg] = pp->cyc + 4;
    }
    if (lr.vi_write && lr.vi_reg) {
        vu->vi[lr.vi_reg] = lr.vi_value;
    }
    if (lr.branch) {
        pp->jit_taken = true;
        pp->jit_target = lr.target;
    }
}

void jit_push_mac(Vu* vu, Pipe* pp, uint32_t mac)
{
    push_flags(*vu, *pp, true, mac, false, 0);
}


// XGKICK transfer progress for the cycles this pair took (cyc already incremented).
void jit_kick(Pipe* pp, uint64_t before)
{
    pp->kick_credit += pp->cyc - before;
    if (pp->kick_credit >= 2) {
        uint32_t qwc = static_cast<uint32_t>(pp->kick_credit / 2);
        pp->kick_credit &= 1;
        pp->kick_pending = !gs::gif_kick_step(qwc);
    }
}

bool lower_is_branch(const Decoded& d)
{
    if (d.ibit || (d.lower & 0x80000000u)) {
        return false;
    }
    uint32_t major = d.lower >> 25;
    return major == 0x20 || major == 0x21 || major == 0x24 || major == 0x25 || (major >= 0x28 && major <= 0x2f && major != 0x2a && major != 0x2b);
}

struct JitCache {
    struct Entry {
        uint32_t gen = 0;      // micro_gen + 1 when compiled
        JitBlock* block = nullptr; // nullptr with gen set: can't start a block here
    };
    Entry entries[2048];
    std::vector<std::unique_ptr<JitBlock>> blocks;
    uint8_t* code = nullptr;
    size_t code_size = 0, code_used = 0;
    uint8_t* retire_stub = nullptr; // shared code at the start of the buffer
    uint8_t* settle_stub = nullptr;
};
JitCache g_jit[2];

constexpr size_t kJitCodeSize = 16u << 20;
constexpr uint32_t kJitMaxPairs = 256;

void jit_flush(JitCache& c)
{
    for (auto& e : c.entries) {
        e = JitCache::Entry {};
    }
    c.blocks.clear();
    c.code_used = 0;
    c.retire_stub = nullptr;
    c.settle_stub = nullptr;
}

// ---- code generation ----

const uint8_t* g_retire_stub; // see emit_retire_stub()
const uint8_t* g_settle_stub; // see emit_settle_stub()
// Registers in a block: rbx = Vu*, r12 = Pipe*, r13 = &kJit, r14 = JitScratch*,
// rbp = the cycle count (pp.cyc, written back before calls and at the end), r15 = the
// cycle count before the current pair (XGKICK progress). xmm0-xmm5 only.

#define VU_OFF(f) static_cast<int32_t>(offsetof(Vu, f))
#define PP_OFF(f) static_cast<int32_t>(offsetof(Pipe, f))
#define JC_OFF(f) static_cast<int32_t>(offsetof(JitConsts, f))

// C++ helpers read pp.cyc: write the block's cycle register (rbp) back first. They don't
// change it.
void emit_call(x86::Emitter& e, const void* fn)
{
    e.store64(x86::R12, PP_OFF(cyc), x86::RBP);
    e.mov_imm64(x86::RAX, reinterpret_cast<uintptr_t>(fn));
    e.call(x86::RAX);
}

// Upper ops generated inline: the FMAC arithmetic family.
bool upper_inline(const Upper& u)
{
    switch (u.op) {
    case UOp::ADD: case UOp::SUB: case UOp::MUL: case UOp::MADD: case UOp::MSUB:
    case UOp::ADDA: case UOp::SUBA: case UOp::MULA: case UOp::MADDA: case UOp::MSUBA:
    case UOp::MAX: case UOp::MINI: case UOp::ITOF0: case UOp::ITOF4: case UOp::ITOF12: case UOp::ITOF15: case UOp::ABS:
    case UOp::FTOI0: case UOp::FTOI4: case UOp::FTOI12: case UOp::FTOI15:
        return true;
    default:
        return false;
    }
}

// What an inline upper op writes: the register index (kAcc for ACC), and whether it sets
// the MAC/status flags.
void upper_target(const Decoded& d, int* idx, bool* flags)
{
    const Upper& u = d.up;
    bool acc = u.op == UOp::ADDA || u.op == UOp::SUBA || u.op == UOp::MULA || u.op == UOp::MADDA || u.op == UOp::MSUBA;
    bool unary = (u.op >= UOp::ITOF0 && u.op <= UOp::FTOI15) || u.op == UOp::ABS;
    *idx = acc ? kAcc : unary ? ft_of(d.upper) : fd_of(d.upper);
    *flags = !(u.op == UOp::MAX || u.op == UOp::MINI || unary);
}

// x = vf4(x): denormal lanes become signed zero, Inf/NaN lanes the signed maximum.
// Uses t0, t1, t2 as temporaries.
void emit_clamp(x86::Emitter& e, x86::Xmm x, x86::Xmm t0, x86::Xmm t1, x86::Xmm t2)
{
    using namespace x86;
    e.movaps(t2, x);
    e.andps_mem(t2, R13, JC_OFF(sign));  // t2 = sign
    e.movaps(t0, x);
    e.andps_mem(t0, R13, JC_OFF(exp));   // t0 = e
    e.movaps(t1, t0);
    e.pcmpeqd_mem(t0, R13, JC_OFF(zero)); // t0 = den
    e.pcmpeqd_mem(t1, R13, JC_OFF(exp));  // t1 = inf
    e.orps(t0, t1);                       // lanes to replace
    e.andnps(t0, x);                      // t0 = x & ~(den | inf)
    e.movaps(x, t2);
    e.orps_mem(x, R13, JC_OFF(max));      // x = sign | MAX
    e.andps(x, t1);                       // only inf lanes
    e.andnps(t1, t2);                     // t1 = sign & ~inf (den lanes get sign; normal lanes masked below)
    // normal lanes: from t0; inf lanes: sign|MAX (in x); den lanes: sign.
    // t1 holds sign for non-inf lanes, which is only wanted on den lanes; normal lanes'
    // sign bit is already in t0, so OR-ing it in is harmless.
    e.orps(x, t0);
    e.orps(x, t1);
}

// x = vf4(x) for an operand of SSE arithmetic: Inf/NaN lanes become the signed maximum.
// Denormal lanes are left as they are: VU code runs with MXCSR.DAZ set (see run()), so the
// arithmetic reads them as signed zero, exactly as vf4 would make them. Uses t.
void emit_clamp_arith(x86::Emitter& e, x86::Xmm x, x86::Xmm t)
{
    using namespace x86;
    e.movaps(t, x);
    e.andps_mem(t, R13, JC_OFF(sign));
    e.andps_mem(x, R13, JC_OFF(abs));
    e.pminsd_mem(x, R13, JC_OFF(max)); // as integers: exponent 255 sorts above the maximum
    e.orps(x, t);
}

void emit_store_fields(x86::Emitter& e, x86::Reg base, int32_t disp, int dest);

// MAC flags and the clamped store of xmm0 into [rbx + dst] (dst < 0: no store, VF0).
// Leaves the MAC value in eax. Uses xmm1-xmm5, rcx, rdx.
void emit_fmac_writeback_slow(x86::Emitter& e, int32_t dst, int dest)
{
    using namespace x86;
    e.movaps(XMM1, XMM0);
    e.andps_mem(XMM1, R13, JC_OFF(sign));   // sign
    e.movaps(XMM2, XMM0);
    e.andps_mem(XMM2, R13, JC_OFF(exp));    // e
    e.movaps(XMM3, XMM2);
    e.pcmpeqd_mem(XMM3, R13, JC_OFF(exp));  // over
    e.pcmpeqd_mem(XMM2, R13, JC_OFF(zero)); // den
    e.movaps(XMM4, XMM0);
    e.andps_mem(XMM4, R13, JC_OFF(mant));
    e.pcmpeqd_mem(XMM4, R13, JC_OFF(zero)); // mantissa == 0
    e.andnps(XMM4, XMM2);                   // under = den & mantissa != 0
    // v = over ? sign|MAX : x; v = under ? sign : v
    e.movaps(XMM5, XMM1);
    e.orps_mem(XMM5, R13, JC_OFF(max));
    e.andps(XMM5, XMM3);
    e.movaps(XMM2, XMM3);
    e.andnps(XMM2, XMM0);
    e.movaps(XMM0, XMM2);
    e.orps(XMM0, XMM5);
    e.movaps(XMM5, XMM1);
    e.andps(XMM5, XMM4);
    e.movaps(XMM2, XMM4);
    e.andnps(XMM2, XMM0);
    e.movaps(XMM0, XMM2);
    e.orps(XMM0, XMM5);
    // zero = (v & ~SIGN) == 0
    e.movaps(XMM2, XMM0);
    e.andps_mem(XMM2, R13, JC_OFF(abs));
    e.pcmpeqd_mem(XMM2, R13, JC_OFF(zero));
    if (dst >= 0) {
        if (dest == 15) {
            e.movups_store(RBX, dst, XMM0);
        }
        else if (dest) {
            e.movups_load(XMM5, RBX, dst);
            e.andps_mem(XMM5, R13, JC_OFF(notlane) + dest * 16);
            e.andps_mem(XMM0, R13, JC_OFF(lane) + dest * 16);
            e.orps(XMM0, XMM5);
            e.movups_store(RBX, dst, XMM0);
        }
    }
    // MAC: lanes reversed so x lands in bit 3 of each field.
    e.pshufd(XMM2, XMM2, 0x1b);
    e.movmskps(RAX, XMM2);
    e.pshufd(XMM1, XMM1, 0x1b);
    e.movmskps(RCX, XMM1);
    e.shl32(RCX, 4);
    e.alu32(0x09, RAX, RCX);
    e.pshufd(XMM4, XMM4, 0x1b);
    e.movmskps(RCX, XMM4);
    e.shl32(RCX, 8);
    e.alu32(0x09, RAX, RCX);
    e.pshufd(XMM3, XMM3, 0x1b);
    e.movmskps(RCX, XMM3);
    e.shl32(RCX, 12);
    e.alu32(0x09, RAX, RCX);
    e.and32_imm(RAX, static_cast<uint32_t>(dest | dest << 4 | dest << 8 | dest << 12));
}

struct BlockState;

// Whether reading these lanes of register r needs no clamp (BlockState::clamped).
bool known_clamped(const BlockState& bs, int r, int lanes);

// The upper op's result into xmm0 (sources read before the lower op runs). Only the dest
// lanes of the result are used, so only those lanes of the operands matter.
void emit_upper_compute(x86::Emitter& e, const Decoded& d, const BlockState& bs)
{
    using namespace x86;
    const Upper& u = d.up;
    int fs = fs_of(d.upper), ft = ft_of(d.upper);
    const int lanes = dest_of(d.upper);
    const bool s_ok = known_clamped(bs, fs, lanes);
    const bool t_ok = u.src == Src::VEC ? known_clamped(bs, ft, lanes) : u.src == Src::BC ? known_clamped(bs, ft, 8 >> u.bc) : false;
    if (u.op >= UOp::ITOF0 && u.op <= UOp::ITOF15) {
        // float(S as integers) * scale, from the raw bits
        e.movups_load(XMM0, RBX, VU_OFF(vf) + fs * 16);
        e.cvtdq2ps(XMM0, XMM0);
        e.movups_load(XMM1, R13, JC_OFF(itof) + (static_cast<int>(u.op) - static_cast<int>(UOp::ITOF0)) * 16);
        e.mulps(XMM0, XMM1);
        return;
    }
    if (u.op >= UOp::FTOI0 && u.op <= UOp::FTOI15) {
        // Truncate s * 2^k: exact in float, so the same as the interpreter's double math;
        // values from 2^31 up saturate to 0x7fffffff (cvttps2dq already gives 0x80000000
        // for the negative side).
        e.movups_load(XMM0, RBX, VU_OFF(vf) + fs * 16);
        if (!s_ok) {
            emit_clamp(e, XMM0, XMM2, XMM3, XMM4);
        }
        e.movups_load(XMM1, R13, JC_OFF(ftoi) + (static_cast<int>(u.op) - static_cast<int>(UOp::FTOI0)) * 16);
        e.mulps(XMM0, XMM1);
        e.movaps(XMM2, XMM0);
        e.movups_load(XMM3, R13, JC_OFF(big));
        e.pcmpgtd(XMM2, XMM3);                 // bits > 0x4effffff: >= 2^31 (positive)
        e.cvttps2dq(XMM0, XMM0);
        e.movups_load(XMM3, R13, JC_OFF(imax));
        e.andps(XMM3, XMM2);
        e.andnps(XMM2, XMM0);
        e.movaps(XMM0, XMM2);
        e.orps(XMM0, XMM3);
        return;
    }
    if (u.op == UOp::ABS) {
        e.movups_load(XMM0, RBX, VU_OFF(vf) + fs * 16);
        if (!s_ok) {
            emit_clamp(e, XMM0, XMM2, XMM3, XMM4);
        }
        e.andps_mem(XMM0, R13, JC_OFF(abs));
        return;
    }
    // T -> xmm1
    switch (u.src) {
    case Src::VEC:
        e.movups_load(XMM1, RBX, VU_OFF(vf) + ft * 16);
        break;
    case Src::BC:
        e.movss_load(XMM1, RBX, VU_OFF(vf) + ft * 16 + u.bc * 4);
        e.shufps(XMM1, XMM1, 0);
        break;
    case Src::I:
        e.movss_load(XMM1, RBX, VU_OFF(i_reg));
        e.shufps(XMM1, XMM1, 0);
        break;
    case Src::Q:
        e.movss_load(XMM1, RBX, VU_OFF(q));
        e.shufps(XMM1, XMM1, 0);
        break;
    }
    // S -> xmm0. MAX/MINI compare the bits, so they need denormals cleared too.
    e.movups_load(XMM0, RBX, VU_OFF(vf) + fs * 16);
    if (u.op == UOp::MAX || u.op == UOp::MINI) {
        if (!t_ok) {
            emit_clamp(e, XMM1, XMM2, XMM3, XMM4);
        }
        if (!s_ok) {
            emit_clamp(e, XMM0, XMM2, XMM3, XMM4);
        }
    }
    else {
        if (!t_ok) {
            emit_clamp_arith(e, XMM1, XMM2);
        }
        if (!s_ok) {
            emit_clamp_arith(e, XMM0, XMM2);
        }
    }
    switch (u.op) {
    case UOp::ADD: case UOp::ADDA: e.addps(XMM0, XMM1); break;
    case UOp::SUB: case UOp::SUBA: e.subps(XMM0, XMM1); break;
    case UOp::MUL: case UOp::MULA: e.mulps(XMM0, XMM1); break;
    case UOp::MAX: case UOp::MINI: {
        // Ordered as signed integers after mapping negatives to 0x80000000 - x.
        for (Xmm r : { XMM0, XMM1 }) {
            Xmm k = r == XMM0 ? XMM2 : XMM3;
            e.movaps(XMM4, r);
            e.psrad(XMM4, 31);                       // negative lanes
            e.movups_load(k, R13, JC_OFF(top));
            e.psubd(k, r);                           // 0x80000000 - x
            e.andps(k, XMM4);
            e.andnps(XMM4, r);
            e.orps(k, XMM4);                         // key
        }
        // MAX keeps s where ks >= kt: take t where kt > ks. MINI: take t where ks > kt.
        if (u.op == UOp::MAX) {
            e.pcmpgtd(XMM3, XMM2); // xmm3 = kt > ks
            e.movaps(XMM4, XMM3);
        }
        else {
            e.pcmpgtd(XMM2, XMM3); // xmm2 = ks > kt
            e.movaps(XMM4, XMM2);
        }
        e.andps(XMM1, XMM4);
        e.andnps(XMM4, XMM0);
        e.movaps(XMM0, XMM4);
        e.orps(XMM0, XMM1);
        break;
    }
    case UOp::MADD: case UOp::MADDA:
    case UOp::MSUB: case UOp::MSUBA:
        e.mulps(XMM0, XMM1);
        emit_clamp_arith(e, XMM0, XMM2);
        e.movups_load(XMM5, RBX, VU_OFF(acc));
        if (!known_clamped(bs, kAcc, lanes)) {
            emit_clamp_arith(e, XMM5, XMM2);
        }
        if (u.op == UOp::MADD || u.op == UOp::MADDA) {
            e.addps(XMM5, XMM0);
        }
        else {
            e.subps(XMM5, XMM0);
        }
        e.movaps(XMM0, XMM5);
        break;
    default:
        break;
    }
}

bool lower_is_nop(const Decoded& d)
{
    // MOVE with VF0 as destination (the assembler's NOP) changes nothing.
    uint32_t w = d.lower;
    return (w & 0x80000000u) && (w & 0x3f) == 0x3c && ((((w >> 6) & 31) << 2) | (w & 3)) == 0x30 && ft_of(w) == 0;
}

void emit_fmac_writeback(x86::Emitter& e, int32_t dst, int dest)
{
    using namespace x86;
    // Fast path: no lane in `dest` is zero, denormal, Inf or NaN (exponent 0 or 255), so the
    // value needs no clamping and only the sign flags can be set.
    e.movaps(XMM1, XMM0);
    e.andps_mem(XMM1, R13, JC_OFF(exp));
    e.movaps(XMM2, XMM1);
    e.pcmpeqd_mem(XMM1, R13, JC_OFF(exp));
    e.pcmpeqd_mem(XMM2, R13, JC_OFF(zero));
    e.orps(XMM1, XMM2);
    e.pshufd(XMM1, XMM1, 0x1b); // MAC lane order: x in bit 3
    e.movmskps(RAX, XMM1);
    e.test32_imm(RAX, static_cast<uint32_t>(dest));
    uint8_t* slow = e.jcc(CC_NE);
    if (dst >= 0) {
        if (dest == 15) {
            e.movups_store(RBX, dst, XMM0);
        }
        else if (dest) {
            e.movups_load(XMM5, RBX, dst);
            e.andps_mem(XMM5, R13, JC_OFF(notlane) + dest * 16);
            e.movaps(XMM1, XMM0);
            e.andps_mem(XMM1, R13, JC_OFF(lane) + dest * 16);
            e.orps(XMM1, XMM5);
            e.movups_store(RBX, dst, XMM1);
        }
    }
    e.pshufd(XMM1, XMM0, 0x1b);
    e.movmskps(RAX, XMM1);
    e.shl32(RAX, 4);
    e.and32_imm(RAX, static_cast<uint32_t>(dest << 4));
    uint8_t* done = e.jmp();
    e.bind(slow);
    emit_fmac_writeback_slow(e, dst, dest);
    e.bind(done);
}

// ---- inline lower ops ----

// The flag queue push of push_flags(pp, true, eax, false, 0). Uses rcx, rdx.
//
// With four updates queued the oldest has landed (each was pushed by a later pair, and every
// pair takes a cycle: it is at least 4 cycles old), so it is landed here first, as
// settle_flags would land it. Its MAC goes to vu.mac and into mac_landed_or, and the status
// register follows only when something may read it (settle_flags, the settle stub:
// Pipe::macs_landed). The queue stays at four, and nothing lands later in a loop with
// branches on each value.
void emit_push_mac(x86::Emitter& e)
{
    using namespace x86;
    const int32_t fl = PP_OFF(flags);
    e.cmp32_imm(R12, PP_OFF(nflags), 4);
    {
        uint8_t* few = e.jcc(CC_B);
        e.load32(RDX, R12, PP_OFF(flags_head));
        e.imul32_imm(RDX, RDX, static_cast<int32_t>(sizeof(FlagUpdate)));
        e.add64(RDX, R12);
        e.cmp8_imm(RDX, fl + static_cast<int32_t>(offsetof(FlagUpdate, has_mac)), 0);
        uint8_t* no_mac = e.jcc(CC_E);
        e.load32(RCX, RDX, fl + static_cast<int32_t>(offsetof(FlagUpdate, mac)));
        e.store32(RBX, VU_OFF(mac), RCX);
        e.or32_mem(R12, PP_OFF(mac_landed_or), RCX);
        e.store8_imm(R12, PP_OFF(macs_landed), 1);
        e.bind(no_mac);
        e.cmp8_imm(RDX, fl + static_cast<int32_t>(offsetof(FlagUpdate, has_clip)), 0);
        uint8_t* no_clip = e.jcc(CC_E);
        e.load32(RCX, RDX, fl + static_cast<int32_t>(offsetof(FlagUpdate, clip)));
        e.store32(RBX, VU_OFF(clip), RCX);
        e.bind(no_clip);
        e.load32(RCX, R12, PP_OFF(flags_head));
        e.add32_imm(RCX, 1);
        e.and32_imm(RCX, Pipe::kFlagQueue - 1);
        e.store32(R12, PP_OFF(flags_head), RCX);
        e.dec32_mem(R12, PP_OFF(nflags));
        e.bind(few);
    }
    e.cmp32_imm(R12, PP_OFF(nflags), Pipe::kFlagQueue);
    uint8_t* full = e.jcc(CC_E);
    e.load32(RDX, R12, PP_OFF(flags_head));
    e.load32(RCX, R12, PP_OFF(nflags));
    e.alu32(0x01, RDX, RCX);
    e.and32_imm(RDX, Pipe::kFlagQueue - 1);
    e.imul32_imm(RDX, RDX, static_cast<int32_t>(sizeof(FlagUpdate)));
    e.add64(RDX, R12);
    e.lea(RCX, RBP, 4);
    e.store64(RDX, fl + static_cast<int32_t>(offsetof(FlagUpdate, ready)), RCX);
    e.store8_imm(RDX, fl + static_cast<int32_t>(offsetof(FlagUpdate, has_mac)), 1);
    e.store32(RDX, fl + static_cast<int32_t>(offsetof(FlagUpdate, mac)), RAX);
    e.store8_imm(RDX, fl + static_cast<int32_t>(offsetof(FlagUpdate, has_clip)), 0);
    e.inc32_mem(R12, PP_OFF(nflags));
    uint8_t* done = e.jmp();
    e.bind(full); // queue full: the C++ path settles due results first
    e.mov(kArg2, RAX);
    e.mov(kArg0, RBX);
    e.mov(kArg1, R12);
    emit_call(e, reinterpret_cast<const void*>(&jit_push_mac));
    e.bind(done);
}

uint32_t lower_idx(uint32_t w)
{
    return (((w >> 6) & 31) << 2) | (w & 3);
}

// Lower ops generated inline (the rest call jit_lower).
bool lower_inline(const Decoded& d)
{
    uint32_t w = d.lower;
    if (w & 0x80000000u) {
        uint32_t op = w & 0x3f;
        if (op == 0x30 || op == 0x31 || op == 0x32 || op == 0x34 || op == 0x35) {
            return true; // IADD ISUB IADDI IAND IOR
        }
        if (op < 0x3c) {
            return false;
        }
        switch (lower_idx(w)) {
        case 0x30: case 0x31: case 0x34: case 0x35: case 0x36: case 0x37: // MOVE MR32 LQI SQI LQD SQD
        case 0x3b: case 0x3c: case 0x3d: case 0x3e: case 0x3f:            // WAITQ MTIR MFIR ILWR ISWR
        case 0x68: case 0x69: case 0x7b:                                    // XTOP XITOP WAITP
            return true;
        default:
            return false;
        }
    }
    switch (w >> 25) {
    case 0x00: case 0x01: case 0x04: case 0x05: case 0x08: case 0x09: // LQ SQ ILW ISW IADDIU ISUBIU
    case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17: // flag tests
    case 0x18: case 0x1a: case 0x1b: case 0x1c:
    case 0x20: case 0x21: case 0x24: case 0x25: case 0x28: case 0x29: case 0x2c: case 0x2d: case 0x2e: case 0x2f: // branches
        return true;
    default:
        return false;
    }
}

// Inline lower ops that use xmm registers (the upper result must be saved first).
bool lower_touches_xmm(const Decoded& d)
{
    uint32_t w = d.lower;
    if (!(w & 0x80000000u)) {
        uint32_t m = w >> 25;
        return m == 0x00 || m == 0x01;
    }
    if ((w & 0x3f) < 0x3c) {
        return false;
    }
    uint32_t idx = lower_idx(w);
    return idx == 0x30 || idx == 0x31 || idx == 0x34 || idx == 0x35 || idx == 0x36 || idx == 0x37 || idx == 0x3d;
}

// rax = &data[(vi[reg] + imm) & mask] (with rbx added; address [rax + VU_OFF(data)]).
void emit_mem_addr(x86::Emitter& e, int reg, int32_t imm, uint32_t mask)
{
    using namespace x86;
    e.load16z(RAX, RBX, VU_OFF(vi) + reg * 2);
    if (imm) {
        e.add32_imm(RAX, imm);
    }
    e.and32_imm(RAX, mask);
    e.shl32(RAX, 4);
    e.add64(RAX, RBX);
}

// Stores xmm0 into the fields of [base + disp] selected by dest. Uses xmm5.
void emit_store_fields(x86::Emitter& e, x86::Reg base, int32_t disp, int dest)
{
    using namespace x86;
    if (dest == 15) {
        e.movups_store(base, disp, XMM0);
    }
    else if (dest) {
        e.movups_load(XMM5, base, disp);
        e.andps_mem(XMM5, R13, JC_OFF(notlane) + dest * 16);
        e.andps_mem(XMM0, R13, JC_OFF(lane) + dest * 16);
        e.orps(XMM0, XMM5);
        e.movups_store(base, disp, XMM0);
    }
}

// vf[reg] fields <- xmm0, and its result time (a lower op's writeback).
void emit_vf_write(x86::Emitter& e, int reg, int dest)
{
    using namespace x86;
    if (reg == 0) {
        return;
    }
    emit_store_fields(e, RBX, VU_OFF(vf) + reg * 16, dest);
    e.lea(RCX, RBP, 4);
    e.store64(R12, PP_OFF(ready) + reg * 8, RCX);
}

void emit_vi_store(x86::Emitter& e, int reg, x86::Reg src)
{
    if (reg) {
        e.store16(x86::RBX, VU_OFF(vi) + reg * 2, src);
    }
}

void emit_vi_add(x86::Emitter& e, int reg, int32_t delta)
{
    using namespace x86;
    if (reg) {
        e.load16z(RCX, RBX, VU_OFF(vi) + reg * 2);
        e.add32_imm(RCX, delta);
        e.store16(RBX, VU_OFF(vi) + reg * 2, RCX);
    }
}

void emit_branch_taken(x86::Emitter& e, uint32_t target)
{
    e.store8_imm(x86::R12, PP_OFF(jit_taken), 1);
    e.store32_imm(x86::R12, PP_OFF(jit_target), target);
}

int ilw_lane(int dest)
{
    return dest & 8 ? 0 : dest & 4 ? 1 : dest & 2 ? 2 : 3;
}

// Generates the lower op of jp inline; false if it isn't one of those (call jit_lower).
bool emit_lower(x86::Emitter& e, const JitPair& jp)
{
    using namespace x86;
    const Vu& vu = vu1(); // data and micro sizes (only VU1 is recompiled)
    uint32_t w = jp.dec.lower;
    int dest = dest_of(w);
    int it = ft_of(w), is = fs_of(w), id = fd_of(w);
    uint32_t dmask = vu.data_qwc - 1;
    uint32_t mmask = vu.micro_size - 1;
    int32_t data = VU_OFF(data);
    auto target_of = [&](int32_t off) { return (jp.pc + 8 + static_cast<uint32_t>(off) * 8) & mmask; };
    if (w & 0x80000000u) {
        uint32_t op = w & 0x3f;
        switch (op) {
        case 0x30: case 0x31: case 0x34: case 0x35: { // IADD ISUB IAND IOR
            if (!id) {
                return true;
            }
            e.load16z(RAX, RBX, VU_OFF(vi) + is * 2);
            e.load16z(RCX, RBX, VU_OFF(vi) + it * 2);
            e.alu32(op == 0x30 ? 0x01 : op == 0x31 ? 0x29 : op == 0x34 ? 0x21 : 0x09, RAX, RCX);
            emit_vi_store(e, id, RAX);
            return true;
        }
        case 0x32: // IADDI
            if (it) {
                e.load16z(RAX, RBX, VU_OFF(vi) + is * 2);
                e.add32_imm(RAX, static_cast<int32_t>(w << 21) >> 27);
                emit_vi_store(e, it, RAX);
            }
            return true;
        default:
            break;
        }
        if (op < 0x3c) {
            return false;
        }
        int fsf = (w >> 21) & 3;
        switch (lower_idx(w)) {
        case 0x30: // MOVE
            e.movups_load(XMM0, RBX, VU_OFF(vf) + is * 16);
            emit_vf_write(e, it, dest);
            return true;
        case 0x31: // MR32
            e.movups_load(XMM0, RBX, VU_OFF(vf) + is * 16);
            e.pshufd(XMM0, XMM0, 0x39);
            emit_vf_write(e, it, dest);
            return true;
        case 0x34: // LQI: load from vi[is], then vi[is]++
            emit_mem_addr(e, is, 0, dmask);
            e.movups_load(XMM0, RAX, data);
            emit_vi_add(e, is, 1);
            emit_vf_write(e, it, dest);
            return true;
        case 0x35: // SQI: store to vi[it], then vi[it]++
            emit_mem_addr(e, it, 0, dmask);
            e.movups_load(XMM0, RBX, VU_OFF(vf) + is * 16);
            emit_store_fields(e, RAX, data, dest);
            emit_vi_add(e, it, 1);
            return true;
        case 0x36: // LQD: --vi[is], then load
            emit_vi_add(e, is, -1);
            emit_mem_addr(e, is, 0, dmask);
            e.movups_load(XMM0, RAX, data);
            emit_vf_write(e, it, dest);
            return true;
        case 0x37: // SQD: --vi[it], then store
            emit_vi_add(e, it, -1);
            emit_mem_addr(e, it, 0, dmask);
            e.movups_load(XMM0, RBX, VU_OFF(vf) + is * 16);
            emit_store_fields(e, RAX, data, dest);
            return true;
        case 0x3b: case 0x7b: // WAITQ, WAITP: the stall happened at issue
            return true;
        case 0x3c: // MTIR
            e.load32(RAX, RBX, VU_OFF(vf) + is * 16 + fsf * 4);
            emit_vi_store(e, it, RAX);
            return true;
        case 0x3d: // MFIR: sign-extended vi[is] in every field
            e.load16z(RAX, RBX, VU_OFF(vi) + is * 2);
            e.movsx16(RAX, RAX);
            e.movd_to_xmm(XMM0, RAX);
            e.pshufd(XMM0, XMM0, 0);
            emit_vf_write(e, it, dest);
            return true;
        case 0x3e: // ILWR
            emit_mem_addr(e, is, 0, dmask);
            e.load32(RCX, RAX, data + ilw_lane(dest) * 4);
            emit_vi_store(e, it, RCX);
            return true;
        case 0x3f: // ISWR
            emit_mem_addr(e, is, 0, dmask);
            e.load16z(RCX, RBX, VU_OFF(vi) + it * 2);
            for (int i = 0; i < 4; i++) {
                if (has(dest, i)) {
                    e.store32(RAX, data + i * 4, RCX);
                }
            }
            return true;
        case 0x68: // XTOP
            e.load32(RAX, RBX, VU_OFF(top));
            emit_vi_store(e, it, RAX);
            return true;
        case 0x69: // XITOP
            e.load32(RAX, RBX, VU_OFF(itop));
            emit_vi_store(e, it, RAX);
            return true;
        default:
            return false;
        }
    }
    uint32_t major = w >> 25;
    int32_t imm11v = imm11(w);
    uint32_t imm15 = ((w >> 10) & 0x7800) | (w & 0x7ff);
    uint32_t imm24 = w & 0xffffff;
    uint32_t imm12 = ((w >> 10) & 0x800) | (w & 0x7ff);
    // vi[r] = (value in rax) ? 1 : 0 style helpers
    if (major >= 0x10 && major <= 0x1c) {
        e.store64(R12, PP_OFF(cyc), RBP);
        e.call_rel(g_settle_stub); // flag instructions see every result due by now
    }
    auto set_bool = [&](int r, Cond cc) {
        e.setcc(cc, RAX);
        e.and32_imm(RAX, 1);
        emit_vi_store(e, r, RAX);
    };
    switch (major) {
    case 0x00: // LQ
        emit_mem_addr(e, is, imm11v, dmask);
        e.movups_load(XMM0, RAX, data);
        emit_vf_write(e, it, dest);
        return true;
    case 0x01: // SQ
        emit_mem_addr(e, it, imm11v, dmask);
        e.movups_load(XMM0, RBX, VU_OFF(vf) + is * 16);
        emit_store_fields(e, RAX, data, dest);
        return true;
    case 0x04: // ILW
        emit_mem_addr(e, is, imm11v, dmask);
        e.load32(RCX, RAX, data + ilw_lane(dest) * 4);
        emit_vi_store(e, it, RCX);
        return true;
    case 0x05: // ISW
        emit_mem_addr(e, is, imm11v, dmask);
        e.load16z(RCX, RBX, VU_OFF(vi) + it * 2);
        for (int i = 0; i < 4; i++) {
            if (has(dest, i)) {
                e.store32(RAX, data + i * 4, RCX);
            }
        }
        return true;
    case 0x08: case 0x09: // IADDIU ISUBIU
        if (it) {
            e.load16z(RAX, RBX, VU_OFF(vi) + is * 2);
            e.add32_imm(RAX, major == 0x08 ? static_cast<int32_t>(imm15) : -static_cast<int32_t>(imm15));
            emit_vi_store(e, it, RAX);
        }
        return true;
    case 0x10: // FCEQ
        e.load32(RAX, RBX, VU_OFF(clip));
        e.and32_imm(RAX, 0xffffff);
        e.cmp32_imm_r(RAX, static_cast<int32_t>(imm24));
        set_bool(1, CC_E);
        return true;
    case 0x11: // FCSET
        e.store32_imm(RBX, VU_OFF(clip), imm24);
        e.store32_imm(R12, PP_OFF(clip_now), imm24);
        return true;
    case 0x12: // FCAND
        e.load32(RAX, RBX, VU_OFF(clip));
        e.and32_imm(RAX, imm24);
        e.cmp32_imm_r(RAX, 0);
        set_bool(1, CC_NE);
        return true;
    case 0x13: // FCOR
        e.load32(RAX, RBX, VU_OFF(clip));
        e.or32_imm(RAX, imm24);
        e.and32_imm(RAX, 0xffffff);
        e.cmp32_imm_r(RAX, 0xffffff);
        set_bool(1, CC_E);
        return true;
    case 0x14: // FSEQ
        e.load32(RAX, RBX, VU_OFF(status));
        e.and32_imm(RAX, 0xfff);
        e.cmp32_imm_r(RAX, static_cast<int32_t>(imm12));
        set_bool(it, CC_E);
        return true;
    case 0x15: // FSSET
        e.load32(RAX, RBX, VU_OFF(status));
        e.and32_imm(RAX, 0x3f);
        e.or32_imm(RAX, imm12 & 0xfc0);
        e.store32(RBX, VU_OFF(status), RAX);
        return true;
    case 0x16: // FSAND
        e.load32(RAX, RBX, VU_OFF(status));
        e.and32_imm(RAX, imm12);
        emit_vi_store(e, it, RAX);
        return true;
    case 0x17: // FSOR
        e.load32(RAX, RBX, VU_OFF(status));
        e.or32_imm(RAX, imm12);
        emit_vi_store(e, it, RAX);
        return true;
    case 0x18: // FMEQ
        e.load32(RAX, RBX, VU_OFF(mac));
        e.and32_imm(RAX, 0xffff);
        e.load16z(RCX, RBX, VU_OFF(vi) + is * 2);
        e.alu32(0x39, RAX, RCX);
        set_bool(it, CC_E);
        return true;
    case 0x1a: // FMAND
        e.load32(RAX, RBX, VU_OFF(mac));
        e.load16z(RCX, RBX, VU_OFF(vi) + is * 2);
        e.alu32(0x21, RAX, RCX);
        emit_vi_store(e, it, RAX);
        return true;
    case 0x1b: // FMOR
        e.load32(RAX, RBX, VU_OFF(mac));
        e.load16z(RCX, RBX, VU_OFF(vi) + is * 2);
        e.alu32(0x09, RAX, RCX);
        emit_vi_store(e, it, RAX);
        return true;
    case 0x1c: // FCGET
        e.load32(RAX, RBX, VU_OFF(clip));
        e.and32_imm(RAX, 0xfff);
        emit_vi_store(e, it, RAX);
        return true;
    case 0x20: // B
        emit_branch_taken(e, target_of(imm11v));
        return true;
    case 0x21: // BAL
        e.mov_imm32(RAX, (jp.pc + 16) / 8);
        emit_vi_store(e, it, RAX);
        emit_branch_taken(e, target_of(imm11v));
        return true;
    case 0x24: case 0x25: // JR JALR (target from vi[is] before the link is written)
        e.load16z(RAX, RBX, VU_OFF(vi) + is * 2);
        e.shl32(RAX, 3);
        e.and32_imm(RAX, mmask);
        e.store32(R12, PP_OFF(jit_target), RAX);
        e.store8_imm(R12, PP_OFF(jit_taken), 1);
        if (major == 0x25) {
            e.mov_imm32(RAX, (jp.pc + 16) / 8);
            emit_vi_store(e, it, RAX);
        }
        return true;
    case 0x28: case 0x29: case 0x2c: case 0x2d: case 0x2e: case 0x2f: {
        Cond cc;
        if (major == 0x28 || major == 0x29) {
            e.load16z(RAX, RBX, VU_OFF(vi) + it * 2);
            e.load16z(RCX, RBX, VU_OFF(vi) + is * 2);
            e.alu32(0x39, RAX, RCX);
            cc = major == 0x28 ? CC_E : CC_NE;
        }
        else {
            e.load16z(RAX, RBX, VU_OFF(vi) + is * 2);
            e.movsx16(RAX, RAX);
            e.cmp32_imm_r(RAX, 0);
            cc = major == 0x2c ? CC_L : major == 0x2d ? CC_G : major == 0x2e ? CC_LE : CC_GE;
        }
        e.setcc(cc, RAX);
        e.store8(R12, PP_OFF(jit_taken), RAX);
        e.store32_imm(R12, PP_OFF(jit_target), target_of(imm11v));
        return true;
    }
    default:
        return false;
    }
}

// What the block has written so far: for each VF register (and ACC), the index of the
// last pair in this block that wrote it (-100: none). A source written 4 or more pairs
// earlier is certainly ready (every pair takes at least a cycle), so its interlock check
// is left out. Writes that aren't known exactly count as just made.
struct BlockState {
    int pair = 0;
    int last_write[34];
    // Per register, the lanes (x = bit 3, as dest fields) known to hold a clamped value: written
    // by an inline FMAC writeback earlier in the block, which stores clamped results (no
    // Inf/NaN, no denormals), and not written since by anything else. Clamping them again
    // changes nothing, so operand clamps of such lanes are left out. VF0 is constant.
    uint8_t clamped[34] = { 15 };
    // Per pair: its MAC flag update can never be read (dead_mac), so it is not queued; its
    // sticky status bits are folded in at the next queued update (mac_or_pending).
    std::vector<char> dead_mac;
    bool mac_or_pending = false;
    BlockState()
    {
        for (int& w : last_write) {
            w = -100;
        }
    }
};

bool known_clamped(const BlockState& bs, int r, int lanes)
{
    return (bs.clamped[r] & lanes) == lanes;
}

// Registers a pair's lower op may write (for BlockState): exact for inline ops.
void note_lower_writes(BlockState& bs, const Decoded& d)
{
    if (d.ibit) {
        return;
    }
    uint32_t w = d.lower;
    int it = ft_of(w);
    if (!(w & 0x80000000u)) {
        if ((w >> 25) == 0x00) { // LQ
            bs.last_write[it] = bs.pair;
        }
        return;
    }
    if ((w & 0x3f) < 0x3c) {
        return; // integer ALU
    }
    switch (lower_idx(w)) {
    case 0x30: case 0x31: case 0x34: case 0x36: case 0x3d: case 0x40: case 0x41: case 0x64: // MOVE MR32 LQI LQD MFIR RNEXT RGET MFP
        bs.last_write[it] = bs.pair;
        break;
    default:
        break;
    }
}

// Profiling aid (VU_JIT_MAP=file, tools/vu_bench): where each pair's stages start in the
// generated code, so CPU samples can be charged to VU instructions.
struct JitMapEntry {
    const uint8_t* code;
    uint32_t pc;
    int stage; // 0 interlocks, 1 retire, 2 upper, 3 lower, 4 writeback, 5 flags, 6 cycle/kick
};
std::vector<JitMapEntry> g_jit_map;
bool jit_map_on()
{
    static const bool on = std::getenv("VU_JIT_MAP") != nullptr;
    return on;
}
inline void jit_mark(x86::Emitter& e, uint32_t pc, int stage)
{
    if (jit_map_on()) {
        g_jit_map.push_back({ e.cur(), pc, stage });
    }
}

bool reads_mac_or_status(const Decoded& d);

// Status gets the sticky Z/S/U/O bits of the dropped MAC updates (nothing reads status
// meanwhile). Uses rcx, rdx.
void emit_fold_mac_or(x86::Emitter& e, BlockState& bs)
{
    using namespace x86;
    if (!bs.mac_or_pending) {
        return;
    }
    const int32_t acc = static_cast<int32_t>(offsetof(JitScratch, mac_or));
    e.load32(RCX, R14, acc);
    e.mov_imm32(RDX, 0);
    static const uint32_t masks[4] = { 0x000f, 0x00f0, 0x0f00, 0xf000 };
    for (int k = 0; k < 4; k++) {
        e.test32_imm(RCX, masks[k]);
        uint8_t* z = e.jcc(CC_E);
        e.or32_imm(RDX, 1u << (k + 6));
        e.bind(z);
    }
    e.load32(RCX, RBX, VU_OFF(status));
    e.alu32(0x09, RCX, RDX);
    e.store32(RBX, VU_OFF(status), RCX);
    e.store32_imm(R14, acc, 0);
    bs.mac_or_pending = false;
}

// One pair, as exec_pair does it.
void emit_pair(x86::Emitter& e, const JitPair& jp, BlockState& bs)
{
    using namespace x86;
    const Decoded& d = jp.dec;
    jit_mark(e, jp.pc, 0);
    // Interlocks: cycle = max(cycle, sources ready, Q/P when waited on).
    e.mov(R15, RBP);
    e.mov(RAX, RBP);
    for (int k = 0; k < 4; k++) {
        int lw = d.rd[k] != kNoReg ? bs.last_write[d.rd[k]] : 0;
        if (d.rd[k] != kNoReg && (lw < 0 || bs.pair - lw < 4)) {
            int32_t off = PP_OFF(ready) + d.rd[k] * 8;
            e.cmp64_mem(RAX, R12, off);
            e.cmov64_mem(CC_B, RAX, R12, off);
        }
    }
    if (d.waits_q) {
        e.cmp8_imm(R12, PP_OFF(q_pending), 0);
        uint8_t* skip = e.jcc(CC_E);
        e.cmp64_mem(RAX, R12, PP_OFF(q_ready));
        e.cmov64_mem(CC_B, RAX, R12, PP_OFF(q_ready));
        e.bind(skip);
    }
    if (d.waits_p) {
        e.cmp8_imm(R12, PP_OFF(p_pending), 0);
        uint8_t* skip = e.jcc(CC_E);
        e.cmp64_mem(RAX, R12, PP_OFF(p_ready));
        e.cmov64_mem(CC_B, RAX, R12, PP_OFF(p_ready));
        e.bind(skip);
    }
    e.mov(RBP, RAX);
    // Results whose time has come.
    jit_mark(e, jp.pc, 1);
    e.cmp64_mem(RAX, R12, PP_OFF(next_retire));
    {
        uint8_t* skip = e.jcc(CC_B);
        e.call_rel(g_retire_stub);
        e.bind(skip);
    }
    // Upper op.
    jit_mark(e, jp.pc, 2);
    bool up_nop = d.up.op == UOp::NOP;
    bool up_inl = !up_nop && upper_inline(d.up);
    // Whether the lower op is a call (which clobbers xmm0): then the upper result waits in scratch.
    bool lower_inl = d.ibit || lower_is_nop(d) || lower_inline(d);
    bool lower_called = !lower_inl;
    if (up_inl) {
        emit_upper_compute(e, d, bs);
        if (lower_called || lower_touches_xmm(d)) {
            lower_called = true;
            e.movups_store(R14, static_cast<int32_t>(offsetof(JitScratch, ur) + offsetof(UpperResult, r)), XMM0);
        }
    }
    else if (!up_nop) {
        e.mov(kArg0, RBX);
        e.mov(kArg1, R12);
        e.mov_imm64(kArg2, reinterpret_cast<uintptr_t>(&jp));
        e.mov(kArg3, R14);
        emit_call(e, reinterpret_cast<const void*>(&jit_upper));
    }
    // I bit: the lower word is the new I (after the upper op read the old one).
    if (d.ibit) {
        e.store32_imm(RBX, VU_OFF(i_reg), d.lower);
    }
    // Lower op (executes and writes back before the upper op writes back). One reading the
    // flags sees the sticky bits of updates dropped before it (dead_mac_updates).
    jit_mark(e, jp.pc, 3);
    if (reads_mac_or_status(d)) {
        emit_fold_mac_or(e, bs);
    }
    if (!d.ibit && !lower_is_nop(d)) {
        if (!lower_inl || !emit_lower(e, jp)) {
            e.mov(kArg0, RBX);
            e.mov(kArg1, R12);
            e.mov_imm64(kArg2, reinterpret_cast<uintptr_t>(&jp));
            emit_call(e, reinterpret_cast<const void*>(&jit_lower));
        }
    }
    // What the lower op wrote is no longer known clamped (it wrote back before the upper op).
    note_lower_writes(bs, d);
    for (int r = 0; r < 34; r++) {
        if (bs.last_write[r] == bs.pair) {
            bs.clamped[r] = 0;
        }
    }
    // Upper writeback.
    jit_mark(e, jp.pc, 4);
    if (up_inl) {
        int idx;
        bool flags;
        upper_target(d, &idx, &flags);
        int32_t dst = idx == kAcc ? VU_OFF(acc) : idx ? VU_OFF(vf) + idx * 16 : -1;
        if (lower_called) {
            e.movups_load(XMM0, R14, static_cast<int32_t>(offsetof(JitScratch, ur) + offsetof(UpperResult, r)));
        }
        bool raw = d.up.op >= UOp::FTOI0 && d.up.op <= UOp::FTOI15;
        if (raw) {
            if (idx != 0) {
                emit_store_fields(e, RBX, dst, dest_of(d.upper)); // integer bits as they are
                bs.clamped[idx] &= ~dest_of(d.upper);
            }
        }
        else if (idx != 0 || flags) {
            emit_fmac_writeback(e, dst, dest_of(d.upper));
            if (idx != 0) {
                bs.clamped[idx] |= dest_of(d.upper);
            }
        }
        if (idx != 0) {
            e.lea(RCX, RBP, 4);
            e.store64(R12, PP_OFF(ready) + idx * 8, RCX);
        }
        jit_mark(e, jp.pc, 5);
        if (flags) {
            const int32_t acc = static_cast<int32_t>(offsetof(JitScratch, mac_or));
            if (bs.dead_mac[bs.pair]) {
                e.or32_mem(R14, acc, RAX); // only its sticky bits survive
                bs.mac_or_pending = true;
            }
            else {
                emit_fold_mac_or(e, bs);
                emit_push_mac(e);
            }
        }
    }
    else if (!up_nop) {
        e.mov(kArg0, RBX);
        e.mov(kArg1, R12);
        e.mov(kArg2, R14);
        emit_call(e, reinterpret_cast<const void*>(&jit_upper_wb));
    }
    // Note what this pair wrote, for later interlock checks in the block (the lower op's above).
    if (!up_nop) {
        if (up_inl) {
            int idx;
            bool fl;
            upper_target(d, &idx, &fl);
            bs.last_write[idx] = bs.pair;
        }
        else { // not known exactly: either field may be the destination
            bs.last_write[fd_of(d.upper)] = bs.pair;
            bs.last_write[ft_of(d.upper)] = bs.pair;
            bs.last_write[kAcc] = bs.pair;
            for (int r : { fd_of(d.upper), ft_of(d.upper), kAcc }) {
                if (r != 0) {
                    bs.clamped[r] = 0;
                }
            }
        }
    }
    bs.pair++;
    // Cycle and pair counts, XGKICK progress.
    jit_mark(e, jp.pc, 6);
    e.lea(RBP, RBP, 1);
    e.cmp8_imm(R12, PP_OFF(kick_pending), 0);
    {
        uint8_t* skip = e.jcc(CC_E);
        e.mov(kArg0, R12);
        e.mov(kArg1, R15);
        emit_call(e, reinterpret_cast<const void*>(&jit_kick));
        e.bind(skip);
    }
}

// The shared retire routine (called with rbx = Vu*, r12 = Pipe*, rax = cycle): lands due
// flag results inline; Q/P pending goes to retire_slow. Clobbers rax, rcx, rdx, xmm0-5.

uint8_t* emit_retire_stub(x86::Emitter& e)
{
    using namespace x86;
    uint8_t* start = e.cur();
    // Q: vu.q = q_next; status D/I (and sticky) from q_status.
    e.cmp8_imm(R12, PP_OFF(q_pending), 0);
    uint8_t* no_q = e.jcc(CC_E);
    e.cmp64_mem(RAX, R12, PP_OFF(q_ready));
    uint8_t* q_later = e.jcc(CC_B);
    e.load32(RCX, R12, PP_OFF(q_next));
    e.store32(RBX, VU_OFF(q), RCX);
    e.load32(RCX, R12, PP_OFF(q_status));
    e.mov32(RDX, RCX);
    e.shl32(RDX, 6);
    e.alu32(0x09, RCX, RDX);
    e.load32(RDX, RBX, VU_OFF(status));
    e.and32_imm(RDX, ~0x30u);
    e.alu32(0x09, RDX, RCX);
    e.store32(RBX, VU_OFF(status), RDX);
    e.store8_imm(R12, PP_OFF(q_pending), 0);
    e.bind(no_q);
    e.bind(q_later);
    e.cmp8_imm(R12, PP_OFF(p_pending), 0);
    uint8_t* no_p = e.jcc(CC_E);
    e.cmp64_mem(RAX, R12, PP_OFF(p_ready));
    uint8_t* p_later = e.jcc(CC_B);
    e.load32(RCX, R12, PP_OFF(p_next));
    e.store32(RBX, VU_OFF(p), RCX);
    e.store8_imm(R12, PP_OFF(p_pending), 0);
    e.bind(no_p);
    e.bind(p_later);
    // next_retire = min(q_ready, p_ready) over what is still pending
    e.mov_imm64(RCX, UINT64_MAX);
    for (bool q : { true, false }) {
        e.cmp8_imm(R12, q ? PP_OFF(q_pending) : PP_OFF(p_pending), 0);
        uint8_t* skip = e.jcc(CC_E);
        int32_t off = q ? PP_OFF(q_ready) : PP_OFF(p_ready);
        e.cmp64_mem(RCX, R12, off);
        e.cmov64_mem(CC_A, RCX, R12, off);
        e.bind(skip);
    }
    e.store64(R12, PP_OFF(next_retire), RCX);
    e.ret();
    return start;
}

// The shared settle routine (rbx = Vu*, r12 = Pipe*): lands flag results due by the
// current cycle before a flag instruction reads them. Clobbers rax, rcx, rdx.
uint8_t* emit_settle_stub(x86::Emitter& e)
{
    using namespace x86;
    uint8_t* start = e.cur();
    const int32_t fl = PP_OFF(flags);
    // First the status of MACs landed without it (fold_landed_macs).
    e.cmp8_imm(R12, PP_OFF(macs_landed), 0);
    {
        uint8_t* none = e.jcc(CC_E);
        static const uint32_t masks[4] = { 0x000f, 0x00f0, 0x0f00, 0xf000 };
        e.mov_imm32(RAX, 0);
        e.load32(RCX, RBX, VU_OFF(mac));
        for (int k = 0; k < 4; k++) {
            e.test32_imm(RCX, masks[k]);
            uint8_t* z = e.jcc(CC_E);
            e.or32_imm(RAX, 1u << k);
            e.bind(z);
        }
        e.load32(RCX, R12, PP_OFF(mac_landed_or));
        for (int k = 0; k < 4; k++) {
            e.test32_imm(RCX, masks[k]);
            uint8_t* z = e.jcc(CC_E);
            e.or32_imm(RAX, 1u << (k + 6));
            e.bind(z);
        }
        e.load32(RCX, RBX, VU_OFF(status));
        e.and32_imm(RCX, ~0xfu);
        e.alu32(0x09, RCX, RAX);
        e.store32(RBX, VU_OFF(status), RCX);
        e.store32_imm(R12, PP_OFF(mac_landed_or), 0);
        e.store8_imm(R12, PP_OFF(macs_landed), 0);
        e.bind(none);
    }
    e.load64(RAX, R12, PP_OFF(cyc));
    uint8_t* loop = e.cur();
    e.cmp32_imm(R12, PP_OFF(nflags), 0);
    uint8_t* empty = e.jcc(CC_E);
    e.load32(RDX, R12, PP_OFF(flags_head));
    e.imul32_imm(RDX, RDX, static_cast<int32_t>(sizeof(FlagUpdate)));
    e.add64(RDX, R12);
    e.cmp64_mem(RAX, RDX, fl + static_cast<int32_t>(offsetof(FlagUpdate, ready)));
    uint8_t* not_yet = e.jcc(CC_B);
    e.cmp8_imm(RDX, fl + static_cast<int32_t>(offsetof(FlagUpdate, has_mac)), 0);
    uint8_t* no_mac = e.jcc(CC_E);
    {
        e.load32(RCX, RDX, fl + static_cast<int32_t>(offsetof(FlagUpdate, mac)));
        e.store32(RBX, VU_OFF(mac), RCX);
        e.push(RAX);
        e.mov_imm32(RAX, 0);
        static const uint32_t masks[4] = { 0x000f, 0x00f0, 0x0f00, 0xf000 };
        for (int k = 0; k < 4; k++) {
            e.test32_imm(RCX, masks[k]);
            uint8_t* z = e.jcc(CC_E);
            e.or32_imm(RAX, (1u << k) | (1u << (k + 6)));
            e.bind(z);
        }
        e.load32(RCX, RBX, VU_OFF(status));
        e.and32_imm(RCX, ~0xfu);
        e.alu32(0x09, RCX, RAX);
        e.store32(RBX, VU_OFF(status), RCX);
        e.pop(RAX);
    }
    e.bind(no_mac);
    e.cmp8_imm(RDX, fl + static_cast<int32_t>(offsetof(FlagUpdate, has_clip)), 0);
    uint8_t* no_clip = e.jcc(CC_E);
    e.load32(RCX, RDX, fl + static_cast<int32_t>(offsetof(FlagUpdate, clip)));
    e.store32(RBX, VU_OFF(clip), RCX);
    e.bind(no_clip);
    e.load32(RCX, R12, PP_OFF(flags_head));
    e.add32_imm(RCX, 1);
    e.and32_imm(RCX, Pipe::kFlagQueue - 1);
    e.store32(R12, PP_OFF(flags_head), RCX);
    e.dec32_mem(R12, PP_OFF(nflags));
    e.jmp_to(loop);
    e.bind(empty);
    e.bind(not_yet);
    e.ret();
    return start;
}

// Flag instructions that see the MAC or status register: FSEQ FSSET FSAND FSOR FMEQ FMAND
// FMOR (FSSET writes the sticky bits, so updates before it must have landed as they would).
// The clip ones (FCEQ FCSET FCAND FCOR FCGET) don't.
bool reads_mac_or_status(const Decoded& d)
{
    uint32_t op = d.lower >> 25;
    return !d.ibit && !(d.lower & 0x80000000u) && ((op >= 0x14 && op <= 0x18) || op == 0x1a || op == 0x1b);
}

// Which inline FMAC flag updates in the block no instruction can ever see (their sticky status
// bits are folded in before the next read or push, or at the block's end). A MAC value lands
// 4 cycles after its op and stays visible until the next one lands. Op i's value is hidden
// when the next flag-setting op j lands (4 pairs after it: every pair takes a cycle) before
// the next instruction reading MAC or status (reads_mac_or_status), or, with no such read
// left in the block, before the block ends or in the blocks after it (tail_hidden: see
// hides_earlier_macs). Status keeps i's sticky bits.
std::vector<char> dead_mac_updates(const JitBlock& blk, bool tail_hidden)
{
    int n = static_cast<int>(blk.pairs.size());
    std::vector<char> sets(n, 0), reads(n, 0), dead(n, 0);
    for (int i = 0; i < n; i++) {
        const Decoded& d = blk.pairs[i].dec;
        if (d.up.op != UOp::NOP && upper_inline(d.up)) {
            int idx;
            bool flags;
            upper_target(d, &idx, &flags);
            sets[i] = flags;
        }
        reads[i] = reads_mac_or_status(d);
    }
    // From the end: the next read after i (a read in pair i itself comes before i lands), and
    // the first flag-setting op after i (the earliest later landing).
    int next_read = -1, next_set = -1;
    for (int i = n - 1; i >= 0; i--) {
        if (sets[i]) {
            if (next_set >= 0) {
                bool lands = next_read >= 0 ? next_set + 4 <= next_read : next_set + 4 <= n - 1;
                dead[i] = lands || (next_read < 0 && tail_hidden);
            }
            else {
                dead[i] = next_read < 0 && tail_hidden;
            }
        }
        if (reads[i]) {
            next_read = i;
        }
        if (sets[i]) {
            next_set = i;
        }
    }
    return dead;
}

// Generates the code for the pairs of blk.
bool jit_emit(JitCache& c, JitBlock& blk, uint32_t exit_pc, bool branch_exit, bool end_exit, bool tail_hidden)
{
    using namespace x86;
    if (!c.code) {
        c.code = alloc_exec(kJitCodeSize);
        c.code_size = c.code ? kJitCodeSize : 0;
        if (!c.code) {
            return false;
        }
    }
    if (!c.retire_stub) {
        Emitter se(c.code + c.code_used, c.code_size - c.code_used);
        c.retire_stub = emit_retire_stub(se);
        c.settle_stub = emit_settle_stub(se);
        c.code_used += (se.size() + 15) & ~size_t(15);
    }
    g_retire_stub = c.retire_stub;
    g_settle_stub = c.settle_stub;
    if (c.code_size - c.code_used < 256 + blk.pairs.size() * 1024) {
        return false;
    }
    Emitter e(c.code + c.code_used, c.code_size - c.code_used);
    // Prologue: five callee-saved registers keep the stack 16-byte aligned; 32 bytes of
    // shadow space for Windows calls.
    e.push(RBX);
    e.push(RBP);
    e.push(R12);
    e.push(R13);
    e.push(R14);
    e.push(R15);
    e.sub_imm(RSP, 40); // six pushes + 40 keep 16-byte alignment, with 32 bytes of shadow space
    e.mov(RBX, kArg0);
    e.mov(R12, kArg1);
    e.mov(R14, kArg2);
    e.mov_imm64(R13, reinterpret_cast<uintptr_t>(&kJit));
    e.load64(RBP, R12, PP_OFF(cyc));
    e.store8_imm(R12, PP_OFF(jit_taken), 0);
    BlockState bs;
    bs.dead_mac = dead_mac_updates(blk, tail_hidden);
    for (const JitPair& jp : blk.pairs) {
        emit_pair(e, jp, bs);
    }
    emit_fold_mac_or(e, bs); // the last updates were dropped: their sticky bits before leaving
    e.store64(R12, PP_OFF(cyc), RBP);
    e.mov_imm64(RAX, reinterpret_cast<uintptr_t>(&g_pairs_run));
    e.add64_mem_imm(RAX, 0, static_cast<int32_t>(blk.pairs.size()));
    e.mov_imm32(RAX, exit_pc | (end_exit ? kJitEnd : 0));
    if (branch_exit) {
        e.cmp8_imm(R12, PP_OFF(jit_taken), 0);
        e.cmov32_mem(CC_NE, RAX, R12, PP_OFF(jit_target));
    }
    e.add_imm(RSP, 40);
    e.pop(R15);
    e.pop(R14);
    e.pop(R13);
    e.pop(R12);
    e.pop(RBP);
    e.pop(RBX);
    e.ret();
    if (e.overflow()) {
        return false;
    }
    blk.fn = reinterpret_cast<uint32_t (*)(Vu*, Pipe*, JitScratch*)>(e.base());
    c.code_used += (e.size() + 15) & ~size_t(15);
    return true;
}

// The block starting at pc, compiled on first use (nullptr: interpret this pair).
// The blocks a block ending with this branch pair can go on to (none if any: JR, JALR).
bool branch_successors(Vu& vu, const JitPair& br, uint32_t past_delay, std::vector<uint32_t>& next)
{
    uint32_t mask = vu.micro_size - 1;
    uint32_t major = br.dec.lower >> 25;
    if (major == 0x24 || major == 0x25) {
        return false; // JR, JALR: anywhere
    }
    next.push_back((br.pc + 8 + static_cast<uint32_t>(imm11(br.dec.lower)) * 8) & mask);
    if (major != 0x20 && major != 0x21) {
        next.push_back(past_delay); // conditional: also on past the delay slot
    }
    return true;
}

// Whether the code from pc hides the MAC values of updates before it: a flag-setting op lands
// (4 pairs after it: every pair takes a cycle) before any flag instruction reads MAC or status
// (reads_mac_or_status). since: pairs since such an op before pc (-1: none yet). A block's end
// goes on into each block after it (depth more), but not past the program's end or a JR. The
// pairs looked at go into deps: the caller's code is only right while they are unchanged.
bool hides_earlier_macs(Vu& vu, uint32_t pc, int since, int depth, std::vector<JitPair>& deps)
{
    uint32_t mask = vu.micro_size - 1;
    int end_at = -1; // the block's last pair (after a branch or E bit, its delay slot)
    JitPair br {};
    bool have_br = false;
    bool ends = false;
    for (int k = 0; k < static_cast<int>(kJitMaxPairs); k++) {
        uint32_t p = (pc + 8 * static_cast<uint32_t>(k)) & mask;
        const Decoded& d = decoded(vu, p);
        deps.push_back({ d, p });
        if (reads_mac_or_status(d) && (since < 0 || since < 4)) {
            return false;
        }
        if (since < 0 && d.up.op != UOp::NOP && upper_inline(d.up)) {
            int idx;
            bool flags;
            upper_target(d, &idx, &flags);
            if (flags) {
                since = 0;
            }
        }
        if (since >= 4) {
            return true;
        }
        if (k == end_at) {
            if (ends || !have_br || depth <= 0) {
                return false; // the program ends here (its flags are what it leaves), or too far
            }
            std::vector<uint32_t> next;
            if (!branch_successors(vu, br, (p + 8) & mask, next)) {
                return false;
            }
            for (uint32_t n : next) {
                if (!hides_earlier_macs(vu, n, since < 0 ? -1 : since + 1, depth - 1, deps)) {
                    return false;
                }
            }
            return true;
        }
        if (end_at < 0 && (lower_is_branch(d) || d.ebit)) {
            end_at = k + 1;
            ends = d.ebit;
            br = deps.back(); // a copy: deps grows
            have_br = lower_is_branch(d);
        }
        if (since >= 0) {
            since++;
        }
    }
    return false;
}

// Whether every way on from blk hides the MAC values of its last updates (hides_earlier_macs).
bool tail_macs_hidden(Vu& vu, JitBlock& blk, uint32_t exit_pc, bool branch_exit, bool end_exit)
{
    if (end_exit || blk.pairs.size() < 2) {
        return false; // the program ends: its flags are what it leaves
    }
    std::vector<uint32_t> next;
    if (branch_exit) {
        if (!branch_successors(vu, blk.pairs[blk.pairs.size() - 2], exit_pc, next)) {
            return false;
        }
    }
    else {
        next.push_back(exit_pc);
    }
    for (uint32_t pc : next) {
        if (!hides_earlier_macs(vu, pc, -1, 3, blk.deps)) {
            return false;
        }
    }
    return true;
}

JitBlock* jit_block(Vu& vu, uint32_t pc)
{
    JitCache& c = g_jit[vu.index];
    JitCache::Entry& ent = c.entries[(pc >> 3) & 2047];
    if (ent.gen == vu.micro_gen + 1) {
        return ent.block;
    }
    // Microcode uploads (MPG) bump micro_gen; the game re-sends programs every frame, mostly
    // unchanged or elsewhere. A block whose instruction words are all still there is kept.
    if (ent.block) {
        bool same = true;
        for (const std::vector<JitPair>* list : { &ent.block->pairs, &ent.block->deps }) {
            for (const JitPair& jp : *list) {
                uint32_t w[2];
                std::memcpy(w, vu.micro + (jp.pc & (vu.micro_size - 1)), 8);
                if (w[0] != jp.dec.lower || w[1] != jp.dec.upper) {
                    same = false;
                    break;
                }
            }
        }
        if (same) {
            ent.gen = vu.micro_gen + 1;
            return ent.block;
        }
    }
    ent.gen = vu.micro_gen + 1;
    ent.block = nullptr;
    auto blk = std::make_unique<JitBlock>();
    blk->pairs.reserve(kJitMaxPairs + 1);
    uint32_t mask = vu.micro_size - 1;
    uint32_t p = pc;
    bool branch_exit = false, end_exit = false;
    uint32_t exit_pc = 0;
    for (uint32_t k = 0; k < kJitMaxPairs; k++) {
        const Decoded& d = decoded(vu, p);
        uint32_t next = (p + 8) & mask;
        if (lower_is_branch(d) || d.ebit) {
            // The pair and its delay slot end the block; anything unusual in the delay
            // slot (another branch or E bit) is left to the interpreter.
            const Decoded& ds = decoded(vu, next);
            if (lower_is_branch(ds) || ds.ebit || (lower_is_branch(d) && d.ebit)) {
                break;
            }
            blk->pairs.push_back({ d, p });
            blk->pairs.push_back({ ds, next });
            exit_pc = (next + 8) & mask;
            branch_exit = lower_is_branch(d);
            end_exit = d.ebit;
            break;
        }
        blk->pairs.push_back({ d, p });
        p = next;
        exit_pc = p;
    }
    if (blk->pairs.empty()) {
        return nullptr;
    }
    bool tail_hidden = tail_macs_hidden(vu, *blk, exit_pc, branch_exit, end_exit);
    if (!jit_emit(c, *blk, exit_pc, branch_exit, end_exit, tail_hidden)) {
        jit_flush(c); // out of code space: start over
        return nullptr;
    }
    blk->npairs = static_cast<uint32_t>(blk->pairs.size());
    ent.block = blk.get();
    c.blocks.push_back(std::move(blk));
    return ent.block;
}

void jit_run(Vu& vu, Pipe& pp, RunState& st, JitBlock& blk)
{
    uint32_t r = blk.fn(&vu, &pp, &t_jit_scratch);
    st.pc = r & ~kJitEnd;
    st.done = (r & kJitEnd) != 0;
}
