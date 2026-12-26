#include <algorithm>
#include <vector>
#include "cchalt.h"
#include "math.h"
#include "source/common.h"
#include "source/hit.h"
#include "system/libccs2.h"
#include "system/libhit.h"
#include "system/system.h"
#include <iterator>

namespace {

struct alignas(16) HitSphereScratch {
    sceVu0FVECTOR rv;
    sceVu0FVECTOR op;
    sceVu0FVECTOR tv;
    sceVu0FVECTOR qv;
    sceVu0FVECTOR hp;
};

struct alignas(16) HitVecScratch {
    sceVu0FVECTOR t;
};

} // namespace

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

int ccCharHitEntryNum;
ccCharHit* ccCharHitTop;
ccCharHit* ccCharHitTail;
short ccModelHitSerialNumber;
int ccModelHitEntryNum;
ccModelHit* ccModelHitTop;
ccModelHit* ccModelHitTail;
int hitResultNum;
int hitResultPtr;

// Contacts from the current query; grows with the number of hits.
std::vector<HIT_RESULT> hitResult;
HIT_RESULT hitResultNearest;
unsigned int hitResultCharType;
HIT_SPHERE hitSphere;

static HIT_RESULT* NextHitResult()
{
    if (hitResultNum >= static_cast<int>(hitResult.size())) {
        hitResult.resize(hitResultNum + 1);
    }
    return &hitResult[hitResultNum];
}

