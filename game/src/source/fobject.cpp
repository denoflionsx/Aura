#include "source/fobject.h"
#include "pc_vk_render.h"
#include "libvu0.h"
#include "math.h"
#include "source/field.h"
#include "source/player.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"

namespace {

// Field objects sit on a half-chip grid. Cancel player-relative roundoff before transforming the mesh.
float Field_Object_Position(float* position, float* local, float* world)
{
    ccTransPosW2P(local, world);
    ccTransPosP2W(position, local);
    position[0] = roundf(position[0]);
    position[1] = roundf(position[1]);
    return sqrt(local[0] * local[0] + local[1] * local[1]);
}

} // namespace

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

void FOBJECT::SetPosition2(int x, int y, int w, int h, FIELD* f, ccStream* ccs, const char* name, const char* anmname)
{
    float xpos, ypos;

    if (anmname) {
        anm = new ccAnm;
        anm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF(anmname, 0), 0);
        anm->AnimateForward();
    }
    else {
        clump = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF(name, 0));
    }

    f->SetObjectPosition2(x, y, w, h, clump, 0, 0.0f);

    xpos = FIELD::kChipUnits * x + FIELD::kChipUnits * w / 2.0f;
    ypos = FIELD::kChipUnits * y + FIELD::kChipUnits * h / 2.0f;

    wp[0] = xpos;
    wp[1] = ypos;
    wp[3] = 1.0f;

    mx = (int)(xpos / FIELD::kQuadUnits);
    my = (int)(ypos / FIELD::kQuadUnits);
}

void FOBJECT::Draw(float*)
{
    sceVu0FVECTOR local;
    const float fade = FIELD::Draw_Fade(Field_Object_Position(pos, local, wp));
    if (fade == 0.0f && PC_FieldRadius() > 8) {
        return;
    }

    if (clump) {
        clump->SetTransparency(fade);
        clump->SetMatrix_PosRotZYX(pos, rot);
        clump->SetHitMatrix(clump);
        clump->HitEnable();
        clump->Draw();
    }
    else {
        anm->AnimateForward();
        anm->localtp = fade;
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
    if (clump) {
        if (!flag) {
            delete clump;
        }
    }
    if (anm) {
        delete anm;
    }
}

void FOBJECT2::SetPosition2(int x, int y, int w, int h, FIELD* f, ccStream* ccs, const char* name, const char* anmname)
{
    float xpos, ypos;
    int j;
    int i;
    flag = 0;
    this->w = w * FIELD::kChipUnits;
    this->h = h * FIELD::kChipUnits;

    if (anmname) {
        anm = new ccAnm;
        anm->SetAnm((ccAnmChunk*)ccs->GetChunkAdrsF(anmname, 0), 0);
        anm->AnimateForward();
    }
    else {
        clump = new ccClump((ccClumpChunk*)ccs->GetChunkAdrsF(name, 0));
    }

    xpos = FIELD::kChipUnits * x + FIELD::kChipUnits * w / 2.0f;
    ypos = FIELD::kChipUnits * y + FIELD::kChipUnits * h / 2.0f;

    wp[0] = xpos;
    wp[1] = ypos;
    wp[3] = 1.0f;

    for (j = y; j < h + y; j++) {
        for (i = x; i < w + x; i++) {
            f->check[i][j] = 1;
        }
    }

    mx = (int)(xpos / FIELD::kQuadUnits);
    my = (int)(ypos / FIELD::kQuadUnits);
}

void FOBJECT2::Draw()
{
    sceVu0FVECTOR position;
    const float distance = Field_Object_Position(position, lp, wp);
    const bool expanded = PC_FieldRadius() > 8;
    const float fade = expanded ? FIELD::Draw_Fade(distance) : fminf(1.0f, (9600.0f - distance) / 1000.0f);
    if (expanded ? fade <= 0.0f : distance > 9600.0f) {
        if (clump) {
            clump->HitDisable();
        }
        disp = 0;
        return;
    }

    disp = 1;
    sceVu0CopyVector(pos, position);
    pos[3] = 1.0f;
    rot[3] = 1.0f;
    if (anm) {
        anm->AnimateForward();
        anm->localtp = fade;
        anm->SetMatrix_PosRotZYX(pos, rot);
        anm->HitEnable();
        anm->SetHitMatrix();
        anm->Draw();
    }
    else if (clump) {
        clump->SetTransparency(fade);
        clump->SetMatrix_PosRotZYX(pos, rot);
        clump->SetHitMatrix(clump);
        clump->HitEnable();
        clump->Draw();
    }
    else if (model) {
        FIELD::Draw_Model(model, pos, expanded ? fade : 1.0f);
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

void FCOVER::SetPosition(int, int, int t, FIELD*, ccStream* ccs, const char* name, float z)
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

void FCOVER::Draw(float* position)
{
    if (model) {
        sceVu0FVECTOR local;
        ccTransPosW2P(local, position);
        const float distance = sqrt(local[0] * local[0] + local[1] * local[1]);
        FIELD::Draw_Model(model, position, FIELD::Draw_Fade(distance));
    }
}
