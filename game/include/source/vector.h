#ifndef VECTOR_H
#define VECTOR_H

#include "types.h"
#include "portability.h"

// Stores vf0: (0, 0, 0, 1)
#define ZERO_VECTOR(v)                                                                                                                                                   \
    do {                                                                                                                                                                 \
        float* zv_ = (float*)(v);                                                                                                                                        \
        zv_[0] = zv_[1] = zv_[2] = 0.0f;                                                                                                                                 \
        zv_[3] = 1.0f;                                                                                                                                                   \
    } while (0)

inline void ClearVector(float* v)
{
    ZERO_VECTOR(v);
}

// VU0 float to fixed point, 12 fraction bits
inline int Ftoi12(float f)
{
    int fixed_point = 0;

    int i;

    VU_FTOI12(i, f);
    fixed_point = i;
    return fixed_point;
}

inline void ZeroVector(float* v)
{
    SQ_ZERO_MEMORY(v);
}

inline int Ftoi0(float f)
{
    int i = 0;

    VU_FTOI0(i, f);
    return i;
}

#endif
