// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 1034 after 335
#pragma name_counter 2039 after 753
#pragma name_counter 3922 after 2011
#pragma name_counter 5149 after 2772
#pragma name_counter 6556 after 4030
#define LIBCC3D_IMPL

#include "cchalt.h"
#include "math.h"
#include "portability.h"
#include "system/syshelper.h"
#include "system/anmctrl.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/sysblt.h"
#include "system/syslayer.h"
#include "system/sysmem.h"
#include "system/sysview.h"
#include "system/system.h"
#include "system/sysframe.h"
#include "system/thread.h"
#include "source/vector.h"
#include "system/sysdl.h"
#include "pc_render.h"

extern const ulong alphaBlendTbl[];

#pragma optimization_level 4

// Null while unresolved
static inline ccChunkBasis* GetChunk(ccChunkIndex* index)
{
    if (index->chunk == 0 || index->chunk == (ccChunkBasis*)4) {
        goto none;
    }

    return index->chunk;
none:
    return 0;
}

// VU1 entry points, from ccInitDL.dsm
extern unsigned int mc01_Start00[];
extern unsigned int mc01_Start01[];
extern unsigned int mc02_Start00[];
extern unsigned int mc02_Start01[];
extern unsigned int mc_SetObjParam[];
extern unsigned int mc_SetMatrix[];
extern unsigned int mc_DrawTriFast[];
extern unsigned int mc_DrawTriSFast[];
extern unsigned int mc_DrawTriL[];
extern unsigned int mc_DrawTriLC[];
extern unsigned int mc03_SetParam[];
// VU0 bounding-box test entry point
extern unsigned int mc0_CheckBoundingBox[];

// Unused; retail's link dropped them
unsigned short objaref;
sceVu0FVECTOR frontVector;
sceVu0FVECTOR lightVector = { 0.0f, 0.0f, -1.0f, 0.0f };
// Unused; retail's link dropped it
sceVu0FVECTOR cameraVector;

void ccClutChunk::Init(ccChunkIndex* index, ccClutChunkDesc* desc)
{
    this->index = index;
    bltData = 0;
    bltGrpChunk = 0;
    dupBltData = 0;
    dupGrpChunk = 0;
    *(ulong*)&tex0 = SCE_GS_SET_TEX0(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1);
    SetBltData(desc);
}

ccClutChunk::~ccClutChunk()
{
    if (dupBltData && bltData) {
        delete bltData;
    }
    if (dupGrpChunk && bltGrpChunk) {
        bltGrpChunk->DelChunk(this);
    }
}

void ccClutChunk::AddBltGrp(ccChunkIndex* index)
{

    bltGrpChunk = ccBltGrpChunk::SearchChunk(index);
    bltGrpChunk->AddChunk(this);
    dupGrpChunk = 1;
}

void ccClutChunk::SetBltData(ccClutChunkDesc* desc)
{

    if (desc->psm == SCE_GS_PSMT8) {
        w = 16;
        h = 16;
    }
    else {
        w = 8;
        h = 2;
    }



    flag = desc->flag & 5;
    cpsm = desc->cpsm;
    psm = desc->psm;

    tex0.CPSM = desc->cpsm;



    if (dupBltData && bltData) {
        delete bltData;
    }

    dupBltData = 1;
    bltData = new ccBltData;
    bltData->Init(1, desc->cpsm, w, h);


    SetBuffAdrs(desc->pos.x, desc->pos.y);
}

void ccClutChunk::DelBltData()
{
    if (bltData && dupBltData) {
        delete bltData;
    }
    bltData = 0;
    dupBltData = 0;

    flag &= ~3;
}

inline void ccClutChunk::SetBuffAdrs(short adrs)
{
    if (bltData) {
        bltData->SetBuffAdrs(adrs);
    }

    tex0.CBP = adrs;
}

void ccClutChunk::SetBuffAdrs(short fx, short fy)
{
    SetBuffAdrs(ccGetBuffAdrs(cpsm, fx, fy));
}

ccClutRoll::~ccClutRoll()
{
    ClearRollRange();
}

void ccClutRoll::ClearRollRange()
{
    if (data) {
        ccFree(data);
        data = 0;
    }
    clutChunk = 0;
    start = 0;
    end = 0;
}

void ccTexChunk::Init(ccChunkIndex* index, ccChunkIndex* clutIndex, ccTexChunkDesc* desc)
{
    this->index = index;
    this->clutIndex = clutIndex;
    bltData = 0;
    bltGrpChunk = 0;
    dupBltData = 0;
    dupGrpChunk = 0;
    SetBltData(desc);
}

ccTexChunk::~ccTexChunk()
{
    if (dupBltData && bltData) {
        delete[] bltData;
    }
    if (dupGrpChunk && bltGrpChunk) {
        bltGrpChunk->DelChunk(this);
    }
}

void ccTexChunk::AddBltGrp(ccChunkIndex* index)
{

    bltGrpChunk = ccBltGrpChunk::SearchChunk(index);
    bltGrpChunk->AddChunk(this);
    dupGrpChunk = 1;
}

void ccTexChunk::SetBltData(ccTexChunkDesc* desc)
{


    unsigned short w = 1 << desc->tw;
    unsigned short h = 1 << desc->th;
    int i;










    flag = desc->flag & 0x1D;
    this->w = w;
    this->h = h;
    mipmap = desc->mipmap;
    psm = desc->psm;
    aref = desc->aref;
    tw = desc->tw;
    th = desc->th;



    if (desc->flag & 0x10) {
        *(ulong*)&clamp = 5;
    }
    else {
        *(ulong*)&clamp = 0;
    }



    if (dupBltData && bltData) {
        delete[] bltData;
    }

    if (~desc->flag & 0x40) {
        bltData = new ccBltData[mipmap + 1];
        for (i = 0; i <= mipmap; i++) {
            bltData[i].Init(0, desc->psm, w, h);
            w >>= 1;
            h >>= 1;
        }
        dupBltData = 1;
    }
    else {
        bltData = 0;
        dupBltData = 0;
    }


    SetBuffAdrs(desc->pos);
}

void ccTexChunk::DelBltData()
{
    if (dupBltData && bltData) {
        delete[] bltData;
    }
    dupBltData = 0;
    bltData = 0;
    flag &= ~3;
}

// One buffer address per mip level
void ccTexChunk::SetBuffAdrs(short* buffAdrs)
{
    unsigned int i;
    unsigned short w;
    if (bltData) {
        for (i = 0; i <= mipmap; i++) {
            bltData[i].SetBuffAdrs(buffAdrs[i]);
        }
    }


    w = 1 << tw;

    for (i = 0; i <= mipmap; i++) {
        switch (i) {
        case 0:
            *(ulong*)&tex0 = SCE_GS_SET_TEX0(buffAdrs[0], ccGetTexTransW(psm, w), psm, tw, th, 1, 0, 0, 0, 0, 0, 0);
            *(ulong*)&tex1 = SCE_GS_SET_TEX1(0, mipmap, 0, 0, 0, 0, 0);
            *(ulong*)&miptbp1 = 0;
            break;
        case 1:
            miptbp1.TBP1 = buffAdrs[1];
            miptbp1.TBW1 = ccGetTexTransW(psm, w);
            break;
        case 2:
            miptbp1.TBP2 = buffAdrs[2];
            miptbp1.TBW2 = ccGetTexTransW(psm, w);
            break;
        case 3:
            miptbp1.TBP3 = buffAdrs[3];
            miptbp1.TBW3 = ccGetTexTransW(psm, w);
            break;
        }
        w >>= 1;
    }
}

void ccTexChunk::SetBuffAdrs(ccBuffPos* buffPos)
{
    short buffAdrs[4];
    int i;
    for (i = 0; i <= mipmap; i++) {
        buffAdrs[i] = ccGetBuffAdrs(psm, buffPos[i].x, buffPos[i].y);
    }
    SetBuffAdrs(buffAdrs);
}

ccAnmChunk::~ccAnmChunk()
{
    int i;
    for (i = 0; i < indexNum; i++) {
        if (indexTbl[i].ctrl) {
            // Fixed channels point into the frame data.
            // Keyed channels own their interpolation tables.
            switch (indexTbl[i].ctrl->ccstag) {
            case 0x102: {
                ccAnmObjCtrl* ctrl = static_cast<ccAnmObjCtrl*>(indexTbl[i].ctrl);

                if (ctrl->trans != 0 && ctrl->flag.trans != 1) {
                    ccFree(ctrl->trans);
                }
                if (ctrl->rot != 0 && ctrl->flag.rot != 1) {
                    ccFree(ctrl->rot);
                }
                if (ctrl->scale != 0 && ctrl->flag.scale != 1) {
                    ccFree(ctrl->scale);
                }
                if (ctrl->tp != 0 && ctrl->flag.tp != 1) {
                    ccFree(ctrl->tp);
                }

                delete ctrl;
            } break;
            case 0x202: {
                ccAnmMatCtrl* ctrl = static_cast<ccAnmMatCtrl*>(indexTbl[i].ctrl);

                if (ctrl->upos != 0 && ctrl->flag.upos != 1) {
                    ccFree(ctrl->upos);
                }
                if (ctrl->vpos != 0 && ctrl->flag.vpos != 1) {
                    ccFree(ctrl->vpos);
                }

                delete ctrl;
            } break;
            case 0x603: {
                ccAnmDistantLightCtrl* ctrl = static_cast<ccAnmDistantLightCtrl*>(indexTbl[i].ctrl);

                if (ctrl->rot != 0 && ctrl->flag.rot != 1) {
                    ccFree(ctrl->rot);
                }
                if (ctrl->color != 0 && ctrl->flag.color != 1) {
                    ccFree(ctrl->color);
                }
                if (ctrl->intensity != 0 && ctrl->flag.intensity != 1) {
                    ccFree(ctrl->intensity);
                }

                delete ctrl;
                break;
            }
            case 0x605: {
                ccAnmDirectLightCtrl* ctrl = static_cast<ccAnmDirectLightCtrl*>(indexTbl[i].ctrl);

                if (ctrl->trans != 0 && ctrl->flag.trans != 1) {
                    ccFree(ctrl->trans);
                }
                if (ctrl->rot != 0 && ctrl->flag.rot != 1) {
                    ccFree(ctrl->rot);
                }
                if (ctrl->color != 0 && ctrl->flag.color != 1) {
                    ccFree(ctrl->color);
                }
                if (ctrl->intensity != 0 && ctrl->flag.intensity != 1) {
                    ccFree(ctrl->intensity);
                }
                if (ctrl->farDownStart != 0 && ctrl->flag.farDownStart != 1) {
                    ccFree(ctrl->farDownStart);
                }
                if (ctrl->farDownEnd != 0 && ctrl->flag.farDownEnd != 1) {
                    ccFree(ctrl->farDownEnd);
                }
                if (ctrl->hotSpot != 0 && ctrl->flag.hotSpot != 1) {
                    ccFree(ctrl->hotSpot);
                }
                if (ctrl->fallOff != 0 && ctrl->flag.fallOff != 1) {
                    ccFree(ctrl->fallOff);
                }

                delete ctrl;
                break;
            }
            case 0x607: {
                ccAnmSpotLightCtrl* ctrl = static_cast<ccAnmSpotLightCtrl*>(indexTbl[i].ctrl);

                if (ctrl->trans != 0 && ctrl->flag.trans != 1) {
                    ccFree(ctrl->trans);
                }
                if (ctrl->rot != 0 && ctrl->flag.rot != 1) {
                    ccFree(ctrl->rot);
                }
                if (ctrl->color != 0 && ctrl->flag.color != 1) {
                    ccFree(ctrl->color);
                }
                if (ctrl->intensity != 0 && ctrl->flag.intensity != 1) {
                    ccFree(ctrl->intensity);
                }
                if (ctrl->farDownStart != 0 && ctrl->flag.farDownStart != 1) {
                    ccFree(ctrl->farDownStart);
                }
                if (ctrl->farDownEnd != 0 && ctrl->flag.farDownEnd != 1) {
                    ccFree(ctrl->farDownEnd);
                }
                if (ctrl->hotSpot != 0 && ctrl->flag.hotSpot != 1) {
                    ccFree(ctrl->hotSpot);
                }
                if (ctrl->fallOff != 0 && ctrl->flag.fallOff != 1) {
                    ccFree(ctrl->fallOff);
                }

                delete ctrl;
                break;
            }
            case 0x609: {
                ccAnmOmniLightCtrl* ctrl = static_cast<ccAnmOmniLightCtrl*>(indexTbl[i].ctrl);

                if (ctrl->trans != 0 && ctrl->flag.trans != 1) {
                    ccFree(ctrl->trans);
                }
                if (ctrl->color != 0 && ctrl->flag.color != 1) {
                    ccFree(ctrl->color);
                }
                if (ctrl->intensity != 0 && ctrl->flag.intensity != 1) {
                    ccFree(ctrl->intensity);
                }
                if (ctrl->farDownStart != 0 && ctrl->flag.farDownStart != 1) {
                    ccFree(ctrl->farDownStart);
                }
                if (ctrl->farDownEnd != 0 && ctrl->flag.farDownEnd != 1) {
                    ccFree(ctrl->farDownEnd);
                }

                delete ctrl;
                break;
            }
            }
        }
    }
    ccFree(indexTbl);
    ccFree(parentTbl);
}

ccMaterial defaultMaterial;
ccCam defaultCamera;
ccDistantLight defaultDistantLight;
ccBltGrpChunk* ccBltGrpChunk::root;

ccBltGrpChunk::~ccBltGrpChunk()
{
    ccBltGrpTexList* tnow;
    ccBltGrpTexList* tnxt;
    ccBltGrpClutList* cnow;
    ccBltGrpClutList* cnxt;
    ccBltGrpChunk* chunk;
    for (tnow = texRoot; tnow; tnow = tnxt) {
        tnxt = tnow->next;
        delete tnow;
    }




    for (cnow = clutRoot; cnow; cnow = cnxt) {
        cnxt = cnow->next;
        delete cnow;
    }





    for (chunk = root; chunk; chunk = chunk->next) {
        if (chunk == this) {


            root = chunk->next;



            break;
        }
    }
}

// Creates the group on first use
#ifdef __MWERKS__
inline
#endif
    ccBltGrpChunk* ccBltGrpChunk::SearchChunk(ccChunkIndex* index)
{
    ccBltGrpChunk* chunk;
    if ((spointer)index->chunk != 4) {
        return (ccBltGrpChunk*)index->chunk;
    }


    for (chunk = root; chunk; chunk = chunk->next) {
        if (ccCmpChunkName(chunk->name, index->name)) {
            return chunk;
        }
    }


    chunk = new ccBltGrpChunk(index);



    index->chunk = chunk;
    index->ccstag = 0x1000;
    return chunk;
}

void ccBltGrpChunk::AddChunk(ccTexChunk* chunk)
{
    ccBltGrpTexList* now;












    now = new ccBltGrpTexList;
    now->texChunk = chunk;
    now->next = texRoot;
    texRoot = now;
}

void ccBltGrpChunk::AddChunk(ccClutChunk* chunk)
{
    ccBltGrpClutList* now;












    now = new ccBltGrpClutList;
    now->clutChunk = chunk;
    now->next = clutRoot;
    clutRoot = now;
}

void ccBltGrpChunk::DelChunk(ccTexChunk* chunk)
{
    ccBltGrpTexList* now;
    ccBltGrpTexList* old;

    old = 0;
    for (now = texRoot; now; old = now, now = now->next) {

        if (now->texChunk == chunk) {
            if (!old) {
                texRoot = now->next;
            }
            else {
                old->next = now->next;
            }

            delete now;
            break;
        }
    }


    if (IsEmpty()) {
        delete this;
    }
}

void ccBltGrpChunk::DelChunk(ccClutChunk* chunk)
{
    ccBltGrpClutList* now;
    ccBltGrpClutList* old;
    old = 0;
    for (now = clutRoot; now; old = now, now = now->next) {

        if (now->clutChunk == chunk) {
            if (!old) {
                clutRoot = now->next;
            }
            else {
                old->next = now->next;
            }

            delete now;
            break;
        }
    }


    if (IsEmpty()) {
        delete this;
    }
}

void ccBltGrpChunk::LockBlt()
{
    ccBltGrpTexList* tnow;

    for (tnow = texRoot; tnow; tnow = tnow->next) {
        if (tnow->texChunk->bltData) {
            tnow->texChunk->bltData->flag |= 2;
        }
    }

    ccBltGrpClutList* cnow;
    for (cnow = clutRoot; cnow; cnow = cnow->next) {
        if (cnow->clutChunk->bltData) {
            cnow->clutChunk->bltData->flag |= 2;
        }
    }
}

void ccBltGrpChunk::UnlockBlt()
{
    ccBltGrpTexList* tnow;

    for (tnow = texRoot; tnow; tnow = tnow->next) {
        if (tnow->texChunk->bltData) {
            tnow->texChunk->bltData->flag &= ~2;
        }
    }

    ccBltGrpClutList* cnow;
    for (cnow = clutRoot; cnow; cnow = cnow->next) {
        if (cnow->clutChunk->bltData) {
            cnow->clutChunk->bltData->flag &= ~2;
        }
    }
}

void ccBltGrpChunk::MakePacketLoadData(ccLayer* layer)
{
    ccBltGrpTexList* tnow;
    for (tnow = texRoot; tnow; tnow = tnow->next) {
        if (tnow->texChunk->bltData) {
            tnow->texChunk->bltData->MakePacketLoadData(layer, tnow->texChunk->mipmap + 1, 0);
        }
    }
    ccBltGrpClutList* cnow;
    for (cnow = clutRoot; cnow; cnow = cnow->next) {
        if (cnow->clutChunk->bltData) {
            cnow->clutChunk->bltData->MakePacketLoadData(layer, 0);
        }
    }
}

ccCoord::ccCoord()
{
    sceVu0UnitMatrix(matrix);
    sceVu0UnitMatrix(lwMatrix);
    parent = 0;
    flag = 0;
    matCalcSW = 1;
    worldtp = 1.0f;
    localtp = 1.0f;
}

void ccCoord::SetMatrix_PosRotXYZScale(float* pos, float* rot, float* scale)
{
    class S {
    public:
        sceVu0FMATRIX m1;
    };
    S* s;
    s = (S*)ccSpadAlloc(sizeof(S));

    sceVu0UnitMatrix(s->m1);
    s->m1[0][0] = scale[0];
    s->m1[1][1] = scale[1];
    s->m1[2][2] = scale[2];

    sceVu0RotMatrixX(s->m1, s->m1, rot[0]);
    sceVu0RotMatrixY(s->m1, s->m1, rot[1]);
    sceVu0RotMatrixZ(s->m1, s->m1, rot[2]);



    sceVu0TransMatrix(matrix, s->m1, pos);
    matCalcSW = 1;
    ccSys->spadAdrs = (upointer)s;
}

void ccCoord::SetMatrix_PosRotZYXScale(float* pos, float* rot, float* scale)
{
    class S {
    public:
        sceVu0FMATRIX m1;
    };
    S* s = (S*)ccSpadAlloc(sizeof(S));
    sceVu0UnitMatrix(s->m1);
    s->m1[0][0] = scale[0];
    s->m1[1][1] = scale[1];
    s->m1[2][2] = scale[2];

    sceVu0RotMatrix(s->m1, s->m1, rot);





    sceVu0TransMatrix(matrix, s->m1, pos);
    matCalcSW = 1;
    ccSys->spadAdrs = (upointer)s;
}

void ccCoord::SetMatrix_RotZYX(float* rot)
{
    class S {
    public:
        sceVu0FMATRIX m1;
    };
    S* s = (S*)ccSpadAlloc(sizeof(S));
    sceVu0UnitMatrix(s->m1);
    sceVu0RotMatrix(matrix, s->m1, rot);
    matCalcSW = 1;
    ccSys->spadAdrs = (upointer)s;
}

