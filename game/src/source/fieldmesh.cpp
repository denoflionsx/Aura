#include "libvu0.h"
#include "math.h"
#include "source/field.h"
#include "source/fieldmesh.h"
#include "source/player.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/syslayer.h"
#include "system/system.h"
#ifdef PC_PORT
#include "pc_vk_render.h"
#endif

// FAKEMATCH
static double DroppedDouble(double a, double b)
{
    return a + b;
}

FIELD_MESH::FIELD_MESH()
{
    disp = 1;
    model = 0;
    mx = my = 0;
    ofs_x = ofs_y = 0.0f;
    pos[0] = pos[1] = pos[2] = 0.0f;
    rot[0] = rot[1] = rot[2] = 0.0f;
    return;
}

FIELD_MESH::~FIELD_MESH()
{
    if (model) {
        delete model;
    }
}

void FIELD_MESH::SetParent(FIELD* p)
{
    parent = p;
}

void FIELD_MESH::SetClump(ccStream* ccs, char* name)
{
    model = new ccModel((ccModelChunk*)ccs->GetChunkAdrsF(name, 0));
    model->Duplicate(39);
}

struct S {
    sceVu0FMATRIX local_world;
    ccDrawModelParam param;
    float t;
};

static inline void SetParam(S* s, float t)
{
    s->param.modifier = 0;
    s->param.local_world = &s->local_world;
    s->param.layer = ccLayer::active;
    s->param.view = s->param.layer->view;
    s->param.env = ccDrawEnv::active;
    s->param.transparency = t;
    s->param.tex1 = *(ulong*)&s->param.env->tex1;
    s->param.prim = 0x2C;
}

void FIELD_MESH::draw()
{
    sceVu0FVECTOR tmp;
    sceVu0FVECTOR lp;
    float l;
    S* s;
    sceVu0CopyVector(tmp, pos);
    ccTransPosW2P(lp, tmp);
    ccTransPosP2W(wp, lp);

    ofs_x = lp[0];
    ofs_y = lp[1];

    if (dispSW) {

        l = sqrt(lp[0] * lp[0] + lp[1] * lp[1]);
        if (l < 8400.0f) {






            s = (S*)ccSpadAlloc(sizeof(S));


            sceVu0UnitMatrix(s->local_world);
            sceVu0TransMatrix(s->local_world, s->local_world, wp);



            if (l < 6700.0f) {
                s->t = 1.0f;
            }
            else {
                s->t = 7200.0f - l;
                s->t /= 500.0f;
            }


            SetParam(s, s->t);


            model->Draw(&s->param);

            ccSys->spadAdrs = (upointer)s;
        }
    }
}

static inline void SetVertexHeightFirst(FIELD_MESH* m, ccModelDmaVertex* v, int x, int y)
{
    float h;

    h = m->parent->GetHeight(x, y);
    if (h > m->maxz) {
        m->maxz = h;
    }

    if (h < m->minz) {
        m->minz = h;
    }

    h = h / m->model->vertexScale;
    h = 4096.0f * h;
    v->z = h;
}

static inline void SetVertexHeight(FIELD_MESH* m, ccModelDmaVertex* v, int x, int y)
{
    float h;

    h = m->parent->GetHeight(x, y);
    if (h > m->maxz) {
        m->maxz = h;
    }

    if (h < m->minz) {
        m->minz = h;
    }

    h = 4096.0f * (h / m->model->vertexScale);
    v->z = h;
}

static inline void SetVertexColor(FIELD_MESH* m, ccModelDmaColor* c, int x, int y)
{
    float col[4];

    m->parent->GetColor(col, x, y);
    c->r = col[0];
    c->g = col[1];
    c->b = col[2];
}

