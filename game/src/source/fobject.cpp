#include "libvu0.h"
#include "math.h"
#include "source/field.h"
#include "source/fobject.h"
#include "source/player.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/syslayer.h"
#include "system/system.h"

// FAKEMATCH
static double DroppedDouble(double a, double b)
{
    return a + b;
}

inline float FadeValue(float l)
{
    float t;

    if (l < 6700.0f) {
        t = 1.0f;
    }
    else {
        t = 7200.0f - l;
        t /= 500.0f;
    }

    return t;
}

inline void SetFade(ccCoord* c, float l)
{
    c->localtp = FadeValue(l);
}

inline float FadeValue2(float l)
{
    float t;

    if (l < 8600.0f) {
        t = 1.0f;
    }
    else {
        t = 9600.0f - l;
        t /= 1000.0f;
    }

    return t;
}

inline void SetFade2(ccCoord* c, float l)
{
    c->localtp = FadeValue2(l);
}

inline void SetDrawParam(ccDrawModelParam* p, float (*lw)[4], float t)
{
    p->modifier = 0;
    p->local_world = (float (*)[4][4])lw;
    p->layer = ccLayer::active;
    p->view = p->layer->view;
    p->env = ccDrawEnv::active;
    p->transparency = t;
    p->tex1 = *(ulong*)&p->env->tex1;
    p->prim = 0x2C;
}

FOBJECT::FOBJECT()
{
    type = 1;
    clump = 0;
    anm = 0;
    pos[0] = pos[1] = pos[2] = 0.0f;
    rot[0] = rot[1] = rot[2] = 0.0f;
}

FOBJECT::~FOBJECT()
{
    if (clump) {
        delete clump;
    }

    if (anm) {
        delete anm;
    }
}

void FOBJECT::SetPosition2(int x, int y, int w, int h, FIELD* f, ccStream* ccs, char* name, char* anmname)
{
    float xpos;
    float ypos;

    if (anmname) {
        anm = new ccAnm;
        anm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF(anmname, 0), 0);
        anm->AnimateForward();
    }
    else {
        clump = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF(name, 0));
    }

    f->SetObjectPosition2(x, y, w, h, clump, 0, 0.0f);
    xpos = 1200.0f * x + 1200.0f * w / 2.0f;
    ypos = 1200.0f * y + 1200.0f * h / 2.0f;
    wp[0] = xpos;
    wp[1] = ypos;
    wp[3] = 1.0f;
    mx = (int)(xpos / 600.0f);
    my = (int)(ypos / 600.0f);
}

void FOBJECT::Draw(float*)
{
    float len;
    sceVu0FVECTOR lp;

    ccTransPosW2P(lp, wp);
    ccTransPosP2W(pos, lp);
    len = sqrt(lp[0] * lp[0] + lp[1] * lp[1]);
    if (clump) {
        clump->SetTransparency(FadeValue(len));
        clump->SetMatrix_PosRotZYX(pos, rot);
        clump->SetHitMatrix(clump);
        clump->HitEnable();
        clump->Draw();
    }
    else {
        anm->AnimateForward();
        SetFade(anm, len);
        anm->SetMatrix_PosRotZYX(pos, rot);
        anm->SetHitMatrix();
        anm->HitEnable();
        anm->Draw();
    }
}

FOBJECT2::FOBJECT2()
{
    type = 0;
    flag = 0;
    clump = 0;
    anm = 0;
    model = 0;
    pos[0] = pos[1] = pos[2] = 0.0f;
    rot[0] = rot[1] = rot[2] = 0.0f;
}

FOBJECT2::~FOBJECT2()
{
    if (model) {
        delete model;
    }

    if (clump && !flag) {
        delete clump;
    }

    if (anm) {
        delete anm;
    }
}

void FOBJECT2::SetPosition2(int x, int y, int w, int h, FIELD* f, ccStream* ccs, char* name, char* anmname)
{
    float xpos;
    float ypos;
    int j;
    int i;

    flag = 0;
    if (anmname) {
        anm = new ccAnm;
        anm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF(anmname, 0), 0);
        anm->AnimateForward();
    }
    else {
        clump = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF(name, 0));
    }

    xpos = 1200.0f * x + 1200.0f * w / 2.0f;
    ypos = 1200.0f * y + 1200.0f * h / 2.0f;
    wp[0] = xpos;
    wp[1] = ypos;
    wp[3] = 1.0f;
    for (j = y; j < h + y; j++) {
        for (i = x; i < w + x; i++) {
            f->check[i][j] = 1;
        }
    }

    mx = (int)(xpos / 600.0f);
    my = (int)(ypos / 600.0f);
}