void ccCoord::SetMatrix_PosRotXYZ(float* pos, float* rot)
{
    class S {
    public:
        sceVu0FMATRIX m1;
    };
    S* s = (S*)ccSpadAlloc(sizeof(S));
    sceVu0UnitMatrix(s->m1);

    sceVu0RotMatrixX(s->m1, s->m1, rot[0]);
    sceVu0RotMatrixY(s->m1, s->m1, rot[1]);
    sceVu0RotMatrixZ(s->m1, s->m1, rot[2]);



    sceVu0TransMatrix(matrix, s->m1, pos);
    matCalcSW = 1;
    ccSys->spadAdrs = (upointer)s;
}

void ccCoord::SetMatrix_PosRotZYX(float* pos, float* rot)
{
    class S {
    public:
        sceVu0FMATRIX m1;
    };
    S* s = (S*)ccSpadAlloc(sizeof(S));
    sceVu0UnitMatrix(s->m1);

    sceVu0RotMatrix(s->m1, s->m1, rot);





    sceVu0TransMatrix(matrix, s->m1, pos);
    matCalcSW = 1;
    ccSys->spadAdrs = (upointer)s;
}

// Rebuilds stale matrices root-down; VI1 stacks parents, VI2 the top
void ccCoord::_SetLWMatrix()
{
#ifdef __MWERKS__
    __asm__ volatile(".set noreorder; \
        viaddi $vi1, $vi0, 1; \
        viaddi $vi2, $vi0, 1; \
        push: lb $t0, 0x8D($a0); \
        beqz $t0, skip; \
        nop; \
        viadd $vi2, $vi0, $vi1; \
        skip: qmtc2.ni $a0, $vf1; \
        vsqi.xyzw $vf1, ($vi1++); \
        lw $a0, 0x80($a0); \
        bnez $a0, push; \
        nop; \
        vsqi.xyzw $vf0, ($vi1++); \
        viaddi $vi1, $vi2, 1; \
        vlqi.xyzw $vf21, ($vi1++); \
        vlqi.xyzw $vf20, ($vi2++); \
        viaddi $vi2, $vi2, -1; \
        qmfc2.ni $t0, $vf21; \
        beqz $t0, root; \
        nop; \
        lqc2 $vf5, 0x0($t0); \
        lqc2 $vf6, 0x10($t0); \
        lqc2 $vf7, 0x20($t0); \
        beq $zero, $zero, child; \
        lqc2 $vf8, 0x30($t0); \
        root: qmfc2.ni $a0, $vf20; \
        lqc2 $vf5, 0x40($a0); \
        lqc2 $vf6, 0x50($a0); \
        lqc2 $vf7, 0x60($a0); \
        beq $zero, $zero, store; \
        lqc2 $vf8, 0x70($a0); \
        child: qmfc2.ni $a0, $vf20; \
        lqc2 $vf9, 0x40($a0); \
        lqc2 $vf10, 0x50($a0); \
        lqc2 $vf11, 0x60($a0); \
        lqc2 $vf12, 0x70($a0); \
        vmulax.xyzw $ACC, $vf5, $vf9x; \
        vmadday.xyzw $ACC, $vf6, $vf9y; \
        vmaddaz.xyzw $ACC, $vf7, $vf9z; \
        vmaddw.xyzw $vf1, $vf8, $vf9w; \
        vmulax.xyzw $ACC, $vf5, $vf10x; \
        vmadday.xyzw $ACC, $vf6, $vf10y; \
        vmaddaz.xyzw $ACC, $vf7, $vf10z; \
        vmaddw.xyzw $vf2, $vf8, $vf10w; \
        vmulax.xyzw $ACC, $vf5, $vf11x; \
        vmadday.xyzw $ACC, $vf6, $vf11y; \
        vmaddaz.xyzw $ACC, $vf7, $vf11z; \
        vmaddw.xyzw $vf3, $vf8, $vf11w; \
        vmulax.xyzw $ACC, $vf5, $vf12x; \
        vmadday.xyzw $ACC, $vf6, $vf12y; \
        vmaddaz.xyzw $ACC, $vf7, $vf12z; \
        vmaddw.xyzw $vf8, $vf8, $vf12w; \
        vmove.xyzw $vf5, $vf1; \
        vmove.xyzw $vf6, $vf2; \
        vmove.xyzw $vf7, $vf3; \
        store: vlqd.x $vf20, (--$vi2); \
        addu $t0, $zero, $zero; \
        sqc2 $vf5, 0x0($a0); \
        sqc2 $vf6, 0x10($a0); \
        sqc2 $vf7, 0x20($a0); \
        sqc2 $vf8, 0x30($a0); \
        sb $zero, 0x8D($a0); \
        cfc2.ni $t0, $vi2; \
        bnez $t0, child; \
        nop; \
        nop"
                     :
                     : "r"(this)
                     : "memory");
#else
    ccCoord* chain[255];
    ccCoord* c;
    int n;
    int top;

    // Chain to the root; top: stale coord nearest the root, else this
    n = 0;
    top = 0;
    for (c = this; c; c = c->parent) {
        if (c->matCalcSW) {
            top = n;
        }

        chain[n++] = c;
    }

    for (; top >= 0; top--) {
        c = chain[top];
        if (c->parent) {
            sceVu0MulMatrix(c->lwMatrix, c->parent->lwMatrix, c->matrix);
        }
        else {
            sceVu0CopyMatrix(c->lwMatrix, c->matrix);
        }

        c->matCalcSW = 0;
    }
#endif
}

// World transparency along the parent chain; refreshes stale links
float ccCoord::_GetTransparency()
{
    class S {
    public:
        ccCoord* cdTbl[64];
        sceVu0FMATRIX m0;
    };
    S* s;
    ccCoord* cp;
    ccCoord** cpp;
    ccCoord** cpp2;
    int flag;
    float tp;

    s = (S*)ccSpadAlloc(sizeof(S));





    cpp = s->cdTbl;
    cpp2 = s->cdTbl;
    cp = this;
    do {



        if (cp->flag & 4) {
            cpp2 = cpp;
        }

        *cpp++ = cp;

        if (!(cp->flag & 1)) {
            break;
        }
    } while (cp = cp->parent);

    *cpp = 0;


    cp = cpp2[0];
    flag = cp->flag;
    if (cpp2[1] && (flag & 1)) {

        cp->worldtp = tp = cp->localtp * cpp2[1]->worldtp;
    }
    else {
        tp = cp->worldtp;
    }
    cp->flag = flag & ~4;


    for (cpp2--; cpp2 >= s->cdTbl; cpp2--) {
        cp = *cpp2;
        flag = cp->flag;
        cp->worldtp = tp *= cp->localtp;
        cp->flag = flag & ~4;
    }
    ccSys->spadAdrs = (upointer)s;
    return tp;
}

void ccCam::Init(ccCamChunk* chunk)
{
    viewRange = 45.0f;
    index = chunk ? chunk->index : 0;
    next = 0;
    parent = 0;
    sceVu0UnitMatrix(matrix);
}

void ccCam::SetMatrix_PosRotXYZDebug(float* pos, float* rot, sceVu0FVECTOR* debugMat)
{
    class S {
    public:
        sceVu0FVECTOR v0;
        sceVu0FMATRIX m0;
    };
    S* s;
    s = (S*)ccSpadAlloc(sizeof(S));

    sceVu0UnitMatrix(s->m0);
    sceVu0RotMatrixX(s->m0, s->m0, 3.1415927f);


    if (debugMat) {
        sceVu0MulMatrix(s->m0, s->m0, debugMat);
    }
    sceVu0RotMatrixX(s->m0, s->m0, rot[0]);
    sceVu0RotMatrixY(s->m0, s->m0, rot[1]);
    sceVu0RotMatrixZ(s->m0, s->m0, rot[2]);
    s->v0[0] = pos[0];
    s->v0[1] = pos[1];
    s->v0[2] = pos[2];
    s->v0[3] = 1.0f;
    sceVu0TransMatrix(s->m0, s->m0, s->v0);
    sceVu0InversMatrix(s->m0, s->m0);
    sceVu0CopyMatrix(matrix, s->m0);

    ccSys->spadAdrs = (upointer)s;
}

void ccCam::SetMatrix_PosRotXYZ(float* pos, float* rot)
{
    class S {
    public:
        sceVu0FVECTOR v0;
        sceVu0FMATRIX m0;
    };
    S* s = (S*)ccSpadAlloc(sizeof(S));

    sceVu0UnitMatrix(s->m0);
    sceVu0RotMatrixX(s->m0, s->m0, 3.1415927f);


    sceVu0RotMatrixX(s->m0, s->m0, rot[0]);
    sceVu0RotMatrixY(s->m0, s->m0, rot[1]);
    sceVu0RotMatrixZ(s->m0, s->m0, rot[2]);
    s->v0[0] = pos[0];
    s->v0[1] = pos[1];
    s->v0[2] = pos[2];
    s->v0[3] = 1.0f;
    sceVu0TransMatrix(s->m0, s->m0, s->v0);
    sceVu0InversMatrix(s->m0, s->m0);
    sceVu0CopyMatrix(matrix, s->m0);












    ccSys->spadAdrs = (upointer)s;
}

void ccCam::SetMatrix_PosTarget(float* pos, float* view)
{
    class S {
    public:
        sceVu0FVECTOR v0;
        sceVu0FVECTOR v1;
    };
    S* s;
    s = (S*)ccSpadAlloc(sizeof(S));

    sceVu0SubVector(s->v0, view, pos); // Straight down needs a different up vector
    if (s->v0[0] == 0.0f && s->v0[1] == 0.0f) {

        s->v1[0] = 1.0f;
        s->v1[1] = 0.0f;
        s->v1[2] = 0.0f;
        s->v1[3] = 0.0f;
    }
    else {
        s->v1[0] = 0.0f;
        s->v1[1] = 0.0f;
        s->v1[2] = -1.0f;
        s->v1[3] = 0.0f;
    }
    sceVu0CameraMatrix(matrix, pos, s->v0, s->v1);

    ccSys->spadAdrs = (upointer)s;
}

class ccDebugCam {
public:
    /* 0x00 */ ccCam cam;
    /* 0x50 */ sceVu0FMATRIX matrix;
    /* 0x90 */ unsigned char flag;
    /* 0x91 */ unsigned char type;
    /* 0x94 */ float spd;
}; /* size 0xa0 */

// FAKEMATCH
static void DroppedDebugCam(ccDebugCam* debugCam)
{
    ccCam cams[2];

    debugCam->flag = 0;
}

// vmm is 12-bit fixed point
void ccBbox_SetBox(ccBbox* bbox, ccVertexMinMum* vmm, float scale)
{
    bbox->center[0] = scale / 4096.0f * ((vmm->minx + vmm->maxx) >> 1);
    bbox->center[1] = scale / 4096.0f * ((vmm->miny + vmm->maxy) >> 1);
    bbox->center[2] = scale / 4096.0f * ((vmm->minz + vmm->maxz) >> 1);
    bbox->center[3] = 1.0f;


    bbox->vertex[0][0] = vmm->minx * (scale / 4096.0f);
    bbox->vertex[1][0] = vmm->maxx * (scale / 4096.0f);
    bbox->vertex[0][1] = vmm->miny * (scale / 4096.0f);
    bbox->vertex[1][1] = vmm->maxy * (scale / 4096.0f);
    bbox->vertex[0][2] = vmm->minz * (scale / 4096.0f);
    bbox->vertex[1][2] = vmm->maxz * (scale / 4096.0f);
    bbox->vertex[1][3] = 1.0f;
    bbox->vertex[0][3] = 1.0f;
}

ccLight* ccCreateLight(ccLightChunk* chunk)
{

    switch (chunk->type) {
    case 1:
        return new ccDistantLight(chunk);
    case 2:
        return new ccDirectLight(chunk);
    case 3:
        return new ccSpotLight(chunk);
    case 4:
        return new ccOmniLight(chunk);
    }
    return 0;
}

// col: RGB, or HSV if the top byte is set
void ccSetColor(float* vec, unsigned int col, float rate)
{
    if (!(col >> 24)) {
        class S {
        public:
            sceVu0IVECTOR ivec;
            sceVu0FVECTOR fvec;
        };
        S* s;

        s = (S*)ccSpadAlloc(sizeof(S));
        s->ivec[0] = col & 0xFF;
        s->ivec[1] = (col >> 8) & 0xFF;
        s->ivec[2] = (col >> 16) & 0xFF;
        s->ivec[3] = 0;
        sceVu0ITOF0Vector(s->fvec, s->ivec);
        if (rate == 1.0f) {
            sceVu0ScaleVector(vec, s->fvec, 0.003921569f);
        }
        else {
            sceVu0ScaleVector(vec, s->fvec, rate / 255.0f);
        }

        ccSys->spadAdrs = (upointer)s;
    }
    else {
        float h;
        float s;
        float v;
        float p1;
        float p2;
        float p3;
        int i;

        i = (int)(col & 0xFF) * 6;
        h = i & 0xFF;
        s = (col >> 8) & 0xFF;
        v = (col >> 16) & 0xFF;
        h *= 1.0f / 256.0f;
        s *= 1.0f / 255.0f;
        v *= rate / 255.0f;
        p1 = v * (1.0f - s);
        p2 = v * (1.0f - s * h);
        p3 = v * (1.0f + s * h - s);
        switch (i / 256) {
        case 0:
            vec[0] = v;
            vec[1] = p3;
            vec[2] = p1;
            break;
        case 1:
            vec[0] = p2;
            vec[1] = v;
            vec[2] = p1;
            break;
        case 2:
            vec[0] = p1;
            vec[1] = v;
            vec[2] = p3;
            break;
        case 3:
            vec[0] = p1;
            vec[1] = p2;
            vec[2] = v;
            break;
        case 4:
            vec[0] = p3;
            vec[1] = p1;
            vec[2] = v;
            break;
        case 5:
            vec[0] = v;
            vec[1] = p1;
            vec[2] = p2;
            break;
        }
    }
}

void ccSetBlendColor(float* color, unsigned int col1, unsigned int col2, float rate)
{
    class S {
    public:
        sceVu0FVECTOR col1, col2;
    };
    S* s;
    s = (S*)ccSpadAlloc(sizeof(S));
    ccSetColor(s->col1, col1, 1.0f - rate);
    ccSetColor(s->col2, col2, rate);
    color[0] = s->col1[0] + s->col2[0];
    color[1] = s->col1[1] + s->col2[1];
    color[2] = s->col1[2] + s->col2[2];
    ccSys->spadAdrs = (upointer)s;
}

ccLight::ccLight(short typ, signed char pri)
{
    chunk = 0;
    type = typ;
    priority = pri;
    grpRoot = 0;
}

ccLight::ccLight(ccLightChunk* chunk, signed char pri)
{
    this->chunk = chunk;
    type = chunk->type;
    priority = pri;
    grpRoot = 0;
}

ccLight::~ccLight()
{
    if (grpRoot) {
        grpRoot->DelGrp(this);
    }
}

// Null prev inserts at the head
void ccLightGrp::AddNext(ccLight* l1, ccLight* l2)
{
    if (l2->grpRoot) {
        return;
    }

    l2->grpRoot = this;
    if (!l1) {

        l2->before = 0;
        l2->next = begin;
        if (begin) {
            begin->before = l2;
        }
        begin = l2;
    }
    else {
        l2->before = l1;
        l2->next = l1->next;
        if (l1->next) {
            l1->next->before = l2;
        }
        l1->next = l2;
    }

    if (!l2->next) {
        end = l2;
    }
}

// Goes after lights of equal or higher priority
void ccLightGrp::AddGrp(ccLight* light)
{
    ccLight* old;
    ccLight* now;
    if (light->grpRoot) {
        return;
    }

    old = 0;

    for (now = begin; now; old = now, now = now->next) {
        if (light->priority > now->priority) {
            break;
        }
    }

    AddNext(old, light);
}

void ccLightGrp::DelGrp(ccLight* light)
{
    if (!light->grpRoot || light->grpRoot != this) {

        return;
    }


    if (light->next) {
        light->next->before = light->before;
    }
    else {
        end = light->before;
    }

    if (light->before) {
        light->before->next = light->next;
    }
    else {
        begin = light->next;
    }

    light->grpRoot = 0;
    light->next = light->before = 0;
}

void ccDistantLight::Init(ccLightChunk* c)
{

    sceVu0CopyVector(color, ccDefBlackColor);
    intensity = 1.0f;
}

int ccDistantLight::CheckRange(ccLightSetInfo* setInfo, float* pos)
{
    if (intensity <= 0.0078125f) {
        return 0;
    }

    CalcDirc();
    sceVu0CopyVector(setInfo->normal, dirc);
    sceVu0ScaleVector(setInfo->color, color, intensity);
    return 1;
}

void ccDistantLight::GetDirc(float* d)
{
    CalcDirc();
    sceVu0CopyVector(d, dirc);
}

void ccDirectLight::Init(ccLightChunk* c)
{
    sceVu0UnitMatrix(matrix);
    sceVu0UnitMatrix(invertMatrix);
    sceVu0CopyVector(color, ccDefBlackColor);
    intensity = 1.0f;
    farDownEnd = 0.0f;
    farDownStart = 0.0f;

    hotSpot = 1000.0f;
    fallOff = 2000.0f;
}

int ccDirectLight::CheckRange(ccLightSetInfo* setInfo, float* checkPos)
{
    class S {
    public: /* 0x00 */
        sceVu0FVECTOR pos;
    };
    S* s;
    float rr;
    float v;
    if (intensity <= 0.0078125f) {
        return 0;
    }



    s = (S*)ccSpadAlloc(sizeof(S));


    if (matCalcSW) {
        if (matCalcSW) {
            matCalcSW = 1;
            if (parent == 0) {
                sceVu0CopyMatrix(lwMatrix, ccCoord::matrix);
                sceVu0InversMatrix(invertMatrix, lwMatrix);
            }
            else {
                _SetLWMatrix();
                sceVu0InversMatrix(invertMatrix, lwMatrix);
            }
        }
    }
    sceVu0ApplyMatrix(s->pos, invertMatrix, checkPos);


    s->pos[2] = -s->pos[2];
    if (s->pos[2] < 0.0f) {
        goto out;
    }
    if (farDownEnd != 0.0f && s->pos[2] > farDownEnd) {
        goto out;
    }

    rr = s->pos[0] * s->pos[0] + s->pos[1] * s->pos[1];
    if (rr > fallOff2) {
        goto out;
    }

    if (farDownEnd != 0.0f && s->pos[2] > farDownStart) {

        v = intensity * (farDownEnd - s->pos[2]) / (farDownEnd - farDownStart);
    }
    else {
        v = intensity;
    }


    rr = sqrtf(rr);
    if (rr > hotSpot) {
        v = v * (fallOff - rr) / (fallOff - hotSpot);
    }
    if (v <= 0.0078125f) {
        goto out;
    }
    sceVu0ApplyMatrix(setInfo->normal, lwMatrix, lightVector);
    sceVu0ScaleVector(setInfo->color, color, v);
    ccSys->spadAdrs = (upointer)s;
    return 1;
out:

    ccSys->spadAdrs = (upointer)s;
    return 0;
}

void ccSpotLight::Init(ccLightChunk* c)
{
    sceVu0UnitMatrix(matrix);
    sceVu0UnitMatrix(invertMatrix);
    sceVu0CopyVector(color, ccDefBlackColor);
    intensity = 1.0f;
    farDownEnd = 0.0f;
    farDownStart = 0.0f;

    hotSpot = 1000.0f;
    fallOff = 2000.0f;
}

