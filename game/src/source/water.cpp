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

#pragma optimization_level 4

// FAKEMATCH
static double DroppedDouble(double a, double b)
{
    return a + b;
}

void waterUVModifi(ccObj* obj)
{
    struct S {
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
    S* s;
    if (obj->CheckBoundingBox()) {
















        s = (S*)ccSpadAlloc(sizeof(S));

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
            s->u -= 1792.0f;
            s->v -= 1824.0f;









            s->u /= 512.0f;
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
    struct S {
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
    S* s;
    if (!obj->CheckBoundingBox()) {
        return 0;
    }

















    s = (S*)ccSpadAlloc(sizeof(S));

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
        s->u -= 1792.0f;
        s->v -= 1824.0f;









        s->u /= 512.0f;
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
