#include "cchalt.h"
#include "math.h"
#include "source/common.h"
#include "source/hit.h"
#include "system/libccs2.h"
#include "system/libhit.h"
#include "system/system.h"

class HIT_LINE {
public:
    /* 0x00 */ unsigned int mask;
    /* 0x04 */ float xmin;
    /* 0x08 */ float ymin;
    /* 0x0C */ float zmin;
    /* 0x10 */ float dummy;
    /* 0x14 */ float xmax;
    /* 0x18 */ float ymax;
    /* 0x1C */ float zmax;
    /* 0x20 */ float dummy2;
    /* 0x30 */ sceVu0FVECTOR sp;
    /* 0x40 */ sceVu0FVECTOR ep;
    /* 0x50 */ sceVu0FVECTOR dv;
}; /* size 0x60 */
#ifndef PC_PORT
typedef char check_size_HIT_LINE[sizeof(HIT_LINE) == 0x60 ? 1 : -1];
#endif

class HIT_SPHERE {
public:
    /* 0x00 */ unsigned int mask;
    /* 0x04 */ float xmin;
    /* 0x08 */ float ymin;
    /* 0x0C */ float zmin;
    /* 0x10 */ float r;
    /* 0x14 */ float xmax;
    /* 0x18 */ float ymax;
    /* 0x1C */ float zmax;
    /* 0x20 */ float r2;
    /* 0x30 */ sceVu0FVECTOR cp;
}; /* size 0x40 */
#ifndef PC_PORT
typedef char check_size_HIT_SPHERE[sizeof(HIT_SPHERE) == 0x40 ? 1 : -1];
#endif

int ccCharHitEntryNum;
ccCharHit* ccCharHitTop;
ccCharHit* ccCharHitTail;
short ccModelHitSerialNumber;
int ccModelHitEntryNum;
ccModelHit* ccModelHitTop;
ccModelHit* ccModelHitTail;
int hitResultNum;
int hitResultPtr;

HIT_RESULT hitResult[32];
HIT_RESULT hitResultNearest;
unsigned int hitResultCharType;
HIT_LINE hitLine;
HIT_SPHERE hitSphere;