void FOBJECT2::Draw()
{
    struct S {
        sceVu0FMATRIX local_world;
        ccDrawModelParam param;
    };
    float x;
    float y;
    float l;
    sceVu0FVECTOR tmp;
    S* s;

    sceVu0CopyVector(tmp, wp);
    ccTransPosW2P(lp, tmp);
    ccTransPosP2W(tmp, lp);
    disp = 1;
    l = sqrt(lp[0] * lp[0] + lp[1] * lp[1]);
    x = lp[0];
    y = lp[1];
    if (l > 9600.0f) {
        if (clump) {
            clump->HitDisable();
        }

        disp = 0;
    }
    else {
        pos[0] = tmp[0];
        pos[1] = tmp[1];
        pos[2] = tmp[2];
        pos[3] = 1.0f;
        rot[3] = 1.0f;
        if (clump || anm) {
            if (anm) {
                anm->AnimateForward();
                SetFade2(anm, l);
                anm->SetMatrix_PosRotZYX(pos, rot);
                anm->HitEnable();
                anm->SetHitMatrix();
                anm->Draw();
            }
            else {
                clump->SetTransparency(FadeValue2(l));
                clump->SetMatrix_PosRotZYX(pos, rot);
                clump->SetHitMatrix(clump);
                clump->HitEnable();
                clump->Draw();
            }
        }
        else if (model) {
            s = (S*)ccSpadAlloc(sizeof(S));
            sceVu0UnitMatrix(s->local_world);
            sceVu0TransMatrix(s->local_world, s->local_world, pos);
            s->param.modifier = 0;
            s->param.local_world = (float (*)[4][4])s->local_world;
            s->param.layer = ccLayer::active;
            s->param.view = s->param.layer->view;
            s->param.env = ccDrawEnv::active;
            s->param.transparency = 1.0f;
            s->param.tex1 = *(ulong*)&s->param.env->tex1;
            s->param.prim = 0x2C;
            model->Draw(&s->param);
            ccSys->spadAdrs = (upointer)s;
        }
    }
}

void FOBJECT2::HitEnable()
{
    if (clump || anm) {
        if (anm) {
            anm->SetTransMatrix(wp);
            anm->HitEnable();
            anm->SetHitMatrix();
        }
        else {
            clump->SetTransMatrix(wp);
            clump->SetHitMatrix(clump);
            clump->HitEnable();
        }
    }
}

FCOVER::FCOVER()
{
    type = 0;
    pos[0] = pos[1] = pos[2] = 0.0f;
    rot[0] = rot[1] = rot[2] = 0.0f;
    model = 0;
}

FCOVER::~FCOVER()
{
    if (model) {
        delete model;
    }
}

void FCOVER::SetPosition(int, int, int t, FIELD*, ccStream* ccs, char* name, float z)
{
    model = new ccModel((ccModelChunk*)ccs->GetChunkAdrsF(name, 0));
    model->Duplicate(0x27);
    switch (t) {
    case 0:
        pos[0] = -300.0f;
        pos[1] = -300.0f;
        break;
    case 1:
        pos[0] = 300.0f;
        pos[1] = -300.0f;
        break;
    case 2:
        pos[0] = -300.0f;
        pos[1] = 300.0f;
        break;
    case 3:
        pos[0] = 300.0f;
        pos[1] = 300.0f;
        break;
    }

    z = 2.5f;
    pos[2] = z;
}

void FCOVER::Draw(float* p)
{
    struct S {
        sceVu0FMATRIX local_world;
        ccDrawModelParam param;
        float t;
    };
    sceVu0FVECTOR lp;
    float l;
    S* s;

    if (model) {
        ccTransPosW2P(lp, p);
        l = sqrt(lp[0] * lp[0] + lp[1] * lp[1]);
        if (l <= 7200.0f) {
            s = (S*)ccSpadAlloc(sizeof(S));
            sceVu0UnitMatrix(s->local_world);
            sceVu0TransMatrix(s->local_world, s->local_world, p);
            if (l < 6700.0f) {
                s->t = 1.0f;
            }
            else {
                s->t = 7200.0f - l;
                s->t /= 500.0f;
            }

            SetDrawParam(&s->param, s->local_world, s->t);
            model->Draw(&s->param);
            ccSys->spadAdrs = (upointer)s;
        }
    }
}