int ccSpotLight::CheckRange(ccLightSetInfo* setInfo, float* checkPos)
{
    class S {
    public: /* 0x00 */
        sceVu0FVECTOR pos;
    };
    S* s;
    float r;
    if (intensity <= 0.0078125f) {
        return 0;
    }



    s = (S*)ccSpadAlloc(sizeof(S));


    if (matCalcSW) {
        if (matCalcSW) {
            matCalcSW = 1;
            if (parent == 0) {
                sceVu0CopyMatrix(lwMatrix, ccCoord::matrix);
                sceVu0InversMatrix(invertMatrix, lwMatrix);
            }
            else {
                _SetLWMatrix();
                sceVu0InversMatrix(invertMatrix, lwMatrix);
            }
        }
    }
    sceVu0ApplyMatrix(s->pos, invertMatrix, checkPos);


    s->pos[2] = -s->pos[2];
    if (s->pos[2] < 0.0f) {
        goto out;
    }
    if (farDownEnd != 0.0f && s->pos[2] > farDownEnd) {
        goto out;
    }

    r = sqrtf(s->pos[0] * s->pos[0] + s->pos[1] * s->pos[1]);
    float fallOffR;
    fallOffR = fallOffTan * s->pos[2];
    if (r > fallOffR) {
        goto out;
    }
    float v;
    if (farDownEnd != 0.0f && s->pos[2] > farDownStart) {

        v = intensity * (farDownEnd - s->pos[2]) / (farDownEnd - farDownStart);
    }
    else {
        v = intensity;
    }
    float hotSpotR;

    hotSpotR = hotSpotTan * s->pos[2];
    if (r > hotSpotR) {
        v = v * (fallOffR - r) / (fallOffR - hotSpotR);
    }
    if (v <= 0.0078125f) {
        goto out;
    }
    sceVu0ApplyMatrix(setInfo->normal, lwMatrix, lightVector);
    sceVu0ScaleVector(setInfo->color, color, v);
    ccSys->spadAdrs = (upointer)s;
    return 1;
out:

    ccSys->spadAdrs = (upointer)s;
    return 0;
}

void ccOmniLight::Init(ccLightChunk* c)
{
    type = 4;

    sceVu0CopyVector(color, ccDefBlackColor);
    intensity = 1.0f;
    farDownEnd = 0.0f;
    farDownStart = 0.0f;
}

int ccOmniLight::CheckRange(ccLightSetInfo* setInfo, float* checkPos)
{
    class S {
    public: /* 0x00 */
        sceVu0FVECTOR pos; /* 0x10 */
        sceVu0FVECTOR pos2;
    };
    S* s;
    float v;
    float r;
    if (intensity <= 0.0078125f) {
        return 0;
    }




    s = (S*)ccSpadAlloc(sizeof(S));


    if (matCalcSW) {
        if (matCalcSW) {
            matCalcSW = 1;
            if (parent == 0) {
                sceVu0CopyMatrix(lwMatrix, matrix);
            }
            else {
                _SetLWMatrix();
            }
        }
    }
    sceVu0SubVector(s->pos, checkPos, lwMatrix[3]);



    sceVu0MulVector(s->pos2, s->pos, s->pos);
    r = s->pos2[0] + s->pos2[1] + s->pos2[2];
    if (farDownEnd != 0.0f) {

        if (r > farDownEnd2) {
            goto out;
        }
        r = sqrtf(r);
        if (r > farDownStart) {
            v = intensity * (farDownEnd - r) / (farDownEnd - farDownStart);
            if (v <= 0.0078125f) {
                goto out;
            }
        }
        else {
            v = intensity;
        }
    }
    else {
        v = intensity;
    }


    sceVu0Normalize(setInfo->normal, s->pos);
    sceVu0ScaleVector(setInfo->color, color, v);
    ccSys->spadAdrs = (upointer)s;
    return 1;
out:

    ccSys->spadAdrs = (upointer)s;
    return 0;
}

inline void ccTex::Set(ccTexChunk* t)
{
    texChunk = t;
    if (t && t->clutIndex) {
        clutChunk = (ccClutChunk*)GetChunk(t->clutIndex);
    }
    else {
        clutChunk = 0;
    }

    dupFlag = 0;
}

inline void ccTex::Change(ccTexChunk* t)
{
    texChunk = t;
    if (texChunk->clutIndex && (spointer)texChunk->clutIndex->chunk != 4) {
        clutChunk = (ccClutChunk*)GetChunk(texChunk->clutIndex);
    }
}

inline void ccTex::MakePacketLoadData(ccLayer* layer, _sceDmaTag* tag)
{
    if (texChunk && texChunk->bltData) {
        texChunk->bltData->MakePacketLoadData(layer, texChunk->mipmap + 1, tag);
    }

    if (clutChunk && clutChunk->bltData) {
        clutChunk->bltData->MakePacketLoadData(layer, tag);
    }
}

void ccMaterial::Init(ccMaterialChunk* chunk)
{
    if (chunk) {
        this->chunk = chunk;
        transparency = chunk->transparency;
        u = 0;
        v = 0;
        if (chunk->texIndex && (spointer)chunk->texIndex->chunk != 4) {
            tex.Set((ccTexChunk*)chunk->texIndex->chunk);
        }
        else {
            tex.texChunk = 0;
            tex.clutChunk = 0;
            tex.dupFlag = 0;
        }
    }
    else {
        this->chunk = 0;
        u = 0;
        v = 0;
        transparency = 1.0f;
        tex.texChunk = 0;
        tex.clutChunk = 0;
        tex.dupFlag = 0;
    }
}

void ccMmat::Init(ccMmatChunk* chunk)
{
    vertexNum = chunk->vertexNum;
    if (chunk->materialIndex->subst) {
        material = (ccMaterial*)chunk->materialIndex->subst;
    }
    else {
        material = 0;
    }


    dmaTagSize = chunk->dmaTagSize;
    dmaTagData = chunk->dmaTagData;
    vertexData = chunk->vertexData;
    normalData = chunk->normalData;
    colorData = chunk->colorData;
    stData = chunk->stData;


    boneNum = 0;
#ifdef PC_PORT
    offsetNum = chunk->offsetNum;
#else
    offsetNum = 0;
#endif
    offsetTbl = 0;
    bone2Id = 0;


    csBoneData = chunk->csBoneData;
    csBoneSize = chunk->csBoneSize;
    dupFlag = 0;
}

void ccMmat::Copy(const ccMmat& orig)
{
    vertexNum = orig.vertexNum;
    material = orig.material;


    dmaTagSize = orig.dmaTagSize;
    dmaTagData = orig.dmaTagData;
    vertexData = orig.vertexData;
    normalData = orig.normalData;
    colorData = orig.colorData;
    stData = orig.stData;



    boneNum = 0;
#ifdef PC_PORT
    offsetNum = orig.offsetNum;
#else
    offsetNum = 0;
#endif
    offsetTbl = 0;
    bone2Id = 0;


    csBoneData = orig.csBoneData;
    csBoneSize = orig.csBoneSize;
    dupFlag = 0;
}

// New buffer's tail quadword is cleared first
inline ccModelDmaVertex* ccModelDmaVertex_Duplicate(ccModelDmaVertex* src, unsigned int num)
{
    unsigned int size = ccModelDmaVertex_GetUseSize(num);
    ccModelDmaVertex* dst = (ccModelDmaVertex*)ccMalloc(size);
    int n;

    ((u_long128*)dst)[(size >> 4) - 1] = 0;
    for (n = 0; n < num; n++) {
        dst[n] = src[n];
    }

    return dst;
}

inline ccModelDmaNormal* ccModelDmaNormal_Duplicate(ccModelDmaNormal* src, unsigned int num)
{
    unsigned int size = ccModelDmaNormal_GetUseSize(num);
    ccModelDmaNormal* dst = (ccModelDmaNormal*)ccMalloc(size);
    int n;

    ((u_long128*)dst)[(size >> 4) - 1] = 0;
    for (n = 0; n < num; n++) {
        dst[n] = src[n];
    }

    return dst;
}

inline ccModelDmaColor* ccModelDmaColor_Duplicate(ccModelDmaColor* src, unsigned int num)
{
    unsigned int size = ccModelDmaColor_GetUseSize(num);
    ccModelDmaColor* dst = (ccModelDmaColor*)ccMalloc(size);
    int n;

    ((u_long128*)dst)[(size >> 4) - 1] = 0;
    for (n = 0; n < num; n++) {
        dst[n] = src[n];
    }

    return dst;
}

inline ccModelDmaST* ccModelDmaST_Duplicate(ccModelDmaST* src, unsigned int num)
{
    unsigned int size = ccModelDmaST_GetUseSize(num);
    ccModelDmaST* dst = (ccModelDmaST*)ccMalloc(size);
    int n;

    ((u_long128*)dst)[(size >> 4) - 1] = 0;
    for (n = 0; n < num; n++) {
        dst[n] = src[n];
    }

    return dst;
}

#ifdef PC_PORT
#include "pc_vk_render.h"
#endif

void ccMmat::Duplicate(unsigned int dup, unsigned short type)
{
    void* data;
    unsigned char f;
    __int128* dp0;
    __int128* dp1;
    int i;

    if (dup & 0x2000) {
        if (material) {
            data = material;
            material = new ccMaterial(*(ccMaterial*)data);
            if (dupFlag & 0x2000) {
                delete (ccMaterial*)data;
            }

            dupFlag |= 0x2000;
        }
    }

    f = 0;
    if (type & 2) {
        ccHalt();
    }

    if (type & 4) {
        if (dup & 0xF) {
            if (data = csBoneData) {
                dp1 = (__int128*)ccMalloc(csBoneSize * 16);
                dp0 = (__int128*)data;

                // Retail bug: copies the new, uninitialized buffer over the old
                for (i = 0; i < csBoneSize; i++) {
                    dp0[i] = dp1[i];
                }

                csBoneData = dp1;
                if (dupFlag & 0xF) {
                    ccFree(data);
                }

                dupFlag |= 0xF;
            }
        }
    }
    else {
        if (dup & 1) {
            if (data = vertexData) {
                vertexData = ccModelDmaVertex_Duplicate((ccModelDmaVertex*)data, vertexNum);
                if (dupFlag & 1) {
                    ccFree(data);
                }

                f = 1;
                dupFlag |= 1;
            }
        }

        if (dup & 2) {
            if (data = normalData) {
                normalData = ccModelDmaNormal_Duplicate((ccModelDmaNormal*)data, vertexNum);
                if (dupFlag & 2) {
                    ccFree(data);
                }

                f = 1;
                dupFlag |= 2;
            }
        }

        if (dup & 4) {
            if (data = colorData) {
                colorData = ccModelDmaColor_Duplicate((ccModelDmaColor*)data, vertexNum);
                if (dupFlag & 4) {
                    ccFree(data);
                }

                f = 1;
                dupFlag |= 4;
            }
        }

        if (dup & 8) {
            if (data = stData) {
                stData = ccModelDmaST_Duplicate((ccModelDmaST*)data, vertexNum);
                if (dupFlag & 8) {
                    ccFree(data);
                }

                f = 1;
                dupFlag |= 8;
            }
        }

        if (f) {
            if (dmaTagData) {
                if (dupFlag & 0x100) {
                    ccFree(dmaTagData);
                }

                dmaTagData = (_sceDmaTag*)ccMalloc(dmaTagSize);
                ccModelDmaData_SetDmaTag(this, type);
                dupFlag |= 0x100;
            }
        }
#ifdef PC_PORT
        if (f) {
            PC_VkInvalidateMesh(this);
        }
#endif
    }
}

#ifdef PC_PORT
extern "C" unsigned int g_pc_vk_water_tbp;
extern "C" unsigned int g_pc_vk_water_frame;
extern "C" const void* g_pc_vk_water_tex_chunk;
void* g_pc_vk_cur_obj = 0;

static const void* s_pc_vk_dyn_mmats[64];
static int s_pc_vk_dyn_mmat_count = 0;

extern "C" void PC_VkMarkDynamicMmat(const void* mmat)
{
    int i;
    if (!mmat) {
        return;
    }
    for (i = 0; i < s_pc_vk_dyn_mmat_count; i++) {
        if (s_pc_vk_dyn_mmats[i] == mmat) {
            return;
        }
    }
    if (s_pc_vk_dyn_mmat_count < 64) {
        s_pc_vk_dyn_mmats[s_pc_vk_dyn_mmat_count++] = mmat;
    }
}

static void PC_VkUnmarkDynamicMmat(const void* mmat)
{
    int i;
    for (i = 0; i < s_pc_vk_dyn_mmat_count; i++) {
        if (s_pc_vk_dyn_mmats[i] == mmat) {
            s_pc_vk_dyn_mmats[i] = s_pc_vk_dyn_mmats[--s_pc_vk_dyn_mmat_count];
            return;
        }
    }
}

static int PC_VkIsDynamicMmat(const void* mmat)
{
    int i;
    for (i = 0; i < s_pc_vk_dyn_mmat_count; i++) {
        if (s_pc_vk_dyn_mmats[i] == mmat) {
            return 1;
        }
    }
    return 0;
}
#endif
// dupFlag marks the buffers this copy owns
inline ccMmat::~ccMmat()
{
#ifdef PC_PORT
    PC_VkUnmarkDynamicMmat(this);
    PC_VkInvalidateMesh(this);
    if (csBoneData) {
        PC_VkInvalidateMesh(csBoneData);
    }
    if (vertexData) {
        PC_VkInvalidateMesh(vertexData);
    }
#endif
    if ((dupFlag & 0xF) && csBoneData) {
        ccFree(csBoneData);
    }



    if ((dupFlag & 1) && vertexData) {
        ccFree(vertexData);
    }

    if ((dupFlag & 2) && normalData) {
        ccFree(normalData);
    }

    if ((dupFlag & 4) && colorData) {
        ccFree(colorData);
    }

    if ((dupFlag & 8) && stData) {
        ccFree(stData);
    }

    if ((dupFlag & 0x100) && dmaTagData) {
        ccFree(dmaTagData);
    }

    if ((dupFlag & 0x2000) && material) {
        delete material;
    }
}

inline void ccModel::SetBlendType(int type)
{
    *(ulong*)&alpha = alphaBlendTbl[type];
    if (!type) {
        SetRenderState(CCRS_ZWRITEENABLE, 1);
        flag &= ~0x20;
    }
    else {
        SetRenderState(CCRS_ZWRITEENABLE, 0);
        flag |= 0x20;
    }
}

void ccModel::Init(ccModelChunk* chunk, ccCoord** boneObjTbl, unsigned int boneObjNum)
{
    int i;


    index = chunk->index;
    vertexScale = chunk->vertexScale;
    objTbl = boneObjTbl;
    objNum = boneObjNum;
    type = chunk->type;
    mmatNum = chunk->mmatNum;
    mmat = new ccMmat[chunk->mmatNum];
    zoffs = chunk->zoffs;
    useMatNum = 0;
    useMatTbl = 0;
    dupFlag = 0;
    boneFlag = 0;

    flag = 0;
    test = 0x50000;
    SetBlendType(chunk->blendType);


    if (type & 6) {
        bbox = 0;
    }
    else {
        bbox = &chunk->bbox;
    }


    if (chunk->hitIndex) {
        hit = new ccModelHit;
        hit->data = ((ccHitChunk*)chunk->hitIndex->chunk)->hitModel;
    }
    else {
        hit = 0;
    }










    for (i = 0; i < mmatNum; i++) {
        mmat[i].Init(&chunk->mmat[i]);
    }


    SetUseMaterialTbl();
}

ccModel::~ccModel()
{


    if (useMatTbl) {
        delete[] useMatTbl;
    }





    if ((dupFlag & 0x40) && objTbl) {
        ccFree(objTbl);
    }

    if ((dupFlag & 0x20) && bbox) {
        delete bbox;
    }


    if (hit) {
        delete hit;
    }


    if (mmat) {
        delete[] mmat;
    }
}

void ccModel::Copy(const ccModel& orig)
{
    int i;
    if (orig.mmat) {
        mmat = new ccMmat[orig.mmatNum];
        for (i = 0; i < orig.mmatNum; i++) {
            mmat[i].Copy(orig.mmat[i]);
        }
    }
    if (orig.useMatTbl) {
        useMatTbl = 0;
        useMatNum = 0;
        SetUseMaterialTbl();
    }
    index = orig.index;
    bbox = orig.bbox;
    vertexScale = orig.vertexScale;
    objTbl = orig.objTbl;
    objNum = orig.objNum;
    flag = orig.flag;
    boneFlag = orig.boneFlag;

    zoffs = orig.zoffs;
    type = orig.type;
    mmatNum = orig.mmatNum;

    dupFlag = 0;

    alpha = orig.alpha;
    test = orig.test;



    hit = 0;
}

static inline void DuplicateBbox(ccModel* model, ccBbox* b)
{
    model->bbox = new ccBbox;
    *model->bbox = *b;
    if (model->dupFlag & 0x20) {
        delete b;
    }

    model->dupFlag |= 0x20;
}

void ccModel::Duplicate(unsigned int dup)
{
    int i;

    if (dup & 0x20) {
        if (bbox) {
            DuplicateBbox(this, bbox);
        }
    }

    for (i = 0; i < mmatNum; i++) {
        mmat[i].Duplicate(dup, type);
    }

    SetUseMaterialTbl();
}

void ccModel::ChangeClut(ccClutChunk* clutChunk, ccClutChunk* check)
{
    int i;

    for (i = 0; i < mmatNum; i++) {
        if (!check || check == mmat[i].material->tex.clutChunk) {

            mmat[i].material->tex.clutChunk = clutChunk;
        }
    }
}

void ccModel::ChangeTex(ccTexChunk* texChunk, ccTexChunk* check)
{
    int i;

    for (i = 0; i < mmatNum; i++) {
        if (!check || check == mmat[i].material->tex.texChunk) {

            mmat[i].material->tex.Change(texChunk);
        }
    }
}

void ccModel::SetUV(int u, int v, ccMaterialChunk* check, int mask)
{
    int i;

    for (i = 0; i < useMatNum; i++) {
        if (!check || check == useMatTbl[i]->chunk) {

            if (!(mask & 1)) {
                useMatTbl[i]->u = u - (short)useMatTbl[i]->chunk->cropU;
            }
            if (!(mask & 2)) {
                useMatTbl[i]->v = v - (short)useMatTbl[i]->chunk->cropV;
            }
        }
    }
}

void ccModel::SetUseMaterialTbl()
{
    class CreateTbl {
    public: /* 0x00 */
        ccMaterial* mat;
    }; /* size 0x4 */
    CreateTbl* create;
    ccMaterial* mat;
    int matNum;
    int i;
    int j;
    if (useMatTbl) {
        delete[] useMatTbl;
    }






    create = new CreateTbl[mmatNum];


    matNum = 0;


    for (i = 0; i < mmatNum; i++) {
        mat = mmat[i].material;
        if (mat) {
            for (j = 0; j < matNum; j++) {

                if (create[j].mat == mat) {
                    goto next;
                }
            }
            create[matNum++].mat = mat;
        }
    next:;
    }


    useMatNum = matNum;
    useMatTbl = 0;
    if (matNum) {
        useMatTbl = new ccMaterial*[matNum];
        for (i = 0; i < matNum; i++) {
            useMatTbl[i] = create[i].mat;
        }
    }












































    delete[] create;
}

void ccModel::SetRenderState(CC_RENDER_STATE_TYPE state, int value)
{
    switch (state) {

    case CCRS_ZENABLE:
        test = (test & ~0x10000) | (value << 16);


        break;


    case CCRS_ZWRITEENABLE:
        if (!value) {
            test = (test & ~0x300F) | 0x1001;
        }
        else {
            test = (test & ~0x300F) | 0x100B;
        }
        break;
    default:
        return;
    }
}

void ccMorpher::SetTarget(ccModel* model, float rate, int num)
{
    targetTbl[num].targetModel = model;
    targetTbl[num].rate = rate;
}

void ccMorpher::SetTargetNum(int num)
{
    targetNum = num;
}

inline float Itof0(int i)
{
    float f;

    VU_ITOF0(f, i);
    return f;
}

inline void* zzLayerGetWork(ccLayer* l, int size)
{
    return l->packetCtrl.GetWork(size);
}

static inline ccModelDmaVertex* VertexDataOf(ccDrawModelParam* param)
{
    return param->vertexData;
}

