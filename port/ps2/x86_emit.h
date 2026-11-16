// A small x86-64 machine-code emitter for the VU1 recompiler (port/ps2/vu_jit.inc): the
// instructions it needs, encoded by hand, into executable memory.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace ps2::x86 {

enum Reg : uint8_t { RAX = 0, RCX, RDX, RBX, RSP, RBP, RSI, RDI, R8, R9, R10, R11, R12, R13, R14, R15 };
enum Xmm : uint8_t { XMM0 = 0, XMM1, XMM2, XMM3, XMM4, XMM5, XMM6, XMM7 };
enum Cond : uint8_t { CC_O = 0, CC_NO, CC_B, CC_AE, CC_E, CC_NE, CC_BE, CC_A, CC_S, CC_NS, CC_P, CC_NP, CC_L, CC_GE, CC_LE, CC_G };

// Calling convention of the host: integer argument registers.
#ifdef _WIN32
constexpr Reg kArg0 = RCX, kArg1 = RDX, kArg2 = R8, kArg3 = R9;
#else
constexpr Reg kArg0 = RDI, kArg1 = RSI, kArg2 = RDX, kArg3 = RCX;
#endif

// Executable memory, allocated once.
uint8_t* alloc_exec(size_t size);

class Emitter {
public:
    Emitter(uint8_t* buf, size_t cap) : base_(buf), p_(buf), end_(buf + cap) {}

    uint8_t* base() const { return base_; }
    uint8_t* cur() const { return p_; }
    size_t size() const { return static_cast<size_t>(p_ - base_); }
    bool overflow() const { return p_ > end_ - 64; }

    void byte(uint8_t b) { *p_++ = b; }
    void u32(uint32_t v) { std::memcpy(p_, &v, 4); p_ += 4; }
    void u64(uint64_t v) { std::memcpy(p_, &v, 8); p_ += 8; }

    // REX prefix: w = 64-bit operand, r = ModRM.reg high bit, b = ModRM.rm / base high bit.
    void rex(bool w, int reg, int rm, bool force = false)
    {
        uint8_t r = static_cast<uint8_t>(0x40 | (w ? 8 : 0) | ((reg & 8) ? 4 : 0) | ((rm & 8) ? 1 : 0));
        if (r != 0x40 || force) {
            byte(r);
        }
    }
    // ModRM + optional SIB + displacement for [base + disp].
    void mem(int reg, Reg base, int32_t disp)
    {
        int b = base & 7;
        uint8_t mod = disp == 0 && b != 5 ? 0 : (disp >= -128 && disp <= 127) ? 1 : 2;
        byte(static_cast<uint8_t>((mod << 6) | ((reg & 7) << 3) | b));
        if (b == 4) {
            byte(0x24); // SIB: base = rsp/r12, no index
        }
        if (mod == 1) {
            byte(static_cast<uint8_t>(static_cast<int8_t>(disp)));
        }
        else if (mod == 2) {
            u32(static_cast<uint32_t>(disp));
        }
    }
    void modrm_rr(int reg, int rm) { byte(static_cast<uint8_t>(0xc0 | ((reg & 7) << 3) | (rm & 7))); }

