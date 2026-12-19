#ifndef PORTABILITY_H
#define PORTABILITY_H

// Macros that let PC ports (which define PC_PORT) compile this source for 64-bit hosts.
// Under the PS2 compilers each expands to the original construct.

// Memory-mapped hardware registers. PC ports have no EE hardware, so PC_HW_REG(T, addr)
// stands in for `(volatile T*)addr`: *REG reads and *REG = v writes go to the port's
// register model.
#if defined(PC_PORT) && defined(__cplusplus)
extern "C" unsigned long long pc_hw_read(unsigned int addr, int size);
extern "C" void pc_hw_write(unsigned int addr, unsigned long long value, int size);

template <class T> class PcHwRef {
public:
    explicit PcHwRef(unsigned int addr)
        : addr_(addr)
    {
    }
    const PcHwRef& operator=(T value) const
    {
        pc_hw_write(addr_, (unsigned long long)value, (int)sizeof(T));
        return *this;
    }
    operator T() const
    {
        return (T)pc_hw_read(addr_, (int)sizeof(T));
    }

private:
    unsigned int addr_;
};

template <class T> class PcHwPtr {
public:
    explicit PcHwPtr(unsigned int addr)
        : addr_(addr)
    {
    }
    PcHwRef<T> operator*() const
    {
        return PcHwRef<T>(addr_);
    }

private:
    unsigned int addr_;
};

#define PC_HW_REG(T, addr) (PcHwPtr<T>(addr))
#endif

// Whole-array assignment, which Metrowerks C++ accepts as an extension: ARRAY_COPY(a, b) is a = b.
#ifdef PC_PORT
#define ARRAY_COPY(dst, src) __builtin_memcpy(&(dst), &(src), sizeof(dst))
#else
#define ARRAY_COPY(dst, src) dst = src
#endif

// Signed integer division as the R5900 does it, for a division the game makes by zero: no trap,
// the quotient -1 (1 for a negative dividend). PS2_DIV(a, b) is a / b.
#ifdef PC_PORT
static inline int pc_r5900_div(int a, int b)
{
    return b == 0 ? (a < 0 ? 1 : -1) : (a == (int)0x80000000 && b == -1) ? a : a / b;
}
#define PS2_DIV(a, b) pc_r5900_div((a), (b))
#else
#define PS2_DIV(a, b) ((a) / (b))
#endif

// Signed integer remainder as the R5900 gives it (HI after div): the dividend itself for a
// remainder by zero, which traps in a browser (WebAssembly) and is undefined on a PC. PS2_MOD(a, b)
// is a % b.
#ifdef PC_PORT
static inline int pc_r5900_mod(int a, int b)
{
    return b == 0 ? a : (a == (int)0x80000000 && b == -1) ? 0 : a % b;
}
#define PS2_MOD(a, b) pc_r5900_mod((a), (b))
#else
#define PS2_MOD(a, b) ((a) % (b))
#endif

// EE and VU0 macro-mode idioms that the game writes as inline assembly.
#ifdef PC_PORT
// Float to unsigned as the game's compiler does it on the PS2: through libgcc's fptoui, which
// gives 0 for negative values (and NaN) and saturates at 2^32 and above, where a PC compiler's
// conversion of a negative value wraps (it is undefined in C++). Use where the value can be
// negative, e.g. screen-space texture coordinates off the screen's edge.
static inline unsigned int pc_fptoui(float f)
{
    if (!(f > 0.0f)) {
        return 0;
    }
    if (f >= 4294967296.0f) {
        return 0xFFFFFFFFu;
    }
    return (unsigned int)f;
}

// VU float-to-int conversion: scale, truncate toward zero, saturate. VU floats have no NaN.
static inline int pc_vu_ftoi(float f, float scale)
{
    float v = f * scale;

    if (!(v == v)) {
        return 0;
    }
    if (v >= 2147483647.0f) {
        return 0x7FFFFFFF;
    }
    if (v <= -2147483648.0f) {
        return (int)0x80000000u;
    }
    return (int)v;
}
// Stores VF0, the VU's constant (0, 0, 0, 1).
#define VU_STORE_VF0(p)                                                                                                                                                  \
    do {                                                                                                                                                                 \
        float* pc_v_ = (float*)(p);                                                                                                                                      \
        pc_v_[0] = pc_v_[1] = pc_v_[2] = 0.0f;                                                                                                                           \
        pc_v_[3] = 1.0f;                                                                                                                                                 \
    } while (0)
// Zeroes the quadword at p.
#define SQ_ZERO(p) __builtin_memset((void*)(p), 0, 16)
#define SQ_ZERO_MEMORY(p) __builtin_memset((void*)(p), 0, 16)
// Zeroes a u_long128 lvalue.
#define SQ_ZERO_TO(lv) ((lv) = 0)
// Scalar conversions through VF1.x: 0 or 12 fractional bits.
#define VU_FTOI0(dst, src) ((dst) = pc_vu_ftoi((src), 1.0f))
#define VU_FTOI12(dst, src) ((dst) = pc_vu_ftoi((src), 4096.0f))
#define VU_ITOF0(dst, src) ((dst) = (float)(src))
#else
#define VU_STORE_VF0(p) __asm__ volatile("sqc2 $vf0, 0x0(%0)" : : "r"(p))
#define SQ_ZERO(p) __asm__ volatile("sq $zero, 0x0(%0)" : : "r"(p))
#define SQ_ZERO_MEMORY(p) __asm__ volatile("sq $zero, 0x0(%0)" : : "r"(p) : "memory")
#define SQ_ZERO_TO(lv) __asm__ volatile("sq $zero, %0" : "=m"(lv))
#define VU_FTOI0(dst, src) __asm__ volatile("qmtc2.ni %1, $vf1; vftoi0.x $vf1, $vf1; qmfc2.ni %0, $vf1; dsll32 %0, %0, 0; dsra32 %0, %0, 0" : "=r"(dst) : "r"(src))
#define VU_FTOI12(dst, src) __asm__ volatile("qmtc2.ni %1, $vf1; vftoi12.x $vf1, $vf1; qmfc2.ni %0, $vf1; dsll32 %0, %0, 0; dsra32 %0, %0, 0" : "=r"(dst) : "r"(src))
#define VU_ITOF0(dst, src) __asm__ volatile("qmtc2.ni %1, $vf1; vitof0.x $vf1, $vf1; qmfc2.ni %0, $vf1" : "=r"(dst) : "r"(src))
#endif

#endif
