#include "libvu0.h"
#include "math.h"
#include "system/libcc3d.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/system.h"
#ifdef PC_PORT
#include "portability.h"
#include "pc_vk_render.h"
#endif

namespace {

struct WaterUVScratch {
    int i;
    float u;
    float v;
    int vertexNum;
    ccModel* model;
    ccMmat* mat;
    ccModelDmaVertex* vertexData;
    ccModelDmaST* stData;
    sceVu0FVECTOR vec;
    sceVu0FVECTOR wvec;
    sceVu0IVECTOR svec;
    sceVu0FVECTOR pos;
    sceVu0FMATRIX wsMatrix;
    float scale;
};

struct WaterUVClipScratch {
    int i;
    float u;
    float v;
    float l;
    int vertexNum;
    ccModel* model;
    ccMmat* mat;
    ccModelDmaVertex* vertexData;
    ccModelDmaST* stData;
    sceVu0FVECTOR vec;
    sceVu0FVECTOR wvec;
    sceVu0IVECTOR svec;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR wp;
    sceVu0FMATRIX wsMatrix;
    float scale;
};

} // namespace

// The texture window width. Its integer initializer keeps it a loaded object, not a folded literal.
const float waterWidth = 512;

void waterUVModifi(ccObj* obj)
{
    WaterUVScratch* s;
    if (obj->CheckBoundingBox()) {
        s = (WaterUVScratch*)ccSpadAlloc(sizeof(WaterUVScratch));

        sceVu0CopyVector(s->pos, obj->matrix[3]);

        s->model = obj->model;
        s->mat = s->model->mmat;
        s->vertexNum = s->mat->vertexNum;
        s->vertexData = s->mat->vertexData;
        s->stData = obj->model->mmat->stData;

        s->i = 0;

        s->scale = s->model->vertexScale / 4096.0f;

        sceVu0CopyMatrix(s->wsMatrix, sysLayer.view->world_screen);

        while (s->vertexNum) {
            s->vec[0] = s->vertexData[s->i].x;
            s->vec[1] = s->vertexData[s->i].y;
            s->vec[2] = s->vertexData[s->i].z;
            sceVu0ScaleVector(s->vec, s->vec, s->scale);
            s->vec[3] = 1.0f;

            sceVu0ApplyMatrix(s->wvec, obj->lwMatrix, s->vec);

            sceVu0RotTransPers(s->svec, s->wsMatrix, s->wvec, 0);

            s->u = s->svec[0] / 16;
            s->v = s->svec[1] / 16;
            s->u -= 2048.0f - waterWidth / 2.0f;
            s->v -= 1824.0f;
            if (s->u < 0.0f) {
                s->u = 0.0f;
            }
            else if (s->u > waterWidth) {
                s->u = waterWidth;
            }
            if (s->v < 0.0f) {
                s->v = 0.0f;
            }
            else if (s->v > 448.0f) {
                s->v = 448.0f;
            }

            s->u /= waterWidth;
            s->v /= 448.0f;
#ifdef PC_PORT
            // Off-screen vertices have negative coordinates; the PS2's conversion makes them 0.
            s->stData[s->i].s = pc_fptoui(256.0f * s->u);
            s->stData[s->i].t = pc_fptoui(256.0f * s->v);
#else
            s->stData[s->i].s = 256.0f * s->u;
            s->stData[s->i].t = 256.0f * s->v;
#endif
            s->i++;
            s->vertexNum--;
        }
#ifdef PC_PORT
        PC_VkMarkDynamicMmat(s->mat);
#endif

        ccSys->spadAdrs = (upointer)s;
    }
}

int waterUVModifi2(ccObj* obj, float* camPos, float clp)
{
    WaterUVClipScratch* s;
    if (!obj->CheckBoundingBox()) {
        return 0;
    }

    s = (WaterUVClipScratch*)ccSpadAlloc(sizeof(WaterUVClipScratch));

    sceVu0CopyVector(s->pos, obj->matrix[3]);
    sceVu0SubVector(s->wp, camPos, s->pos);

    s->l = sqrt(s->wp[0] * s->wp[0] + s->wp[1] * s->wp[1]);

    if (s->l > clp) {
        ccSys->spadAdrs = (upointer)s;
        return 0;
    }

    s->model = obj->model;
    s->mat = s->model->mmat;
    s->vertexNum = s->mat->vertexNum;
    s->vertexData = s->mat->vertexData;
    s->stData = obj->model->mmat->stData;

    s->i = 0;

    s->scale = s->model->vertexScale / 4096.0f;

    sceVu0CopyMatrix(s->wsMatrix, sysLayer.view->world_screen);

    while (s->vertexNum) {
        s->vec[0] = s->vertexData[s->i].x;
        s->vec[1] = s->vertexData[s->i].y;
        s->vec[2] = s->vertexData[s->i].z;
        sceVu0ScaleVector(s->vec, s->vec, s->scale);
        s->vec[3] = 1.0f;

        sceVu0ApplyMatrix(s->wvec, obj->lwMatrix, s->vec);

        sceVu0RotTransPers(s->svec, s->wsMatrix, s->wvec, 0);

        s->u = s->svec[0] / 16;
        s->v = s->svec[1] / 16;
        s->u -= 2048.0f - waterWidth / 2.0f;
        s->v -= 1824.0f;
        if (s->u < 0.0f) {
            s->u = 0.0f;
        }
        else if (s->u > waterWidth) {
            s->u = waterWidth;
        }
        if (s->v < 0.0f) {
            s->v = 0.0f;
        }
        else if (s->v > 448.0f) {
            s->v = 448.0f;
        }

        s->u /= waterWidth;
        s->v /= 448.0f;
#ifdef PC_PORT
        s->stData[s->i].s = pc_fptoui(256.0f * s->u);
        s->stData[s->i].t = pc_fptoui(256.0f * s->v);
#else
        s->stData[s->i].s = 256.0f * s->u;
        s->stData[s->i].t = 256.0f * s->v;
#endif
        s->i++;
        s->vertexNum--;
    }
#ifdef PC_PORT
    PC_VkMarkDynamicMmat(s->mat);
#endif

    ccSys->spadAdrs = (upointer)s;
    return 1;
}
