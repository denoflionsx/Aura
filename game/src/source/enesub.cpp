// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 864 after 127
#pragma name_counter 1847 after 932
#pragma name_counter 2553 after 1516
#pragma name_counter 2652 after 1613
#include "source/enesub.h"
#include "libdma.h"
#include "math.h"
#include "portability.h"
#include "stdlib.h"
#include "source/calc.h"
#include "source/camera.h"
#include "source/effect.h"
#include "source/enemy.h"
#include "source/hit.h"
#include "source/player.h"
#include "source/skillparam.h"
#include "source/world_man.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/libhit.h"
#include "system/syslayer.h"
#include "system/system.h"
#include "source/skill.h"
#include "source/vector.h"

class cczEffDlVert {
public:
    /* 0x00 */ cczQW rgbaq;
    /* 0x10 */ cczQW xyz2;
}; /* size 0x20 */

class cczEffDl {
public:
    /* 0x00 */ sceDmaTag nextTag;
    /* 0x10 */ sceGifTag giftag1;
    /* 0x20 */ sceGsTest test1;
    /* 0x28 */ slong test1addr;
    /* 0x30 */ sceGsTest zbuf1;
    /* 0x38 */ slong zbuf1addr;
    /* 0x40 */ sceGsAlpha alpha1;
    /* 0x48 */ slong alpha1addr;
    /* 0x50 */ sceGifTag giftag2;
    /* 0x60 */ cczEffDlVert vert[][2];
}; /* size 0x60 */

class ccGimBoxRad : public ccPrimRadiate {
public:
    ccGimBoxRad(ccPrimRadInfo* info, ccChar* user);
    void ctrl();
};

class ccEnemyWeaponRad : public ccPrimRadiate {
public:
    ccEnemyWeaponRad(ccPrimRadInfo* info, ccChar* user)
        : ccPrimRadiate(info, user)
    {
    }

    ~ccEnemyWeaponRad()
    {
    }

    void ctrl();
};

// Colours by attribute, as RGBA and in HSV form.
static unsigned int attrRgbTable[8] = {
    0x80FFFFFF, 0x80FFFF00, 0x800080FF, 0x80FF0000, 0x800000FF, 0x8000FF00, 0x8000FFFF, 0x80FF00FF,
};
static unsigned int attrHsvTable[8] = {
    0x0080FFFF, 0x0080FFFF, 0x001CFFFF, 0x0098FFFF, 0x0008FFFF, 0x0055FFFF, 0x002AFFFF, 0x00D5FFFF,
};
// GIF tags (RGBAQ, XYZ2 pairs): alpha-blended Gouraud strips, lines
static ulong cczGsPrimPoly[2] = { 0x4026400000008000, 0x5151 };
static ulong cczGsPrimLine[2] = { 0x4024C00000008000, 0x5151 };
// GIF tag and A+D writes: TEST_1, ZBUF_1, ALPHA_1.
static ulong cczEffGSprim[10] = {
    0x1000000000000003, 0xE, 0x73001, 0x47, 0x100000000, 0x4E, 0x44, 0x42, 0, 0,
};

// FAKEMATCH
static double DroppedDouble(double a, double b)
{
    return a + b;
}

// Packed 8-bit HSV: V low, H high
unsigned int hsv2rgb(unsigned int col)
{
    sceVu0IVECTOR ivec;
    sceVu0FVECTOR fvec;
    float p1;
    float p2;
    float p3;
    float h;
    float s;
    float v;
    unsigned int dcol;
    float f;
    float i;
    ivec[0] = col & 0xFF;
    ivec[1] = (col >> 8) & 0xFF;
    ivec[2] = (col >> 16) & 0xFF;
    ivec[3] = 0;

    sceVu0ITOF0Vector(fvec, ivec);
    sceVu0ScaleVector(fvec, fvec, 1.0f / 255.0f);

    h = fvec[2];
    s = fvec[1];
    v = fvec[0];



    h *= 6.0f;
    f = modff(h, &i);
    p1 = v * (1.0f - s);
    p2 = v * (1.0f - s * f);
    p3 = v * (1.0f - s * (1.0f - f));

    switch ((int)i) {
    case 0:

        fvec[0] = v;
        fvec[1] = p3;
        fvec[2] = p1;
        break;
    case 1:

        fvec[0] = p2;
        fvec[1] = v;
        fvec[2] = p1;
        break;
    case 2:

        fvec[0] = p1;
        fvec[1] = v;
        fvec[2] = p3;
        break;
    case 3:

        fvec[0] = p1;
        fvec[1] = p2;
        fvec[2] = v;
        break;
    case 4:

        fvec[0] = p3;
        fvec[1] = p1;
        fvec[2] = v;
        break;
    case 5:

        fvec[0] = v;
        fvec[1] = p1;
        fvec[2] = p2;
        break;
    }



    sceVu0ScaleVector(fvec, fvec, 255.0f);
    sceVu0FTOI0Vector(ivec, fvec);

    dcol = ivec[0] | ivec[1] << 8 | ivec[2] << 16;
    return dcol;
}

// FAKEMATCH
static int DroppedBG()
{
    return worldman->GetBG();
}

// Retail bug: green and blue clamps write r
unsigned int ccFractionalRgba(unsigned int c0, unsigned int c1, float per)
{
    int r0;
    int g0;
    int b0;
    int a0;
    int r1;
    int g1;
    int b1;
    int a1;
    int r;
    int g;
    int b;
    int a;
    float af;
    unsigned int ret;
    r0 = c0 & 0xFF;
    g0 = (c0 >> 8) & 0xFF;
    b0 = (c0 >> 16) & 0xFF;
    a0 = (c0 >> 24) & 0xFF;

    r1 = c1 & 0xFF;
    g1 = (c1 >> 8) & 0xFF;
    b1 = (c1 >> 16) & 0xFF;
    a1 = (c1 >> 24) & 0xFF;

    if (a0 < a1) {
        af = a1 - a0;
        af *= per;
        af += a0;
        a = af;
    }
    else {
        af = a0 - a1;
        af *= per;
        af += a1;
        a = af;
    }
    if (a < 0) {
        a = 0;
    }
    if (a > 255) {
        a = 255;
    }

    if (r0 < r1) {
        af = r1 - r0;
        af *= per;
        af += r0;
        r = af;
    }
    else {
        af = r0 - r1;
        af *= per;
        af += r1;
        r = af;
    }
    if (r < 0) {
        r = 0;
    }
    if (r > 255) {
        r = 255;
    }

    if (g0 < g1) {
        af = g1 - g0;
        af *= per;
        af += g0;
        g = af;
    }
    else {
        af = g0 - g1;
        af *= per;
        af += g1;
        g = af;
    }
    if (g < 0) {
        r = 0;
    }
    if (g > 255) {
        r = 255;
    }

    if (b0 < b1) {
        af = b1 - b0;
        af *= per;
        af += b0;
        b = af;
    }
    else {
        af = b0 - b1;
        af *= per;
        af += b1;
        b = af;
    }
    if (b < 0) {
        r = 0;
    }
    if (b > 255) {
        r = 255;
    }

    ret = (a << 24) | (b << 16) | (g << 8) | r;
    return ret;
}

// Scales saturation by (1.4 - per0); returns RGBA
unsigned int ccFractionalHsv(unsigned int c0, float per0, float per1)
{
    int h;
    int s;
    int v;
    int a;
    float af;
    unsigned int hsv;
    unsigned int col;
    v = c0 & 0xFF;
    s = (c0 >> 8) & 0xFF;
    h = (c0 >> 16) & 0xFF;
    a = (c0 >> 24) & 0xFF;




    af = s;

    af *= 1.4f - per0;
    s = af;
    if (s < 0) {
        s = 0;
    }
    if (s > 255) {
        s = 255;
    }




    af = a;
    af *= per1;
    a = af;
    if (a < 0) {
        a = 0;
    }
    if (a > 255) {
        a = 255;
    }



    hsv = (h << 16) | (s << 8) | v;
    col = (a << 24) | hsv2rgb(hsv);
    return col;
}

// Cubic Bezier
void eneSplineB(float* dp, float* p0, float* p1, float* p2, float* p3, float t)
{
    float b0;
    float b1;
    float b2;
    float b3;
    float T;

    T = 1.0f - t;
    b0 = T * (T * T);
    b1 = t * (3.0f * T * T);
    b2 = t * (3.0f * T * t);
    b3 = t * (t * t);

    dp[0] = p0[0] * b0 + p1[0] * b1 + p2[0] * b2 + p3[0] * b3;
    dp[1] = p0[1] * b0 + p1[1] * b1 + p2[1] * b2 + p3[1] * b3;
    dp[2] = p0[2] * b0 + p1[2] * b1 + p2[2] * b2 + p3[2] * b3;
    dp[3] = 1.0f;
}