static float FloatZeroVector[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
static float FloatZeroPosition[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

static void prepareHitLine(HIT_LINE* line, float* sp, float* ep, unsigned int mask, ccModelHit* mhit);
static void prepareHitSphere(HIT_SPHERE* q, float* cp, float radius, unsigned int mask, ccModelHit* mhit);
static void setNearest();
static void collisionLM(HIT_LINE* line, ccModelHit* mhit, int maskType);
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
    float dd;
    int result;
    ccCharHit* pp;
    sceVu0FVECTOR tp;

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
                            if (tp[0] == 0.0f && tp[1] == 0.0f && tp[2] == 0.0f) {
                                tp[0] = 1.0f;
                            }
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
    for (auto* entry = ccModelHitTop; entry; entry = entry->next) {
        if (sn == entry->sn) {
            ccHalt();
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
    HIT_LINE line;
    hitResultNum = 0;
    for (auto* model = ccModelHitTop; model; model = model->next) {
        prepareHitLine(&line, sp, ep, mask, model);
        collisionLM(&line, model, maskType);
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
    const auto transform = [mhit](float* out, const float* point) {
        const float x = point[0] - mhit->rm[3][0];
        const float y = point[1] - mhit->rm[3][1];
        const float z = point[2] - mhit->rm[3][2];
        if (mhit->type) {
            for (int axis = 0; axis < 3; ++axis) {
                out[axis] = mhit->im[0][axis] * x + mhit->im[1][axis] * y + mhit->im[2][axis] * z;
            }
        }
        else {
            out[0] = x;
            out[1] = y;
            out[2] = z;
        }
        out[3] = 1.0f;
    };
    transform(line->sp, sp);
    transform(line->ep, ep);
    line->xmin = std::min(line->sp[0], line->ep[0]);
    line->xmax = std::max(line->sp[0], line->ep[0]);
    line->ymin = std::min(line->sp[1], line->ep[1]);
    line->ymax = std::max(line->sp[1], line->ep[1]);
    line->zmin = std::min(line->sp[2], line->ep[2]);
    line->zmax = std::max(line->sp[2], line->ep[2]);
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

    hitNum = hitResultNum;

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
    unsigned int col = 0;
    unsigned int attlibute;
    float dist;
    int hitNum;

    attlibute = 0;
    dist = 10000.0f;

    hitNum = hitResultNum;

    for (i = 0; i < static_cast<unsigned int>(hitNum); i++) {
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

static void collisionLM(HIT_LINE* line, ccModelHit* mhit, int maskType)
{
    const auto overlaps = [line](const auto& box) {
        return line->xmin <= box.xmax && line->xmax >= box.xmin && line->ymin <= box.ymax && line->ymax >= box.ymin && line->zmin <= box.zmax && line->zmax >= box.zmin;
    };
    const auto outside = [line](float* edge, float* vertex) {
        sceVu0FVECTOR normal, offset;
        sceVu0OuterProduct(normal, edge, line->dv);
        sceVu0SubVector(offset, line->sp, vertex);
        return sceVu0InnerProduct(normal, offset) < -0.001f;
    };

    auto* model = mhit->data;
    if (!overlaps(*model)) {
        return;
    }
    sceVu0SubVector(line->dv, line->ep, line->sp);
    sceVu0Normalize(line->dv, line->dv);

    auto* next = reinterpret_cast<HIT_OBJECT*>(model + 1);
    for (int index = 0; index < model->objectNum; ++index) {
        const auto& object = *next;
        auto* polygons = reinterpret_cast<HIT_POLYGON*>(next + 1);
        next = reinterpret_cast<HIT_OBJECT*>(polygons + object.polygonNum);
        if (!(mhit->hitObjMask & (1u << (index & 31))) || (model->objectNum != 1 && !overlaps(object))) {
            continue;
        }

        for (int face = 0; face < object.polygonNum; ++face) {
            auto& polygon = polygons[face];
            const auto bits = line->mask & polygon.attlibute;
            if ((maskType ? bits != line->mask : !bits) || !overlaps(polygon)) {
                continue;
            }

            const float start = polygon.d + sceVu0InnerProduct(polygon.nv, line->sp);
            const float end = polygon.d + sceVu0InnerProduct(polygon.nv, line->ep);
            if (start < 0.0f || !(end <= 0.0f)) {
                continue;
            }
            const float slope = sceVu0InnerProduct(polygon.nv, line->dv);
            if (slope == 0.0f || outside(polygon.dv1, polygon.vp1) || outside(polygon.dv2, polygon.vp2) || outside(polygon.dv3, polygon.vp3)) {
                continue;
            }

            auto* hit = NextHitResult();
            sceVu0FVECTOR point;
            sceVu0ScaleVector(point, line->dv, -start);
            sceVu0DivVector(point, point, slope);
            hit->dist = sqrtf(sceVu0InnerProduct(point, point));
            sceVu0AddVector(point, line->sp, point);
            point[3] = 1.0f;
            sceVu0ApplyMatrix(hit->cp, mhit->rm, point);
            hit->cp[3] = 1.0f;
            sceVu0ApplyMatrix(hit->nv, mhit->rm, polygon.nv);
            sceVu0SubVector(hit->nv, hit->nv, mhit->rm[3]);
            sceVu0Normalize(hit->nv, hit->nv);
            hit->nv[3] = 1.0f;
            hit->model = mhit;
            hit->face.objectNum = index;
            hit->face.polygonNum = face;
            hit->face.attlibute = polygon.attlibute;
            sceVu0CopyVector(hit->face.nv, polygon.nv);
            ++hitResultNum;
        }
    }
}

float collisionQM(HIT_SPHERE* q, ccModelHit* mhit, int maskType)
{
    HitSphereScratch* sp;
    HIT_MODEL* model;
    HIT_OBJECT* obj;
    HIT_POLYGON* poly;
    HIT_RESULT* hr;
    int i, j, hitCnt, evFlag, step;
    float t = 0.0f, ds = 0.0f, de = 0.0f, dist = 0.0f, distMin = 0.0f;
    hitCnt = 0;
    distMin = 999999.0f;

    sp = static_cast<HitSphereScratch*>(ccSpadAlloc(sizeof(HitSphereScratch)));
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

                    hr = NextHitResult();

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

                        hitResultPtr = hitResultNum;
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
            ccSpadFree(sp);

            return distMin;
        }
    }
    ccSpadFree(sp);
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
    HitVecScratch* sp;
    int i, j, k;
    float f;
    int result, hitNum;
    sceVu0FVECTOR tp;
    result = 0;

    sp = static_cast<HitVecScratch*>(ccSpadAlloc(sizeof(HitVecScratch)));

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

    ccSpadFree(sp);

    return result;
}

float ccModelHitCheckQ(float* offset, float* pos, float radius, unsigned int mask, int maskType)
{
    HitVecScratch* sp;
    int i;
    int j;
    int hitNum;
    float d;

    sp = static_cast<HitVecScratch*>(ccSpadAlloc(sizeof(HitVecScratch)));

    sceVu0CopyVector(sp->t, pos);
    sp->t[3] = 1.0f;

    d = _ccHitCheckQM(sp->t, radius, mask, maskType);

    if (-1.0f != d) {
        ccHitResultGrouping();

        hitNum = hitResultNum;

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

    ccSpadFree(sp);
    return d;
}

float ccModelHitCheckQZ(float* offset, float* pos, float radius, unsigned int mask, int maskType)
{
    HitVecScratch* sp;
    int i;
    int j;
    int hitNum;
    float d;

    sp = static_cast<HitVecScratch*>(ccSpadAlloc(sizeof(HitVecScratch)));

    sceVu0CopyVector(sp->t, pos);
    sp->t[3] = 1.0f;

    d = _ccHitCheckQM(sp->t, radius, mask, maskType);

    if (-1.0f != d) {
        ccHitResultGrouping();

        hitNum = hitResultNum;

        for (i = 0, j = 0; i < hitNum; i++) {
            if (hitResult[i].temp != -1) {
                sceVu0ScaleVector(sp->t, hitResult[i].nv, radius - hitResult[i].dist);

                sceVu0AddVector(offset, offset, sp->t);
                j++;
            }
        }
    }

    offset[3] = 1.0f;

    ccSpadFree(sp);
    return d;
}