    // ---- integer ----
    void push(Reg r) { rex(false, 0, r); byte(static_cast<uint8_t>(0x50 | (r & 7))); }
    void pop(Reg r) { rex(false, 0, r); byte(static_cast<uint8_t>(0x58 | (r & 7))); }
    void ret() { byte(0xc3); }
    void mov(Reg dst, Reg src) { rex(true, src, dst); byte(0x89); modrm_rr(src, dst); }
    void mov_imm64(Reg dst, uint64_t v) { rex(true, 0, dst); byte(static_cast<uint8_t>(0xb8 | (dst & 7))); u64(v); }
    void mov_imm32(Reg dst, uint32_t v) { rex(false, 0, dst); byte(static_cast<uint8_t>(0xb8 | (dst & 7))); u32(v); }
    void call(Reg r) { rex(false, 0, r); byte(0xff); modrm_rr(2, r); }
    void sub_imm(Reg r, int32_t v) { rex(true, 0, r); byte(0x81); modrm_rr(5, r); u32(static_cast<uint32_t>(v)); }
    void add_imm(Reg r, int32_t v) { rex(true, 0, r); byte(0x81); modrm_rr(0, r); u32(static_cast<uint32_t>(v)); }
    // 64-bit loads/stores [base + disp]
    void load64(Reg dst, Reg base, int32_t disp) { rex(true, dst, base); byte(0x8b); mem(dst, base, disp); }
    void store64(Reg base, int32_t disp, Reg src) { rex(true, src, base); byte(0x89); mem(src, base, disp); }
    void load32(Reg dst, Reg base, int32_t disp) { rex(false, dst, base); byte(0x8b); mem(dst, base, disp); }
    void store32(Reg base, int32_t disp, Reg src) { rex(false, src, base); byte(0x89); mem(src, base, disp); }
    void load8z(Reg dst, Reg base, int32_t disp) { rex(false, dst, base); byte(0x0f); byte(0xb6); mem(dst, base, disp); }
    void load16z(Reg dst, Reg base, int32_t disp) { rex(false, dst, base); byte(0x0f); byte(0xb7); mem(dst, base, disp); }
    void store16(Reg base, int32_t disp, Reg src) { byte(0x66); rex(false, src, base); byte(0x89); mem(src, base, disp); }
    void store8_imm(Reg base, int32_t disp, uint8_t v) { rex(false, 0, base); byte(0xc6); mem(0, base, disp); byte(v); }
    void store32_imm(Reg base, int32_t disp, uint32_t v) { rex(false, 0, base); byte(0xc7); mem(0, base, disp); u32(v); }
    void cmp8_imm(Reg base, int32_t disp, uint8_t v) { rex(false, 0, base); byte(0x80); mem(7, base, disp); byte(v); }
    void cmp32_imm(Reg base, int32_t disp, uint32_t v) { rex(false, 0, base); byte(0x81); mem(7, base, disp); u32(v); }
    void cmp64(Reg a, Reg b) { rex(true, b, a); byte(0x39); modrm_rr(b, a); }
    void cmp64_mem(Reg a, Reg base, int32_t disp) { rex(true, a, base); byte(0x3b); mem(a, base, disp); } // cmp a, [base+disp]
    void cmov32_mem(Cond cc, Reg dst, Reg base, int32_t disp) { rex(false, dst, base); byte(0x0f); byte(static_cast<uint8_t>(0x40 | cc)); mem(dst, base, disp); }
    void cmov64_mem(Cond cc, Reg dst, Reg base, int32_t disp) { rex(true, dst, base); byte(0x0f); byte(static_cast<uint8_t>(0x40 | cc)); mem(dst, base, disp); }
    void cmov64(Cond cc, Reg dst, Reg src) { rex(true, dst, src); byte(0x0f); byte(static_cast<uint8_t>(0x40 | cc)); modrm_rr(dst, src); }
    void inc64_mem(Reg base, int32_t disp) { rex(true, 0, base); byte(0xff); mem(0, base, disp); }
    void add64_mem_imm(Reg base, int32_t disp, int32_t v) { rex(true, 0, base); byte(0x81); mem(0, base, disp); u32(static_cast<uint32_t>(v)); }
    void lea(Reg dst, Reg base, int32_t disp) { rex(true, dst, base); byte(0x8d); mem(dst, base, disp); }