// Hermite from p1 to p2; alpha is the tangent tension
void eneSplineH(float* dp, float* p0, float* p1, float* p2, float* p3, float t, float alpha)
{
    float t2;
    float t3;
    sceVu0FVECTOR m0;
    sceVu0FVECTOR m1;
    sceVu0FVECTOR b0;
    sceVu0FVECTOR b1;
    sceVu0FVECTOR b2;
    sceVu0FVECTOR b3;
    float lf;
    t2 = t * t;
    t3 = t2 * t;






    lf = (1.0f - alpha) / 2.0f;


    sceVu0SubVector(b0, p1, p0);
    sceVu0AddVector(b0, b0, p2);
    sceVu0SubVector(m0, b0, p1);
    m0[0] *= lf;
    m0[1] *= lf;
    m0[2] *= lf;

    sceVu0SubVector(b0, p2, p1);
    sceVu0AddVector(b0, b0, p3);
    sceVu0SubVector(m1, b0, p2);
    m1[0] *= lf;
    m1[1] *= lf;
    m1[2] *= lf;


    lf = 1.0f + (2.0f * t3 - 3.0f * t2);
    sceVu0CopyVector(b0, p1);
    b0[0] *= lf;
    b0[1] *= lf;
    b0[2] *= lf;

    lf = t + (t3 - 2.0f * t2);
    sceVu0CopyVector(b1, m0);
    b1[0] *= lf;
    b1[1] *= lf;
    b1[2] *= lf;

    lf = t3 - t2;
    sceVu0CopyVector(b2, m1);
    b2[0] *= lf;
    b2[1] *= lf;
    b2[2] *= lf;

    lf = -2.0f * t3 + 3.0f * t2;
    sceVu0CopyVector(b3, p2);
    b3[0] *= lf;
    b3[1] *= lf;
    b3[2] *= lf;

    sceVu0AddVector(dp, b0, b1);
    sceVu0AddVector(dp, dp, b2);
    sceVu0AddVector(dp, dp, b3);
    dp[3] = 1.0f;
}

void ccPrimPacket::makePacket(cczQW v1, cczQW c1, cczQW v2, cczQW c2, int k)
{
    class S {
    public:
        cczQW v1;
        cczQW v2;
        cczQW c1;
        cczQW c2;
    };
    S* s;
    unsigned int kick;
    cczEffDl* dl;
    cczEffDlVert* dlvt;
    s = (S*)ccSpadAlloc(sizeof(S));



    sceVu0CopyVector(s->v1.fv, v1.fv);
    sceVu0CopyVector(s->v2.fv, v2.fv);
    sceVu0CopyVector(s->c1.fv, c1.fv);
    sceVu0CopyVector(s->c2.fv, c2.fv);




    sortZ += s->v1.ui32[2];
    sortZ += s->v2.ui32[2];







    if (s->v1.i32[2] < 0 || s->v2.i32[2] < 0) {









        k = 0;
    }



















    if ((abs(s->v1.i32[0] - 0x8000) > 0x1600 && abs(s->v2.i32[0] - 0x8000) > 0x1600) || (abs(s->v1.i32[1] - 0x8000) > 0x1200 && abs(s->v2.i32[1] - 0x8000) > 0x1200)) {






        k = 0;
    }









    switch (k) {
    case 0:
        kick = 0x8000;
        break;
    case 1:
        kick = 0;
        break;
    }

    dl = (cczEffDl*)&packetTop[packetSize * flip];



    dlvt = dl->vert[packetNum];

    dlvt[0].rgbaq.ul128 = s->c1.ul128;

    dlvt[0].xyz2.i32[0] = s->v1.i32[0];
    dlvt[0].xyz2.i32[1] = s->v1.i32[1];
    dlvt[0].xyz2.i32[2] = s->v1.i32[2];
    dlvt[0].xyz2.ui32[3] = kick;


    dlvt = dl->vert[packetNum];

    dlvt[1].rgbaq.ul128 = s->c2.ul128;

    dlvt[1].xyz2.i32[0] = s->v2.i32[0];
    dlvt[1].xyz2.i32[1] = s->v2.i32[1];
    dlvt[1].xyz2.i32[2] = s->v2.i32[2];
    dlvt[1].xyz2.ui32[3] = kick;



    packetNum++;


    ccSys->spadAdrs = (upointer)s;
}

inline void AddSort(float z, cczQW* pack)
{
    ccLayer::active->sort.Add(z, (_sceDmaTag*)pack, (_sceDmaTag*)pack);
}

static void CopyPrimitiveTagWord(cczQW& packet, const ulong (&tag)[2], int index)
{
    packet.ul64[index] = tag[index];
}

void ccPrimPacket::sendPacket(int sw)
{
    cczQW* pack;
    unsigned int qwc;

    if (packetNum >= 2) {


        pack = &packetTop[packetSize * flip];



        qwc = ((packetNum * 4 + 6) * sizeof(cczQW) + 15) >> 4;





        pack[0].ul128 = 0;


        pack[0].ul64[0] = qwc - 1 + 0x20000000;



        pack[0].ui32[2] = 0x11000000;

        pack[0].ui32[3] = (packetNum * 4 + 5) | 0x50000000;




        pack[1].ul64[0] = cczEffGSprim[0];
        pack[1].ul64[1] = cczEffGSprim[1];
































        pack[2].ul64[0] = cczEffGSprim[2];
        pack[2].ul64[1] = cczEffGSprim[3];







        cczEffGSprim[4] = ccSys->zbuf_1;




        pack[3].ul64[0] = cczEffGSprim[4];
        pack[3].ul64[1] = cczEffGSprim[5];




        pack[4].ul64[0] = cczEffGSprim[6];
        pack[4].ul64[1] = cczEffGSprim[7];




        switch (sw) {
        case 0:

            CopyPrimitiveTagWord(pack[5], cczGsPrimPoly, 0);
            CopyPrimitiveTagWord(pack[5], cczGsPrimPoly, 1);
            break;
        case 1:

            CopyPrimitiveTagWord(pack[5], cczGsPrimLine, 0);
            CopyPrimitiveTagWord(pack[5], cczGsPrimLine, 1);
            break;
        }

        pack[5].ui32[0] |= packetNum;




        sortZ /= 2.0f * packetNum;


        AddSort(sortZ, pack);
    }
}

void ccPrimPart::setAlphaPart(float rate)
{
    ccPrimVert* lv;
    int ai;
    float af;
    int i;


    for (i = 0; i < 4; i++) {

        lv = &vert[i];
        if (i & 1) {
            ai = col1 >> 24;
        }
        else {
            ai = col0 >> 24;
        }






        af = ai;
        af *= rate;
        ai = af;

        if (ai > 255) {
            ai = 255;
        }
        if (ai < 0) {
            ai = 0;
        }

        lv->color &= 0xFFFFFF;
        lv->color |= ai << 24;
    }
}

ccPrimRadiate::ccPrimRadiate(ccPrimRadInfo* inf, ccChar* chr)
{




    user = 0;
    info = 0;
    part = 0;
    partC = 0;
    lgt = 0;



    user = chr;
    info = inf;



    init();




    part = new ccPrimPart[info->pnum];



    if (inf->type & 0x10) {
        partC = new ccPrimPart[info->pnum];
    }




    lgt = new ccOmniLight;



    init();
}

ccPrimRadiate::~ccPrimRadiate()
{

    user = 0;
    info = 0;


    if (part) {
        delete[] part;
    }
    if (partC) {
        delete[] partC;
    }


    if (lgt) {

        delLight();

        delete lgt;
    }
}

void ccPrimRadiate::init()
{
    ZERO_VECTOR(pos);
    *(u_long128*)rot = 0;

    type = info->type;
    pnum = info->pnum;
    center = info->center;
    angle = 6.2831855f / pnum;
    bank = 0.0f;
    scale = 1.0f;
    lscale = 1.0f;

    alpha = 1.0f;
    width = info->width;
    length = info->length;
    fzoom = info->fzoom;

    dpLength = 0.0f;
    dpBank = 0.0f;





















    setColorRadiate(info->col0, info->col1);


    radFlag = 0;
    lgtFlag = 0;


    life = actNum = actCnt = 0;
    param[0] = param[1] = param[2] = param[3] = 0.0f;
}

inline void ccOmniLight::SetFar(float e, float e2)
{
    farDownEnd = e;
    farDownEnd2 = e2;
}

static inline void ApplyPartColors(ccPrimPart* part)
{
    ccPrimVert* lv;
    int j;

    for (j = 0; j < 4; j++) {
        lv = &part->vert[j];
        if (j & 1) {
            lv->color = part->col1;
        }
        else {
            lv->color = part->col0;
        }
    }
}

inline void ccPrimPart::setColorPart(unsigned int c0, unsigned int c1)
{
    col0 = c0;
    col1 = c1;
    ApplyPartColors(this);
}

void ccPrimRadiate::setColorRadiate(unsigned int col0, unsigned int col1)
{
    ccPrimPart* lc;
    int i;
    unsigned int col2;
    float lrate;

    if (type & 0x10) {


        if (type & 0x20) {

            if (partC) {
                for (i = 0; i < pnum; i++) {
                    lc = &partC[i];
                    lc->col0 = col0;
                    lc->col1 = col0;

                    ApplyPartColors(lc);
                }
            }

            if (part) {
                for (i = 0; i < pnum; i++) {
                    lc = &part[i];
                    lc->col0 = col0;
                    lc->col1 = col1;

                    ApplyPartColors(lc);
                }
            }
        }
        else {



            if (center && length) {

                lrate = center / (center + length);
                col2 = ccFractionalRgba(col0, col1, lrate);
            }
            else {
                col2 = 0;
            }

            if (partC) {
                for (i = 0; i < pnum; i++) {
                    lc = &partC[i];
                    lc->col0 = col0;
                    lc->col1 = col2;

                    ApplyPartColors(lc);
                }
            }

            if (part) {
                for (i = 0; i < pnum; i++) {
                    lc = &part[i];
                    lc->col0 = col2;
                    lc->col1 = col1;

                    ApplyPartColors(lc);
                }
            }
        }
    }
    else {
        if (part) {
            for (i = 0; i < pnum; i++) {
                lc = &part[i];
                lc->col0 = col0;
                lc->col1 = col1;

                ApplyPartColors(lc);
            }
        }
    }


    if (lgt) {



        lgt->farDownStart = 0.0f;
        lgt->SetFar(1000.0f, 1000000.0f);
#pragma stale_hascall(0, 1)


        lgt->SetColor(col0 & 0xFFFFFF, 1.0f);
    }
}

void ccPrimRadiate::setLight(float* lp)
{

    ccTransPosFW2LW(lp, lp);
    lgt->SetTransMatrix(lp);

    cc3d->AddLightGrp(lgt);

    lgtFlag = 1;
}

