#include "libvu0.h"
#include "math.h"
#include "source/player.h"
#include "source/sobj.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/libhit.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "system/system.h"
#include "source/camera.h"
#include <iterator>

namespace {

struct StaticModelDrawScratch {
    sceVu0FMATRIX local_world;
    ccDrawModelParam param;
};

} // namespace

STATICOBJECT::STATICOBJECT(ccStream* ccs, STATIC_OBJ_INFO* info)
{
    int i;
    ccDummyPosChunk* dmy;
    ccDummyPosRotChunk* dmy2;

    clump = 0;
    anm = 0;

    for (i = 0; i < 3; i++) {
        pos[i] = 0.0f;
        rot[i] = 0.0f;
    }

    if (info->anmname) {
        anm = new ccAnm;
        anm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF(info->anmname, 0), 0);
    }
    else {
        clump = new ccClump((ccClumpChunk*)GetChunk(ccs, info->clumpname));
    }

    if (info->posname) {
        switch (info->postype) {
        case 1:
            dmy = (ccDummyPosChunk*)ccs->GetChunkAdrsF(info->posname, 0);
            sceVu0CopyVector(pos, dmy->pos);
            break;
        case 2:
            dmy2 = (ccDummyPosRotChunk*)ccs->GetChunkAdrsF(info->posname, 0);
            sceVu0CopyVector(pos, dmy2->pos);
            sceVu0CopyVector(rot, dmy2->rot);
            break;
        }
    }

    clip = info->clip;
    type = info->type;

    if (anm) {
        anm->SetMatrix_PosRotZYX(pos, rot);
    }
    if (clump) {
        clump->SetMatrix_PosRotZYX(pos, rot);
    }
}

STATICOBJECT::STATICOBJECT(ccStream* ccs, STATIC_OBJ_INFO* info, int)
{
    int i;
    ccDummyPosChunk* dmy;
    ccDummyPosRotChunk* dmy2;

    clump = 0;
    anm = 0;

    for (i = 0; i < 3; i++) {
        pos[i] = 0.0f;
        rot[i] = 0.0f;
    }

    if (info->anmname) {
        anm = new ccAnm;
        anm->SetLightEnv(LIGHT_ENV_GLOBAL);
        anm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF(info->anmname, 0), 0);
    }
    else {
        clump = new ccClump((ccClumpChunk*)GetChunk(ccs, info->clumpname));
    }

    if (info->posname) {
        switch (info->postype) {
        case 1:
            dmy = (ccDummyPosChunk*)ccs->GetChunkAdrsF(info->posname, 0);
            sceVu0CopyVector(pos, dmy->pos);
            break;
        case 2:
            dmy2 = (ccDummyPosRotChunk*)ccs->GetChunkAdrsF(info->posname, 0);
            sceVu0CopyVector(pos, dmy2->pos);
            sceVu0CopyVector(rot, dmy2->rot);
            break;
        }
    }

    clip = info->clip;
    type = info->type;

    if (anm) {
        anm->SetMatrix_PosRotZYX(pos, rot);
    }
    if (clump) {
        clump->SetMatrix_PosRotZYX(pos, rot);
    }
}

STATICOBJECT::~STATICOBJECT()
{
    if (anm) {
        delete anm;
    }
    if (clump) {
        delete clump;
    }
}

void STATICOBJECT::Draw()
{
    sceVu0FVECTOR lp, camPos;
    float l;

    cameraGetPos(camPos, camID);

    sceVu0SubVector(lp, camPos, pos);

    l = sqrt(lp[0] * lp[0] + lp[1] * lp[1]);

    if (l < clip || clip == 0.0f) {
        if (anm) {
            anm->AnimateForward();
            anm->Draw();
        }
        else {
            clump->Draw();
        }
    }
}

void STATICOBJECT::SetPos(float* p)
{
    sceVu0CopyVector(pos, p);

    if (anm) {
        anm->SetMatrix_PosRotZYX(pos, rot);
    }
    else {
        clump->SetMatrix_PosRotZYX(pos, rot);
    }
}

// ccModel::HitEnable without the hit-type store
static inline void EnableModelHit(ccModel* model)
{
    if (model->hit) {
        model->hit->HitEnable(0);
    }
}

STATICMODEL::STATICMODEL(ccStream* ccs, STATIC_MODEL_INFO* info)
{
    int i;
    ccDummyPosChunk* dmy;
    ccDummyPosRotChunk* dmy2;

    model = 0;
    for (i = 0; i < 3; i++) {
        pos[i] = 0.0f;
        rot[i] = 0.0f;
    }

    model = new ccModel((ccModelChunk*)ccs->GetChunkAdrsF(info->modelname, 0));

    if (model->hit) {
        EnableModelHit(model);
    }

    if (info->posname) {
        switch (info->postype) {
        case 1:
            dmy = (ccDummyPosChunk*)ccs->GetChunkAdrsF(info->posname, 0);
            sceVu0CopyVector(pos, dmy->pos);
            break;
        case 2:
            dmy2 = (ccDummyPosRotChunk*)ccs->GetChunkAdrsF(info->posname, 0);
            sceVu0CopyVector(pos, dmy2->pos);
            sceVu0CopyVector(rot, dmy2->rot);
            break;
        }
    }

    clip = info->clip;
    type = info->type;
}

STATICMODEL::~STATICMODEL()
{
    if (model) {
        delete model;
    }
}

// Fills a model's draw parameters for the active layer and draw environment
static inline void SetStaticDrawParam(ccDrawModelParam* p, float (*lw)[4], int prim)
{
    p->modifier = 0;
    p->local_world = (float (*)[4][4])lw;
    p->layer = ccLayer::active;
    p->view = p->layer->view;
    p->env = ccDrawEnv::active;
    p->transparency = 1.0f;
    p->tex1 = *(ulong*)&p->env->tex1;
    p->prim = prim;
}

void STATICMODEL::Draw()
{
    sceVu0FVECTOR lp;
    sceVu0FVECTOR camPos;
    StaticModelDrawScratch* s;
    cameraGetPos(camPos, camID);
    sceVu0SubVector(lp, camPos, pos);

    s = (StaticModelDrawScratch*)ccSpadAlloc(sizeof(StaticModelDrawScratch));

    sceVu0UnitMatrix(s->local_world);
    sceVu0TransMatrix(s->local_world, s->local_world, pos);

    SetStaticDrawParam(&s->param, s->local_world, 0x2C);

    model->Draw(&s->param);

    ccSys->spadAdrs = (upointer)s;
}

void STATICMODEL::DrawWithOutFog()
{
    sceVu0FVECTOR lp;
    float l;
    StaticModelDrawScratch* s;
    ccTransPosW2P(lp, pos);

    l = sqrt(lp[0] * lp[0] + lp[1] * lp[1]);

    if (l < clip || clip == 0.0f) {
        s = (StaticModelDrawScratch*)ccSpadAlloc(sizeof(StaticModelDrawScratch));

        sceVu0UnitMatrix(s->local_world);
        sceVu0TransMatrix(s->local_world, s->local_world, pos);

        SetStaticDrawParam(&s->param, s->local_world, 0xC);

        model->Draw(&s->param);

        ccSys->spadAdrs = (upointer)s;
    }
}

void STATICMODEL::SetPos(float* p)
{
    sceVu0CopyVector(pos, p);
    sceVu0FMATRIX hm;
    if (model->hit) {
        sceVu0UnitMatrix(hm);
        sceVu0TransMatrix(hm, hm, pos);
        model->SetHitMatrix(hm);
    }
}

void STATICMODEL::GetPos(float* p)
{
    sceVu0CopyVector(p, pos);
}