// Switches to a fresh vertex buffer once
static inline int SetupVertex(ccDrawModelParam* param, ccModelDmaVertex*& v0, ccModelDmaVertex*& v1)
{
    unsigned int size;
    int ok;

    if (!(param->rwflag & 1)) {
        size = (param->vertexNum * sizeof(ccModelDmaVertex) + 15) & ~15;
        v1 = (ccModelDmaVertex*)zzLayerGetWork(param->layer, size);
        if (v1) {
            ((u_long128*)v1)[(size >> 4) - 1] = 0;
            v0 = VertexDataOf(param);
            param->rwflag |= 1;
            param->vertexData = v1;
            param->dmaTagData = 0;
            ok = 1;
        }
        else {
            ok = 0;
        }
    }
    else {
        v1 = VertexDataOf(param);
        ok = 1;
        v0 = v1;
    }

    return ok;
}

void ccMorpher::Modify(ccDrawModelParam* param)
{
    class ttbl {
    public:
        /* 0x00 */ ulong rate;
        /* 0x08 */ ccModelDmaVertex* vertex;
    };
    class S {
    public:
        /* 0x00 */ ttbl tbl[16];
    };
    ccModelDmaVertex* v0;
    ccModelDmaVertex* v1;
    S* s;
    ccMorphTarget* tbl;
    int num;
    int vnum;

    if (!targetNum) {
        return;
    }

    if (!SetupVertex(param, v0, v1)) {
        return;
    }

    s = (S*)ccSpadAlloc(sizeof(S));
    tbl = targetTbl;
    num = targetNum;
    vnum = param->vertexNum;
    {
        int i;

        for (i = 0; i < num; i++) {
            ccModel* targetModel;
            ccModelChunk* modelChunk;

            targetModel = tbl[i].targetModel;
            s->tbl[i].vertex = targetModel->mmat[param->mmatNum].vertexData;
            if (targetModel->index) {
                modelChunk = (ccModelChunk*)targetModel->index->chunk;
                if (modelChunk->vertexScale != param->vertexScale) {
                    float l_scale;
                    unsigned int l_mmatNum;
                    ccMmat* l_mmat;
                    unsigned int k;

                    l_scale = targetModel->vertexScale / param->vertexScale;
                    l_mmatNum = targetModel->mmatNum;
                    l_mmat = targetModel->mmat;
                    for (k = 0; k < l_mmatNum; k++, l_mmat++) {
                        ccModelDmaVertex* vdata;
                        unsigned int vnum;
                        unsigned int j;

                        vdata = l_mmat->vertexData;
                        vnum = l_mmat->vertexNum;
                        for (j = 0; j < vnum; j++) {
                            vdata[j].x = Ftoi0(l_scale * Itof0(vdata[j].x));
                            vdata[j].y = Ftoi0(l_scale * Itof0(vdata[j].y));
                            vdata[j].z = Ftoi0(l_scale * Itof0(vdata[j].z));
                        }
                    }

                    modelChunk->vertexScale = param->vertexScale;
                    targetModel->vertexScale = param->vertexScale;
                }
            }

            {
                float frate;
                ulong lrate;

                frate = tbl[i].rate;

                // 4.12 fixed-point rate in three halfwords
#ifdef PC_PORT
                {
                    // Same bits as the VU sequence: the converted rate in the low word and the float's
                    // sign extension (as mfc1 leaves it) in the high word, then replicated by halfword.
                    union {
                        float f;
                        int i;
                    } bits;
                    u_long r;

                    bits.f = frate;
                    r = (unsigned int)pc_vu_ftoi(frate, 4096.0f) | ((u_long)(unsigned int)(bits.i >> 31) << 32);
                    lrate = (((r << 16) | r) << 16) | r;
                }
#else
                __asm__ volatile("qmtc2.ni %1, $vf1; vftoi12.x $vf1, $vf1; qmfc2.ni %0, $vf1; dsll $t0, %0, 16; or $t0, $t0, %0; dsll $t0, $t0, 16; or %0, $t0, %0"
                                 : "=r"(lrate)
                                 : "r"(frate)
                                 : "t0");
#endif
                s->tbl[i].rate = lrate;
            }
        }
    }

#ifdef PC_PORT
    {
        // The MMI loop in C++. Per vertex, over all targets: accumulate the halfword difference
        // (target - base) times the rate in 32-bit lanes, then shift down 12 bits and add the base
        // with signed saturation. Each target's vertex pointer advances as in the loop.
        int j;
        int t;
        int k;

        for (j = 0; j < vnum; j++, v0++, v1++) {
            signed short base[3] = { v0->x, v0->y, v0->z };
            unsigned int acc[3] = { 0, 0, 0 };
            signed short out[3];

            for (t = 0; t < num; t++) {
                ccModelDmaVertex* tv = s->tbl[t].vertex;
                signed short target[3] = { tv->x, tv->y, tv->z };

                for (k = 0; k < 3; k++) {
                    signed short d = (signed short)(target[k] - base[k]);
                    signed short rate = (signed short)(s->tbl[t].rate >> (16 * k));

                    acc[k] += (unsigned int)(d * rate);
                }
                s->tbl[t].vertex = tv + 1;
            }
            for (k = 0; k < 3; k++) {
                int sum = (signed short)((int)acc[k] >> 12) + base[k];

                out[k] = (signed short)(sum > 32767 ? 32767 : sum < -32768 ? -32768 : sum);
            }
            v1->x = out[0];
            v1->y = out[1];
            v1->z = out[2];
        }
    }
#else
    // Operands bind v0/v1; bare names would be registers
    __asm__ volatile(".set noreorder; \
        addu $t1, $zero, %2; \
        dsll $t1, $t1, 1; \
        addu $t1, $t1, %2; \
        dsll $t1, $t1, 1; \
        addu $t1, $t1, %1; \
        addu $t6, $zero, %3; \
        dsll $t6, $t6, 4; \
        addu $t6, $t6, %4; \
        vloop: ldl $t0, 0x7(%0); \
        ldr $t0, 0x0(%0); \
        addiu %0, %0, 0x6; \
        addu $t4, $zero, %4; \
        pmthi $zero; \
        pmtlo $zero; \
        pextlh $t0, $zero, $t0; \
        tloop: lw $t2, 0x8($t4); \
        ld $t3, 0x0($t4); \
        addiu $t2, $t2, 0x6; \
        ldl $t5, 0x1($t2); \
        ldr $t5, -0x6($t2); \
        sw $t2, 0x8($t4); \
        addiu $t4, $t4, 0x10; \
        pextlh $t3, $zero, $t3; \
        pextlh $t5, $zero, $t5; \
        psubh $t5, $t5, $t0; \
        bne $t4, $t6, tloop; \
        pmaddh $t5, $t5, $t3; \
        addiu %1, %1, 0x6; \
        psraw $t5, $t5, 12; \
        paddsh $t5, $t5, $t0; \
        ppach $t5, $zero, $t5; \
        sh $t5, -0x6(%1); \
        dsrl $t5, $t5, 16; \
        sh $t5, -0x4(%1); \
        dsrl $t5, $t5, 16; \
        bne %1, $t1, vloop; \
        sh $t5, -0x2(%1);"
                     : "+&r"(v0), "+&r"(v1)
                     : "r"(vnum), "r"(num), "r"(s)
                     : "t0", "t1", "t2", "t3", "t4", "t5", "t6", "memory");
#endif
    ccSys->spadAdrs = (upointer)s;
}

void ccObj::Duplicate(unsigned int dup)
{
    ccModel* m;
    ccShadowModel* s;
    if (model) {
        if (dup & 0x4000) {
            m = model;

            model = new ccModel(*model);

            if (dupModel) {

                ccHalt();
                delete m;
            }

            dupModel = 1;
        }


        model->Duplicate(dup);
    }

    if (shadow) {
        if (dup & 0x4000) {
            s = shadow;

            shadow = new ccShadowModel(*shadow);

            if (dupShadow) {

                ccHalt();
                delete s;
            }

            dupShadow = 1;
        }


        shadow->Duplicate(dup);
    }
}

void ccObj::Init(ccObjChunk* chunk, ccCoord** boneObjTbl, unsigned int boneObjNum)
{



    ccstag = 0x100;


    parent = 0;


    if (GetChunk(chunk->modelIndex)) {

        dupModel = 1;
        model = new ccModel((ccModelChunk*)GetChunk(chunk->modelIndex), boneObjTbl, boneObjNum);
        dispSW = 3;
    }
    else {
        dupModel = 0;
        model = 0;
        dispSW = 0;
    }


    if (chunk->shadowIndex && GetChunk(chunk->shadowIndex)) {


        dupShadow = 1;
        shadow = new ccShadowModel((ccModelChunk*)GetChunk(chunk->shadowIndex), 0, 0);
        shadowSW = 1;
    }
    else {
        dupShadow = 0;
        shadow = 0;
        shadowSW = 0;
    }

    index = chunk->index;
    modifier = 0;
    fogSW = 1;
    aa1SW = 0;

    if (chunk->succession & 1) {
        flag |= 1;
    }
    if (chunk->succession & 2) {
        partFlag = 1;
    }
    else {
        partFlag = 0;
    }
}

ccObj::~ccObj()
{
    if (dupModel && model) {
        delete model;
    }
    if (dupShadow && shadow) {
        delete shadow;
    }
}

void ccObj::SetModel(ccModel* model)
{
    if (this->model) {
        if (dupModel) {
            delete this->model;
        }
    }
    dispSW = model ? 3 : 0;
    dupModel = 0;
    this->model = model;
}

void ccObj::SetRenderState(CC_RENDER_STATE_TYPE state, int value)
{
    if (model) {
        model->SetRenderState(state, value);
    }
}

void ccPart::Init(ccPartChunk* chunk)
{
    ccstag = 0xD00;


    index = chunk->index;
    parent = 0;
}

void ccEff::Init(ccEffChunk* chunk, int fogSw)
{
    index = chunk->index;
    pos[0] = 0.0f;
    pos[1] = 0.0f;
    pos[2] = 0.0f;
    pos[3] = 1.0f;
    scaleX = 1.0f;
    scaleY = 1.0f;
    transparency = 1.0f;
    rotate = 0.0f;
    color = 0x808080;
    patNum = chunk->patNum;
    pat = chunk->pat;
    wh = chunk->wh;
    x0 = chunk->x0;
    x1 = chunk->x1;
    y0 = chunk->y0;
    y1 = chunk->y1;
    zoffs = chunk->zoffs;
    flag = chunk->flag;
    tex.Set((ccTexChunk*)chunk->texIndex->chunk);


    prim = ((fogSw & 0xFFFF) << 5) | 0x54;
    test = 0x50000;

    SetBlendType(chunk->flag & 7);
}

void ccEff::ChangeClut(ccClutChunk* clutChunk, ccClutChunk* chunk)
{
    if (chunk == tex.clutChunk) {
        tex.clutChunk = clutChunk;
    }
}

void ccEff::SetRenderState(CC_RENDER_STATE_TYPE state, int value)
{
    switch (state) {

    case CCRS_ZENABLE:
        test = (test & ~0x10000) | ((slong)value << 16);


        break;


    case CCRS_ZWRITEENABLE:
        if (!value) {
            test = (test & ~0x300F) | 0x1001;
        }
        else {
            test = (test & ~0x300F) | 0x100B;
        }
        break;
    default:
        return;
    }
}

void ccEff::SetBlendType(int type)
{
    *(ulong*)&alpha = alphaBlendTbl[type];
    if (!type) {
        SetRenderState(CCRS_ZWRITEENABLE, 1);
        flag &= ~0x20;
    }
    else {
        SetRenderState(CCRS_ZWRITEENABLE, 0);
        flag |= 0x20;
    }
}

void ccEff::Draw(float* pos, unsigned short patNum)
{
    this->pos[0] = pos[0];
    this->pos[1] = pos[1];
    this->pos[2] = pos[2];
    Draw(patNum);
}

int ccModel::CheckBoundingBox(sceVu0FMATRIX lw)
{
    sceVu0FMATRIX m;

    if (bbox) {
        sceVu0MulMatrix(m, ccLayer::active->view->world_screen, lw);
        if (!_ccCheckBoundingBoxEx((sceVu0FVECTOR*)bbox, ccLayer::active->view, m, (spointer)mc0_CheckBoundingBox >> 3)) {
            return 0;
        }

        return 1;
    }

    return 1;
}

class ccNoize : public ccModifier {
public:
    /* 0x10 */ float scale;

    ~ccNoize();
}; /* size 0x14 */

// FAKEMATCH
ccNoize::~ccNoize()
{
}

extern unsigned int mc_DrawEff[];

inline void* zzGetWork(ccDrawPacketCtrl* c, int size)
{
    return c->GetWork(size);
}

static inline float ClipMinDepth(ccView* view)
{
    return view->bboxClipMin[3];
}

static inline float ClipMaxDepth(ccView* view)
{
    return view->bboxClipMax[3];
}

// Camera-facing sprite via the VU1 effect microprogram
void ccEff::Draw(unsigned short patNum)
{
    class S {
    public: /* 0x00 */
        sceVu0FMATRIX m0; /* 0x40 */
        float z;
    };
    int t;
    unsigned int uv;
    S* s;
    ccLayer* layer;
    ccView* view;
    ccEffPac0* dl;
    t = Ftoi0(transparency * (int)pat[patNum].transparency) >> 5;
    if (t < 0) {
        return;
    }
    if (t > 255) {
        t = 255;
    }

    uv = *(unsigned int*)&pat[patNum].u;






    s = (S*)ccSpadAlloc(sizeof(S));

    layer = ccLayer::active;
    view = layer->view;


    sceVu0UnitMatrix(s->m0);
    s->m0[0][0] = scaleX;
    s->m0[1][1] = scaleY;
    if (rotate) {
        sceVu0RotMatrixZ(s->m0, s->m0, rotate);
    }
    sceVu0MulMatrix(s->m0, view->fview, s->m0);
    sceVu0TransMatrix(s->m0, s->m0, pos);
    sceVu0MulMatrix(s->m0, view->world_screen, s->m0);


    if (!(s->m0[3][3] < ClipMinDepth(view)) && s->m0[3][3] <= ClipMaxDepth(view)) {



        dl = (ccEffPac0*)zzGetWork(&layer->packetCtrl, sizeof(ccEffPac0));
        if (dl) {
            *(u_long128*)&dl->nextTag1 = 0;
            dl->nextTag1.id = 0x20;
            dl->nextTag1.next = &dl->nextTag2;

            *(u_long128*)&dl->nextTag2 = 0;
            dl->nextTag2.id = 0x20;
            dl->nextTag2.qwc = 0x19;
            dl->nextTag2.p[0] = 0x05000000;
            dl->nextTag2.p[1] = 0x01000404;





            tex.MakePacketLoadData(layer, &dl->nextTag1);


            if (t < 0x1000 || (flag & 0x20) || (tex.texChunk ? tex.texChunk->flag & 8 : 0)) {




                layer->sort.Add(s->m0[3][2] / s->m0[3][3], &dl->nextTag1, &dl->nextTag2);
            }
            else {





                AddPacketFront(&layer->packetCtrl, &dl->nextTag1, &dl->nextTag2);
            }











            dl->vif0[0] = 0x20000000;
            dl->vif0[1] = 0x50505050;
            dl->vif0[2] = 0x13000000;
            dl->vif0[3] = 0x6C124000;

            sceVu0CopyMatrix(dl->matrix, s->m0);
            dl->fogInfo[0] = ccDrawEnv::active->fMin;
            dl->fogInfo[1] = ccDrawEnv::active->fMax;
            dl->fogInfo[2] = ccDrawEnv::active->fogB;
            dl->fogInfo[3] = ccDrawEnv::active->fogA;

            ulong gif0Tbl[2] = { 0xA000000000000001, 0xEEEEEEEEEEEEEEEE };



            ulong gif1Tbl[2] = { 0, 0x000000052525252A };
            ulong test1;
            int aref;
            gif1Tbl[0] = 1 | 0x8000 | ((slong)1 << 46) | ((ulong)prim << 47) | ((slong)9 << 60);




            *(u_long128*)&dl->gtag0 = *(u_long128*)gif0Tbl;


            if (!(flag & 0x20)) {

                aref = tex.texChunk ? (tex.texChunk->aref * t) >> 7 : 0;
                test1 = test | ((slong)aref << 4);
            }
            else {
                test1 = test;
            }

            *(ulong*)&dl->alpha = *(ulong*)&alpha;
            dl->alphaAdrs = 0x42;







            if (test1 & 0x10000) {
                *(ulong*)&dl->test = test1;
                dl->testAdrs = 0x47;
                *(ulong*)&dl->zbuf = ccSys->zbuf_1;
                dl->zbufAdrs = 0x4E;
            }
            else {
                *(ulong*)&dl->test = (test1 & ~(slong)0x70000) | 0x30000;
                dl->testAdrs = 0x47;
                *(ulong*)&dl->zbuf = ccSys->zbuf_1 | ((slong)1 << 32);
                dl->zbufAdrs = 0x4E;
            }




            if (tex.texChunk) {

                if (tex.clutChunk) {
                    *(ulong*)&dl->tex0 = *(ulong*)&tex.texChunk->tex0 | *(ulong*)&tex.clutChunk->tex0;
                }
                else {
                    *(ulong*)&dl->tex0 = *(ulong*)&tex.texChunk->tex0;
                }
                dl->tex0Adrs = 6;
                *(ulong*)&dl->tex1 = *(ulong*)&tex.texChunk->tex1 | *(ulong*)&ccDrawEnv::active->tex1;
                dl->tex1Adrs = 0x14;
                *(ulong*)&dl->miptbp1 = *(ulong*)&tex.texChunk->miptbp1;
                dl->miptbp1Adrs = 0x34;
                *(ulong*)&dl->clamp = *(ulong*)&tex.texChunk->clamp;
                dl->clampAdrs = 8;
            }
            else {
                *(ulong*)&dl->tex0 = 0;
                dl->tex0Adrs = 6;
                *(ulong*)&dl->tex1 = 0;
                dl->tex1Adrs = 0x14;
                *(ulong*)&dl->miptbp1 = 0;
                dl->miptbp1Adrs = 0x34;
                *(ulong*)&dl->clamp = 0;
                dl->clampAdrs = 8;
            }
            *(ulong*)&dl->texflush = 0;
            dl->texflushAdrs = 0x3F;
            *(ulong*)&dl->rgbaq = (unsigned int)((color & 0xFFFFFF) | (t << 24)) | ((slong)0x3F800000 << 32);
            dl->rgbaqAdrs = 1;
            *(ulong*)&dl->fogcol = ccDrawEnv::active->fogColor;
            dl->fogcolAdrs = 0x3D;

            *(u_long128*)&dl->gtag1 = *(u_long128*)gif1Tbl;



            dl->vif1[0] = 0x05000001;
            dl->vif1[1] = 0x30000000;
            dl->vif1[2] = uv & 0xFFFF;
            dl->vif1[3] = uv >> 16;
            dl->vif1[4] = 0;
            dl->vif1[5] = 0x3F800000;
            dl->vif1[6] = 0;
            dl->vif1[7] = 0x75044020;
            dl->uv0 = 0;
            dl->uv1 = wh & 0xFFFF;
            dl->uv2 = wh & 0xFFFF0000;
            dl->uv3 = wh;


            dl->vif2[0] = 0;
            dl->vif2[1] = 0x74044024;

            dl->x0 = dl->x2 = x0;

            dl->x1 = dl->x3 = x1;

            dl->y0 = dl->y1 = y0;

            dl->y2 = dl->y3 = y1;




            dl->vif3[0] = 0;
            dl->vif3[1] = ((spointer)mc_DrawEff >> 3) | 0x14000000;
        }
    }
    ccSys->spadAdrs = (upointer)s;
}

void ccEffObj::Init(ccEffChunk* chunk)
{
    eff.Init(chunk, 1);
    ccstag = 0xE00;
    pat = 0;

    if (chunk->succession & 1) {
        flag |= 1;
    }
    if (chunk->succession & 2) {
        partFlag = 1;
    }
    else {
        partFlag = 0;
    }
}