void ccPrimRadiate::delLight()
{

    if (lgtFlag) {
        cc3d->DelLightGrp(lgt);
        lgtFlag = 0;
    }
}

void ccPrimRadiate::create()
{
    class S {
    public:
        sceVu0FVECTOR rot;
        sceVu0FVECTOR vec;
        sceVu0FMATRIX mat0;
    };
    S* s;
    s = (S*)ccSpadAlloc(sizeof(S));



    sceVu0CopyVector(s->rot, rot);






    if (type & 1) {

        if (checkCameraType() == 1) {

            cameraGetRot2(s->vec, camID);
        }
        else {
            cameraGetRot(s->vec, camID);
        }






























        s->rot[1] = -s->vec[0];
        ccPiLimit(&s->rot[1]);
        s->rot[2] = 1.5707964f + s->vec[2];
        ccPiLimit(&s->rot[2]);
        s->rot[3] = 0.0f;
    }


    sceVu0UnitMatrix(s->mat0);

    sceVu0RotMatrixX(s->mat0, s->mat0, s->rot[0]);
    sceVu0RotMatrixY(s->mat0, s->mat0, s->rot[1]);
    sceVu0RotMatrixZ(s->mat0, s->mat0, s->rot[2]);






    if (part) {
        if (type & 4) {
            createPlate(s->mat0);
        }
        else if (type & 8) {
            createRing(s->mat0);
        }
    }









    ccSys->spadAdrs = (upointer)s;
}

void ccPrimRadiate::createPlate(sceVu0FVECTOR* mat0)
{
    ccPrimPart* lc;
    sceVu0FVECTOR vec;
    sceVu0FMATRIX mat1;
    sceVu0FMATRIX bmat0;
    sceVu0FMATRIX bmat;
    float ang;
    float yoffs;
    float zoffs;
    float coffs;
    float fz;
    int i;

    yoffs = width / 2.0f * scale;
    zoffs = scale * (length * lscale);
    coffs = center * scale;

    fz = fzoom;


    sceVu0UnitMatrix(bmat0);
    sceVu0RotMatrixY(bmat0, bmat0, bank);



    for (i = 0; i < pnum; i++) {




        if (dpLength) {
            zoffs = scale * (lscale * (length + ccRandF(length * dpLength)));
        }


        sceVu0CopyMatrix(bmat, bmat0);



        if (dpBank) {
            sceVu0RotMatrixY(bmat, bmat, ccRandF(bank * dpBank));
        }



        lc = &part[i];


        sceVu0UnitMatrix(mat1);
        ang = angle * i;
        ccPiLimit(&ang);
        sceVu0RotMatrixX(mat1, mat1, ang);


        sceVu0MulMatrix(mat1, mat0, mat1);





        sceVu0CopyVector(mat1[3], pos);













        ZERO_VECTOR(vec);
        vec[1] = -yoffs;
        vec[2] = coffs;
        sceVu0ApplyMatrix(vec, mat1, vec);
        sceVu0CopyVector(lc->vert[0].pos, vec);



        ZERO_VECTOR(vec);
        vec[1] = -yoffs * fz;
        vec[2] = coffs + zoffs;

        if (!(type & 1)) {
            sceVu0ApplyMatrix(vec, bmat, vec);
        }
        sceVu0ApplyMatrix(vec, mat1, vec);
        sceVu0CopyVector(lc->vert[1].pos, vec);



        ZERO_VECTOR(vec);
        vec[1] = yoffs;
        vec[2] = coffs;
        sceVu0ApplyMatrix(vec, mat1, vec);
        sceVu0CopyVector(lc->vert[2].pos, vec);



        ZERO_VECTOR(vec);
        vec[1] = yoffs * fz;
        vec[2] = coffs + zoffs;

        if (!(type & 1)) {
            sceVu0ApplyMatrix(vec, bmat, vec);
        }
        sceVu0ApplyMatrix(vec, mat1, vec);
        sceVu0CopyVector(lc->vert[3].pos, vec);




        lc->setAlphaPart(alpha);

















        if (partC) {
            lc = &partC[i];



            sceVu0UnitMatrix(mat1);
            ang = angle * i;
            ccPiLimit(&ang);
            sceVu0RotMatrixX(mat1, mat1, ang);
            sceVu0MulMatrix(mat1, mat0, mat1);
            sceVu0CopyVector(mat1[3], pos);






            ZERO_VECTOR(vec);
            if (!(type & 1)) {
                vec[1] = -yoffs;
                vec[2] = coffs;
                sceVu0ApplyMatrix(vec, bmat, vec);

                vec[0] = -vec[0];
                vec[1] = 0.0f;
                vec[2] = 0.0f;
                vec[3] = 1.0f;
            }
            sceVu0ApplyMatrix(vec, mat1, vec);
            sceVu0CopyVector(lc->vert[0].pos, vec);



            ZERO_VECTOR(vec);
            vec[1] = -yoffs;
            vec[2] = coffs;





            sceVu0ApplyMatrix(vec, mat1, vec);
            sceVu0CopyVector(lc->vert[1].pos, vec);



            sceVu0UnitMatrix(mat1);
            ang = angle * (i + 1);
            ccPiLimit(&ang);
            sceVu0RotMatrixX(mat1, mat1, ang);
            sceVu0MulMatrix(mat1, mat0, mat1);
            sceVu0CopyVector(mat1[3], pos);



            ZERO_VECTOR(vec);
            if (!(type & 1)) {
                vec[1] = yoffs;
                vec[2] = coffs;
                sceVu0ApplyMatrix(vec, bmat, vec);
                vec[0] = -vec[0];
                vec[1] = 0.0f;
                vec[2] = 0.0f;
                vec[3] = 1.0f;
            }
            sceVu0ApplyMatrix(vec, mat1, vec);
            sceVu0CopyVector(lc->vert[2].pos, vec);



            ZERO_VECTOR(vec);
            vec[1] = yoffs;
            vec[2] = coffs;





            sceVu0ApplyMatrix(vec, mat1, vec);
            sceVu0CopyVector(lc->vert[3].pos, vec);


            lc->setAlphaPart(alpha);
        }
    }
}

void ccPrimRadiate::createRing(sceVu0FVECTOR* mat0)
{
    ccPrimPart* lc;
    sceVu0FVECTOR vec;
    sceVu0FMATRIX mat1;
    sceVu0FMATRIX bmat;
    sceVu0FMATRIX bmat0;
    float ang;
    float zoffs;
    float coffs;
    int i;




    zoffs = scale * (length * lscale);
    coffs = center * scale;


    sceVu0UnitMatrix(bmat0);
    sceVu0RotMatrixY(bmat0, bmat0, bank);



    for (i = 0; i < pnum; i++) {





        if (dpLength) {

            zoffs = lscale * (length + ccRandF(length * dpLength));
        }


        sceVu0CopyMatrix(bmat, bmat0);



        if (dpBank) {

            sceVu0RotMatrixY(bmat, bmat, ccRandF(bank * dpBank));
        }

        lc = &part[i];











        sceVu0UnitMatrix(mat1);
        ang = angle * i;
        ccPiLimit(&ang);
        sceVu0RotMatrixX(mat1, mat1, ang);
        sceVu0MulMatrix(mat1, mat0, mat1);
        sceVu0CopyVector(mat1[3], pos);




        ZERO_VECTOR(vec);
        vec[1] = 0.0f;
        vec[2] = coffs;
        sceVu0ApplyMatrix(vec, mat1, vec);
        sceVu0CopyVector(lc->vert[0].pos, vec);



        ZERO_VECTOR(vec);
        vec[1] = 0.0f;
        vec[2] = coffs + zoffs;


        if (!(type & 1)) {
            sceVu0ApplyMatrix(vec, bmat, vec);
        }
        sceVu0ApplyMatrix(vec, mat1, vec);
        sceVu0CopyVector(lc->vert[1].pos, vec);



        sceVu0UnitMatrix(mat1);
        ang = angle * (i + 1);
        ccPiLimit(&ang);
        sceVu0RotMatrixX(mat1, mat1, ang);
        sceVu0MulMatrix(mat1, mat0, mat1);
        sceVu0CopyVector(mat1[3], pos);



        ZERO_VECTOR(vec);
        vec[1] = 0.0f;
        vec[2] = coffs;
        sceVu0ApplyMatrix(vec, mat1, vec);
        sceVu0CopyVector(lc->vert[2].pos, vec);



        ZERO_VECTOR(vec);
        vec[1] = 0.0f;
        vec[2] = coffs + zoffs;


        if (!(type & 1)) {
            sceVu0ApplyMatrix(vec, bmat, vec);
        }

        sceVu0ApplyMatrix(vec, mat1, vec);
        sceVu0CopyVector(lc->vert[3].pos, vec);





        lc->setAlphaPart(alpha);
    }
}

// Starts a double-buffered packet for pnum segments
inline bool ccPrimPacket::open(int pnum)
{
    packetNum = 0;
    sortZ = 0.0f;
    flip = (flip + 1) & 1;
    packetSize = pnum * 4 + 6;
    packetTop = (cczQW*)worldman->effLayer->packetCtrl.GetWork(packetSize * sizeof(cczQW) * 2);
    return packetTop == 0 ? false : true;
}

inline u_long128 ccRgbaq(unsigned int col)
{
    cczQW q;
    ulong lcol = col;

    q.ul64[0] = (lcol & 0xFF) | ((lcol & 0xFF00) << 24);
    q.ul64[1] = ((lcol & 0xFF0000) >> 16) | ((lcol & 0xFF000000) << 8);
    return *(u_long128*)&q;
}