    // ---- SSE (xmm0-7 only, [base + disp] memory operands) ----
    void sse_rm(uint8_t prefix, uint8_t op, Xmm x, Reg base, int32_t disp)
    {
        if (prefix) {
            byte(prefix);
        }
        rex(false, x, base);
        byte(0x0f);
        byte(op);
        mem(x, base, disp);
    }
    void sse_rr(uint8_t prefix, uint8_t op, Xmm d, Xmm s)
    {
        if (prefix) {
            byte(prefix);
        }
        byte(0x0f);
        byte(op);
        modrm_rr(d, s);
    }
    void movups_load(Xmm x, Reg base, int32_t disp) { sse_rm(0, 0x10, x, base, disp); }
    void movups_store(Reg base, int32_t disp, Xmm x) { sse_rm(0, 0x11, x, base, disp); }
    void movss_load(Xmm x, Reg base, int32_t disp) { sse_rm(0xf3, 0x10, x, base, disp); }
    void movaps(Xmm d, Xmm s) { sse_rr(0, 0x28, d, s); }
    void addps(Xmm d, Xmm s) { sse_rr(0, 0x58, d, s); }
    void subps(Xmm d, Xmm s) { sse_rr(0, 0x5c, d, s); }
    void mulps(Xmm d, Xmm s) { sse_rr(0, 0x59, d, s); }
    void andps(Xmm d, Xmm s) { sse_rr(0, 0x54, d, s); }
    void andnps(Xmm d, Xmm s) { sse_rr(0, 0x55, d, s); } // d = ~d & s
    void orps(Xmm d, Xmm s) { sse_rr(0, 0x56, d, s); }
    void xorps(Xmm d, Xmm s) { sse_rr(0, 0x57, d, s); }
    void andps_mem(Xmm d, Reg base, int32_t disp) { sse_rm(0, 0x54, d, base, disp); }
    void andnps_mem(Xmm d, Reg base, int32_t disp) { sse_rm(0, 0x55, d, base, disp); }
    void orps_mem(Xmm d, Reg base, int32_t disp) { sse_rm(0, 0x56, d, base, disp); }
    void pcmpeqd(Xmm d, Xmm s) { sse_rr(0x66, 0x76, d, s); }
    void pcmpeqd_mem(Xmm d, Reg base, int32_t disp) { sse_rm(0x66, 0x76, d, base, disp); }
    void movmskps(Reg d, Xmm s) { rex(false, d, s); byte(0x0f); byte(0x50); modrm_rr(d, s); }
    void shufps(Xmm d, Xmm s, uint8_t imm) { sse_rr(0, 0xc6, d, s); byte(imm); }
    void pshufd(Xmm d, Xmm s, uint8_t imm) { sse_rr(0x66, 0x70, d, s); byte(imm); }
    // integer ALU on 32-bit registers
    void alu32(uint8_t op, Reg d, Reg s) { rex(false, s, d); byte(op); modrm_rr(s, d); } // op: 01 add, 09 or, 21 and, 29 sub, 31 xor, 39 cmp, 85 test
    void and32_imm(Reg d, uint32_t v) { rex(false, 0, d); byte(0x81); modrm_rr(4, d); u32(v); }
    void or32_mem(Reg base, int32_t disp, Reg src) { rex(false, src, base); byte(0x09); mem(src, base, disp); } // [base+disp] |= src
    void or32_imm(Reg d, uint32_t v) { rex(false, 0, d); byte(0x81); modrm_rr(1, d); u32(v); }
    void shl32(Reg d, uint8_t n) { rex(false, 0, d); byte(0xc1); modrm_rr(4, d); byte(n); }
    void shr32(Reg d, uint8_t n) { rex(false, 0, d); byte(0xc1); modrm_rr(5, d); byte(n); }
    void add32_imm(Reg d, int32_t v) { rex(false, 0, d); byte(0x81); modrm_rr(0, d); u32(static_cast<uint32_t>(v)); }
    void mov32(Reg dst, Reg src) { rex(false, src, dst); byte(0x89); modrm_rr(src, dst); }