void ccEffObj::ChangeClut(ccClutChunk* clutChunk, ccClutChunk* chunk)
{
    if (chunk == eff.tex.clutChunk) {
        eff.tex.clutChunk = clutChunk;
    }
}

void ccEffObj::SetRenderState(CC_RENDER_STATE_TYPE state, int value)
{
    eff.SetRenderState(state, value);
}

void ccEffObj::DrawNoAnm()
{

    if (pat == 0xFFFF) {
        return;
    }

    UpdateLWMatrix();
    eff.Draw(lwMatrix[3], pat);
}

int ccEffObj::Animate(int frame)
{
    if (pat == 0xFFFF) {
        return -1;
    }
    if (pat == 0xFFFE) {
        pat = frame - 1;
    }
    else {
        pat += frame;
    }
    if (pat >= eff.patNum) {
        pat = 0xFFFF;
    }
    return pat;
}

void ccEffObj::StartAnm()
{
    pat = 0xFFFE;
}

void ccEffObj::EndAnm()
{
    SetTransparency(0.0f);
    pat = 0xFFFF;
}

int ccEffObj::CheckAnimate()
{
    return (pat == 0xFFFF) ? 0 : 1;
}

// chunk is shared; coord is per instance
inline ccObj::ccObj(ccCoordChunk* coord, ccObjChunk* chunk, ccCoord** boneObjTbl, unsigned int boneObjNum)
{
    Init(chunk, boneObjTbl, boneObjNum);
    index = coord->index;
    if (coord->succession & 1) {
        flag |= 1;
    }

    if (coord->succession & 2) {
        partFlag = 1;
    }
    else {
        partFlag = 0;
    }
}

inline ccEffObj::ccEffObj(ccEffChunk* chunk, ccCoordChunk* coord)
    : eff(chunk, 1)
{
    ccstag = 0xE00;
    pat = 0;
    if (chunk->succession & 1) {
        flag |= 1;
    }

    if (chunk->succession & 2) {
        partFlag = 1;
    }
    else {
        partFlag = 0;
    }

    index = coord->index;
    if (coord->succession & 1) {
        flag |= 1;
    }

    if (coord->succession & 2) {
        partFlag = 1;
    }
    else {
        partFlag = 0;
    }
}

// Roots (-1) parent to the clump
inline void ccClump::SetParent()
{
    int i;

    for (i = 0; i < objNum; i++) {
        if (((ccClumpChunk*)index->chunk)->parentTbl[i] != -1) {
            objTbl[i]->parent = objTbl[((ccClumpChunk*)index->chunk)->parentTbl[i]];
        }
        else {
            objTbl[i]->parent = this;
        }
    }
}

void ccClump::Init(ccClumpChunk* chunk)
{
    int i;
    ccChunkIndex* objIndex;
    ccChunkIndex* baseIndex;

    index = chunk->index;
    ccstag = 0x900;
    if (chunk) {
        dupObj = 1;
        objTbl = (ccCoord**)ccMalloc(chunk->objNum * sizeof(ccCoord*));
        objNum = chunk->objNum;
        for (i = 0; i < objNum; i++) {
            objIndex = chunk->objIndexTbl[i];
            if ((baseIndex = ccGetExternalIndex(objIndex)) != 0) {
                switch (baseIndex->ccstag) {
                case 0x100:
                    objTbl[i] = new ccObj((ccCoordChunk*)objIndex->chunk, (ccObjChunk*)baseIndex->chunk, objTbl, objNum);
                    break;
                case 0xE00:
                    objTbl[i] = new ccEffObj((ccEffChunk*)baseIndex->chunk, (ccCoordChunk*)objIndex->chunk);
                    break;
                case 0xD00:
                    objTbl[i] = new ccPart((ccPartChunk*)baseIndex->chunk, (ccCoordChunk*)objIndex->chunk);
                    break;
                }
            }
        }

        SetParent();
    }
    else {
        objTbl = 0;
        objNum = 0;
        dupObj = 0;
    }
}

ccClump::~ccClump()
{
    int i;
    if (dupObj) {

        for (i = 0; i < objNum; i++) {
            switch (objTbl[i]->ccstag) {
            case 0x100:
                delete (ccObj*)objTbl[i];
                break;
            case 0xE00:

                delete (ccEffObj*)objTbl[i];
                break;
            case 0xD00:

                delete (ccPart*)objTbl[i];
                break;
            }
        }

        ccFree(objTbl);
    }
}

inline ccCoord::ccCoord(ccCoord& orig)
{
    sceVu0CopyMatrix(matrix, orig.matrix);
    sceVu0CopyMatrix(lwMatrix, orig.lwMatrix);
    parent = orig.parent;
    ccstag = orig.ccstag;
    matCalcSW = orig.matCalcSW;
    flag = orig.flag;
    localtp = orig.localtp;
    worldtp = orig.worldtp;
}

// Shares model and shadow until Duplicate
inline ccObj::ccObj(ccObj& orig)
    : ccCoord(orig)
{
    index = orig.index;
    model = orig.model;
    shadow = orig.shadow;
    dispSW = orig.dispSW;
    shadowSW = orig.shadowSW;
    fogSW = orig.fogSW;
    aa1SW = orig.aa1SW;
    dupModel = 0;
    dupShadow = 0;
    partFlag = orig.partFlag;
}

// Only boned models (type & 4)
inline void ccModel::SetBoneObjTbl(ccCoord** boneObjTbl, unsigned int boneObjNum)
{
    if (type & 4) {
        objTbl = boneObjTbl;
        objNum = boneObjNum;
    }
}

inline void ccObj::SetBoneObjTbl(ccCoord** boneObjTbl, unsigned int boneObjNum)
{
    if (model) {
        model->SetBoneObjTbl(boneObjTbl, boneObjNum);
    }
}

void ccClump::Duplicate(unsigned int dup)
{
    int i;
    ccCoord** oldObjTbl;
    if (dup & 0x8000) {
        oldObjTbl = objTbl;
        objTbl = (ccCoord**)ccMalloc(objNum * sizeof(ccCoord*));
        for (i = 0; i < objNum; i++) {
            if (oldObjTbl[i]) {
                switch (oldObjTbl[i]->ccstag) {
                case 0x100:
                    objTbl[i] = new ccObj(*(ccObj*)oldObjTbl[i]);
                    if (dupObj) {

                        ccHalt();
                        delete (ccObj*)oldObjTbl[i];
                    }
                    break;


                case 0xE00:
                    ccHalt();
                    break;
                case 0xD00:

                    ccHalt();
                    break;
                }
            }
        }

        SetParent();
        dupObj = 1;
    }


    for (i = 0; i < objNum; i++) {
        if (objTbl[i]) {
            switch (objTbl[i]->ccstag) {
            case 0x100:
                ((ccObj*)objTbl[i])->Duplicate(dup);

                ((ccObj*)objTbl[i])->SetBoneObjTbl(objTbl, objNum);
                break;
            case 0xE00:

                ccHalt();
                break;
            case 0xD00:

                ccHalt();
                break;
            }
        }
    }
}

void ccClump::HitEnable()
{
    for (int i = 0; i < objNum; i++) {
        switch (objTbl[i]->ccstag) {
        case 0x100:
            if (((ccObj*)objTbl[i])->model && ((ccObj*)objTbl[i])->model->hit) {
                ((ccObj*)objTbl[i])->model->hit->HitEnable(0);
            }
            break;
        }
    }
}

void ccClump::HitEnable(int type)
{
    for (int i = 0; i < objNum; i++) {
        switch (objTbl[i]->ccstag) {
        case 0x100:
            if (((ccObj*)objTbl[i])->model) {
                ((ccObj*)objTbl[i])->model->HitEnable(type);
            }
            break;
        }
    }
}

void ccClump::HitDisable()
{
    for (int i = 0; i < objNum; i++) {
        switch (objTbl[i]->ccstag) {
        case 0x100:
            if (((ccObj*)objTbl[i])->model && ((ccObj*)objTbl[i])->model->hit) {
                ((ccObj*)objTbl[i])->model->hit->HitDisable();
            }
            break;
        }
    }
}

void ccClump::SetHitMatrix(ccCoord* coord)
{
    for (int i = 0; i < objNum; i++) {
        switch (objTbl[i]->ccstag) {
        case 0x100:
            if (((ccObj*)objTbl[i])->model) {
                ((ccObj*)objTbl[i])->model->SetHitMatrix(coord);
            }
            break;
        }
    }
}

void ccClump::SetHitMatrix(sceVu0FMATRIX lwMatrix)
{
    for (int i = 0; i < objNum; i++) {
        switch (objTbl[i]->ccstag) {
        case 0x100:
            if (((ccObj*)objTbl[i])->model) {
                ((ccObj*)objTbl[i])->model->SetHitMatrix(lwMatrix);
            }
            break;
        }
    }
}

// With result: collects every match and returns null
ccCoord* ccClump::GetObjAdrsF(const char* name, int f, ccSubstSearchResult* result)
{
    ccSearchChunkName tmp;
    int i;
    ccChunkIndex* index;
    ccSetSearchChunkName(tmp, name);

    for (i = 0; i < objNum; i++) {

        switch (objTbl[i]->ccstag) {
        case 0x100:
            index = ((ccObj*)objTbl[i])->index;
            break;
        case 0xE00:
            index = ((ccEffObj*)objTbl[i])->index;
            break;
        case 0xD00:
            index = ((ccPart*)objTbl[i])->index;
            break;
        default:
            continue;
        }
        if (ccMatchIndex(tmp, index)) {
            if (result) {
                result->SetTbl(objTbl[i], objTbl[i]->ccstag);
            }
            else {
                return objTbl[i];
            }
        }
    }

    if (!result && !f) {



        ccHalt();
    }
    return 0;
}

inline void ccModel::ChangeTex(ccTexChunk* texChunk, ccMaterialChunk* check)
{
    int i;

    for (i = 0; i < useMatNum; i++) {
        if (check == useMatTbl[i]->chunk) {
            useMatTbl[i]->tex.Change(texChunk);
        }
    }
}

void ccClump::ChangeTex(ccTexChunk* texChunk, ccMaterialChunk* check)
{
    int i;

    for (i = 0; i < objNum; i++) {
        switch (objTbl[i]->ccstag) {
        case 0x100:
            if (((ccObj*)objTbl[i])->model) {
                ((ccObj*)objTbl[i])->model->ChangeTex(texChunk, check);
            }
            break;
        case 0xE00:
            break;
        }
    }
}

void ccClump::ChangeClut(ccClutChunk* clutChunk, ccClutChunk* check)
{
    int i;

    for (i = 0; i < objNum; i++) {
        switch (objTbl[i]->ccstag) {
        case 0x100:
            if (((ccObj*)objTbl[i])->model) {
                ((ccObj*)objTbl[i])->model->ChangeClut(clutChunk, check);
            }
            break;
        case 0xE00:
            ((ccEffObj*)objTbl[i])->ChangeClut(clutChunk, check);
            break;
        }
    }
}

inline void ccModel::ChangeClut(ccClutChunk* clutChunk, ccMaterialChunk* check)
{
    int i;

    for (i = 0; i < useMatNum; i++) {
        if (check == useMatTbl[i]->chunk) {
            useMatTbl[i]->tex.clutChunk = clutChunk;
        }
    }
}

void ccClump::ChangeClut(ccClutChunk* clutChunk, ccMaterialChunk* check)
{
    int i;

    for (i = 0; i < objNum; i++) {
        switch (objTbl[i]->ccstag) {
        case 0x100:
            if (((ccObj*)objTbl[i])->model) {
                ((ccObj*)objTbl[i])->model->ChangeClut(clutChunk, check);
            }
            break;
        case 0xE00:
            break;
        }
    }
}

inline int FogPrim(int prim, int sw)
{
    return (prim & ~0x20) | ((sw & 0xFFFF) << 5);
}

void ccClump::SetFogSw(int sw)
{
    int i;

    for (i = 0; i < objNum; i++) {
        switch (objTbl[i]->ccstag) {
        case 0x100:
            ((ccObj*)objTbl[i])->fogSW = sw;
            break;
        case 0xE00:
            ((ccEffObj*)objTbl[i])->eff.SetPrim(FogPrim(((ccEffObj*)objTbl[i])->eff.GetPrim(), sw));
            break;
        }
    }
}

void ccClump::SetShadowSw(int sw)
{
    int i;

    for (i = 0; i < objNum; i++) {
        switch (objTbl[i]->ccstag) {
        case 0x100:
            ((ccObj*)objTbl[i])->shadowSW = sw;
            break;
        }
    }
}

void ccClump::SetTransparency(float t)
{
    int i;

    for (i = 0; i < objNum; i++) {
        switch (objTbl[i]->ccstag) {
        case 0x100:
            objTbl[i]->SetTransparency(t);
            break;
        }
    }
}

// Bytes of DMA tags; 48 vertices per block
unsigned int ccModelDmaTag_GetUseSize(unsigned int vertexNum, unsigned short type)
{
    unsigned int n;

    n = (vertexNum + 47) / 48;
    return (n * (((type & 1) ? 1 : 2) + 5 + ((type & 1) ? 0 : 1) + ((type & 0x400) ? 0 : 1)) + 2) * 16;
}

unsigned int ccModelDmaVertex_GetUseSize(unsigned int vertexNum)
{
    unsigned int size;

    size = vertexNum * sizeof(ccModelDmaVertex);
    size = (size + 15) & ~15;
    return size;
}

unsigned int ccModelDmaNormal_GetUseSize(unsigned int vertexNum)
{
    unsigned int size;

    size = vertexNum * 4;
    size = (size + 15) & ~15;
    return size;
}

unsigned int ccModelDmaColor_GetUseSize(unsigned int vertexNum)
{
    unsigned int size;

    size = vertexNum * sizeof(ccModelDmaColor);
    size = (size + 15) & ~15;
    return size;
}

unsigned int ccModelDmaST_GetUseSize(unsigned int vertexNum)
{
    unsigned int size;

    size = vertexNum * sizeof(ccModelDmaST);
    size = (size + 15) & ~15;
    return size;
}

// Unused; retail's link dropped it
static int ccVu1TripleBuffOffs[3];
// VU1 ITOP for the two double-buffered triangle blocks
static int triOffsTbl[2] = { 0x276, 0xEC };

// Per-block VIF/GIF headers and MSCAL tags; Set* fill the REF tags
void ccModelDmaTag_SetTag(_sceDmaTag* dp, unsigned int vertexNum, unsigned short type)
{
    int num;
    int cnt;
    int sk2;
    int n;
    sk2 = ((type & 1) ? 1 : 2) + 1 + ((type & 0x400) ? 0 : 1) + ((type & 1) ? 0 : 1);




    *(u_long128*)dp = 0;
    dp->id = 0x10;
    dp->qwc = 0;
    dp->p[0] = 0x030000EC;
    dp->p[1] = 0x0200018A;
    dp++;

    cnt = 0;
    for (num = vertexNum; num > 0; num -= 48, cnt++) {
        n = (num < 48) ? num : 48;


        *(u_long128*)dp = 0;
        dp->id = 0x10;
        dp->qwc = 2;


        ((unsigned int*)&dp[1])[0] = 0;
        ((unsigned int*)&dp[1])[1] = 0x10000000;
        ((unsigned int*)&dp[1])[2] = 0x05000000;
        ((unsigned int*)&dp[1])[3] = 0x6C01C000;


        *(u_long128*)&dp[2] = 0;
        ((ulong*)&dp[2])[0] = (slong)n | 0x8000 | ((slong)4 << 60);
        ((ulong*)&dp[2])[1] = 0x512A;
        dp += 3;

        dp += sk2;


        *(u_long128*)dp = 0;
        dp->id = 0x10;
        dp->qwc = 0;
        dp->p[0] = triOffsTbl[cnt & 1] | 0x04000000;
        if (type & 1) {
            dp->p[1] = ((spointer)(cnt == 0 ? mc02_Start00 : mc02_Start01) >> 3) | 0x14000000;
        }
        else {
            dp->p[1] = ((spointer)(cnt == 0 ? mc01_Start00 : mc01_Start01) >> 3) | 0x14000000;
        }
        dp += 1;
    }

    *(u_long128*)dp = 0;
    dp->id = 0x60;
    dp->qwc = 0;
    dp->p[0] = 0;
    dp->p[1] = 0x01000404;
}

// Positions unpack as V3-16
void ccModelDmaTag_SetVertex(_sceDmaTag* dp, unsigned int vertexNum, unsigned short type, ccModelDmaVertex* vertexData)
{
    int num;
    int sk2;
    int i;
    int n;

    sk2 = ((type & 1) ? 1 : 2) + ((type & 1) ? 0 : 1) + ((type & 0x400) ? 0 : 1) + 1;



    dp++;

    for (i = 0, num = vertexNum; num > 0; num -= 48, i++) {
        n = (num < 48) ? num : 48;




        *(u_long128*)&dp[3] = 0;
        dp[3].id = 0x30;
        dp[3].qwc = (n * sizeof(ccModelDmaVertex) + 15) >> 4;
        dp[3].next = (_sceDmaTag*)&vertexData[i * 48];
        dp[3].p[0] = 0x05000000;
        dp[3].p[1] = 0x69008009 | (n << 16);
        dp += 4;

        dp += sk2;
    }
}

// Unlit-color models mask the fourth component with STMASK
void ccModelDmaTag_SetNormal(_sceDmaTag* dp, unsigned int vertexNum, unsigned short type, ccModelDmaNormal* normalData)
{
    int num, sk2, i, n;
    if (!normalData) {
        return;
    }

    dp++;


    sk2 = ((type & 1) ? 0 : 1) + ((type & 0x400) ? 0 : 1) + 1;




    for (i = 0, num = vertexNum; num > 0; num -= 48, i++) {
        n = (num < 48) ? num : 48;


        if (type & 1) {

            *(u_long128*)&dp[4] = 0;
            dp[4].id = 0x30;
            dp[4].qwc = (n * sizeof(ccModelDmaNormal) + 15) >> 4;
            dp[4].next = (_sceDmaTag*)&normalData[i * 48];
            dp[4].p[0] = 0x05000000;
            dp[4].p[1] = 0x6E00800A | (n << 16);
            dp += 5;
        }
        else {
            *(u_long128*)&dp[4] = 0;
            dp[4].id = 0x10;
            dp[4].qwc = 0;
            dp[4].p[0] = 0x20000000;
            dp[4].p[1] = 0x3F3F3F3F;


            *(u_long128*)&dp[5] = 0;
            dp[5].id = 0x30;






            dp[5].qwc = (n * sizeof(ccModelDmaNormal) + 15) >> 4;
            dp[5].next = (_sceDmaTag*)&normalData[i * 48];
            dp[5].p[0] = 0x05000000;
            dp[5].p[1] = 0x7E008009 | (n << 16);

            dp += 6;
        }
        dp += sk2;
    }
}

// Without vertex colors, reuses a default 48-color block
void ccModelDmaTag_SetColor(_sceDmaTag* dp, unsigned int vertexNum, unsigned short type, ccModelDmaColor* colorData)
{
    class colorTbl {
    public:
        /* 0x0 */ unsigned int col[4];
    }; /* size 0x10 */

    static const colorTbl defaultDmaColorData[4] = {
        { 0x80808080, 0x80808080, 0x80808080, 0x80808080 },
        { 0x80808080, 0x80808080, 0x80808080, 0x80808080 },
        { 0x80808080, 0x80808080, 0x80808080, 0x80808080 },
        { 0x80808080, 0x80808080, 0x80808080, 0x80808080 },
    };
    int i;
    int num;
    int sk1;
    int sk2;
    int n;

    if (type & 1) {
        return;
    }












    sk1 = ((type & 1) ? 1 : 2) + 4;


    sk2 = ((type & 0x400) ? 0 : 1) + 1;

    dp++;
    num = vertexNum;
    if (type & 0x200) {
        for (; num > 0; num -= 48) {


            dp += sk1;

            *(u_long128*)dp = 0;
            dp->id = 0x30;
            dp->qwc = 3;
            dp->next = (_sceDmaTag*)defaultDmaColorData;
            dp->p[0] = 0x05000000;
            dp->p[1] = 0x6230C00A;
            dp += 1;
            dp += sk2;
        }
    }
    else {
        for (i = 0; num > 0; num -= 48, i++) {
            n = (num < 48) ? num : 48;

            dp += sk1;

            *(u_long128*)dp = 0;
            dp->id = 0x30;
            dp->qwc = (n * sizeof(ccModelDmaColor) + 15) >> 4;
            dp->next = (_sceDmaTag*)&colorData[i * 48];
            dp->p[0] = 0x05000000;
            dp->p[1] = 0x6E00C00A | (n << 16);
            dp += 1;

            dp += sk2;
        }
    }
}