void ccPrimRadiate::disp(ccPrimPart* ptop)
{
    class S {
    public:
        cczQW v1, v2;
        cczQW v3;
        cczQW v4;
        cczQW c1;
        cczQW c2;
        cczQW c3;
        cczQW c4;
        sceVu0FVECTOR tp;
    };
    S* s;
    ccPrimPart* lc;
    ccPrimVert* lv;
    int i;
    if (packet.open(pnum * 2) == false) {
        return;
    }



    worldman->SetActiveLayer(6);







    s = (S*)ccSpadAlloc(sizeof(S));

    for (i = 0; i < pnum; i++) {
        lc = &ptop[i];



        lv = &lc->vert[0];


        ccTransPosFW2LW(lv->pos, lv->pos);
        sceVu0CopyVector(s->tp, lv->pos);
        sceVu0RotTransPers(s->v1.i32, ccLayer::active->view->world_screen, s->tp, 0);

        s->c1.ul128 = ccRgbaq(lv->color);



        lv = &lc->vert[1];
        ccTransPosFW2LW(lv->pos, lv->pos);
        sceVu0CopyVector(s->tp, lv->pos);
        sceVu0RotTransPers(s->v2.i32, ccLayer::active->view->world_screen, s->tp, 0);

        s->c2.ul128 = ccRgbaq(lv->color);



        lv = &lc->vert[2];
        ccTransPosFW2LW(lv->pos, lv->pos);
        sceVu0CopyVector(s->tp, lv->pos);
        sceVu0RotTransPers(s->v3.i32, ccLayer::active->view->world_screen, s->tp, 0);

        s->c3.ul128 = ccRgbaq(lv->color);



        lv = &lc->vert[3];
        ccTransPosFW2LW(lv->pos, lv->pos);
        sceVu0CopyVector(s->tp, lv->pos);
        sceVu0RotTransPers(s->v4.i32, ccLayer::active->view->world_screen, s->tp, 0);

        s->c4.ul128 = ccRgbaq(lv->color);



        packet.makePacket(s->v1, s->c1, s->v2, s->c2, 0);
        packet.makePacket(s->v3, s->c3, s->v4, s->c4, 1);
    }

    ccSys->spadAdrs = (upointer)s;




    packet.sendPacket(0);
    worldman->SetActiveLayer(0);
}

void ccPrimRadiate::main()
{

    if (radFlag) {

        ctrl();

        create();

        if (part) {
            disp(part);
        }
        if (partC) {
            disp(partC);
        }
    }
}

// Dust particle type from the ground attribute
int ccCheckDustColor(ccChar* tp)
{
    int c;
    int ha;
    sceVu0FVECTOR p;
    sceVu0CopyVector(p, tp->pos);
    ccLandHitCheck(p, 0x20000000);
    ha = checkHitResultAttlibute() & 0xF0F0F0;


    switch (ha) {
    case 0x606060:
    case 0x505050:
    case 0x404040:
    case 0xE0E0E0:
    case 0xD0D0D0:
    case 0xC0C0C0:
    case 0x90B0C0:
    case 0x7090A0:
    case 0x507080:
    case 0x405060:
    case 0x304050:
        c = 0x74;


        break;





    case 0x8080F0:
    case 0x70C0E0:
    case 0x60B0D0:
    case 0xC0D000:
    case 0xB0C000:
    default:
        c = 0x75;
        break;
    }


    return c;
}

void ccEnemyEffDust(float* lpos, int num, float scale)
{
    ccEnemyEffDust(lpos, num, scale, 30, 0x6D);
}

void ccEnemyEffDust(float* lpos, int num, float scale, int life, int ptcl)
{
    class S {
    public:
        sceVu0FVECTOR pos;
        sceVu0FVECTOR spd;
        sceVu0FMATRIX mat;
    };
    S* s;
    int i;

    s = (S*)ccSpadAlloc(sizeof(S));

    for (i = 0; i < num; i++) {

        sceVu0UnitMatrix(s->mat);
        sceVu0RotMatrixZ(s->mat, s->mat, ccRandF(3.1415927f));


        ZERO_VECTOR(s->pos);

        s->pos[0] = 10.0f * scale;
        sceVu0ApplyMatrix(s->pos, s->mat, s->pos);

        s->pos[0] += lpos[0];
        s->pos[1] += lpos[1];

        s->pos[2] += lpos[2];
        s->pos[3] = 1.0f;


        ZERO_VECTOR(s->spd);
        s->spd[0] = scale / 2.0f;
        sceVu0ApplyMatrix(s->spd, s->mat, s->spd);

        s->spd[2] += scale / 4.0f;


        effSmoke(s->pos, s->spd, scale, life, ptcl, 0x200, 0x20);
    }

    ccSys->spadAdrs = (upointer)s;
}

void ccEnemyEffDustRing(float* lpos, float scale, float radius, int div, int life, int ptcl)
{
    class S {
    public:
        sceVu0FVECTOR pos;
        sceVu0FVECTOR spd;
        sceVu0FMATRIX mat;
    };
    S* s;
    float lrad;
    int i;


    if (div < 4) {

        ccEnemyEffDust(lpos, div, scale, life, ptcl);
        return;
    }


    s = (S*)ccSpadAlloc(sizeof(S));


    lrad = ccRandF(3.1415927f);

    for (i = 0; i < div; i++) {

        sceVu0UnitMatrix(s->mat);
        sceVu0RotMatrixZ(s->mat, s->mat, lrad);


        ZERO_VECTOR(s->pos);
        s->pos[0] = radius;
        sceVu0ApplyMatrix(s->pos, s->mat, s->pos);
        s->pos[0] += lpos[0];
        s->pos[1] += lpos[1];
        s->pos[2] += lpos[2];
        s->pos[3] = 1.0f;


        ZERO_VECTOR(s->spd);
        s->spd[0] = scale;
        sceVu0ApplyMatrix(s->spd, s->mat, s->spd);

        s->spd[2] += scale / 4.0f;


        effSmoke(s->pos, s->spd, scale, life, ptcl, 0x200, 0x20);

        lrad += 6.2831855f / div;
        if (lrad > 3.1415927f) {
            lrad -= 6.2831855f;
        }
    }

    ccSys->spadAdrs = (upointer)s;
}

void ccEnemyEffDustRing(ccChar* chr, float* opos, float scale, float radius, int div, int life, int ptcl)
{
    class S {
    public:
        sceVu0FVECTOR pos;
        sceVu0FVECTOR vec;
        sceVu0FMATRIX mat;
    };
    S* s;


    s = (S*)ccSpadAlloc(sizeof(S));


    sceVu0CopyVector(s->vec, chr->dirc);
    sceVu0UnitMatrix(s->mat);
    sceVu0RotMatrix(s->mat, s->mat, s->vec);

    sceVu0CopyVector(s->vec, opos);
    sceVu0ApplyMatrix(s->vec, s->mat, s->vec);

    sceVu0CopyVector(s->pos, chr->pos);
    ccTransPosFW2LW(s->pos, s->pos);
    sceVu0AddVector(s->pos, s->pos, s->vec);
    s->pos[3] = 1.0f;


    ccEnemyEffDustRing(s->pos, scale, radius, div, life, ptcl);



    ccSys->spadAdrs = (upointer)s;
}

ccEnemyDustCtrl::ccEnemyDustCtrl(int dn, ccEnemyDustInfo* di, ccEntryObj* op)
{
    ccEnemyDust* lds;
    ccEnemyDust* pre;
    int i;
    dsNum = 0;
    dsTop = 0;
    for (i = 0; i < dn; i++) {
        lds = new ccEnemyDust(di, op);
        if (lds) {
            if (i == 0) {
                dsTop = lds;
            }
            else {
                pre->next = lds;
            }
            pre = lds;
            di++;
            dsNum++;
        }
    }
}

ccEnemyDustCtrl::~ccEnemyDustCtrl()
{
    ccEnemyDust* lds;
    ccEnemyDust* ldsn;
    int i;
    for (i = 0, lds = dsTop; i < dsNum; i++) {
        if (lds) {
            ldsn = lds->next;
            delete lds;
            lds = ldsn;
        }
    }
}

void ccEnemyDustCtrl::ctrl(ccEntryObj* lobj, int note)
{
    class S {
    public:
        sceVu0FVECTOR pos;
        sceVu0FVECTOR vec;
        sceVu0FMATRIX mat;
    };
    ccEnemy* ene;
    ccEnemyDust* ldp;
    ccEnemyDustInfo* info;
    int i;
    short fn;
    short ft;
    S* s;
    ene = (ccEnemy*)lobj;
    if (ene->dispSW && (note || PC_IsFixedTick())) {
        for (i = 0, ldp = dsTop; i < dsNum; i++) {
            if (ldp) {

                info = ldp->info;















                if (info->anmNum == 2 || info->anmNum == 3) {
                    if (ene->anmNum != 2 && ene->anmNum != 3) {
                        goto next;
                    }
                }
                else if (ene->anmNum != info->anmNum) {
                    goto next;
                }







                ft = ene->frameNum;

                if (ft < info->frame0 || ft > info->frame1) {
                    goto next;
                }
                if (info->blank == 0) {

                    if (note == 0) {
                        goto next;
                    }
                }

                else if (info->frame0 != info->frame1) {




                    fn = info->frame0 + (ft - info->frame0) / info->blank * info->blank;


                    if (fn == ldp->frameNum) {
                        goto next;
                    }
                    ldp->frameNum = fn;
                }











                s = (S*)ccSpadAlloc(sizeof(S));


                sceVu0CopyVector(s->vec, ene->dirc);
                sceVu0UnitMatrix(s->mat);
                sceVu0RotMatrix(s->mat, s->mat, s->vec);

                sceVu0CopyVector(s->vec, info->opos);
                sceVu0ApplyMatrix(s->vec, s->mat, s->vec);

                sceVu0CopyVector(s->pos, ene->pos);
                ccTransPosFW2LW(s->pos, s->pos);
                sceVu0AddVector(s->pos, s->pos, s->vec);
                s->pos[3] = 1.0f;


                ccEnemyEffDustRing(s->pos, info->scale, info->radius, info->div, info->life, ene->eneSmoke);




                ccSys->spadAdrs = (upointer)s;
            next:



                ldp = ldp->next;
            }
        }
    }
}