    void add64(Reg d, Reg s) { rex(true, s, d); byte(0x01); modrm_rr(s, d); }
    void imul32_imm(Reg d, Reg s, int32_t v) { rex(false, d, s); byte(0x69); modrm_rr(d, s); u32(static_cast<uint32_t>(v)); }
    void inc32_mem(Reg base, int32_t disp) { rex(false, 0, base); byte(0xff); mem(0, base, disp); }
    void store8(Reg base, int32_t disp, Reg src) { rex(false, src, base, true); byte(0x88); mem(src, base, disp); }
    void setcc(Cond cc, Reg d) { rex(false, 0, d, true); byte(0x0f); byte(static_cast<uint8_t>(0x90 | cc)); modrm_rr(0, d); }
    void movzx16(Reg d, Reg s) { rex(false, d, s); byte(0x0f); byte(0xb7); modrm_rr(d, s); }
    void movsx16(Reg d, Reg s) { rex(false, d, s); byte(0x0f); byte(0xbf); modrm_rr(d, s); }
    void cmp32_imm_r(Reg d, int32_t v) { rex(false, 0, d); byte(0x81); modrm_rr(7, d); u32(static_cast<uint32_t>(v)); }
    void cmp16(Reg a, Reg b) { byte(0x66); rex(false, b, a); byte(0x39); modrm_rr(b, a); }
    void test16(Reg a, Reg b) { byte(0x66); rex(false, b, a); byte(0x85); modrm_rr(b, a); }
    // SSE extras
    void movd_to_xmm(Xmm d, Reg s) { byte(0x66); rex(false, d, s); byte(0x0f); byte(0x6e); modrm_rr(d, s); }
    void cvtdq2ps(Xmm d, Xmm s) { sse_rr(0, 0x5b, d, s); }
    void psrad(Xmm d, uint8_t n) { byte(0x66); byte(0x0f); byte(0x72); modrm_rr(4, d); byte(n); }
    void pcmpgtd(Xmm d, Xmm s) { sse_rr(0x66, 0x66, d, s); }
    void psubd(Xmm d, Xmm s) { sse_rr(0x66, 0xfa, d, s); }

    void cvttps2dq(Xmm d, Xmm s) { sse_rr(0xf3, 0x5b, d, s); }
    // SSE4.1 (x86-64-v2): signed 32-bit minimum
    void pminsd_mem(Xmm d, Reg base, int32_t disp) { byte(0x66); rex(false, d, base); byte(0x0f); byte(0x38); byte(0x39); mem(d, base, disp); }
    void call_rel(const uint8_t* target) { byte(0xe8); int32_t rel = static_cast<int32_t>(target - (p_ + 4)); u32(static_cast<uint32_t>(rel)); }
    void test32_imm(Reg d, uint32_t v) { rex(false, 0, d); byte(0xf7); modrm_rr(0, d); u32(v); }
    void dec32_mem(Reg base, int32_t disp) { rex(false, 0, base); byte(0xff); mem(1, base, disp); }

    // Forward jumps: jcc rel32 with a patch slot.
    uint8_t* jcc(Cond cc) { byte(0x0f); byte(static_cast<uint8_t>(0x80 | cc)); uint8_t* slot = p_; u32(0); return slot; }
    uint8_t* jmp() { byte(0xe9); uint8_t* slot = p_; u32(0); return slot; }
    void bind(uint8_t* slot) { int32_t rel = static_cast<int32_t>(p_ - (slot + 4)); std::memcpy(slot, &rel, 4); }
    void jmp_to(uint8_t* target) { byte(0xe9); int32_t rel = static_cast<int32_t>(target - (p_ + 4)); u32(static_cast<uint32_t>(rel)); }
    void jcc_to(Cond cc, uint8_t* target) { byte(0x0f); byte(static_cast<uint8_t>(0x80 | cc)); int32_t rel = static_cast<int32_t>(target - (p_ + 4)); u32(static_cast<uint32_t>(rel)); }

private:
    uint8_t* base_;
    uint8_t* p_;
    uint8_t* end_;
};

} // namespace ps2::x86