// Texture coordinates unpack as V2-16
void ccModelDmaTag_SetST(_sceDmaTag* dp, unsigned int vertexNum, unsigned short type, ccModelDmaST* stData)
{
    int num;
    int sk1;
    int i;
    int n;

    if (type & 0x400) {
        return;
    }

    sk1 = ((type & 1) ? 1 : 2) + 4 + ((type & 1) ? 0 : 1);




    dp++;

    for (i = 0, num = vertexNum; num > 0; num -= 48, i++) {
        n = (num < 48) ? num : 48;

        dp += sk1;


        *(u_long128*)dp = 0;
        dp->id = 0x30;
        dp->qwc = (n * sizeof(ccModelDmaST) + 15) >> 4;
        dp->next = (_sceDmaTag*)&stData[i * 48];
        dp->p[0] = 0x05000001;
        dp->p[1] = 0x6500C00B | (n << 16);
        dp += 2;
    }
}

void ccModelDmaData_SetDmaTag(ccMmat* mmat, unsigned short type)
{
    ccModelDmaTag_SetTag(mmat->dmaTagData, mmat->vertexNum, type);
    ccModelDmaTag_SetVertex(mmat->dmaTagData, mmat->vertexNum, type, mmat->vertexData);
    ccModelDmaTag_SetNormal(mmat->dmaTagData, mmat->vertexNum, type, mmat->normalData);
    ccModelDmaTag_SetColor(mmat->dmaTagData, mmat->vertexNum, type, mmat->colorData);
    ccModelDmaTag_SetST(mmat->dmaTagData, mmat->vertexNum, type, mmat->stData);
}

// fog receives the GS fog coefficient, 0-255
static void ccSetFogBlendColor(float& fog, unsigned int& fogCol, float zz, int flag)
{
    float fz;
    float nz;
    float br;
    float fr;
    float tr;
    int r0;
    int g0;
    int b0;

    if (flag) {
        fog = 2.55f * (100.0f - ccDrawEnv::active->blendRate);
        fogCol = ccDrawEnv::active->blendColor;
        return;
    }

    nz = ccDrawEnv::active->fogNear;
    fz = ccDrawEnv::active->fogFar;
    if (ccDrawEnv::active->fogNear >= zz) {
        br = ccDrawEnv::active->blendRate;
        fr = ccDrawEnv::active->nearRate;
    }
    else if (ccDrawEnv::active->fogFar <= zz) {
        br = 0.0f;
        fr = ccDrawEnv::active->farRate;
    }
    else {
        br = ccDrawEnv::active->blendRate * (fz - zz) / (fz - nz);
        fr = (zz - nz) * (ccDrawEnv::active->farRate + ccDrawEnv::active->nearRate) / (fz - nz);
    }

    tr = 1.0f / (br + fr);
    r0 = ccDrawEnv::active->fogColor & 0xFF;
    g0 = (ccDrawEnv::active->fogColor >> 8) & 0xFF;
    b0 = (ccDrawEnv::active->fogColor >> 16) & 0xFF;
    r0 = tr * (br * (int)(ccDrawEnv::active->blendColor & 0xFF) + fr * r0);
    g0 = tr * (br * (int)((ccDrawEnv::active->blendColor >> 8) & 0xFF) + fr * g0);
    b0 = tr * (br * (int)((ccDrawEnv::active->blendColor >> 16) & 0xFF) + fr * b0);
    fogCol = r0 + (g0 << 8) + (b0 << 16);
    fog = 2.55f * (100.0f - ((br > fr) ? br : fr));
}

// Steps past payloads, selected by tag ID
inline void AddPacketAfter(_sceDmaTag* head, _sceDmaTag* tail, _sceDmaTag* tag)
{
    if ((1 << (tag->id >> 4)) & 0x39) {
        tag += tag->qwc + 1;
    }

    if ((1 << (tail->id >> 4)) & 0x39) {
        tail += tail->qwc + 1;
    }

    tail->next = tag->next;
    tag->next = head;
}

// Packed as u | v << 16
static inline unsigned int GetMaterialUV(ccMaterial* material)
{
    return material ? *(unsigned int*)&material->u : 0;
}

static inline void InitModelPacket(ccModel_ModelD0* d0, ccModel_ModelD1* d1, _sceDmaTag* data, unsigned int uv)
{
    *(u_long128*)&d0->callTag = 0;
    d0->callTag.id = 0x50;
    d0->callTag.qwc = 2;
    d0->callTag.next = data;
    *(u_long128*)&d1->nextTag = 0;
    d1->nextTag.id = 0x20;
    d1->nextTag.qwc = 0;
    AddPacketAfter(&d1->nextTag, &d1->nextTag, &d0->callTag);
    d0->vif0[0] = 0x11000000;
    d0->vif0[1] = 0x05000000;
    d0->vif0[2] = 0x01000104;
    d0->vif0[3] = 0x30000000;
    d0->vif0[4] = (uv >> 4) & 0xFF;
    d0->vif0[5] = (uv >> 20) & 0xFF;
    *(float*)&d0->vif0[6] = 1.0f / 16.0f;
    *(float*)&d0->vif0[7] = 1.0f;
}

// ccModel::Draw calls this out of line
#pragma auto_inline off
// Tags built on first use; queues a CALL with texture offsets
_sceDmaTag* ccSetModelPacket(ccDrawModelParam* param)
{
    ccModel_ModelPacket* pk;

    if (!param->dmaTagData) {
        param->dmaTagData = (_sceDmaTag*)param->layer->packetCtrl.GetWork(ccModelDmaTag_GetUseSize(param->vertexNum, param->type));
        if (!param->dmaTagData) {
            return 0;
        }

        ccModelDmaTag_SetTag(param->dmaTagData, param->vertexNum, param->type);
        ccModelDmaTag_SetVertex(param->dmaTagData, param->vertexNum, param->type, param->vertexData);
        ccModelDmaTag_SetNormal(param->dmaTagData, param->vertexNum, param->type, param->normalData);
        ccModelDmaTag_SetColor(param->dmaTagData, param->vertexNum, param->type, param->colorData);
        ccModelDmaTag_SetST(param->dmaTagData, param->vertexNum, param->type, param->stData);
    }

    pk = (ccModel_ModelPacket*)param->layer->packetCtrl.GetWork(sizeof(ccModel_ModelPacket));
    if (pk) {
        InitModelPacket(&pk->d0, &pk->d1, param->dmaTagData, GetMaterialUV(param->mmat->material));
    }

    return &pk->d0.callTag;
}
#pragma auto_inline reset

static inline void SetScissor(ccModel_MatrixD0* d0, ccView* view, float* vec, float zMax, float zMin)
{
    vec[0] = 0.0f;
    vec[1] = 0.0f;
    vec[2] = zMax;
    vec[3] = 1.0f;
    sceVu0ApplyMatrix(vec, view->view_screen, vec);
    d0->scissorMin[0] = -view->bboxClipMin[0];
    d0->scissorMin[1] = -view->bboxClipMin[1];
    d0->scissorMin[2] = vec[2] / -zMax;
    d0->scissorMin[3] = -1.0f;
    vec[0] = 0.0f;
    vec[1] = 0.0f;
    vec[2] = zMin;
    vec[3] = 1.0f;
    sceVu0ApplyMatrix(vec, view->view_screen, vec);
    d0->scissorMax[0] = view->bboxClipMax[0];
    d0->scissorMax[1] = view->bboxClipMax[1];
    d0->scissorMax[2] = vec[2] / zMin;
    d0->scissorMax[3] = 1.0f;
}

// Fill the VU1/GIF portion of a matrix packet; on PC also when a static model falls back from the Vulkan path.
static void ccFillMatrixPacketVu1(ccDrawModelParam* param, ccModel_MatrixPacket* pk)
{
    if (pk->d0.nextTag.qwc != 0) {
        return;
    }
    class S {
    public:
        sceVu0FVECTOR vec;
        sceVu0FVECTOR clip;
        sceVu0FMATRIX m0;
        sceVu0FMATRIX m1;
    };
    S* s = (S*)ccSpadAlloc(sizeof(S));
    ccView* view = param->layer->view;
    pk->d0.nextTag.qwc = 0x15;
    pk->d0.nextTag.p[0] = 0x11000000;
    pk->d0.nextTag.p[1] = 0x50000002;
    pk->d0.gtag0[0] = 1 | 0x8000 | ((slong)1 << 60);
    pk->d0.gtag0[1] = 0xE;
    pk->d0.gtagData[0][1] = 0x3D;
    pk->d0.vtag0[0] = 0;
    pk->d0.vtag0[1] = 0x05000000;
    pk->d0.vtag0[2] = 0x01000404;
    pk->d0.vtag0[3] = 0x6C114008;
    sceVu0UnitMatrix(s->m0);
    s->m0[0][0] = s->m0[1][1] = s->m0[2][2] = param->vertexScale;
    sceVu0MulMatrix(s->m1, *param->local_world, s->m0);
    sceVu0MulMatrix(pk->d0.localScreen, view->world_screen, s->m1);
    *(u_long128*)pk->d0.clipMin = *(u_long128*)view->clipMin;
    *(u_long128*)pk->d0.clipMax = *(u_long128*)view->clipMax;
    SetScissor(&pk->d0, view, s->vec, view->bboxClipMax[3], view->bboxClipMin[3]);
    pk->d0.vtag1[0] = ((spointer)mc_SetMatrix >> 3) | 0x14000000;
    pk->d0.vtag1[1] = 0x03000000;
    pk->d0.vtag1[2] = 0x02000200;
    pk->d0.vtag1[3] = 0;
    ccSys->spadAdrs = (upointer)s;
}

// VU1 transform block: matrices, clip and scissor ranges, fog
static ccModel_MatrixPacket* ccSetMatrixPacket(ccDrawModelParam* param)
{
    ccModel_MatrixPacket* pk;
    ccDrawEnv* env;
    unsigned int fogCol;
    float fog;

    pk = (ccModel_MatrixPacket*)param->layer->packetCtrl.GetWork(sizeof(ccModel_MatrixPacket));
    if (pk) {
        env = param->env;
        *(u_long128*)&pk->d0.nextTag = 0;
        pk->d0.nextTag.id = 0x20;
        *(u_long128*)&pk->d1.nextTag = 0;
        pk->d1.nextTag.id = 0x20;
        pk->d1.nextTag.qwc = 0;
        if (param->type & 1) {
            sceVu0MulMatrix(pk->d0.localLight, param->lightNormal, *param->local_world);
            pk->d0.localLight[0][3] = pk->d0.localLight[1][3] = pk->d0.localLight[2][3] = 0.0f;
            pk->d0.localLight[3][0] = pk->d0.localLight[3][1] = pk->d0.localLight[3][2] = 0.0f;
            sceVu0CopyMatrix(pk->d0.lightColor, param->lightColor);
        }

        if (env->blendRate == 0.0f) {
            pk->d0.fogA = env->fogA;
            pk->d0.fogB = env->fogB;
            pk->d0.fogMin = env->fMin;
            pk->d0.fogMax = env->fMax;
            pk->d0.gtagData[0][0] = env->fogColor;
        }
        else {
            ccSetFogBlendColor(fog, fogCol, param->local_screen[3][3], (int)param->prim & 0x20);
            pk->d0.fogB = 0.0f;
            pk->d0.fogA = 0.0f;
            pk->d0.fogMin = pk->d0.fogMax = fog;
            pk->d0.gtagData[0][0] = fogCol;
            param->prim |= 0x20;
        }

        AddPacketAfter(&pk->d1.nextTag, &pk->d1.nextTag, &pk->d0.nextTag);
#ifdef PC_PORT
        if (PC_VkActive() && !(param->type & 6)) {
            return pk; // qwc stays 0: the VU1 part is filled only on fallback
        }
#endif
        ccFillMatrixPacketVu1(param, pk);
    }

    return pk;
}

// Upper GIF tag word: NREG 4, PRE set, PRIM p
inline unsigned int PrimTag(int p)
{
    return p << 15 | 0x40004000;
}

// GS texture, alpha and depth-test registers, plus VU1 setup
_sceDmaTag* ccSetMaterialPacket(ccDrawModelParam* param)
{
    ccModel_MaterialPacket* pk;
    ulong prim;
    ulong test1;
    ccTexChunk* texChunk;

    pk = (ccModel_MaterialPacket*)param->layer->packetCtrl.GetWork(sizeof(ccModel_MaterialPacket));
    if (pk) {
        *(u_long128*)&pk->nextTag = 0;
        pk->nextTag.id = 0x20;
        pk->nextTag.qwc = 0xC;
        pk->nextTag.p[0] = 0x11000000;
        pk->nextTag.p[1] = 0x50000009;
        pk->gtag0[0] = 8 | 0x8000 | ((slong)1 << 60);
        pk->gtag0[1] = 0xE;
        pk->gtagData[0][0] = 0;
        pk->gtagData[0][1] = 0x3F;
        texChunk = param->material->tex.GetTexChunk();
        if (param->type & 0x400) {
            texChunk = 0;
        }

        if ((param->flag & 0x20) == 0) {
            test1 = param->test | ((slong)(texChunk ? (int)(texChunk->aref * param->t) : 0) << 4);
        }
        else {
            test1 = param->test;
        }

        if (texChunk) {
            prim = param->prim | 0x50;
            if (param->material->tex.clutChunk) {
                pk->gtagData[2][0] = *(ulong*)&texChunk->tex0 | *(ulong*)&param->material->tex.clutChunk->tex0;
            }
            else {
                pk->gtagData[2][0] = *(ulong*)&texChunk->tex0;
            }

            pk->gtagData[2][1] = 6;
            pk->gtagData[1][0] = *(ulong*)&texChunk->clamp;
            pk->gtagData[1][1] = 8;
            pk->gtagData[3][0] = *(ulong*)&texChunk->miptbp1;
            pk->gtagData[3][1] = 0x34;
            pk->gtagData[4][0] = *(ulong*)&texChunk->tex1 | param->tex1;
            pk->gtagData[4][1] = 0x14;
        }
        else {
            prim = param->prim | ((param->t == 1.0f ? (slong)0 : (slong)1) << 6);
            pk->gtagData[1][1] = 0x7F;
            pk->gtagData[2][1] = 0x7F;
            pk->gtagData[3][1] = 0x7F;
            pk->gtagData[4][1] = 0x7F;
        }

        pk->gtagData[5][0] = param->alpha;
        pk->gtagData[5][1] = 0x42;
        if (test1 & 0x10000) {
            pk->gtagData[6][1] = 0x47;
            pk->gtagData[6][0] = test1;
            pk->gtagData[7][1] = 0x4E;
            pk->gtagData[7][0] = ccSys->zbuf_1;
        }
        else {
            pk->gtagData[6][1] = 0x47;
            pk->gtagData[6][0] = (test1 & ~(slong)0x70000) | 0x30000;
            pk->gtagData[7][1] = 0x4E;
            pk->gtagData[7][0] = ccSys->zbuf_1 | ((slong)1 << 32);
        }

        pk->vtag0[0] = 0x05000000;
        pk->vtag0[1] = 0x01000404;
        pk->vtag0[2] = 0x6C024008;
        *(float*)&pk->vtag0[3] = param->view->divZ;
        pk->vtag0[4] = PrimTag(((int)prim & ~7) + 5);
        pk->vtag0[5] = param->microCode;
        *(float*)&pk->vtag0[6] = param->t;
        pk->vtag0[7] = 0;
        pk->vtag0[8] = PrimTag(prim);
        pk->vtag0[9] = 0;
        pk->vtag0[10] = 0;
        pk->vtag0[11] = ((spointer)mc_SetObjParam >> 3) | 0x14000000;
    }

    return &pk->nextTag;
}
#ifdef PC_PORT
// Provided by the PC port: runs the VU0 microprogram at func (micro address / 8) on these inputs.
extern "C" int PC_VU0CheckBoundingBox(float vec[][4], float clipMin[4], float clipMax[4], float scissorMin[4], float scissorMax[4], float localScreen[][4], int func);
#endif
// func is the VU0 microprogram address; VI1 returns visibility
int _ccCheckBoundingBoxEx(sceVu0FVECTOR* vec, ccView* view, sceVu0FMATRIX localScreen, int func)
{
    sceVu0FVECTOR* clipMin;
    sceVu0FVECTOR* clipMax;
    sceVu0FVECTOR* scissorMin;
    sceVu0FVECTOR* scissorMax;
    int res;

    scissorMax = &view->bboxClipMax;
    scissorMin = &view->bboxClipMin;
    clipMax = &view->clipMax;
    clipMin = &view->clipMin;
#ifdef PC_PORT
    if (PC_VkPadFrustumCull() && view) {
        float pMin[4] = { (*scissorMin)[0], (*scissorMin)[1], (*scissorMin)[2], (*scissorMin)[3] };
        float pMax[4] = { (*scissorMax)[0], (*scissorMax)[1], (*scissorMax)[2], (*scissorMax)[3] };
        float pw = (pMax[0] - pMin[0]) * 0.20f;
        float ph = (pMax[1] - pMin[1]) * 0.20f;
        pMin[0] -= pw;
        pMax[0] += pw;
        pMin[1] -= ph;
        pMax[1] += ph;
        res = PC_VU0CheckBoundingBox(vec, *clipMin, *clipMax, pMin, pMax, localScreen, func);
    }
    else {
        res = PC_VU0CheckBoundingBox(vec, *clipMin, *clipMax, *scissorMin, *scissorMax, localScreen, func);
    }
#else
    __asm__ volatile(".set noreorder; \
        wait0: nop; \
        nop; \
        nop; \
        nop; \
        nop; \
        nop; \
        bc2t wait0; \
        nop; \
        nop; \
        ctc2.ni %1, $vi27; \
        lqc2 $vf13, 0(%2); \
        lqc2 $vf14, 0(%3); \
        lqc2 $vf15, 0(%4); \
        lqc2 $vf16, 0(%5); \
        lqc2 $vf1, 0x0(%6); \
        lqc2 $vf2, 0x10(%6); \
        lqc2 $vf3, 0x20(%6); \
        lqc2 $vf4, 0x30(%6); \
        lqc2 $vf18, 0x0(%7); \
        lqc2 $vf19, 0x10(%7); \
        lqc2 $vf20, 0x20(%7); \
        vcallmsr $vi27; \
        nop; \
        nop; \
        wait1: nop; \
        nop; \
        nop; \
        nop; \
        nop; \
        nop; \
        bc2t wait1; \
        nop; \
        nop; \
        vnop; \
        cfc2.ni %0, $vi1"
                     : "=r"(res)
                     : "r"(func), "r"(clipMin), "r"(clipMax), "r"(scissorMin), "r"(scissorMax), "r"(localScreen), "r"(vec));
#endif
    return res;
}

// Steps past the tag's payload, if it has one
inline void LinkTag(_sceDmaTag* t, _sceDmaTag* next)
{
    if ((1 << (t->id >> 4)) & 0x39) {
        t = (_sceDmaTag*)((char*)t + (t->qwc + 1) * 16);
    }

    t->next = next;
}