void ccPiLimit(float* rot)
{
    if (*rot > 3.1415927f) {
        *rot -= 6.2831855f;
    }
    if (*rot < -3.1415927f) {
        *rot += 6.2831855f;
    }
}

float ccPiLimit(float rot)
{
    if (rot > 3.1415927f) {
        rot -= 6.2831855f;
    }
    if (rot < -3.1415927f) {
        rot += 6.2831855f;
    }

    return rot;
}

void lwmat2lmat(sceVu0FVECTOR* lmat, int type)
{
    sceVu0FVECTOR ltrans;
    sceVu0FVECTOR lrot;
    sceVu0FMATRIX umat;







    sceVu0CopyVector(ltrans, lmat[3]);



    switch (type) {





    case 0:
        lrot[0] = 1.5707964f;
        lrot[1] = 1.5707964f;
        lrot[2] = 0.0f;
        lrot[3] = 1.0f;

        sceVu0UnitMatrix(umat);
        sceVu0RotMatrix(umat, umat, lrot);
        sceVu0MulMatrix(lmat, lmat, umat);
        break;
    case 1:
        break;
    }
}

void ccSetMat2Rot(sceVu0FVECTOR* mat, float* rot)
{
    struct S {
        sceVu0FMATRIX m;
        sceVu0FVECTOR t;
        float xd, yd;
        float zd;
    };
    S* s;

    s = (S*)ccSpadAlloc(sizeof(S));

    sceVu0CopyMatrix(s->m, mat);






    ZeroVector(s->t);
    s->t[1] = 1.0f;
    s->t[2] = 1.0f;
    sceVu0ApplyMatrix(s->t, s->m, s->t);
    s->xd = atan2f(s->t[2], s->t[1]);

    sceVu0RotMatrixX(s->m, s->m, -s->xd);




    ZeroVector(s->t);
    s->t[0] = 1.0f;
    sceVu0ApplyMatrix(s->t, s->m, s->t);
    s->yd = -atan2f(s->t[2], s->t[0]);

    sceVu0RotMatrixY(s->m, s->m, -s->yd);



    ZeroVector(s->t);
    s->t[0] = 1.0f;
    sceVu0ApplyMatrix(s->t, s->m, s->t);
    s->zd = atan2f(s->t[1], s->t[0]);

    sceVu0RotMatrixZ(s->m, s->m, -s->zd);



    rot[0] = s->xd;
    rot[1] = s->yd;
    rot[2] = s->zd;
    rot[3] = 0.0f;


    ccSys->spadAdrs = (upointer)s;
}

static void mov2rot(float* mov, float* rot, float*)
{
    sceVu0FMATRIX lmat;
    sceVu0FVECTOR lvec;
    sceVu0FVECTOR lrot;
    float xx0;
    float yy0;
    float zz0;
    float xx1;
    float yy1;
    float zz1;
    float xx;
    float yy;
    float zz;
    float xd;
    float yd;
    float zd;






    xx0 = mov[0];
    yy0 = mov[1];
    zz0 = mov[2];
    ZERO_VECTOR(lrot);

    lrot[2] = 1.5707964f;
    sceVu0UnitMatrix(lmat);
    sceVu0RotMatrix(lmat, lmat, lrot);

    lvec[0] = mov[0];
    lvec[1] = mov[1];
    lvec[2] = mov[2];
    lvec[3] = 0.0f;
    sceVu0ApplyMatrix(lvec, lmat, lvec);

    xx = lvec[0];
    yy = lvec[1];
    zz = lvec[2];













    xd = 0.0f;







    yd = atan2f(xx, zz) - 1.5707964f;
    ccPiLimit(&yd);

    *(u_long128*)lrot = 0;
    lrot[1] = -yd;
    sceVu0UnitMatrix(lmat);
    sceVu0RotMatrix(lmat, lmat, lrot);


    lvec[0] = xx;
    lvec[1] = yy;
    lvec[2] = zz;
    lvec[3] = 0.0f;
    sceVu0ApplyMatrix(lvec, lmat, lvec);
    xx = lvec[0];
    yy = lvec[1];
    zz = lvec[2];




    zd = atan2f(yy, xx);

    *(u_long128*)lrot = 0;
    lrot[2] = -zd;
    sceVu0UnitMatrix(lmat);
    sceVu0RotMatrix(lmat, lmat, lrot);

    lvec[0] = xx;
    lvec[1] = yy;
    lvec[2] = zz;
    lvec[3] = 0.0f;
    sceVu0ApplyMatrix(lvec, lmat, lvec);
    xx1 = lvec[0];
    yy1 = lvec[1];
    zz1 = lvec[2];


















    lrot[0] = yd;
    lrot[1] = -xd;
    lrot[2] = zd - 1.5707964f;
    ccPiLimit(&lrot[2]);

    xd = lrot[0];
    yd = lrot[1];
    zd = lrot[2];


































































































































    rot[0] = xd;
    rot[1] = yd;
    rot[2] = zd;
    rot[3] = 0.0f;
}

inline void ccSetBreathAxis(float (*lmat)[4], int axis)
{
    float tpos[4];
    float rot[4];
    float mat[4][4];

    sceVu0CopyVector(tpos, lmat[3]);
    switch (axis) {
    case 0:
        rot[0] = 1.5707964f;
        rot[1] = 1.5707964f;
        rot[2] = 0.0f;
        rot[3] = 1.0f;
        sceVu0UnitMatrix(mat);
        sceVu0RotMatrix(mat, mat, rot);
        sceVu0MulMatrix(lmat, lmat, mat);
        break;
    case 1:
        break;
    }
}

void ccEnemyBrPart::init(sceVu0FVECTOR* lmat, ccEnemyBrParam* pa)
{
    sceVu0FVECTOR lpos;


    status = 1;
    actNum = 1;
    actCnt = 0;
    landFlag = 0;
    wallFlag = 0;
    effAnmPat = 0;


    bparam = pa;


    life = pa->life;
    velocity[0] = pa->param0[0];
    velocity[1] = pa->param0[1];
    velocity[2] = pa->param0[2];
    velocity[3] = 0.0f;
    eff->scaleX = eff->scaleY = pa->param0[3];







    transparency = 0.0f;
    eff->transparency = transparency;

    eff->rotate = 0.0f;



    ZERO_VECTOR(lpos);
    sceVu0CopyVector(lpos, lmat[3]);

    sceVu0CopyVector(eff->pos, lpos);


    ccSetBreathAxis(lmat, binfo->axis);


    lmat[3][2] = 0.0f;
    lmat[3][1] = 0.0f;
    lmat[3][0] = 0.0f;


    ccSetMat2Rot(lmat, mdirc);
}

void ccEnemyBrPart::anim()
{


    switch (actNum) {



    case 1:
        effAnmPat++;
        effAnmPat++;
        effAnmPat++;
        effAnmPat++;

        if (effAnmPat > 15) {
            effAnmPat = 0;
        }

        eff->scaleX += bparam->param1[3];
        eff->scaleY += bparam->param1[3];










        ccSetDist(&transparency, 1.0f, 0.36f);
        eff->transparency = transparency;

        break;



    case 2:
        effAnmPat++;


        if (effAnmPat > 31) {
            effAnmPat = 31;
        }

        eff->scaleX += bparam->param2[3];
        eff->scaleY += bparam->param2[3];





        ccSetDist(&transparency, -0.5f, 0.02f);
        if (transparency < 0.01f) {
            transparency = 0.0f;
        }
        eff->transparency = transparency;
        break;
    }
}

void ccEnemyBrPart::move()
{
    class S {
    public:
        sceVu0FMATRIX m;
        sceVu0FVECTOR t;
        sceVu0FVECTOR pos;
    };
    float hrw, hrf;
    S* s;
    float lrad, lrate;
    sceVu0FVECTOR lpp;



    s = (S*)ccSpadAlloc(sizeof(S));



    switch (actNum) {
    case 1:





        if (actCnt == 0) {
            lrad = 1.5707964f * rate;

            lrad -= 0.7853982f;
            ccPiLimit(&lrad);
            lrate = cosf(lrad);

            velocity[0] *= lrate;
        }










        velocity[0] += velocity[0] * bparam->param1[0];
        velocity[1] += velocity[1] * bparam->param1[1];
        velocity[2] += velocity[2] * bparam->param1[2];
        break;
    case 2:


        velocity[0] += bparam->param2[0] * (unsigned int)actCnt;
        velocity[1] += bparam->param2[1] * (unsigned int)actCnt;
        velocity[2] += bparam->param2[2] * (unsigned int)actCnt;
        break;
    }



    if (velocity[0] < 0.0f) {
        velocity[0] = 0.0f;
    }
    sceVu0UnitMatrix(s->m);
    sceVu0RotMatrix(s->m, s->m, mdirc);

    sceVu0CopyVector(s->t, velocity);
    sceVu0ApplyMatrix(s->t, s->m, s->t);

    sceVu0AddVector(s->pos, eff->pos, s->t);



    actCnt++;



    if (!wallFlag) {



        hrw = ccHitCheckLM2(eff->pos, s->pos, 0x40000000);
        if (hrw == -1.0f) {
            wallFlag = 0;
        }
        else {
            wallFlag = 1;


            if (actNum == 1) {
                actNum = 2;
                actCnt = 0;
            }

            velocity[0] = 0.0f;
        }
    }













    hrf = ccLandHitCheck(s->pos, 0x20000002);



    if (hrf != s->pos[2]) {

        hrf += 15.0f * eff->scaleY;
    }


    if (s->pos[2] < hrf) {
        landFlag = 1;

        if (actNum == 1) {
            actNum = 2;
            actCnt = 0;
        }
    }


    if (landFlag) {

        s->pos[2] = hrf;
    }






    if (landFlag || wallFlag) {


        if (actCnt < 7 && (actCnt & 1)) {
            explode();
        }
    }







    sceVu0SubVector(s->t, s->pos, eff->pos);



    mov2rot(s->t, mdirc, mdirc);











    sceVu0CopyVector(eff->pos, s->pos);


    ccSys->spadAdrs = (upointer)s;








    ccTransPosW2P(lpp, eff->pos);
    ccTransPosP2W(eff->pos, lpp);
}

