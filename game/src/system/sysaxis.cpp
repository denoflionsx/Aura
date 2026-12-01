#include "system/sysaxis.h"
#include "libvu0.h"
#include "math.h"
#include <iterator>

// Rotation axis of m; -1 if degenerate
int EigenVector(float* t, float* v0, sceVu0FMATRIX m)
{
    sceVu0FMATRIX me;
    sceVu0FVECTOR v1;
    sceVu0FVECTOR nv;
    int i;
    int j;
    int maxcol = 0;
    float f;
    float maxf;
    sceVu0CopyMatrix(me, m);

    for (i = 0; i < 3; i++) {
        me[i][i] -= 1.0f;
    }

    maxf = -1.0f;
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            f = me[(i + 1) % 3][(j + 1) % 3] * me[(i + 2) % 3][(j + 2) % 3] - me[(i + 1) % 3][(j + 2) % 3] * me[(i + 2) % 3][(j + 1) % 3];

            f = fabs(f);
            if (f > maxf) {
                maxf = f;
                maxcol = i;
            }
        }
    }

    for (i = 0; i < 3; i++) {
        v0[i] = me[(maxcol + 1) % 3][i];
        v1[i] = me[(maxcol + 2) % 3][i];
    }
    v0[3] = v1[3] = 1.0f;

    sceVu0OuterProduct(nv, v0, v1);

    sceVu0Normalize(t, nv);

    return maxf < 1e-11f ? -1 : 1;
}

// Orthonormal basis; ev and t are its first two columns
void EigenVec2Mat(sceVu0FMATRIX smat, float* ev, float* t)
{
    sceVu0FVECTOR mv0;
    sceVu0FVECTOR mv1;
    sceVu0FVECTOR mv2;
    int i;
    sceVu0UnitMatrix(smat);
    sceVu0Normalize(mv0, ev);
    sceVu0Normalize(mv1, t);
    sceVu0OuterProduct(mv2, mv0, mv1);
    sceVu0Normalize(mv2, mv2);
    for (i = 0; i < 3; i++) {
        smat[i][0] = mv0[i];
    }
    for (i = 0; i < 3; i++) {
        smat[i][1] = mv1[i];
    }
    for (i = 0; i < 3; i++) {
        smat[i][2] = mv2[i];
    }
}

void m2a(float* a, sceVu0FMATRIX m)
{
    sceVu0FMATRIX r1;
    sceVu0FMATRIX eig;
    sceVu0FMATRIX ieig;
    sceVu0FMATRIX xrot;
    sceVu0FVECTOR vt;

    if (EigenVector(a, vt, m) < 0) {
        a[3] = a[2] = a[1] = a[0] = 0.0f;
    }

    else {
        EigenVec2Mat(eig, a, vt);
        sceVu0TransposeMatrix(ieig, eig);
        sceVu0MulMatrix(r1, m, ieig);
        sceVu0MulMatrix(xrot, eig, r1);
        a[3] = atan2(xrot[1][2], xrot[1][1]);
    }
}

// Axis-angle to matrix (Rodrigues)
void a2m(sceVu0FMATRIX m, float* a)
{
    sceVu0FVECTOR xyz[3];
    sceVu0FVECTOR s;
    int i;
    int j;
    float c;
    sceVu0UnitMatrix(m);

    c = sinf(a[3]);
    sceVu0ScaleVector(s, a, c);

    c = cosf(a[3]);

    for (i = 0; i < std::ssize(xyz); i++) {
        sceVu0ScaleVector(xyz[i], a, a[i]);
    }

    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            if (i == j) {
                m[i][j] = c;
            }
            else if ((i - j + 3) % 3 == 1) {
                m[i][j] = -s[3 - (i + j)];
            }
            else {
                m[i][j] = s[3 - (i + j)];
            }
        }
    }

    c = 1.0f - c;
    for (i = 0; i < std::ssize(xyz); i++) {
        sceVu0ScaleVector(xyz[i], xyz[i], c);
    }

    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            m[i][j] += xyz[i][j];
        }
    }
}