// FAKEMATCH
#pragma optimization_level 1
void FIELD_MESH::SetMESH2(int x, int y, int, int)
{
    ccMmat* mat;
    ccModelDmaVertex* vertexData;
    ccModelDmaNormal* normalData;
    ccModelDmaColor* colorData;



    mat = model->mmat;
    vertexData = mat->vertexData;
    normalData = mat->normalData;
    colorData = mat->colorData;






    minz = 5000.0f;
    maxz = -5000.0f;









    SetVertexHeightFirst(this, &vertexData[0], (x << 1), (y << 1) + 1);
    SetVertexHeight(this, &vertexData[1], (x << 1), (y << 1));
    SetVertexHeight(this, &vertexData[2], (x << 1) + 1, (y << 1) + 1);
    SetVertexColor(this, &colorData[0], (x << 1), (y << 1) + 1);
    SetVertexColor(this, &colorData[1], (x << 1), (y << 1));
    SetVertexColor(this, &colorData[2], (x << 1) + 1, (y << 1) + 1);


    SetVertexHeight(this, &vertexData[3], (x << 1) + 1, (y << 1));
    SetVertexHeight(this, &vertexData[4], (x << 1) + 1, (y << 1) + 1);
    SetVertexHeight(this, &vertexData[5], (x << 1), (y << 1));
    SetVertexColor(this, &colorData[3], (x << 1) + 1, (y << 1));
    SetVertexColor(this, &colorData[4], (x << 1) + 1, (y << 1) + 1);
    SetVertexColor(this, &colorData[5], (x << 1), (y << 1));

    SetVertexHeight(this, &vertexData[6], (x << 1) + 1, (y << 1) + 1);
    SetVertexHeight(this, &vertexData[7], (x << 1) + 1, (y << 1));
    SetVertexHeight(this, &vertexData[8], (x << 1) + 2, (y << 1) + 1);
    SetVertexColor(this, &colorData[6], (x << 1) + 1, (y << 1) + 1);
    SetVertexColor(this, &colorData[7], (x << 1) + 1, (y << 1));
    SetVertexColor(this, &colorData[8], (x << 1) + 2, (y << 1) + 1);

    SetVertexHeight(this, &vertexData[9], (x << 1) + 2, (y << 1));
    SetVertexHeight(this, &vertexData[10], (x << 1) + 2, (y << 1) + 1);
    SetVertexHeight(this, &vertexData[11], (x << 1) + 1, (y << 1));
    SetVertexColor(this, &colorData[9], (x << 1) + 2, (y << 1));
    SetVertexColor(this, &colorData[10], (x << 1) + 2, (y << 1) + 1);
    SetVertexColor(this, &colorData[11], (x << 1) + 1, (y << 1));


    SetVertexHeight(this, &vertexData[12], (x << 1), (y << 1) + 2);
    SetVertexHeight(this, &vertexData[13], (x << 1), (y << 1) + 1);
    SetVertexHeight(this, &vertexData[14], (x << 1) + 1, (y << 1) + 2);
    SetVertexColor(this, &colorData[12], (x << 1), (y << 1) + 2);
    SetVertexColor(this, &colorData[13], (x << 1), (y << 1) + 1);
    SetVertexColor(this, &colorData[14], (x << 1) + 1, (y << 1) + 2);

    SetVertexHeight(this, &vertexData[15], (x << 1) + 1, (y << 1) + 1);
    SetVertexHeight(this, &vertexData[16], (x << 1) + 1, (y << 1) + 2);
    SetVertexHeight(this, &vertexData[17], (x << 1), (y << 1) + 1);
    SetVertexColor(this, &colorData[15], (x << 1) + 1, (y << 1) + 1);
    SetVertexColor(this, &colorData[16], (x << 1) + 1, (y << 1) + 2);
    SetVertexColor(this, &colorData[17], (x << 1), (y << 1) + 1);

    SetVertexHeight(this, &vertexData[18], (x << 1) + 1, (y << 1) + 2);
    SetVertexHeight(this, &vertexData[19], (x << 1) + 1, (y << 1) + 1);
    SetVertexHeight(this, &vertexData[20], (x << 1) + 2, (y << 1) + 2);
    SetVertexColor(this, &colorData[18], (x << 1) + 1, (y << 1) + 2);
    SetVertexColor(this, &colorData[19], (x << 1) + 1, (y << 1) + 1);
    SetVertexColor(this, &colorData[20], (x << 1) + 2, (y << 1) + 2);

    SetVertexHeight(this, &vertexData[21], (x << 1) + 2, (y << 1) + 1);
    SetVertexHeight(this, &vertexData[22], (x << 1) + 2, (y << 1) + 2);
    SetVertexHeight(this, &vertexData[23], (x << 1) + 1, (y << 1) + 1);
    SetVertexColor(this, &colorData[21], (x << 1) + 2, (y << 1) + 1);
    SetVertexColor(this, &colorData[22], (x << 1) + 2, (y << 1) + 2);
    SetVertexColor(this, &colorData[23], (x << 1) + 1, (y << 1) + 1);


























    model->bbox->center[2] = (minz + maxz) / 2.0f;











    model->bbox->vertex[0][2] = minz;
    model->bbox->vertex[1][2] = maxz;
#ifdef PC_PORT
    PC_VkInvalidateMesh(mat);
#endif
}

#pragma optimization_level reset

static inline void PlaceMesh(FIELD_MESH* m, int x, int y, float dx, float dy)
{
    m->dispSW = 1;
    if (m->parent->check3[x][y] == 1) {
        m->dispSW = 0;
    }

    m->pos[0] += dx;
    m->pos[1] += dy;
    m->SetMESH2(x, y, 2, 2);
}

void FIELD_MESH::RelocateMesh(int x, int y)
{


















    mx = x;
    my = y;

    pos[0] = 600.0f + 1200.0f * x;
    pos[1] = 600.0f + 1200.0f * y;

    PlaceMesh(this, mx, my, 0.0f, 0.0f);
}