void ccEnemyBrPart::explode()
{
    class S {
    public:
        sceVu0FMATRIX m;
        sceVu0FVECTOR t;
        sceVu0FVECTOR pos;
        sceVu0FVECTOR spd;
    };
    S* s = (S*)ccSpadAlloc(sizeof(S));





    sceVu0CopyVector(s->pos, eff->pos);

    s->pos[0] += ccRandF(50.0f);
    s->pos[1] += ccRandF(50.0f);
    s->pos[2] += ccRandF(50.0f);




    sceVu0UnitMatrix(s->m);
    sceVu0RotMatrix(s->m, s->m, mdirc);
    sceVu0CopyVector(s->t, velocity);
    sceVu0ApplyMatrix(s->spd, s->m, s->t);


    s->spd[0] *= 0.5f;
    s->spd[1] *= 0.5f;
    s->spd[2] *= 0.5f;







    float lrad = 1.5707964f * rate;

    lrad -= 0.7853982f;
    ccPiLimit(&lrad);
    float lrate = cosf(lrad);

    effSmoke(s->pos, s->spd, eff->scaleX * lrate, 8, binfo->effType, 0x200, 0x20);



    ccSys->spadAdrs = (upointer)s;
}

ccEnemyBreath::ccEnemyBreath()
{
}

ccEnemyBreath::~ccEnemyBreath()
{
    ccEnemyBrPart* bp;
    ccEnemyBrPart* bp1;
    int i;

    for (i = 0, bp = bpart; i < 64; i++) {

        bp1 = bp->next;


        delete bp->eff;
        delete bp;

        bp = bp1;
    }
}

static inline void BindEffectClut(ccEff* effect, ccStream* stream, const char* name)
{
    effect->tex.clutChunk = static_cast<ccClutChunk*>(stream->GetChunkAdrsF(name, 0));
}

void ccEnemyBreath::initBreath(ccEnemyBrInfo* bi)
{
    ccEnemyBrPart* bp0;
    ccEnemyBrPart* bp;
    int i;
    breathNum = 0;


    binfo = bi;
    objMouth = bi->objp;


    for (i = 0; i < 64; i++) {


        bp = new ccEnemyBrPart;



        if (i == 0) {
            bpart = bp;
            bp0 = bp;
        }







        bp->status = 0;
        bp->binfo = bi;


        bp->eff = new ccEff((ccEffChunk*)bi->ccsc->GetChunkAdrsF(bi->effName, 0), 0);



        if (*bi->cltName) {
            BindEffectClut(bp->eff, bi->ccsc, bi->cltName);
        }



        bp0->next = bp;
        bp0 = bp;
    }
}

void ccEnemyBreath::ctrlBreath()
{
    ccEnemyBrPart* bp;
    int i;

    for (i = 0, bp = bpart; i < 64; i++) {
        if (bp->status) {
            if (PC_IsFixedTick()) {
                PcFixedDtScope fixed;
                bp->move();
                bp->anim();
            }

            worldman->SetActiveLayer(3);
            bp->eff->Draw(bp->effAnmPat);
            worldman->SetActiveLayer(0);
            if (PC_IsFixedTick() && bp->decLife()) {
                breathNum--;
            }
        }
        bp = bp->next;
    }
}

void ccEnemyBreath::entryPart(ccEnemyBrParam* pa)
{
    static float lrate;
    static float lnum;
    ccEnemyBrPart* bp;
    int i;

    for (i = 0, bp = bpart; i < 64; i++) {
        if (bp->status == 0) {
            bp->init(objMouth->lwMatrix, pa);
            lnum = (pa->end - pa->start) / (pa->inter + 1);
            lrate = breathNum;
            lrate /= lnum;
            bp->rate = lrate;
            breathNum++;
            break;
        }

        bp = bp->next;
    }
}

void ccEnemyBreath::setBreath(ccEnemyBrParam* pa, ccEntryObj* en)
{
    ccEnemy* len;



    len = (ccEnemy*)en;
    if (PC_IsFixedTick() && len->dispSW && len->transparency >= 0.05f && len->actCnt >= pa->start && len->actCnt <= pa->end && !(len->actCnt & pa->inter)) {
        entryPart(pa);
    }
}

ccGimBoxRad::ccGimBoxRad(ccPrimRadInfo* info, ccChar* user)
    : ccPrimRadiate(info, user)
{
}

static ccPrimRadInfo boxRadInfo[1] = { { 4, 16 } };

ccPrimRadiate* entryBoxRadiate(ccChar* user)
{

    ccPrimRadiate* pp;

    pp = new ccGimBoxRad(boxRadInfo, user);
    return pp;
}

void ccGimBoxRad::ctrl()
{
    unsigned int hsv;
    unsigned int col0;
    unsigned int col1;
    switch (actNum) {
    case 0:









        sceVu0CopyVector(pos, user->pos);



        rot[1] = -1.5707964f;









        hsv = 0x802AFFFF;

        col0 = ccFractionalHsv(hsv, 1.0f, 0.4f);
        col1 = ccFractionalHsv(hsv, 0.0f, 0.0f);
        setColorRadiate(col0, col1);



        center = 0.0f;
        bank = 0.0f;

        length = 80.0f;
        width = 60.0f;


        fzoom = 4.0f;


        dpLength = 0.1f;
        dpBank = 0.1f;



        actNum++;
        actCnt = 0;

        param[0] = 0.0f;
        param[1] = 0.0f;
        param[2] = pos[2];
    case 1:
        rot[0] += 0.18f * PC_DtScale();
        ccPiLimit(&rot[0]);





        alpha = 0.5f * sinf(param[0]);


        lgt->intensity = 3.0f * sinf(param[0]);

        setLight(pos);








        bank = 1.5707964f * sinf(param[1]);

        pos[2] = param[2] - 10.0f + 60.0f * cosf(param[1]);




        length = 30.0f + 60.0f * sinf(param[0]);
        width = 30.0f + 30.0f * sinf(param[0]);
        fzoom = 1.0f + 2.0f * sinf(param[0]);
        dpLength = 0.2f * sinf(param[0]);
        dpBank = 0.1f * sinf(param[0]);
        param[0] += 0.062831856f * PC_DtScale();
        param[1] += 0.031415928f * PC_DtScale();
        if (PC_IsFixedTick() && actCnt++ > 50) {
            actNum++;
            actCnt = 0;
        }
        break;
    case 2:



        radFlag = 0;

        delLight();
        break;
    }
}

void ccEnemyWeaponRad::ctrl()
{
    unsigned int hsv;
    unsigned int col0;
    unsigned int col1;
    switch (actNum) {
    case 0:









        hsv = attrHsvTable[attr] | 0x80000000;







        col0 = ccFractionalHsv(hsv, 1.0f, 0.7f);
        col1 = ccFractionalHsv(hsv, 0.0f, 0.0f);

        setColorRadiate(col0, col1);



        length = 0.0f;
        fzoom = 0.0f;


        width = 6.2831855f / pnum;



        param[0] = 0.0f;
        param[1] = 0.0f;

        actCnt = 0;
        actNum++;
    case 1:
        rot[0] += 0.24f * PC_DtScale();
        ccPiLimit(&rot[0]);





        alpha = sinf(param[0]);


        if (lgt) {


            lgt->intensity = 1.5f * sinf(param[0]);

            setLight(pos);
        }



        length = 40.0f * sinf(param[0]);
        width = 20.0f * sinf(param[0]);
        fzoom = 10.0f * sinf(param[0]);
        param[0] += (3.1415927f / life) * PC_DtScale();
        if (PC_IsFixedTick() && actCnt++ > life) {
            actNum++;
            actCnt = 0;
        }
        break;
    case 2:



        radFlag = 0;


        delLight();
        break;
    }
}

static ccPrimRadInfo wpRadInfo[1] = { { 5, 8 } };

ccEnemyWeapon::ccEnemyWeapon(ccEnemyWpInfo* wi, ccEntryObj* op)
{



    cell = 0;
    info = 0;
    user = 0;
    dmyp = 0;
    objp = 0;
    head = tail = 0;
    wpRadiate = 0;


    next = 0;



    info = wi;
    user = op;



    if (wi->life < 2) {

        cellNum = 1;
    }
    else {
        cellNum = wi->life * (wi->inpNum + 1);
    }

    cell = new ccEnemyCell[cellNum];


    edgeNum = wi->edgeNum;
    type = wi->type;


    setEdgeRate();

    init(0);



    if (*wi->dmyName) {
        dmyp = (ccDummyPosRotChunk*)op->ccsc->GetChunkAdrsF(wi->dmyName, 1);
    }



    if (ccCheckNameExtObject(wi->objName)) {


        objp = (ccObj*)op->anm->GetSubstAdrsF(wi->objName, false);
        extObjFlag = 1;
    }
    else {
        objp = (ccObj*)op->clump->GetObjAdrsF(wi->objName, 0, 0);
        extObjFlag = 0;
    }



    flashFlag = 0;
    flashType = 0;
    flashLife = 0;

    wpRadiate = new ccEnemyWeaponRad(wpRadInfo, 0);
}