inline void AddPacketFront(ccLayer* layer, _sceDmaTag* head, _sceDmaTag* tail)
{
    if (layer->packetCtrl.useGrp->dtag0) {
        LinkTag(tail, layer->packetCtrl.useGrp->dtag0);
        layer->packetCtrl.useGrp->dtag0 = head;
    }
    else {
        layer->packetCtrl.useGrp->dtag0 = head;
        layer->packetCtrl.useGrp->dtag1 = tail;
    }
}

static inline void LoadMaterial(ccMaterial* mat, ccLayer* layer, _sceDmaTag* tag)
{
    mat->tex.MakePacketLoadData(layer, tag);
}

static inline void LoadUseMaterials(ccModel* model, ccLayer* layer, _sceDmaTag* tag)
{
    int i;

    for (i = 0; i < model->useMatNum; i++) {
        LoadMaterial(model->useMatTbl[i], layer, tag);
    }
}

// The render-command layer (port/include/pc_render.h): an unlit or lit mesh (its vertex data the
// mesh's own) as one native packet in place of the material and model packets; 0 when it isn't
// one, or the packet memory ran out (*full).
struct PcMeshPacket {
    sceDmaTag tag;
    void* call[2];
    PcStaticMesh mesh;
};

struct PcVkStaticMeshPacket {
    sceDmaTag tag;
    void* call[2];
    PcVkStaticMesh mesh;
};

static _sceDmaTag* PcVkStaticPacket(ccDrawModelParam* param, ccModel_MatrixPacket* mx, int* full)
{
    ccMmat* mm = param->mmat;
    PcVkStaticMeshPacket* pk;
    ccTexChunk* texChunk;
    ulong prim, test1;

    *full = 0;
    if (!PC_VkActive() || (param->type & 6) || !param->vertexData || !param->normalData) {
        return 0;
    }
    pk = (PcVkStaticMeshPacket*)param->layer->packetCtrl.GetWork(sizeof(PcVkStaticMeshPacket));
    if (!pk) {
        *full = 1;
        return 0;
    }
    *(u_long128*)&pk->tag = 0;
    pk->tag.id = 0x20;
    pk->tag.qwc = 1;
    pk->tag.p[0] = 0;
    pk->tag.p[1] = 0x0F000000;
    pk->call[0] = (void*)PC_VkExecStaticMesh;
    pk->call[1] = &pk->mesh;

    pk->mesh.instanceId = (unsigned long long)(upointer)(g_pc_vk_cur_obj ? g_pc_vk_cur_obj : (void*)param->model);
    pk->mesh.cameraId = (unsigned long long)(upointer)param->view;
    pk->mesh.meshKey = (unsigned long long)(upointer)mm;
    texChunk = (param->type & 0x400) ? 0 : param->material->tex.GetTexChunk();
    sceVu0CopyMatrix(pk->mesh.localWorld, *param->local_world);
    sceVu0CopyMatrix(pk->mesh.worldView, param->view->world_view);
    sceVu0CopyMatrix(pk->mesh.viewScreen, param->view->view_screen);
    if (param->type & 1) {
        sceVu0CopyMatrix(pk->mesh.lightNormal, mx->d0.localLight);
        sceVu0CopyMatrix(pk->mesh.lightColor, mx->d0.lightColor);
    }
    else {
        sceVu0UnitMatrix(pk->mesh.lightNormal);
        sceVu0UnitMatrix(pk->mesh.lightColor);
    }
    pk->mesh.fog[0] = mx->d0.fogMin;
    pk->mesh.fog[1] = mx->d0.fogMax;
    pk->mesh.fog[2] = mx->d0.fogB;
    pk->mesh.fog[3] = mx->d0.fogA;
    pk->mesh.fogColor = (unsigned int)mx->d0.gtagData[0][0];
    pk->mesh.vertexScale = param->vertexScale;
    pk->mesh.transparency = param->t;
    {
        unsigned int uv = GetMaterialUV(mm->material);
        pk->mesh.uvOffset[0] = (float)((uv >> 4) & 0xFF) / 256.0f;
        pk->mesh.uvOffset[1] = (float)((uv >> 20) & 0xFF) / 256.0f;
    }
    pk->mesh.vertexNum = param->vertexNum;
    pk->mesh.modelType = param->type;
    if ((param->flag & 0x20) == 0) {
        test1 = param->test | ((slong)(texChunk ? (int)(texChunk->aref * param->t) : 0) << 4);
    }
    else {
        test1 = param->test;
    }
    if (texChunk) {
        prim = param->prim | 0x50;
        pk->mesh.tex0 = param->material->tex.clutChunk ? (*(ulong*)&texChunk->tex0 | *(ulong*)&param->material->tex.clutChunk->tex0) : *(ulong*)&texChunk->tex0;
        pk->mesh.tex1 = *(ulong*)&texChunk->tex1 | param->tex1;
        pk->mesh.clamp = *(ulong*)&texChunk->clamp;
    }
    else {
        prim = param->prim | ((param->t == 1.0f ? (slong)0 : (slong)1) << 6);
        pk->mesh.tex0 = pk->mesh.tex1 = pk->mesh.clamp = 0;
    }
    pk->mesh.prim = (unsigned int)(prim & 0x7FF);
    pk->mesh.dynamicVerts =
        (param->modifier != 0 || param->vertexData != mm->vertexData || param->colorData != mm->colorData || param->stData != mm->stData || PC_VkIsDynamicMmat(mm)) ? 1
                                                                                                                                                                    : 0;
    pk->mesh.alpha = param->alpha;
    if (test1 & 0x10000) {
        pk->mesh.test = test1;
        pk->mesh.zbuf = ccSys->zbuf_1;
    }
    else {
        pk->mesh.test = (test1 & ~(slong)0x70000) | 0x30000;
        pk->mesh.zbuf = ccSys->zbuf_1 | ((slong)1 << 32);
    }
    pk->mesh.isWaterRefract = (texChunk != 0 && texChunk == g_pc_vk_water_tex_chunk && (PC_RenderFrameCount() - g_pc_vk_water_frame) <= 1u) ? 1 : 0;
    pk->mesh.scissor[0] = param->view->scissor.SCAX0;
    pk->mesh.scissor[1] = param->view->scissor.SCAY0;
    pk->mesh.scissor[2] = param->view->scissor.SCAX1 + 1;
    pk->mesh.scissor[3] = param->view->scissor.SCAY1 + 1;
    pk->mesh.vertex = (const short*)param->vertexData;
    pk->mesh.normal = (const signed char*)param->normalData;
    pk->mesh.color = (const unsigned char*)param->colorData;
    pk->mesh.st = (const unsigned short*)param->stData;
    return &pk->tag;
}

static _sceDmaTag* PcNativeMeshPacket(ccDrawModelParam* param, ccModel_MatrixPacket* mx, int bf, int* full)
{
    if (PC_VkActive()) {
        return PcVkStaticPacket(param, mx, full);
    }
    ccMmat* mm;
    ccModel_MaterialPacket* mat;
    PcMeshPacket* pk;
    int i;

    *full = 0;
    mm = param->mmat;
    if (!PC_NativeRender() || (param->type & 6) || !param->normalData) {
        return 0;
    }
    if (param->dmaTagData
        && (param->dmaTagData != mm->dmaTagData || param->vertexData != mm->vertexData || param->normalData != mm->normalData || param->colorData != mm->colorData
            || param->stData != mm->stData)) {
        return 0; // a modifier's own chain
    }
    if ((!(param->type & 0x201) && !param->colorData) || (!(param->type & 0x400) && !param->stData)) {
        return 0;
    }
    mat = (ccModel_MaterialPacket*)ccSetMaterialPacket(param); // its GS registers and PRIM, unlinked
    pk = (PcMeshPacket*)param->layer->packetCtrl.GetWork(sizeof(PcMeshPacket));
    if (!mat || !pk) {
        *full = 1;
        return 0;
    }
    *(u_long128*)&pk->tag = 0;
    pk->tag.id = 0x20;
    pk->tag.qwc = 1;
    pk->tag.p[0] = 0;
    pk->tag.p[1] = 0x0F000000; // native call: the next quadword
    pk->call[0] = (void*)PC_RenderStaticMesh;
    pk->call[1] = &pk->mesh;
    sceVu0CopyMatrix(pk->mesh.localScreen, mx->d0.localScreen);
    { // (what localScreen is made of, ccSetMatrixPacket: for interpolated frames, pc_render.h)
        sceVu0FMATRIX scale;
        sceVu0UnitMatrix(scale);
        scale[0][0] = scale[1][1] = scale[2][2] = param->vertexScale;
        sceVu0MulMatrix(pk->mesh.localWorld, *param->local_world, scale);
        sceVu0CopyMatrix(pk->mesh.worldView, param->layer->view->world_view);
        sceVu0CopyMatrix(pk->mesh.viewScreen, param->layer->view->view_screen);
        pk->mesh.camera = 1;
    }
    pk->mesh.fog[0] = mx->d0.fogMin;
    pk->mesh.fog[1] = mx->d0.fogMax;
    pk->mesh.fog[2] = mx->d0.fogB;
    pk->mesh.fog[3] = mx->d0.fogA;
    pk->mesh.t = param->t;
    pk->mesh.primTag = mat->vtag0[8];
    pk->mesh.uv = GetMaterialUV(mm->material);
    pk->mesh.vertexNum = param->vertexNum;
    pk->mesh.type = param->type;
    pk->mesh.clip = bf != 1;
    for (i = 0; i < 8; i++) {
        pk->mesh.gsRegs[i][0] = mat->gtagData[i][0];
        pk->mesh.gsRegs[i][1] = mat->gtagData[i][1];
        pk->mesh.objParam[i] = mat->vtag0[3 + i];
    }
    pk->mesh.vertex = (const short*)param->vertexData;
    pk->mesh.normal = (const signed char*)param->normalData;
    pk->mesh.color = (const unsigned char*)param->colorData;
    pk->mesh.st = (const unsigned short*)param->stData;
    return &pk->tag;
}

static inline int CheckBBox(ccBbox* bbox, ccDrawModelParam* param)
{
    return _ccCheckBoundingBoxEx((sceVu0FVECTOR*)bbox, param->view, param->local_screen, (spointer)mc0_CheckBoundingBox >> 3);
}

#ifdef PC_PORT
#include "pc_input.h"

// Where on screen something is drawn, for the mouse (PC_HitBoxBegin/End, pc_input.h): while a box
// is open, each model drawn adds its bounding box's corners, projected, as fractions of the view's
// scissor area (0..1 across, 0..1 down).
int pc_hit_open; // (sprite.cpp too)
static float pc_hit_box[4];

extern "C" void PC_HitBoxBegin(void)
{
    pc_hit_open = 1;
    pc_hit_box[0] = pc_hit_box[1] = 1e30f;
    pc_hit_box[2] = pc_hit_box[3] = -1e30f;
}

extern "C" int PC_HitBoxEnd(float* box)
{
    pc_hit_open = 0;
    if (!(pc_hit_box[0] < pc_hit_box[2])) {
        return 0;
    }
    box[0] = pc_hit_box[0];
    box[1] = pc_hit_box[1];
    box[2] = pc_hit_box[2];
    box[3] = pc_hit_box[3];
    return 1;
}

// A rectangle in GS pixels (sprite.cpp): as fractions of the screen (centred on 2048, as SetFrame
// places a full-screen view).
extern "C" void PC_HitNoteScreen(float x0, float y0, float x1, float y1)
{
    float left = 2048.0f - (float)ccSys->screenW / 2.0f, top = 2048.0f - (float)ccSys->screenH / 2.0f;
    float w = (float)ccSys->screenW, h = (float)ccSys->screenH;
    x0 = (x0 - left) / w, x1 = (x1 - left) / w;
    y0 = (y0 - top) / h, y1 = (y1 - top) / h;
    pc_hit_box[0] = x0 < pc_hit_box[0] ? x0 : pc_hit_box[0];
    pc_hit_box[1] = y0 < pc_hit_box[1] ? y0 : pc_hit_box[1];
    pc_hit_box[2] = x1 > pc_hit_box[2] ? x1 : pc_hit_box[2];
    pc_hit_box[3] = y1 > pc_hit_box[3] ? y1 : pc_hit_box[3];
}

static void PC_HitNote(ccBbox* bbox, ccDrawModelParam* param)
{
    const float* a = ((sceVu0FVECTOR*)bbox)[0];
    const float* b = ((sceVu0FVECTOR*)bbox)[1];
    ccView* v = param->view;
    for (int i = 0; i < 8; i++) {
        sceVu0FVECTOR c = { (i & 1) ? b[0] : a[0], (i & 2) ? b[1] : a[1], (i & 4) ? b[2] : a[2], 1.0f };
        sceVu0FVECTOR o;
        sceVu0ApplyMatrix(o, param->local_screen, c);
        if (!(o[3] > 0.0f)) {
            continue;
        }
        float x = (o[0] / o[3] - v->bboxClipMin[0]) / (v->bboxClipMax[0] - v->bboxClipMin[0]);
        float y = (o[1] / o[3] - v->bboxClipMin[1]) / (v->bboxClipMax[1] - v->bboxClipMin[1]);
        pc_hit_box[0] = x < pc_hit_box[0] ? x : pc_hit_box[0];
        pc_hit_box[1] = y < pc_hit_box[1] ? y : pc_hit_box[1];
        pc_hit_box[2] = x > pc_hit_box[2] ? x : pc_hit_box[2];
        pc_hit_box[3] = y > pc_hit_box[3] ? y : pc_hit_box[3];
    }
}
#endif

void ccModel::Draw(ccDrawModelParam* param)
{
    int bf;
    ccModel_MatrixPacket* nmdl;
    ccModel_MatrixPacket* smdl;
    _sceDmaTag* mdlpk;
    _sceDmaTag* matpk;
    ccMaterial* nowMat;
    unsigned int i;
    unsigned int l_mmatNum;
    ccMmat* l_mmat;
    int full;

    if (mmatNum) {
        if (!(param->transparency < 0.0078125f)) {
            param->vertexScale = vertexScale;
            param->type = type;
            param->flag = flag;
            param->model = this;
            sceVu0MulMatrix(param->local_screen, param->view->world_screen, *param->local_world);
            bf = 2;
            if (bbox) {
                bf = CheckBBox(bbox, param);
                if (!bf) {
                    return;
                }
#ifdef PC_PORT
                if (pc_hit_open) {
                    PC_HitNote(bbox, param);
                }
#endif

                sceVu0ApplyMatrix(param->center, param->local_screen, bbox->center);
                param->center[0] /= param->center[3];
                param->center[1] /= param->center[3];
                param->center[2] /= param->center[3];
                param->center[3] = 1.0f;
            }
            else {
                param->center[0] = param->local_screen[0][3] / param->local_screen[3][3];
                param->center[1] = param->local_screen[1][3] / param->local_screen[3][3];
                param->center[2] = param->local_screen[2][3] / param->local_screen[3][3];
                param->center[3] = 1.0f;
            }

            if (type & 7) {
                param->env->SetLightMatrix(param->lightNormal, param->lightColor, (*param->local_world)[3]);
                param->microCode = (bf == 1) ? (spointer)mc_DrawTriL >> 3 : (spointer)mc_DrawTriLC >> 3;
            }
            else {
                param->microCode = (bf == 1) ? (spointer)mc_DrawTriFast >> 3 : (spointer)mc_DrawTriSFast >> 3;
            }

            param->alpha = *(ulong*)&alpha;
            param->test = test;
            param->flag = flag;
            if (type & 4) {
                DrawBoneType(param);
                return;
            }

            l_mmatNum = mmatNum;
            nmdl = 0;
            l_mmat = mmat;
            smdl = 0;
            for (i = 0; i < l_mmatNum; i++, l_mmat++) {
                nowMat = l_mmat->material;
                param->t = nowMat->transparency * param->transparency;
                if (param->t < 0.0078125f) {
                    continue;
                }

                param->material = nowMat;
                param->rwflag = 0;
                param->dmaTagSize = l_mmat->dmaTagSize;
                param->dmaTagData = l_mmat->dmaTagData;
                param->vertexNum = l_mmat->vertexNum;
                param->vertexData = l_mmat->vertexData;
                param->normalData = l_mmat->normalData;
                param->colorData = l_mmat->colorData;
                param->stData = l_mmat->stData;
                param->mmat = l_mmat;
                param->mmatNum = i;
                if (param->modifier) {
                    param->modifier->Modify(param);
                }

                if (param->t < 0.9921875f || (param->flag & 0x20) || (nowMat->tex.texChunk ? nowMat->tex.texChunk->flag & 8 : 0)) {
                    if (!smdl) {
                        smdl = ccSetMatrixPacket(param);
                        if (!smdl) {
                            return;
                        }
                    }

                    if ((mdlpk = PcNativeMeshPacket(param, smdl, bf, &full)) != 0) {
                        AddPacketAfter(mdlpk, mdlpk, &smdl->d0.nextTag);
                        continue;
                    }
                    if (full) {
                        return;
                    }
#ifdef PC_PORT
                    ccFillMatrixPacketVu1(param, smdl);
#endif
                    mdlpk = ccSetModelPacket(param);
                    if (!mdlpk) {
                        return;
                    }

                    matpk = ccSetMaterialPacket(param);
                    if (!matpk) {
                        return;
                    }

                    AddPacketAfter(mdlpk, mdlpk, &smdl->d0.nextTag);
                    AddPacketAfter(matpk, matpk, &smdl->d0.nextTag);
                }
                else {
                    param->t = 1.0f;
                    if (!nmdl) {
                        nmdl = ccSetMatrixPacket(param);
                        if (!nmdl) {
                            return;
                        }
                    }

                    if ((mdlpk = PcNativeMeshPacket(param, nmdl, bf, &full)) != 0) {
                        AddPacketAfter(mdlpk, mdlpk, &nmdl->d0.nextTag);
                        continue;
                    }
                    if (full) {
                        return;
                    }
#ifdef PC_PORT
                    ccFillMatrixPacketVu1(param, nmdl);
#endif
                    mdlpk = ccSetModelPacket(param);
                    if (!mdlpk) {
                        return;
                    }

                    matpk = ccSetMaterialPacket(param);
                    if (!matpk) {
                        return;
                    }

                    AddPacketAfter(mdlpk, mdlpk, &nmdl->d0.nextTag);
                    AddPacketAfter(matpk, matpk, &nmdl->d0.nextTag);
                }
            }

            if (smdl) {
                LoadUseMaterials(this, param->layer, &smdl->d0.nextTag);
                param->layer->sort.Add(param->center[2], &smdl->d0.nextTag, &smdl->d1.nextTag);
            }

            if (nmdl) {
                LoadUseMaterials(this, param->layer, &nmdl->d0.nextTag);
                AddPacketFront(param->layer, &nmdl->d0.nextTag, &nmdl->d1.nextTag);
            }
        }
    }
}

#ifdef PC_PORT
void PC_WidescreenBoard(ccObj* obj, ccDrawModelParam* param); // port/game/ws_boards.cpp
#endif
void ccObj::Draw(float tp)
{
    unsigned int f;
    ccDrawModelParam* param;
    UpdateLWMatrix();



















    tp *= (flag & 1) ? _GetTransparency() : worldtp;
    f = 0;


    if (model && dispSW == 3 && tp > 1.0f / 128.0f) {


        f |= 1;
    }
    if (shadow && shadowSW) {

        f |= 2;
    }

    if (f) {

        param = (ccDrawModelParam*)ccSpadAlloc(sizeof(ccDrawModelParam));
        param->modifier = modifier;
        param->local_world = (float (*)[4][4])lwMatrix;
        param->layer = ccLayer::active;
        param->view = param->layer->view;
        param->env = ccDrawEnv::active;
        param->transparency = tp;
        param->tex1 = *(ulong*)&param->env->tex1;
        param->prim = ((ulong)fogSW << 5) | 0xC | ((ulong)aa1SW << 7);
#ifdef PC_PORT
        g_pc_vk_cur_obj = this;
        PC_WidescreenBoard(this, param); // full-screen boards keep covering the screen
#endif
        if (f & 1) {

            model->Draw(param);
        }
        if (f & 2) {

            shadow->Draw(param);
        }
#ifdef PC_PORT
        g_pc_vk_cur_obj = 0;
#endif

        ccSys->spadAdrs = (upointer)param;
    }
}

