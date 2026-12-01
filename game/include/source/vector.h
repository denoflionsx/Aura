#ifndef VECTOR_H
#define VECTOR_H

#include "types.h"
#ifdef PC_PORT
#include "portability.h"
#endif

// Stores vf0: (0, 0, 0, 1)
#ifdef PC_PORT
#define ZERO_VECTOR(v)                                                                                                                                                   \
    do {                                                                                                                                                                 \
        float* zv_ = (float*)(v);                                                                                                                                        \
        zv_[0] = zv_[1] = zv_[2] = 0.0f;                                                                                                                                 \
        zv_[3] = 1.0f;                                                                                                                                                   \
    } while (0)
#else
#define ZERO_VECTOR(v) __asm__ volatile("sqc2 $vf0, 0x0(%0)" : : "r"(v) : "memory")
#endif

inline void ClearVector(float* v)
{
    ZERO_VECTOR(v);
}

// VU0 float to fixed point, 12 fraction bits
inline int Ftoi12(float f)
{
    int fixed_point = 0;

#ifdef PC_PORT
    int i;

    VU_FTOI12(i, f);
    fixed_point = i;
#else
    __asm__ volatile("qmtc2.ni %1, $vf1; vftoi12.x $vf1, $vf1; qmfc2.ni %0, $vf1; dsll32 %0, %0, 0; dsra32 %0, %0, 0" : "=r"(fixed_point) : "r"(f));
#endif
    return fixed_point;
}

inline void ZeroVector(float* v)
{
#ifdef PC_PORT
    SQ_ZERO_MEMORY(v);
#else
    __asm__ volatile("sq $0, 0x0(%0)" : : "r"(v) : "memory");
#endif
}

inline int Ftoi0(float f)
{
    int i = 0;

#ifdef PC_PORT
    VU_FTOI0(i, f);
#else
    __asm__ volatile("qmtc2.ni %1, $vf1; vftoi0.x $vf1, $vf1; qmfc2.ni %0, $vf1; dsll32 %0, %0, 0; dsra32 %0, %0, 0" : "=r"(i) : "r"(f));
#endif
    return i;
}

#endif
