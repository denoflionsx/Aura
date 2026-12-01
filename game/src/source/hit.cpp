#include "portability.h"
#include "source/hit.h"

#include "source/mother.h"
#include "source/player.h"
#include "source/world_man.h"
#include "source/vector.h"

#include "system/libhit.h"
#include "system/system.h"

#include "libvu0.h"

namespace {

struct LandHitCheckScratch {
    sceVu0FVECTOR mesh;
    sceVu0FVECTOR model;
    sceVu0FVECTOR s;
    sceVu0FVECTOR mp;
};

struct LandHitCheck2Scratch {
    sceVu0FVECTOR s;
    sceVu0FVECTOR e;
    sceVu0FVECTOR mp;
};

} // namespace

void initHitCheck()
{
    int area = game->GetArea();
    int areaPrev = game->GetAreaPrev();

    if (areaPrev == -1 || area == 0 || (area == 1 && areaPrev == 0)) {
        initHitCheck1();
    }
}

float ccLandHitCheck(float* pos, unsigned int mask)
{
    float d;
    float resultZ;
    LandHitCheckScratch* sp;

    sp = (LandHitCheckScratch*)ccSpadAlloc(sizeof(LandHitCheckScratch));

    ccTransPosW2M(sp->mp, pos);

    sceVu0CopyVector(sp->s, sp->mp);
    sceVu0CopyVector(sp->model, sp->mp);

    sp->s[2] += 105.0f;
    sp->model[2] -= 1000.0f;

    d = ccHitCheckLM2(sp->s, sp->model, mask);
    if (d == -1.0f) {
        sp->model[2] = sp->mp[2];
    }

    switch (game->area) {
    case 0:
        resultZ = sp->model[2];
        break;

    case 2:
        resultZ = sp->model[2];
        break;

    case 1:
        if (!worldman->CheckEventArea()) {
            if (d == -1.0f) {
                sceVu0CopyVector(sp->mesh, sp->mp);
                sp->mesh[3] = 1.0f;
                resultZ = sp->mesh[2] = ccSetGroundHeight(sp->mesh[0], sp->mesh[1]);

                if (resultZ < 0.0f) {
                    resultZ = sp->mesh[2] = sp->mp[2];
                }

                sceVu0CopyVector(hitResultNearest.cp, sp->mesh);
                ZERO_VECTOR(hitResultNearest.nv);
                hitResultNearest.nv[2] = 1.0f;
                hitResultNearest.dist = 0.0f;
                hitResultNearest.model = 0;
                hitResultNearest.face.attlibute = worldman->defSE | 0x20000F0F;
                if (hitResult.size() == 0) {
                    hitResult.resize(1);
                }
                hitResult[0] = hitResultNearest;
                hitResultNum = 1;
            }
            else {
                resultZ = sp->model[2];
            }
        }
        else {
            resultZ = sp->model[2];
        }
        break;

    default:
        resultZ = sp->model[2];
        break;
    }

    ccSys->spadAdrs = (upointer)sp;
    return resultZ;
}

float ccLandHitCheck2(float* pos, float offsetZ, unsigned int mask)
{
    float d;
    float d2;
    float z;
    LandHitCheck2Scratch* sp;
    float result;
    result = 9900.0f;

    sp = (LandHitCheck2Scratch*)ccSpadAlloc(sizeof(LandHitCheck2Scratch));

    ccTransPosW2M(sp->mp, pos);

    sceVu0CopyVector(sp->s, sp->mp);
    sceVu0CopyVector(sp->e, sp->s);
    z = sp->e[2] += offsetZ;

    d = ccHitCheckLM2(sp->s, sp->e, mask);

    if (game->area == 1) {
        if (!worldman->CheckEventArea()) {
            d2 = ccSetGroundHeight(sp->mp[0], sp->mp[1]);

            if (d == -1.0f) {
                if (!(d2 < z)) {
                    result = d2;
                }
            }

            else if (!(d2 < z) && !(d2 <= sp->e[2])) {
                result = d2;
            }

            else if (!(sp->e[2] < z) && !(sp->e[2] <= d2)) {
                result = sp->e[2];
            }

            if (result != -1.0f) {
                goto end;
            }
        }
    }
    if (d != -1.0f && !(sp->e[2] < z)) {
        result = sp->e[2];
    }
end:

    ccSys->spadAdrs = (upointer)sp;

    return result;
}