int ccObj::CheckBoundingBox()
{
    if (model) {
        UpdateLWMatrix();
        return model->CheckBoundingBox(lwMatrix);
    }
    return 0;
}

void ccClump::Draw()
{
    int i;



    for (i = 0; i < objNum; i++) {
        switch (objTbl[i]->ccstag) {
        case 0x100:
            ((ccObj*)objTbl[i])->Draw(1.0f);
            break;

        case 0xE00:
            ((ccEffObj*)objTbl[i])->DrawNoAnm();
            break;
        }
    }
}

static inline float ccAbs(float x)
{
    return x < 0.0f ? -x : x;
}

// General 4x4 inverse: Gauss-Jordan with partial pivoting
void sceVu0InversMatrix2(sceVu0FMATRIX m0, sceVu0FMATRIX m2)
{
    sceVu0FMATRIX m1;
    unsigned int r;
    unsigned int c;
    unsigned int cc;
    unsigned int rowMax;
    unsigned int row;
    float tmp;
    sceVu0CopyMatrix(m1, m2);
    sceVu0UnitMatrix(m0);








    for (c = 0; c < 4; c++) {
        rowMax = c;


        for (r = c + 1; r < 4; r++) {
            if (ccAbs(m1[c][r]) > ccAbs(m1[c][rowMax])) {
                rowMax = r;
            }
        }


        if (m1[rowMax][c] == 0.0f) {
            sceVu0UnitMatrix(m0);
        }


        for (cc = 0; cc < 4; cc++) {
            tmp = m1[cc][c];
            m1[cc][c] = m1[cc][rowMax];
            m1[cc][rowMax] = tmp;
            tmp = m0[cc][c];
            m0[cc][c] = m0[cc][rowMax];
            m0[cc][rowMax] = tmp;
        }



        tmp = 1.0f / m1[c][c];
        for (cc = 0; cc < 4; cc++) {
            m1[cc][c] *= tmp;
            m0[cc][c] *= tmp;
        }


        for (row = 0; row < 4; row++) {
            if (row != c) {
                tmp = m1[c][row];
                for (cc = 0; cc < 4; cc++) {
                    m1[cc][row] -= tmp * m1[cc][c];
                    m0[cc][row] -= tmp * m0[cc][c];
                }
            }
        }
    }
}

// One VU1 packet: bone matrices, GS state, REFs to csBoneData
void ccModel::DrawBoneType(ccDrawModelParam* param)
{
#ifdef PC_PORT
    if (PC_VkActive()) {
        struct PcVkSkinnedPacket {
            sceDmaTag head;
            sceDmaTag tag;
            void* call[2];
            PcVkSkinnedMesh mesh;
        };
        sceVu0FMATRIX invLW;
        sceVu0FMATRIX localLight;
        sceVu0FMATRIX bones[64];
        int i, b;
        int nBones = objNum > 64 ? 64 : (int)objNum;
        float fogVal;
        unsigned int fogCol;
        ulong test1;

        sceVu0MulMatrix(localLight, param->lightNormal, *param->local_world);
        localLight[0][3] = localLight[1][3] = localLight[2][3] = 0.0f;
        localLight[3][0] = localLight[3][1] = localLight[3][2] = 0.0f;
        sceVu0InversMatrix2(invLW, *param->local_world);
        for (b = 0; b < nBones; b++) {
            objTbl[b]->UpdateLWMatrix();
            sceVu0MulMatrix(bones[b], invLW, objTbl[b]->lwMatrix);
        }

        if (param->env->blendRate == 0.0f) {
            fogCol = param->env->fogColor;
        }
        else {
            ccSetFogBlendColor(fogVal, fogCol, param->local_screen[3][3], (int)param->prim & 0x20);
            param->prim |= 0x20;
        }

        for (i = 0; i < (int)mmatNum; i++) {
            ccMaterial* matNow = mmat[i].material;
            float tp = matNow->transparency * param->transparency;
            if (tp < 0.0078125f || !mmat[i].csBoneData || !mmat[i].csBoneSize) {
                continue;
            }
            PcVkSkinnedPacket* pk = (PcVkSkinnedPacket*)param->layer->packetCtrl.GetWork(sizeof(PcVkSkinnedPacket));
            if (!pk) {
                return;
            }
            *(u_long128*)&pk->head = 0;
            pk->head.id = 0x20;
            pk->head.qwc = 0;
            pk->head.next = &pk->tag;
            *(u_long128*)&pk->tag = 0;
            pk->tag.id = 0x20;
            pk->tag.qwc = 1;
            pk->tag.p[0] = 0;
            pk->tag.p[1] = 0x0F000000;
            pk->call[0] = (void*)PC_VkExecSkinnedMesh;
            pk->call[1] = &pk->mesh;

            pk->mesh.instanceId = (unsigned long long)(upointer)(g_pc_vk_cur_obj ? g_pc_vk_cur_obj : (void*)this);
            pk->mesh.cameraId = (unsigned long long)(upointer)param->view;
            pk->mesh.meshKey = (unsigned long long)(upointer)mmat[i].csBoneData;
            ccTexChunk* tc = matNow->tex.GetTexChunk();
            ccClutChunk* cc = tc ? matNow->tex.clutChunk : 0;
            sceVu0CopyMatrix(pk->mesh.localWorld, *param->local_world);
            sceVu0CopyMatrix(pk->mesh.worldView, param->view->world_view);
            sceVu0CopyMatrix(pk->mesh.viewScreen, param->view->view_screen);
            sceVu0CopyMatrix(pk->mesh.lightNormal, localLight);
            sceVu0CopyMatrix(pk->mesh.lightColor, param->lightColor);
            if (param->env->blendRate == 0.0f) {
                pk->mesh.fog[0] = param->env->fMin;
                pk->mesh.fog[1] = param->env->fMax;
                pk->mesh.fog[2] = param->env->fogB;
                pk->mesh.fog[3] = param->env->fogA;
            }
            else {
                pk->mesh.fog[0] = pk->mesh.fog[1] = fogVal;
                pk->mesh.fog[2] = pk->mesh.fog[3] = 0.0f;
            }
            pk->mesh.fogColor = fogCol;
            pk->mesh.transparency = tp;
            pk->mesh.uvOffset[0] = (float)(matNow->u & 0xFFF) / 4096.0f;
            pk->mesh.uvOffset[1] = (float)(matNow->v & 0xFFF) / 4096.0f;
            pk->mesh.vertexNum = mmat[i].vertexNum;
            pk->mesh.offsetNum = mmat[i].offsetNum;
            pk->mesh.boneFlag = boneFlag;
            pk->mesh.boneCount = (unsigned int)nBones;
            pk->mesh.prim = (unsigned int)(param->prim | (tc ? 0x50 : 0x40));
            if (tc) {
                pk->mesh.tex0 = cc ? (*(ulong*)&tc->tex0 | *(ulong*)&cc->tex0) : *(ulong*)&tc->tex0;
                pk->mesh.tex1 = *(ulong*)&tc->tex1 | param->tex1;
                pk->mesh.clamp = *(ulong*)&tc->clamp;
            }
            else {
                pk->mesh.tex0 = pk->mesh.tex1 = pk->mesh.clamp = 0;
            }
            pk->mesh.alpha = param->alpha;
            if ((param->flag & 0x20) == 0) {
                test1 = param->test | ((slong)(tc ? (int)(tc->aref * tp) : 0) << 4);
            }
            else {
                test1 = param->test;
            }
            if (test1 & 0x10000) {
                pk->mesh.test = test1;
                pk->mesh.zbuf = ccSys->zbuf_1;
            }
            else {
                pk->mesh.test = (test1 & ~(slong)0x70000) | 0x30000;
                pk->mesh.zbuf = ccSys->zbuf_1 | ((slong)1 << 32);
            }
            pk->mesh.scissor[0] = param->view->scissor.SCAX0;
            pk->mesh.scissor[1] = param->view->scissor.SCAY0;
            pk->mesh.scissor[2] = param->view->scissor.SCAX1 + 1;
            pk->mesh.scissor[3] = param->view->scissor.SCAY1 + 1;
            pk->mesh.csBoneData = mmat[i].csBoneData;
            pk->mesh.csBoneSize = mmat[i].csBoneSize;
            for (b = 0; b < nBones; b++) {
                sceVu0CopyMatrix(pk->mesh.boneMatrices[b], bones[b]);
            }
            LoadMaterial(matNow, param->layer, &pk->head);
            if (tp < 0.9921875f || (param->flag & 0x20) || (tc && (tc->flag & 8))) {
                param->layer->sort.Add(param->center[2], &pk->head, &pk->tag);
            }
            else {
                AddPacketFront(param->layer, &pk->head, &pk->tag);
            }
        }
        return;
    }
#endif
    class S {
    public:
        /* 0x00 */ sceVu0FMATRIX m0;
        /* 0x40 */ sceVu0FMATRIX localLight;
    }; /* size 0x80 */

    unsigned int qwc0;
    ccDma* dp;
    S* s;
    int i;
    ccMaterial* mat;
    ccDma* dp0;
    float fog;
    unsigned int fogCol;
    ulong test1;
    ccMaterial* matOld;
    ccMaterial* matNow;

    qwc0 = objNum * 4 + 0x1E;
    dp = (ccDma*)param->layer->packetCtrl.GetWork((qwc0 + (mmatNum * 14 + 2)) * 16);
    if (!dp) {
        return;
    }

    dp0 = dp;
    s = (S*)ccSpadAlloc(sizeof(S));
    mat = mmat->material; // UNUSED: for DWARF
    param->t = mmat->material->transparency * param->transparency;
    sceVu0MulMatrix(s->localLight, param->lightNormal, *param->local_world);
    s->localLight[0][3] = s->localLight[1][3] = s->localLight[2][3] = 0.0f;
    s->localLight[3][0] = s->localLight[3][1] = s->localLight[3][2] = 0.0f;
    dp->ul128 = 0;
    dp->dmaTag.qwc = qwc0 - 1;
    dp->dmaTag.id = 0x10;
    dp->ul32[2] = 0x01000404;
    dp->ul32[3] = 0x05000000;
    dp[1].ul32[0] = 0;
    dp[1].ul32[1] = 0;
    dp[1].ul32[2] = 0x13000000;
    dp[1].ul32[3] = 0x6C140000;
    sceVu0CopyMatrix((sceVu0FVECTOR*)&dp[2], param->local_screen);
    sceVu0CopyMatrix((sceVu0FVECTOR*)&dp[6], param->view->world_clip);
    sceVu0CopyMatrix((sceVu0FVECTOR*)&dp[10], s->localLight);
    sceVu0CopyMatrix((sceVu0FVECTOR*)&dp[14], param->lightColor);
    sceVu0CopyVector((float*)&dp[18], param->view->clipMin);
    sceVu0CopyVector((float*)&dp[19], param->view->clipMax);
    dp[20].ul32[0] = 0;
    dp[20].ul32[1] = 0;
    dp[20].ul32[2] = 0;
    dp[20].ul32[3] = 0;
    dp[21].ul32[0] = 0;
    dp[21].ul32[1] = boneFlag;
    dp[21].ul32[2] = objNum;
    dp[21].ul32[3] = *(unsigned int*)&param->t;
    dp[22].ul32[0] = 0;
    dp[22].ul32[1] = 0;
    dp[22].ul32[2] = 0;
    dp[22].ul32[3] = ((objNum * 4) & 0xFF) << 16 | 0x6C000014;
    dp += 23;
    sceVu0InversMatrix2(s->m0, *param->local_world);
    for (i = 0; i < objNum; i++) {
        objTbl[i]->UpdateLWMatrix();
        sceVu0MulMatrix((sceVu0FVECTOR*)dp, s->m0, objTbl[i]->lwMatrix);
        dp += 4;
    }

    dp->ul32[0] = ((spointer)mc03_SetParam >> 3) | 0x14000000;
    dp->ul32[1] = 0;
    dp->ul32[2] = 0;
    dp->ul32[3] = 0x50000006;
    if (param->env->blendRate == 0.0f) {
        fog = param->env->fogB + param->env->fogA * param->local_screen[3][3];
        if (fog < param->env->fMin) {
            fog = param->env->fMin;
        }
        else if (!(fog <= param->env->fMax)) {
            fog = param->env->fMax;
        }

        fogCol = param->env->fogColor;
    }
    else {
        ccSetFogBlendColor(fog, fogCol, param->local_screen[3][3], (int)param->prim & 0x20);
        param->prim |= 0x20;
    }

    dp[1].ul64[0] = 0x8001 | ((slong)0x50000000 << 32);
    dp[1].ul64[1] = 0xEEEEE;
    dp[2].ul64[0] = (ulong)fog << 56;
    dp[2].ul64[1] = 0xA;
    dp[3].ul64[0] = fogCol;
    dp[3].ul64[1] = 0x3D;
    if ((param->flag & 0x20) == 0) {
        test1 = param->test | ((slong)(mat->tex.texChunk ? (int)(mat->tex.texChunk->aref * param->t) : 0) << 4);
    }
    else {
        test1 = param->test;
    }

    if (test1 & 0x10000) {
        dp[4].ul64[0] = test1;
        dp[4].ul64[1] = 0x47;
        dp[5].ul64[0] = ccSys->zbuf_1;
        dp[5].ul64[1] = 0x4E;
        dp += 6;
    }
    else {
        dp[4].ul64[0] = (test1 & ~(slong)0x70000) | 0x30000;
        dp[4].ul64[1] = 0x47;
        dp[5].ul64[0] = ccSys->zbuf_1 | ((slong)1 << 32);
        dp[5].ul64[1] = 0x4E;
        dp += 6;
    }

    dp->ul64[0] = param->alpha;
    dp->ul64[1] = 0x42;
    if (mat->tex.texChunk) {
        param->prim |= 0x50;
    }
    else {
        param->prim |= 0x40;
    }

    dp[1].ul128 = 0;
    dp[1].dmaTag.id = 0x20;
    dp[1].dmaTag.next = &dp[2].dmaTag;
    LoadUseMaterials(this, param->layer, &dp[1].dmaTag);
    dp += 2;
    matOld = 0;
    for (i = 0; i < mmatNum; i++) {
        matNow = mmat[i].material;
        dp->ul128 = 0;
        dp->dmaTag.id = 0x10;
        dp->ul32[2] = 0x30000000;
        dp->ul32[3] = matNow->u & 0xFFF;
        dp[1].ul32[0] = matNow->v & 0xFFF;
        *(float*)&dp[1].ul32[1] = 1.0f;
        *(float*)&dp[1].ul32[2] = 1.0f;
        dp[1].ul32[3] = 0x11000000;
        dp[2].ul32[0] = 0x64014013;
        dp[2].ul32[1] = *(unsigned int*)&matNow->transparency;
        dp[2].ul32[2] = 0;
        dp[3].ul64[1] = 0xEEEEEEEEEEEEEEEEL;
        if (matNow == matOld || !matNow->tex.texChunk) {
            dp->dmaTag.qwc = 3;
            dp[2].ul32[3] = 0x50000001;
            dp[3].ul64[0] = (param->prim << 47) | 0x8000 | ((slong)0x4000 << 32);
            dp += 4;
        }
        else {
            dp->dmaTag.qwc = 8;
            dp[2].ul32[3] = 0x50000006;
            dp[3].ul64[0] = (param->prim << 47) | 0x8001 | ((slong)0x50004000 << 32);
            dp[4].ul64[0] = 0;
            dp[4].ul64[1] = 0x3F;
            if (matNow->tex.clutChunk) {
                dp[5].ul64[0] = *(ulong*)&matNow->tex.texChunk->tex0 | *(ulong*)&matNow->tex.clutChunk->tex0;
            }
            else {
                dp[5].ul64[0] = *(ulong*)&matNow->tex.texChunk->tex0;
            }

            dp[5].ul64[1] = 6;
            dp[6].ul64[0] = *(ulong*)&matNow->tex.texChunk->tex1 | param->tex1;
            dp[6].ul64[1] = 0x14;
            dp[7].ul64[0] = *(ulong*)&matNow->tex.texChunk->miptbp1;
            dp[7].ul64[1] = 0x34;
            dp[8].ul64[0] = *(ulong*)&matNow->tex.texChunk->clamp;
            dp[8].ul64[1] = 8;
            dp += 9;
        }

        matOld = matNow;
        dp->ul128 = 0;
        dp->dmaTag.id = 0x30;
        dp->dmaTag.next = (_sceDmaTag*)mmat[i].csBoneData;
        dp->dmaTag.qwc = mmat[i].csBoneSize;
        dp->ul32[2] = 0x11000000;
        dp++;
    }

    dp->ul128 = 0;
    dp->dmaTag.id = 0x20;
    if (param->t < 0.9921875f || (param->flag & 0x20) || (mat->tex.texChunk ? mat->tex.texChunk->flag & 8 : 0)) {
        param->layer->sort.Add(param->center[2], &dp0->dmaTag, &dp->dmaTag);
    }
    else {
        AddPacketFront(param->layer, &dp0->dmaTag, &dp->dmaTag);
    }

    ccSys->spadAdrs = (upointer)s;
}

// FAKEMATCH
static void DroppedSpad0()
{
    class S {
    public:
        sceVu0IVECTOR iv;
        sceVu0FVECTOR fv;
    };
    S* s;

    s = (S*)ccSpadAlloc(sizeof(S));
    s->iv[0] = 0;
    ccSys->spadAdrs = (upointer)s;
}

// FAKEMATCH
static void DroppedSpad1()
{
    class S {
    public:
        sceVu0FMATRIX m1;
    };
    S* s;

    s = (S*)ccSpadAlloc(sizeof(S));
    s->m1[0][0] = 0.0f;
    ccSys->spadAdrs = (upointer)s;
}

// FAKEMATCH
static void DroppedSpad2()
{
    class S {
    public:
        sceVu0FVECTOR v0;
        sceVu0FMATRIX m0;
    };
    S* s;

    s = (S*)ccSpadAlloc(sizeof(S));
    s->v0[0] = 0.0f;
    ccSys->spadAdrs = (upointer)s;
}

// FAKEMATCH
static void DroppedSpad3()
{
    class S {
    public:
        sceVu0FVECTOR fvt;
        sceVu0FVECTOR fv;
        sceVu0FVECTOR fv2;
        sceVu0IVECTOR iv;
        signed short objid;
        unsigned short flag;
        float fpow;
        float sv;
        float svr;
        sceVu0FMATRIX m0;
        sceVu0FMATRIX m1;
    };
    S* s;

    s = (S*)ccSpadAlloc(sizeof(S));
    s->fvt[0] = 0.0f;
    ccSys->spadAdrs = (upointer)s;
}

// FAKEMATCH
static void DroppedSpad4()
{
    class S {
    public:
        sceVu0FVECTOR v0;
        sceVu0FVECTOR v1;
        sceVu0FMATRIX m0;
        sceVu0FMATRIX m1;
    };
    S* s;

    s = (S*)ccSpadAlloc(sizeof(S));
    s->v0[0] = 0.0f;
    ccSys->spadAdrs = (upointer)s;
}

// FAKEMATCH
static void DroppedSpad5()
{
    class S {
    public:
        sceVu0FVECTOR v0;
        sceVu0FVECTOR v1;
        sceVu0FMATRIX m0;
        sceVu0FMATRIX m1;
    };
    S* s;

    s = (S*)ccSpadAlloc(sizeof(S));
    s->v0[0] = 0.0f;
    ccSys->spadAdrs = (upointer)s;
}

// FAKEMATCH
static ccChunkBasis* DroppedChunkSearch(ccStream* ccs, const char* name)
{
    ccChunkSearchResult res;

    ccs->GetChunkAdrs(name, &res);
    return res.num ? res.tbl->adrs : 0;
}

#include "system/shadow.cpp"