static float FloatZeroVector[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
static float FloatZeroPosition[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

class ccSysMenuItemSelect : public ccSysMenuItem {
public:
    /* 0x18 */ unsigned char sel;
    /* 0x19 */ unsigned char selMax;
    /* 0x1C */ char** selName;
    /* 0x20 */ int* value;

    ccSysMenuItemSelect();
    int MenuFunc();
}; /* size 0x24 */

// FAKEMATCH
int ccSysMenuItemSelect::MenuFunc()
{
    if (ccSys->pad[0].push & 0x2000) {
        if (++sel >= selMax) {
            sel = 0;
        }

        *value = sel;
    }

    font->SetColor(status ? 2 : 7);
    font->SetPos(x, y);
    font->MakePacketStr(selName[sel], 0);
    return 0;
}

// FAKEMATCH
static void DroppedTypes(ccDma* d)
{
    d->ul32[0] = 0;
}

static void prepareHitLine(HIT_LINE* line, float* sp, float* ep, unsigned int mask, ccModelHit* mhit);
static void prepareHitSphere(HIT_SPHERE* q, float* cp, float radius, unsigned int mask, ccModelHit* mhit);
static void setNearest();
float collisionLM(HIT_LINE* line, ccModelHit* mhit, int maskType);
float collisionQM(HIT_SPHERE* q, ccModelHit* mhit, int maskType);

void initHitCheck1()
{
    ccCharHitEntryNum = 0;
    ccCharHitTop = 0;
    ccCharHitTail = 0;

    ccModelHitEntryNum = 0;
    ccModelHitTop = 0;
    ccModelHitTail = 0;
}

float collisionLP(float* ls, float* le, float* pv1, float* pv2, float* pv3, float* pn)
{
    sceVu0FVECTOR lv;
    sceVu0FVECTOR rv;
    sceVu0FVECTOR op;
    sceVu0FVECTOR tv;
    float ds;
    float de;
    float pd;













    sceVu0SubVector(lv, le, ls);
    sceVu0Normalize(lv, lv);


    pd = -1.0f * sceVu0InnerProduct(pn, pv1);




    ds = pd + sceVu0InnerProduct(pn, ls);
    de = pd + sceVu0InnerProduct(pn, le);



    if (ds < 0.0f) {
        goto fail;
    }
    if (!(ds < 0.0f || de <= 0.0f)) {
        goto fail;
    }
    de = sceVu0InnerProduct(pn, lv);


    if (0.0f == de) {
        goto fail;
    }




    sceVu0SubVector(tv, pv2, pv1);


    sceVu0OuterProduct(op, tv, lv);


    sceVu0SubVector(rv, ls, pv1);
    sceVu0Normalize(rv, rv);



    if (sceVu0InnerProduct(op, rv) < -0.001f) {
        goto fail;
    }


    sceVu0SubVector(tv, pv3, pv2);


    sceVu0OuterProduct(op, tv, lv);


    sceVu0SubVector(rv, ls, pv2);
    sceVu0Normalize(rv, rv);



    if (sceVu0InnerProduct(op, rv) < -0.001f) {
        goto fail;
    }


    sceVu0SubVector(tv, pv1, pv3);


    sceVu0OuterProduct(op, tv, lv);


    sceVu0SubVector(rv, ls, pv3);
    sceVu0Normalize(rv, rv);



    if (sceVu0InnerProduct(op, rv) < -0.001f) {
        goto fail;
    }

    sceVu0ScaleVector(tv, lv, -1.0f * ds);
    sceVu0DivVector(tv, tv, de);
    de = sqrtf(sceVu0InnerProduct(tv, tv));


    sceVu0AddVector(le, ls, tv);
    le[3] = 1.0f;










    return de;
fail:










    return -1.0f;
}

ccCharHit::ccCharHit()
{






    hitSW = 0;
    mask = -1;
    mask2 = -1;
    type = 0;
    next = 0;
    radius = 1.0f;
    height = 0.0f;
    sceVu0CopyVector(pos, FloatZeroPosition);
    sceVu0CopyVector(offset, FloatZeroVector);
}

ccCharHit::~ccCharHit()
{


    if (hitSW) {
        HitDisable();
    }
}

void ccCharHit::HitEnable()
{
    if (!hitSW) {
        hitSW = 1;
        next = 0;

        if (!ccCharHitTop) {
            ccCharHitTop = this;
        }
        if (ccCharHitTail) {
            ccCharHitTail->next = this;
        }
        ccCharHitTail = this;

        ccCharHitEntryNum++;
    }
}

void ccCharHit::HitDisable()
{
    ccCharHit* pp;

    if (hitSW == 1) {
        hitSW = 0;

        pp = ccCharHitTop;

        if (pp == this) {
            ccCharHitTop = next;
            if (!next) {
                ccCharHitTail = 0;
            }
        }
        else {
            while (pp->next != this) {
                pp = pp->next;
            }

            pp->next = next;
            if (ccCharHitTail == this) {
                ccCharHitTail = pp;
            }
        }

        ccCharHitEntryNum--;
    }
}

void ccCharHit::SetHitSW(int sw)
{


    if (hitSW != sw) {
        if (sw) {
            HitEnable();
        }
        else {
            HitDisable();
        }
    }
}

int ccCharHit::CollisionDetection()
{
    int cnt;
    float dd;
    int result;
    ccCharHit* pp;
    sceVu0FVECTOR tp;
    cnt = 0; // UNUSED: for DWARF

    result = 0;





    sceVu0CopyVector(offset, FloatZeroVector);


    hitResultCharType = 0;


    if (hitSW) {



        pp = ccCharHitTop;


        if (pp == this) {
            if (ccCharHitTail == this) {
                goto model;
            }

            pp = pp->next;
        }


        while (pp) {









            if (pp != this) {


                if (pp->hitSW) {


                    if (mask & pp->type) {


                        sceVu0SubVector(tp, pp->pos, pos);
                        dd = sqrtf(sceVu0InnerProduct(tp, tp));


                        dd = pp->radius + radius - dd;


                        if (dd >= 0.0f) {
                            sceVu0SubVector(tp, pos, pp->pos);
                            sceVu0Normalize(tp, tp);
                            sceVu0ScaleVector(tp, tp, dd);
                            tp[3] = 0.0f;


                            sceVu0AddVector(offset, offset, tp);
                            result = 1;


                            hitResultCharType |= pp->type;
                        }
                    }
                }
            }

            pp = pp->next;
        }
    }
model:

    if (mask2) {


        sceVu0CopyVector(tp, pos);
        tp[2] += height;
        tp[3] = 1.0f;
        attlibute = 0;


        if (-1.0f != ccModelHitCheckQ(offset, tp, radius, mask2, 1)) {
            result += 2;
            attlibute = checkHitResultAttlibute();
        }
    }

























    return result;
}

ccModelHit::ccModelHit()
{


    hitSW = 0;
    hitObjMask = -1;
    type = 0;
    next = 0;
    data = 0;
    sceVu0UnitMatrix(rm);
    sceVu0UnitMatrix(im);
    sn = ++ccModelHitSerialNumber;
    age = 0;
}

ccModelHit::~ccModelHit()
{


    if (hitSW) {
        HitDisable();
    }
}

void ccModelHit::HitEnable(int t)
{





    type = t;

    if (!hitSW) {






        MultiplexEntryCheck();

        hitSW = 1;
        next = 0;
        if (!ccModelHitTop) {
            ccModelHitTop = this;
        }
        if (ccModelHitTail) {
            ccModelHitTail->next = this;
        }
        ccModelHitTail = this;

        ccModelHitEntryNum++;
    }
}

void ccModelHit::HitDisable()
{
    ccModelHit* pp;

    if (hitSW == 1) {






        age = 0;

        hitSW = 0;

        pp = ccModelHitTop;

        if (pp == this) {
            ccModelHitTop = next;
            if (!next) {
                ccModelHitTail = 0;
            }
        }
        else {
            while (pp->next != this) {
                pp = pp->next;
            }

            pp->next = next;
            if (ccModelHitTail == this) {
                ccModelHitTail = pp;
            }
        }

        next = 0;

        ccModelHitEntryNum--;


        age = 0;
    }
}

void ccModelHit::MultiplexEntryCheck()
{
    int i;
    ccModelHit* pp;

    i = 0;
    pp = ccModelHitTop;


    while (pp) {
        if (sn == pp->sn) {
            ccHalt();
        }
        else {
            pp = pp->next;
            i++;
        }
    }
}

float ccHitCheckLM(float* sp, float* ep, unsigned int mask)
{

    return _ccHitCheckLM(sp, ep, mask, 0);
}

float ccHitCheckLM2(float* sp, float* ep, unsigned int mask)
{

    return _ccHitCheckLM(sp, ep, mask, 1);
}

float _ccHitCheckLM(float* sp, float* ep, unsigned int mask, int maskType)
{
    ccModelHit* mhit;





    hitResultNum = 0;
    mhit = ccModelHitTop;





    while (mhit) {


        prepareHitLine(&hitLine, sp, ep, mask, mhit);


        collisionLM(&hitLine, mhit, maskType);








        if (mhit == ccModelHitTail) {
            break;
        }

        mhit = mhit->GetNext();
    }


    if (hitResultNum) {




        setNearest();
        sceVu0CopyVector(ep, hitResultNearest.cp);
        return hitResultNearest.dist;
    }


    return -1.0f;
}

static void prepareHitLine(HIT_LINE* line, float* sp, float* ep, unsigned int mask, ccModelHit* mhit)
{
    sceVu0FMATRIX tempM;










    sceVu0SubVector(line->sp, sp, mhit->rm[3]);
    sceVu0SubVector(line->ep, ep, mhit->rm[3]);
    line->sp[3] = line->ep[3] = 1.0f;


    if (mhit->type) {







        sceVu0CopyMatrix(tempM, mhit->im);
        sceVu0CopyVector(tempM[3], FloatZeroPosition);
        sceVu0ApplyMatrix(line->sp, tempM, line->sp);
        sceVu0ApplyMatrix(line->ep, tempM, line->ep);
        line->sp[3] = line->ep[3] = 1.0f;
    }



    if (line->ep[0] > line->sp[0]) {
        line->xmin = line->sp[0];
        line->xmax = line->ep[0];
    }
    else {
        line->xmin = line->ep[0];
        line->xmax = line->sp[0];
    }
    if (line->ep[1] > line->sp[1]) {
        line->ymin = line->sp[1];
        line->ymax = line->ep[1];
    }
    else {
        line->ymin = line->ep[1];
        line->ymax = line->sp[1];
    }
    if (line->ep[2] > line->sp[2]) {
        line->zmin = line->sp[2];
        line->zmax = line->ep[2];
    }
    else {
        line->zmin = line->ep[2];
        line->zmax = line->sp[2];
    }


    sceVu0SubVector(line->dv, line->ep, line->sp);
    sceVu0Normalize(line->dv, line->dv);


    line->mask = mask;
}

static void prepareHitSphere(HIT_SPHERE* q, float* cp, float radius, unsigned int mask, ccModelHit* mhit)
{








    sceVu0SubVector(q->cp, cp, mhit->rm[3]);
    q->cp[3] = 1.0f;

    if (mhit->type) {
        sceVu0ApplyMatrix(q->cp, mhit->im, q->cp);
        sceVu0SubVector(q->cp, q->cp, mhit->im[3]);
        q->cp[3] = 1.0f;
    }


    q->xmin = q->cp[0] - radius;
    q->xmax = q->cp[0] + radius;
    q->ymin = q->cp[1] - radius;
    q->ymax = q->cp[1] + radius;
    q->zmin = q->cp[2] - radius;
    q->zmax = q->cp[2] + radius;


    q->r = radius;
    q->r2 = radius * radius;


    q->mask = mask;
}

static void setNearest()
{
    int i;
    int j;
    int hitNum;
    float d;

    d = hitResult[0].dist;






    hitNum = hitResultNum < 32 ? hitResultNum : 32;







    for (i = 0, j = 0; i < hitNum; i++) {

        if (hitResult[i].dist <= d) {
            j = i;
            d = hitResult[i].dist;
        }
    }


    hitResultNearest = hitResult[j];
}

unsigned int checkHitResultAttlibute()
{
    unsigned int i;
    unsigned int col;
    unsigned int attlibute;
    float dist;
    int hitNum;

    attlibute = 0;
    dist = 10000.0f;







    hitNum = hitResultNum < 32 ? hitResultNum : 32;








    for (i = 0; i < hitNum; i++) {


        if ((hitResult[i].face.attlibute & 0x40000) != 0x40000 && (hitResult[i].face.attlibute & 0xF0F0F0) != 0xE000E0 && hitResult[i].dist < dist) {


            col = hitResult[i].face.attlibute;
            dist = hitResult[i].dist;
        }
        attlibute |= hitResult[i].face.attlibute;
    }


    attlibute &= 0xFF0F0F0F;


    attlibute |= col & 0xF0F0F0;
    return attlibute;
}

float collisionLM(HIT_LINE* line, ccModelHit* mhit, int maskType)
{
    struct SP {
        sceVu0FVECTOR rv;
        sceVu0FVECTOR op;
        sceVu0FVECTOR tv;
    };
    SP* sp;
    HIT_MODEL* model;
    HIT_OBJECT* obj;
    HIT_POLYGON* poly;
    HIT_RESULT* hr;
    int i, j, hitCnt;
    float ds, de, dist, distMin;

    hitCnt = 0;
    distMin = 999999.0f;







    sp = (SP*)ccSpadAlloc(sizeof(SP));
    model = mhit->data;


    if (line->xmin <= model->xmax && line->xmax >= model->xmin && line->ymin <= model->ymax && line->ymax >= model->ymin && line->zmin <= model->zmax
        && line->zmax >= model->zmin) {







        obj = (HIT_OBJECT*)(model + 1);

        for (i = 0; i < model->objectNum; i++) {


            if (mhit->hitObjMask & (1 << i)) {


                if (model->objectNum != 1) {


                    if (!(line->xmin <= obj->xmax && line->xmax >= obj->xmin && line->ymin <= obj->ymax && line->ymax >= obj->ymin && line->zmin <= obj->zmax
                          && line->zmax >= obj->zmin)) {
                        goto nextObject;
                    }
                }



                poly = (HIT_POLYGON*)(obj + 1);

                for (j = 0; j < obj->polygonNum; j++) {


                    if (maskType == 0) {
                        if (!(line->mask & poly->attlibute)) {
                            goto nextPolygon;
                        }
                    }
                    else {
                        if ((line->mask & poly->attlibute) != line->mask) {
                            goto nextPolygon;
                        }
                    }


                    if (!(line->xmin <= poly->xmax && line->xmax >= poly->xmin && line->ymin <= poly->ymax && line->ymax >= poly->ymin && line->zmin <= poly->zmax
                          && line->zmax >= poly->zmin)) {
                        goto nextPolygon;
                    }







                    ds = poly->d + sceVu0InnerProduct(poly->nv, line->sp);
                    de = poly->d + sceVu0InnerProduct(poly->nv, line->ep);



                    if (ds < 0.0f) {
                        goto nextPolygon;
                    }
                    if (!(ds < 0.0f || de <= 0.0f)) {
                        goto nextPolygon;
                    }


                    de = sceVu0InnerProduct(poly->nv, line->dv);


                    if (0.0f == de) {
                        goto nextPolygon;
                    }






                    sceVu0OuterProduct(sp->op, poly->dv1, line->dv);


                    sceVu0SubVector(sp->rv, line->sp, poly->vp1);






                    if (sceVu0InnerProduct(sp->op, sp->rv) < -0.001f) {
                        goto nextPolygon;
                    }




                    sceVu0OuterProduct(sp->op, poly->dv2, line->dv);


                    sceVu0SubVector(sp->rv, line->sp, poly->vp2);






                    if (sceVu0InnerProduct(sp->op, sp->rv) < -0.001f) {
                        goto nextPolygon;
                    }




                    sceVu0OuterProduct(sp->op, poly->dv3, line->dv);


                    sceVu0SubVector(sp->rv, line->sp, poly->vp3);






                    if (sceVu0InnerProduct(sp->op, sp->rv) < -0.001f) {
                        goto nextPolygon;
                    }




                    if (hitResultNum >= 32) {
                        hr = &hitResult[31];
                    }
                    else {
                        hr = &hitResult[hitResultNum];
                    }

                    sceVu0ScaleVector(sp->tv, line->dv, -1.0f * ds);
                    sceVu0DivVector(sp->tv, sp->tv, de);
                    dist = sqrtf(sceVu0InnerProduct(sp->tv, sp->tv));
                    hr->dist = dist;


                    sceVu0AddVector(sp->tv, line->sp, sp->tv);


                    sp->tv[3] = 1.0f;
                    sceVu0ApplyMatrix(hr->cp, mhit->rm, sp->tv);
                    hr->cp[3] = 1.0f;


                    sceVu0ApplyMatrix(hr->nv, mhit->rm, poly->nv);
                    sceVu0SubVector(hr->nv, hr->nv, mhit->rm[3]);
                    sceVu0Normalize(hr->nv, hr->nv);
                    hr->nv[3] = 1.0f;


                    hr->model = mhit;


                    hr->face.objectNum = i;
                    hr->face.polygonNum = j;
                    hr->face.attlibute = poly->attlibute;
                    sceVu0CopyVector(hr->face.nv, poly->nv);


                    if (dist < distMin) {
                        distMin = dist;


                        if (hitResultNum >= 32) {
                            hitResultPtr = 31;
                        }
                        else {
                            hitResultPtr = hitResultNum;
                        }
                    }


                    hitResultNum++;
                    hitCnt++;
                nextPolygon:

                    poly++;
                }
            }
        nextObject:
            obj = (HIT_OBJECT*)((char*)obj + (obj->polygonNum * sizeof(HIT_POLYGON) + sizeof(HIT_OBJECT)));
        }

        if (hitCnt) {

            ccSys->spadAdrs = (upointer)sp;






            return distMin;
        }
    }
    ccSys->spadAdrs = (upointer)sp;

    return -1.0f;
}

float collisionQM(HIT_SPHERE* q, ccModelHit* mhit, int maskType)
{
    struct SP {
        sceVu0FVECTOR rv;
        sceVu0FVECTOR op;
        sceVu0FVECTOR tv;
        sceVu0FVECTOR qv;
        sceVu0FVECTOR hp;
    };
    SP* sp;
    HIT_MODEL* model;
    HIT_OBJECT* obj;
    HIT_POLYGON* poly;
    HIT_RESULT* hr;
    int i, j, hitCnt, evFlag, step;
    float t, ds, de, dist, distMin;
    hitCnt = 0;
    distMin = 999999.0f;






    sp = (SP*)ccSpadAlloc(sizeof(SP));
    model = mhit->data;


    if (q->xmin <= model->xmax && q->xmax >= model->xmin && q->ymin <= model->ymax && q->ymax >= model->ymin && q->zmin <= model->zmax && q->zmax >= model->zmin) {







        obj = (HIT_OBJECT*)(model + 1);

        for (i = 0; i < model->objectNum; i++) {


            if (mhit->hitObjMask & (1 << i)) {


                if (model->objectNum != 1) {


                    if (!(q->xmin <= obj->xmax && q->xmax >= obj->xmin && q->ymin <= obj->ymax && q->ymax >= obj->ymin && q->zmin <= obj->zmax && q->zmax >= obj->zmin)) {
                        goto nextObject;
                    }
                }



                poly = (HIT_POLYGON*)(obj + 1);

                for (j = 0; j < obj->polygonNum; j++) {


                    if (maskType == 0) {
                        if (!(q->mask & poly->attlibute)) {
                            goto nextPolygon;
                        }
                    }
                    else {
                        if ((q->mask & poly->attlibute) != q->mask) {
                            goto nextPolygon;
                        }
                    }


                    if (!(q->xmin <= poly->xmax && q->xmax >= poly->xmin && q->ymin <= poly->ymax && q->ymax >= poly->ymin && q->zmin <= poly->zmax
                          && q->zmax >= poly->zmin)) {
                        goto nextPolygon;
                    }








                    evFlag = 0;


                    ds = poly->d + sceVu0InnerProduct(poly->nv, q->cp);


                    if (ds < 0.0f) {
                        goto nextPolygon;
                    }


                    if (0.0f != ds) {


                        if (!(ds <= q->r)) {
                            goto nextPolygon;
                        }



                        step = 1;
                        dist = ds;


                        sceVu0ScaleVector(sp->qv, poly->nv, -1.0f * ds);







                        sceVu0OuterProduct(sp->op, poly->dv1, sp->qv);


                        sceVu0SubVector(sp->rv, q->cp, poly->vp1);
                        sceVu0Normalize(sp->rv, sp->rv);



                        if (!(sceVu0InnerProduct(sp->op, sp->rv) < -0.001f)) {





                            sceVu0OuterProduct(sp->op, poly->dv2, sp->qv);


                            sceVu0SubVector(sp->rv, q->cp, poly->vp2);
                            sceVu0Normalize(sp->rv, sp->rv);



                            if (!(sceVu0InnerProduct(sp->op, sp->rv) < -0.001f)) {





                                sceVu0OuterProduct(sp->op, poly->dv3, sp->qv);


                                sceVu0SubVector(sp->rv, q->cp, poly->vp3);
                                sceVu0Normalize(sp->rv, sp->rv);



                                if (!(sceVu0InnerProduct(sp->op, sp->rv) < -0.001f)) {


                                    sceVu0AddVector(sp->hp, q->cp, sp->qv);
                                    sp->hp[3] = 1.0f;

                                    goto hit;
                                }
                            }
                        }
                    }
                    step = 2;



                    if (0.0f != poly->dv1[0] || 0.0f != poly->dv1[1] || 0.0f != poly->dv1[2]) {







                        de = sceVu0InnerProduct(poly->dv1, q->cp);
                        t = de - sceVu0InnerProduct(poly->vp1, poly->dv1);


                        if (t >= 0.0f && t <= poly->dvs[0]) {


                            sceVu0ScaleVector(sp->hp, poly->dv1, t);
                            sceVu0AddVector(sp->hp, sp->hp, poly->vp1);
                            sp->hp[3] = 1.0f;


                            sceVu0SubVector(sp->tv, sp->hp, q->cp);
                            de = sceVu0InnerProduct(sp->tv, sp->tv);


                            if (de <= q->r2) {


                                dist = sqrtf(de);

                                evFlag = 1;
                            }
                        }
                    }

                    if (0.0f != poly->dv2[0] || 0.0f != poly->dv2[1] || 0.0f != poly->dv2[2]) {




                        de = sceVu0InnerProduct(poly->dv2, q->cp);
                        t = de - sceVu0InnerProduct(poly->vp2, poly->dv2);


                        if (t >= 0.0f && t <= poly->dvs[1]) {


                            sceVu0ScaleVector(sp->rv, poly->dv2, t);
                            sceVu0AddVector(sp->rv, sp->rv, poly->vp2);
                            sp->rv[3] = 1.0f;


                            sceVu0SubVector(sp->tv, sp->rv, q->cp);
                            de = sceVu0InnerProduct(sp->tv, sp->tv);


                            if (de <= q->r2) {


                                de = sqrtf(de);


                                if (!evFlag || de <= dist) {

                                    sceVu0CopyVector(sp->hp, sp->rv);
                                    dist = de;
                                    evFlag = 2;
                                }
                            }
                        }
                    }
                    if (0.0f != poly->dv3[0] || 0.0f != poly->dv3[1] || 0.0f != poly->dv3[2]) {




                        de = sceVu0InnerProduct(poly->dv3, q->cp);
                        t = de - sceVu0InnerProduct(poly->vp3, poly->dv3);


                        if (t >= 0.0f && t <= poly->dvs[2]) {


                            sceVu0ScaleVector(sp->rv, poly->dv3, t);
                            sceVu0AddVector(sp->rv, sp->rv, poly->vp3);
                            sp->rv[3] = 1.0f;


                            sceVu0SubVector(sp->tv, sp->rv, q->cp);
                            de = sceVu0InnerProduct(sp->tv, sp->tv);


                            if (de <= q->r2) {


                                de = sqrtf(de);


                                if (evFlag && !(de <= dist)) {
                                    goto hit;
                                }

                                sceVu0CopyVector(sp->hp, sp->rv);
                                dist = de;
                                evFlag = 3;

                                goto hit;
                            }
                        }
                    }


                    if (!evFlag) {

                        step = 3;



                        sceVu0SubVector(sp->tv, poly->vp1, q->cp);
                        de = sceVu0InnerProduct(sp->tv, sp->tv);


                        if (de <= q->r2) {


                            dist = sqrtf(de);


                            sceVu0CopyVector(sp->hp, poly->vp1);

                            evFlag = 1;
                        }



                        sceVu0SubVector(sp->tv, poly->vp2, q->cp);
                        de = sceVu0InnerProduct(sp->tv, sp->tv);


                        if (de <= q->r2) {


                            de = sqrtf(de);


                            if (!evFlag || de <= dist) {

                                dist = de;


                                sceVu0CopyVector(sp->hp, poly->vp2);

                                evFlag = 2;
                            }
                        }


                        sceVu0SubVector(sp->tv, poly->vp3, q->cp);
                        de = sceVu0InnerProduct(sp->tv, sp->tv);


                        if (de > q->r2 && !evFlag) {
                            goto nextPolygon;
                        }


                        de = sqrtf(de);


                        if (!evFlag || de <= dist) {

                            dist = de;


                            sceVu0CopyVector(sp->hp, poly->vp3);

                            evFlag = 3;
                        }
                    }
                hit:


                    if (hitResultNum >= 32) {
                        hr = &hitResult[31];
                    }
                    else {
                        hr = &hitResult[hitResultNum];
                    }

                    hr->dist = dist;


                    sp->hp[3] = 1.0f;
                    sceVu0ApplyMatrix(hr->cp, mhit->rm, sp->hp);
                    hr->cp[3] = 1.0f;


                    sceVu0ApplyMatrix(hr->nv, mhit->rm, poly->nv);
                    sceVu0SubVector(hr->nv, hr->nv, mhit->rm[3]);
                    sceVu0Normalize(hr->nv, hr->nv);
                    hr->nv[3] = 1.0f;


                    hr->model = mhit;


                    hr->step = step;
                    hr->evFlag = evFlag;


                    hr->face.objectNum = i;
                    hr->face.polygonNum = j;
                    hr->face.attlibute = poly->attlibute;
                    sceVu0CopyVector(hr->face.nv, poly->nv);


                    if (dist < distMin) {
                        distMin = dist;


                        if (hitResultNum >= 32) {
                            hitResultPtr = 31;
                        }
                        else {
                            hitResultPtr = hitResultNum;
                        }
                    }


                    hitResultNum++;
                    hitCnt++;
                nextPolygon:

                    poly++;
                }
            }
        nextObject:
            obj = (HIT_OBJECT*)((char*)obj + (obj->polygonNum * sizeof(HIT_POLYGON) + sizeof(HIT_OBJECT)));
        }

        if (hitCnt) {

            ccSys->spadAdrs = (upointer)sp;





            return distMin;
        }
    }
    ccSys->spadAdrs = (upointer)sp;
    return -1.0f;
}

static inline float _ccHitCheckQM(float* cp, float radius, unsigned int mask, int maskType)
{
    ccModelHit* mhit;

    hitResultNum = 0;
    for (mhit = ccModelHitTop; mhit; mhit = mhit->next) {
        prepareHitSphere(&hitSphere, cp, radius, mask, mhit);
        collisionQM(&hitSphere, mhit, maskType);
    }

    if (hitResultNum) {
        setNearest();
        sceVu0CopyVector(cp, hitResultNearest.cp);
        return hitResultNearest.dist;
    }

    return -1.0f;
}

void makeNormal(float* v1, float* v2, float* v3, float* nv)
{
    sceVu0FVECTOR a;
    sceVu0FVECTOR b;
    sceVu0FVECTOR p;
    sceVu0SubVector(a, v2, v1);
    sceVu0SubVector(b, v3, v1);
    sceVu0OuterProduct(p, a, b);
    sceVu0Normalize(nv, p);
    nv[3] = 1.0f;
}

void normal2Angle(float* av, float* nv)
{
    sceVu0FVECTOR t;

    float d;

    sceVu0CopyVector(t, nv);
    t[2] = 0.0f;
    t[3] = 1.0f;
    d = sceVu0InnerProduct(t, t);
    t[0] = -atan2f(nv[2], d);
    t[1] = 0.0f;
    t[2] = atan2f(nv[0], -1.0f * nv[1]);
    t[3] = 1.0f;
    sceVu0CopyVector(av, t);
}

int ccHitResultGrouping()
{
    struct SP {
        sceVu0FVECTOR t;
    };
    SP* sp;
    int i, j, k;
    float f;
    int result, hitNum;
    sceVu0FVECTOR tp;
    result = 0;




    sp = (SP*)ccSpadAlloc(sizeof(SP));

    hitNum = hitResultNum;
    if (hitNum) {


        if (hitNum == 1) {
            hitResult[0].temp = 0;
            result = 1;
        }
        else {





            hitNum = hitNum < 32 ? hitNum : 32;








            for (i = 0; i < hitNum; i++) {
                hitResult[i].temp = -1;
            }



            for (i = 0; i < hitNum - 1; i++) {
                if (hitResult[i].temp == -1) {

                    hitResult[i].temp = i;
                    result++;


                    for (j = i + 1; j < hitNum; j++) {
                        if (hitResult[j].temp == -1) {





                            sceVu0SubVector(tp, hitResult[i].face.nv, hitResult[j].face.nv);
                            f = sceVu0InnerProduct(tp, tp);
                            tp[3] = f;
                            if (f < 0.000001f) {
                                hitResult[j].temp = i;
                            }
                        }
                    }
                }
            }



            if (hitResult[hitNum - 1].temp == -1) {
                hitResult[hitNum - 1].temp = hitNum - 1;
            }



            for (i = 0; i < hitNum - 1; i++) {
                if (i == hitResult[i].temp) {


                    for (j = i + 1, k = i; j < hitNum; j++) {
                        if (hitResult[k].temp == hitResult[j].temp) {


                            if (hitResult[k].dist > hitResult[j].dist) {
                                hitResult[k].temp = -1;
                                k = j;
                            }
                            else {
                                hitResult[j].temp = -1;
                            }
                        }
                    }
                }
            }
        }
    }

    ccSys->spadAdrs = (upointer)sp;

    return result;
}

float ccModelHitCheckQ(float* offset, float* pos, float radius, unsigned int mask, int maskType)
{
    struct SP {
        sceVu0FVECTOR t;
    };
    SP* sp;
    int i;
    int j;
    int hitNum;
    float d;

    sp = (SP*)ccSpadAlloc(sizeof(SP));




    sceVu0CopyVector(sp->t, pos);
    sp->t[3] = 1.0f;


    d = _ccHitCheckQM(sp->t, radius, mask, maskType);

    if (-1.0f != d) {


        ccHitResultGrouping();





        hitNum = hitResultNum < 32 ? hitResultNum : 32;








        for (i = 0, j = 0; i < hitNum; i++) {




            if (hitResult[i].temp != -1) {





                sceVu0ScaleVector(sp->t, hitResult[i].nv, radius - hitResult[i].dist);
                sp->t[2] = 0.0f;
                sceVu0AddVector(offset, offset, sp->t);
                j++;
            }
        }
    }

    offset[3] = 1.0f;

    ccSys->spadAdrs = (upointer)sp;
    return d;
}

float ccModelHitCheckQZ(float* offset, float* pos, float radius, unsigned int mask, int maskType)
{
    struct SP {
        sceVu0FVECTOR t;
    };
    SP* sp;
    int i;
    int j;
    int hitNum;
    float d;

    sp = (SP*)ccSpadAlloc(sizeof(SP));




    sceVu0CopyVector(sp->t, pos);
    sp->t[3] = 1.0f;


    d = _ccHitCheckQM(sp->t, radius, mask, maskType);

    if (-1.0f != d) {


        ccHitResultGrouping();





        hitNum = hitResultNum < 32 ? hitResultNum : 32;








        for (i = 0, j = 0; i < hitNum; i++) {




            if (hitResult[i].temp != -1) {





                sceVu0ScaleVector(sp->t, hitResult[i].nv, radius - hitResult[i].dist);

                sceVu0AddVector(offset, offset, sp->t);
                j++;
            }
        }
    }

    offset[3] = 1.0f;

    ccSys->spadAdrs = (upointer)sp;
    return d;
}
