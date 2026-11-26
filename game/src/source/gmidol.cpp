// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 914 after 130
#include "libvu0.h"
#include "portability.h"
#include "source/effect.h"
#include "source/enesub.h"
#include "source/entctrl.h"
#include "source/gimmick.h"
#include "source/player.h"
#include "source/sndlib.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "source/vector.h"

class ccGimIdol : public ccGimmick {
public:
    /* 0x1E0 */ int effsw;
    /* 0x1E4 */ int idolId;
    /* 0x1E8 */ ccPrimRadiate* boxRadiate;

    ccGimIdol(ccEntry* ent);
    unsigned char main();

    void SetEffSw(int sw)
    {
        effsw = sw;
    }

    int& EffSw()
    {
        return effsw;
    }

    void ChangeAnm(const char* name)
    {
        anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(name, 0), 0);
    }
}; /* size 0x1f0 */
#ifndef PC_PORT
typedef char check_size_ccGimIdol[sizeof(ccGimIdol) == 0x1f0 ? 1 : -1];
#endif

const ccChunkName idolAnimTbl[7][3] = {
    { "ANM_xgsanut0", "ANM_xgsadwn0", "ANM_xgsanut1" }, { "ANM_xgsfnut0", "ANM_xgsfdwn0", "ANM_xgsfnut1" }, { "ANM_xgswnut0", "ANM_xgswdwn0", "ANM_xgswnut1" },
    { "ANM_xgslnut0", "ANM_xgsldwn0", "ANM_xgslnut1" }, { "ANM_xgsenut0", "ANM_xgsedwn0", "ANM_xgsenut1" }, { "ANM_xgsdnut0", "ANM_xgsddwn0", "ANM_xgsdnut1" },
    { "ANM_xgstnut0", "ANM_xgstdwn0", "ANM_xgstnut1" },
};

static void ccDestGimIdol(ccEntryObj* obj);

ccChar* ccEntryGimIdol(ccEntry* ent)
{

    ccGimIdol* gw;

    gw = new ccGimIdol(ent);
    return gw;
}

static void ccDestGimIdol(ccEntryObj* obj)
{

    ccGimIdol* gw;

    gw = (ccGimIdol*)obj;

    if (gw->boxRadiate) {
        delete gw->boxRadiate;
    }
}

ccGimIdol::ccGimIdol(ccEntry* ent)
{
    ccEntryParam* lep;
    sceVu0FVECTOR lposp;
    ccCharBaseParam* bParam;
    ccStream* lccsc;
    ccClump* lclump;
    ccAnm* lanm;
    lep = ent->ep;
    ccEntryParamCopy(&entParam, lep);


    sceVu0CopyVector(pos, lep->pos);
    ccTransPosW2P(lposp, lep->pos);
    sceVu0CopyVector(posP, lposp);
    sceVu0CopyVector(dirc, lep->dirc);



    gimId = lep->id;

    idolId = gimId - 0x26;




    SetBaseParam(ccGetGimmickParam(gimId));
    bParam = GetBaseParam();

    effsw = 1;




    switch (entParam.param[2]) {

    case -1:
        actNum = 0;
        break;
    case 0:

        actNum = 2;
        effsw = 0;



        deleteCmnd(1);
        break;
    }




















    ccsc = lccsc = ent->ccsc;

    clump = lclump = new ccClump((ccClumpChunk*)lccsc->GetChunkAdrsF("CMP_trall", 0));



    lanm = anm = new ccAnm;
    lanm->ApplyClump(lclump, lccsc);


    lanm->SetAnm((ccAnmChunk*)lccsc->GetChunkAdrsF(idolAnimTbl[idolId][actNum], 0), 0);






    boxRadiate = entryBoxRadiate(this);



    destFunc = ccDestGimIdol;
}

inline void IdolEffect(ccGimIdol* g)
{
    float v[4];
    float p[4];
    float m[4][4];

    sceVu0CopyVector(v, g->pos);
    p[0] = 0.0f;
    p[1] = 800.0f;
    p[2] = -530.0f;
    p[3] = 1.0f;
    sceVu0UnitMatrix(m);
    sceVu0RotMatrix(m, m, g->dirc);
    sceVu0ApplyMatrix(p, m, p);
    sceVu0AddVector(p, v, p);
    effStatueOfGod(p, &g->effsw);
}

inline void IdolDust(ccGimIdol* g, float scale, float radius)
{
    float p[4];

    ZERO_VECTOR(p);
    p[1] = 800.0f;
    p[2] = -530.0f;
    ccEnemyEffDustRing(g, p, scale, radius, 8, 0x1E, 0x84);
}

unsigned char ccGimIdol::main()
{


    if (freezeFlag) {
        return 0;
    }




    boxRadiate->main();





    if (initFlag) {
        if (effsw == 1) {
            IdolEffect(this);
        }
        initFlag = 0;
    }



    ccTransPosW2P(posP, pos);
    ccTransPosP2W(pos, posP);
    if (PC_IsFixedTick()) {
        PcFixedDtScope fixed;



        switch (actNum) {
        case 0:


            actCnt++;


            if (affectFlag) {
                affectFlag = 0;
                switch (affectType) {
                case 0xB:
                    actNum = 1;
                    actCnt = 0;
                    break;
                }
            }
            break;
        case 1:


            switch (actCnt++) {
            case 0:

                if (idolId == 6) {


                    ccSeOn3D(0xA4, pos);




                    effRemoveTrap(pos, -1, -1);
                }
                else {

                    ccSeOn3D(0x49, pos);


                    effOpenBox(pos);



                    boxRadiate->radFlag = 1;
                }




                deleteCmnd(1);



                g_entCtrl->deleteEventEntry(&entParam);




                entParam.param[2] = 0;



                ChangeAnm(idolAnimTbl[idolId][1]);





                anmFlag = 0;
                break;
            default:

                if (actCnt == 100) {


                    ccSeOn3D(0x38, pos);


                    effsw = 0;
                }
#pragma stale_hascall(0, 0, 0, 1)
                if (actCnt > 100) {
                    if (!(actCnt & 1)) {
                        IdolDust(this, 4.0f, 100.0f);
                    }
                }

                if (anmFlag) {
                    anmFlag = 0;
                    actNum = 2;
                    actCnt = 0;
                }
                break;
            }
            break;
        case 2:


            switch (actCnt++) {
            case 0:


                ChangeAnm(idolAnimTbl[idolId][2]);
                break;
            }
            break;
        }
    }
    if (PC_DynamicTimestepActive()) {
        anmFlag |= anm->AnimateForward();
    }
    else {










        anmFlag = anm->AnimateForward();
    }
    anm->SetMatrix_PosRotZYX(pos, dirc);
    Draw();


    return 0;
}
