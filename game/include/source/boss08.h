#ifndef BOSS08_H
#define BOSS08_H

#include "libvu0.h"
#include "source/vector.h"
#include "source/player.h"

// Returns tpos + (x, 0, z) rotated by d
static inline void GetOffsetPos(float* out, float* tpos, float d, float x, float z)
{
    sceVu0FVECTOR offset;
    sceVu0FMATRIX mat;
    sceVu0FVECTOR tposP;

    ZERO_VECTOR(offset);
    offset[0] = x;
    offset[2] = z;
    sceVu0UnitMatrix(mat);
    sceVu0RotMatrixZ(mat, mat, -1.5707964f);
    sceVu0RotMatrixZ(mat, mat, d);
    sceVu0ApplyMatrix(offset, mat, offset);
    ccTransPosW2P(tposP, tpos);
    sceVu0AddVector(out, tposP, offset);
    ccTransPosP2W(out, out);
}

#endif