ccEnemyWeapon::~ccEnemyWeapon()
{

    info = 0;
    user = 0;
    dmyp = 0;
    objp = 0;
    head = tail = 0;


    if (cell) {
        delete[] cell;
        cell = 0;
    }


    if (wpRadiate) {

        delete (ccEnemyWeaponRad*)wpRadiate;
        wpRadiate = 0;
    }
}

void ccEnemyWeapon::init(int stype)
{
    ccEnemyCell* lc;
    int i;
    attr = stype;


    flashFlag = 0;
    flashType = 0;
    flashLife = 0;






    for (i = 0; i < cellNum; i++) {
        lc = &cell[i];
        initCell(lc);
    }


    cellActive = 0;

    head = tail = 0;
}

// Edge position along the blade's longest axis, 0 to 1
void ccEnemyWeapon::setEdgeRate()
{
    sceVu0FVECTOR lv0;
    sceVu0FVECTOR lv1;
    float xl;
    float yl;
    float zl;
    float wl;
    int i;
    int ax;
    for (i = 0; i < 4; i++) {
        edgeRate[i] = 1.0f;
    }



    sceVu0CopyVector(lv0, info->pos[0]);
    sceVu0CopyVector(lv1, info->pos[edgeNum - 1]);

    xl = fabs(lv1[0] - lv0[0]);
    yl = fabs(lv1[1] - lv0[1]);
    zl = fabs(lv1[2] - lv0[2]);



    if (xl >= yl && xl >= zl) {
        wl = xl;
        ax = 0;
    }
    else if (yl >= xl && yl >= zl) {
        wl = yl;
        ax = 1;
    }
    else if (zl >= xl && zl >= yl) {
        wl = zl;
        ax = 2;
    }
    else {
        for (i = 0; i < edgeNum; i++) {
            edgeRate[i] = 1.0f / edgeNum * i;
        }
        return;
    }


    for (i = 0; i < edgeNum; i++) {
        sceVu0CopyVector(lv1, info->pos[i]);

        edgeRate[i] = fabs(lv1[ax] - lv0[ax]) / wl;
    }
}

void ccEnemyWeapon::initCell(ccEnemyCell* lc)
{

    lc->life = 0;
    lc->alpha = 1.0f;
    lc->insert = 0;



    initCellColorHSV(lc);


    lc->pre = lc->next = 0;
}

void ccEnemyWeapon::initCellColorHSV(ccEnemyCell* lc)
{
    ccPrimVert* lv;
    unsigned int hsv;
    int i;
    float per0;
    float per1;
    float rate;

    hsv = attrHsvTable[attr] | 0x80000000;


    for (i = 0; i < edgeNum; i++) {
        lv = &lc->vert[i];


        lv->calcFlag = 0;

        if (type & 1) {



            lv->color = attrRgbTable[attr];
        }
        else if (type & 2) {








            rate = edgeRate[i];
            per0 = rate;









            per1 = 0.7f * rate;

            lv->color = ccFractionalHsv(hsv, per0, per1);
        }
    }
}

ccEnemyCell* ccEnemyWeapon::getNewCell()
{
    ccEnemyCell* lc;
    int i;


    for (i = 0; i < cellNum; i++) {
        lc = &cell[i];
        if (!lc->life) {
            break;
        }
        lc = 0;
    }
    if (lc) {

        cellActive++;
    }

    else if (tail) {

        lc = tail;

        lc->pre->next = 0;

        tail = lc->pre;
    }


    initCell(lc);

    return lc;
}

inline ccEnemyCell* ccEnemyWeapon::insertCell(ccEnemyCell* lpre, ccEnemyCell* lnext, float t)
{
    ccEnemyCell* icp;
    float life;

    icp = getNewCell();
    lpre->next = icp;
    icp->pre = lpre;
    icp->next = lnext;
    lnext->pre = icp;
    life = lpre->life - t * (lpre->life - lnext->life);
    if (life < 1.0f) {
        life = 1.0f;
    }

    icp->life = life;
    icp->insert = 1;
    return icp;
}

// Spline samples between the 2nd and 3rd newest cells
void ccEnemyWeapon::interpolateCell()
{
    ccEnemyCell* lcp;
    ccEnemyCell* lc[4];
    int i;
    int j;
    ccEnemyCell* icp;
    ccEnemyCell* lpre;
    ccEnemyCell* lnext;
    ccPrimVert* lvp;
    float rate;
    int inum;












    lcp = head;
    for (i = 0; i < 4; i++) {
        lc[3 - i] = lcp;
        lcp = lcp->next;
    }






































































    inum = info->inpNum + 1;


    lpre = lc[2];
    lnext = lc[1];

    rate = 1.0f / inum;

    for (i = 1; i < inum; i++) {

        icp = insertCell(lpre, lnext, rate * i);

        for (j = 0; j < edgeNum; j++) {
            float* position[4];
            position[0] = lc[0]->vert[j].pos;
            position[1] = lc[1]->vert[j].pos;
            position[2] = lc[2]->vert[j].pos;
            position[3] = lc[3]->vert[j].pos;




            ccTransPosFW2LW(position[0], position[0]);
            ccTransPosFW2LW(position[1], position[1]);
            ccTransPosFW2LW(position[2], position[2]);
            ccTransPosFW2LW(position[3], position[3]);


            lvp = &icp->vert[j];

            if (type & 0x20) {


                eneSplineB(lvp->pos, position[3], position[2], position[1], position[0], rate * i);
            }
            else {
                eneSplineH(lvp->pos, position[3], position[2], position[1], position[0], rate * i, info->inpAlpha);
            }
        }

        lpre = icp;
    }
}

inline unsigned int ccAlphaUp(unsigned int col)
{
    int r;
    int g;
    int b;
    int a;
    float af;

    r = col & 0xFF;
    g = (col >> 8) & 0xFF;
    b = (col >> 16) & 0xFF;
    a = (col >> 24) & 0xFF;
    af = a;
    af *= 1.1f;
    a = af;
    if (a < 0) {
        a = 0;
    }

    if (a > 255) {
        a = 255;
    }

    return (a << 24) | (b << 16) | (g << 8) | r;
}

void ccEnemyWeapon::makePacketCell(ccPrimVert* lv0, int k)
{
    class S {
    public:
        cczQW v1;
        cczQW v2;
        cczQW c1;
        cczQW c2;
        sceVu0FVECTOR tp;
    };
    S* s;
    ccPrimVert* lv1;
    ccPrimVert* lv2;
    unsigned int kick;
    kick = 0; // UNUSED: for DWARF
    lv1 = 0; // UNUSED: for DWARF
    s = (S*)ccSpadAlloc(sizeof(S));



    lv2 = lv0 + 1;






    if (lv0->calcFlag) {
        sceVu0CopyVector(s->v1.fv, (float*)lv0->pos2);
    }
    else {



        ccTransPosFW2LW(lv0->pos, lv0->pos);
        sceVu0CopyVector(s->tp, lv0->pos);





        sceVu0RotTransPers(s->v1.i32, ccLayer::active->view->world_screen, s->tp, 0);

        sceVu0CopyVector((float*)lv0->pos2, s->v1.fv);

        lv0->calcFlag = 1;
    }

    s->c1.ul128 = ccRgbaq(lv0->color);



    if (lv2->calcFlag) {
        sceVu0CopyVector(s->v2.fv, (float*)lv2->pos2);
    }
    else {

        ccTransPosFW2LW(lv2->pos, lv2->pos);
        sceVu0CopyVector(s->tp, lv2->pos);

        sceVu0RotTransPers(s->v2.i32, ccLayer::active->view->world_screen, s->tp, 0);
        sceVu0CopyVector((float*)lv2->pos2, s->v2.fv);
        lv2->calcFlag = 1;
    }

    s->c2.ul128 = ccRgbaq(lv2->color);



    if (type & 4) {
        packet.makePacket(s->v1, s->c1, s->v2, s->c2, k);
    }


    if (type & 8) {


        s->c1.ul128 = ccRgbaq(ccAlphaUp(lv0->color));

        s->c2.ul128 = ccRgbaq(ccAlphaUp(lv2->color));



        packetL.makePacket(s->v1, s->c1, s->v2, s->c2, k);
    }


    ccSys->spadAdrs = (upointer)s;
}

// World matrix from objp and dmyp
inline void ccEnemyWeapon::getMatrix(float (*mat)[4])
{
    float wmat[4][4];
    float rmat[4][4];
    float wpos[4];

    if (objp) {
        sceVu0CopyMatrix(wmat, objp->lwMatrix);
    }
    else {
        sceVu0UnitMatrix(wmat);
    }

    if (dmyp) {
        sceVu0CopyVector(wpos, dmyp->pos);
        sceVu0ApplyMatrix(wpos, wmat, wpos);
        sceVu0UnitMatrix(rmat);
        sceVu0RotMatrix(rmat, rmat, dmyp->rot);
        sceVu0MulMatrix(wmat, wmat, rmat);
        sceVu0CopyVector(wmat[3], wpos);
    }

    sceVu0CopyMatrix(mat, wmat);
}

inline void ccPrimRadiate::start(float* p, int a, int l, float sc)
{
    init();
    sceVu0CopyVector(pos, p);
    attr = a;
    life = l;
    scale = sc;
    radFlag = 1;
}

void ccEnemyWeapon::setCell()
{
    ccEnemyCell* lc;
    ccPrimVert* lv;
    sceVu0FVECTOR lpos;
    sceVu0FMATRIX lmat;
    int i;
    ccPrimVert* lv0;
    ccPrimVert* lv1;






    lc = getNewCell();




    if (!tail) {

        tail = lc;
    }

    if (head) {
        head->pre = lc;
    }

    lc->pre = 0;
    lc->next = head;
    head = lc;



    lc->life = info->life;
    lc->alpha = 1.0f;


    getMatrix(lmat);



    for (i = 0; i < edgeNum; i++) {

        sceVu0CopyVector(lpos, info->pos[i]);
        sceVu0ApplyMatrix(lpos, lmat, lpos);

        lv = &lc->vert[i];
        sceVu0CopyVector(lv->pos, lpos);
    }







    if ((type & 0x20) || (type & 0x40)) {

        if (cellActive > 3) {
            interpolateCell();
        }
    }









    if (type & 0x10) {


        if (edgeNum < 2) {

            lv0 = &lc->vert[edgeNum - 1];
            sceVu0CopyVector(lpos, lv0->pos);
        }
        else {
            lv0 = &lc->vert[edgeNum - 1];
            lv1 = &lc->vert[edgeNum - 2];

            sceVu0AddVector(lpos, lv0->pos, lv1->pos);
            sceVu0ScaleVector(lpos, lpos, 0.5f);
            lpos[3] = 1.0f;
        }


        if (flashFlag) {


            if (wpRadiate) {

                wpRadiate->start(lpos, attr, flashLife, info->scale);
            }



            flashFlag = 0;
        }
    }
}

void ccEnemyWeapon::ctrlCell()
{
    ccEnemyCell* lc;
    int i;
    int j;
    int ac;
    ccPrimVert* lv;
    unsigned int ai;
    float af;






    if (extObjFlag) {

        if (user && info) {
            objp = (ccObj*)user->anm->GetSubstAdrsF(info->objName, false);
        }
    }







    ac = cellActive;
    lc = head;
    for (i = 0; i < ac; i++) {











        lc->alpha -= 0.4f / (unsigned int)info->life;

        if (lc->alpha < 0.0f) {
            lc->alpha = 0.0f;
        }









        for (j = 0; j < edgeNum; j++) {
            lv = &lc->vert[j];

            ai = lv->color >> 24;
            af = ai;
            af *= lc->alpha;
            ai = af;
            lv->color &= 0xFFFFFF;
            lv->color |= ai << 24;
        }



        lc->life--;
        if (lc->life <= 0) {
            lc->life = 0;


            cellActive--;



            if (lc->pre == 0) {
                if (lc->next) {
                    lc->next->pre = 0;
                }
                head = lc->next;
            }
            else {
                lc->pre->next = lc->next;
            }

            if (lc->next == 0) {
                if (lc->pre) {
                    lc->pre->next = 0;
                }
                tail = lc->pre;
            }
            else {
                lc->next->pre = lc->pre;
            }
        }



        lc = lc->next;
    }
}

void ccEnemyWeapon::dispCell()
{
    ccEnemyCell* lc;
    ccPrimVert* lv;
    int i;
    int j;
    int pnum;
    ccEnemyCell* c_cell;
    int c_edge;
    int kick;
    lc = 0; // UNUSED: for DWARF
    if (head != tail) {










        pnum = 0;

        for (i = 0; i < cellNum; i++) {
            c_cell = &cell[i];

            if (c_cell->life) {

                for (j = 0; j < edgeNum - 1; j++) {
                    pnum++;
                }
            }

            for (j = 0; j < edgeNum; j++) {
                lv = &c_cell->vert[j];
                lv->calcFlag = 0;
            }
        }



        if (type & 4) {
            if (packet.open(pnum) == false) {
                return;
            }
        }
        if (type & 8) {
            if (packetL.open(pnum) == false) {
                return;
            }
        }





        worldman->SetActiveLayer(6);









        c_edge = 0;
        for (i = 0; i < edgeNum - 1; i++) {

            c_cell = head;
            for (j = 0; j < cellActive; j++) {




                kick = j ? 1 : 0;



                lv = &c_cell->vert[c_edge];
                makePacketCell(lv, kick);











































                c_cell = c_cell->next;
            }
            c_edge++;
        }




        if (type & 8) {
            packetL.sendPacket(1);
        }
        if (type & 4) {
            packet.sendPacket(0);
        }


        worldman->SetActiveLayer(0);
    }
}

void ccEnemyWeapon::ctrlRadiate()
{
    ccEnemyCell llc;
    ccPrimVert* lv;
    sceVu0FVECTOR lpos;
    sceVu0FMATRIX lmat;
    int i;
    ccPrimVert* lv0;
    ccPrimVert* lv1;
    if (wpRadiate) {






















        if (flashType) {

            getMatrix(lmat);


            for (i = 0; i < edgeNum; i++) {

                sceVu0CopyVector(lpos, info->pos[i]);
                sceVu0ApplyMatrix(lpos, lmat, lpos);

                lv = &llc.vert[i];
                sceVu0CopyVector(lv->pos, lpos);
            }

            if (edgeNum < 2) {

                lv0 = &llc.vert[edgeNum - 1];
                sceVu0CopyVector(lpos, lv0->pos);
            }
            else {
                lv0 = &llc.vert[edgeNum - 1];
                lv1 = &llc.vert[edgeNum - 2];

                sceVu0AddVector(lpos, lv0->pos, lv1->pos);
                sceVu0ScaleVector(lpos, lpos, 0.5f);
                lpos[3] = 1.0f;
            }

            sceVu0CopyVector(wpRadiate->pos, lpos);
        }



        wpRadiate->main();
    }
}

bool ccEnemyWeapon::checkWeapon(int lact, int latk)
{
    bool ret = false;

    if (lact == 6) {
        switch (latk) {
        case 0:
            if (type & 0x80) {
                ret = true;
            }
            break;
        case 1:
            if (type & 0x100) {
                ret = true;
            }
            break;
        case 2:
            if (type & 0x200) {
                ret = true;
            }
            break;
        case 3:
            if (type & 0x400) {
                ret = true;
            }
            break;
        case 4:
            if (type & 0x800) {
                ret = true;
            }
            break;
        case 5:
            if (type & 0x1000) {
                ret = true;
            }
            break;
        }
    }
    return ret;
}

ccEnemyWeaponCtrl::ccEnemyWeaponCtrl(int wn, ccEnemyWpInfo* wi, ccEntryObj* op)
{
    ccEnemyWeapon* lwp;
    ccEnemyWeapon* pre;
    int i;

    wpNum = 0;
    wpTop = 0;


    for (i = 0; i < wn; i++) {

        lwp = new ccEnemyWeapon(wi, op);
        if (lwp) {

            if (i == 0) {
                wpTop = lwp;
            }
            else {
                pre->next = lwp;
            }

            pre = lwp;

            wi++;

            wpNum++;
        }
    }
}

ccEnemyWeaponCtrl::~ccEnemyWeaponCtrl()
{
    ccEnemyWeapon* lwp;
    ccEnemyWeapon* lwpn;
    int i;
    for (i = 0, lwp = wpTop; i < wpNum; i++) {
        if (lwp) {
            lwpn = lwp->next;
            delete lwp;
            lwp = lwpn;
        }
    }
}

void ccEnemyWeaponCtrl::ctrl(ccEntryObj* lobj)
{
    ccEnemy* ene;
    ccEnemyWeapon* lwp;
    int i;
    int st;

    ene = (ccEnemy*)lobj;



































    for (i = 0, lwp = wpTop; i < wpNum; i++) {

        if (lwp) {
            if (PC_IsFixedTick()) {
                lwp->ctrlCell();
            }

            if (ene->dispSW) {
                if (PC_IsFixedTick() && lwp->checkWeapon(ene->actNum, ene->atkNum)) {
                    if (!ene->actCnt) {

                        st = ccSkillCheckTypeAttribute(ene->skillParam->type);



                        lwp->init(st);
                    }




                    lwp->setCell();
                }



                lwp->dispCell();
            }




            lwp->ctrlRadiate();

            lwp = lwp->next;
        }
    }
}

void ccEnemyWeaponCtrl::note(ccEntryObj* lobj, ccAnmNote* note)
{
    ccEnemy* ene;
    ccEnemyWeapon* lwp;
    int afw, sw, i;
    sw = 0;



    ene = (ccEnemy*)lobj;




    switch (ene->atkNum) {
    case 0:
    case 1:
    case 4:
    case 5:

        if (note->event == 0x8005) {
            sw = 1;
        }
        break;
    case 2:
    case 3:

        if (note->event == 0x8003) {
            sw = 2;
        }
        break;
    }
    switch (sw) {
    case 1:



        afw = note->param;

        if (afw < 1) {
            afw = 1;
        }
        if (afw > wpNum) {
            afw = wpNum;
        }

        for (i = 0, lwp = wpTop; i < afw - 1; i++) {
            lwp = lwp->next;
        }

        if (lwp) {

            if (lwp->checkWeapon(ene->actNum, ene->atkNum)) {

                lwp->flashFlag = 1;
                lwp->flashType = 0;
                lwp->flashLife = 20;
            }
        }
        break;
    case 2:


        for (i = 0, lwp = wpTop; i < wpNum; i++) {
            if (lwp) {
                if (lwp->checkWeapon(ene->actNum, ene->atkNum)) {

                    lwp->flashFlag = 1;
                    lwp->flashType = 1;
                    lwp->flashLife = 80;
                }
                lwp = lwp->next;
            }
        }
        break;
    }
}

// FAKEMATCH
static void DroppedApply(float* p)
{
    struct S {
        sceVu0FVECTOR pos;
        sceVu0FVECTOR vec;
        sceVu0FMATRIX mat;
    };
    S* s;

    s = (S*)ccSpadAlloc(sizeof(S));
    sceVu0ApplyMatrix(s->vec, s->mat, s->pos);
    sceVu0CopyVector(p, s->vec);
    ccSys->spadAdrs = (upointer)s;
}
