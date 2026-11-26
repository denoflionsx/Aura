// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 1165 after 280
#pragma name_counter 1404 after 469
#include "libvu0.h"
#include "math.h"
#include "portability.h"
#include "source/calc.h"
#include "source/ccSaveData.h"
#include "source/common.h"
#include "source/effect.h"
#include "source/enesub.h"
#include "source/entctrl.h"
#include "source/gimmick.h"
#include "source/player.h"
#include "source/sndlib.h"
#include "source/spcchar.h"
#include "source/world_man.h"
#include "system/fade.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/system.h"
#include "source/vector.h"

class ccGimRadiator : public ccPrimRadiate {
public:
    ccGimRadiator(ccPrimRadInfo* i, ccChar* u);
    void ctrl();
}; /* size 0xa0 */

class ccGimEtc : public ccGimmick {
public:
    /* 0x1E0 */ int effsw;
    /* 0x1E4 bit 0 */ unsigned char spiritFlag : 1;
    /* 0x1E4 bit 1 */ unsigned char spiritType : 1;
    /* 0x1F0 */ sceVu0FVECTOR scale;
    /* 0x200 */ sceVu0FVECTOR vpos;
    /* 0x210 */ float radCnt;
    /* 0x214 */ float windowOfs;
    /* 0x220 */ sceVu0FVECTOR scale0;
    /* 0x230 */ int bounceCnt;
    /* 0x234 */ signed short bounceDeg[4];
    /* 0x23C */ float bounceOfs;
    /* 0x240 */ sceVu0FVECTOR scale1;
    /* 0x250 */ float springCnt;
    /* 0x254 */ float springDec;
    /* 0x258 */ float springZoom;
    /* 0x25C bit 0 */ unsigned char lgtFlag : 1;
    /* 0x260 */ ccOmniLight* lgt[2];
    /* 0x268 */ ccPrimRadiate* gimRad;

    ccGimEtc(ccEntry* ent);
    unsigned char ctrlWarning();
    void setGimRadPos(ccSpcChar* lspc);
    unsigned char ctrlGimRadiator();
    void initFountain(ccEntry* ent);
    void delLight();
    unsigned char ctrlFountain();
    unsigned char ctrlEntrance();
    virtual unsigned char main();

    unsigned char CheckStruck()
    {
        if (affectFlag) {
            affectFlag = 0;
            if (affectType == 11) {
                return 1;
            }
        }

        return 0;
    }

    void SetSpring(float cnt, float zoom, float dec)
    {
        springCnt = cnt;
        springZoom = zoom / springCnt;
        springDec = springCnt / dec;
    }
}; /* size 0x270 */
#ifndef PC_PORT
typedef char check_size_ccGimEtc[sizeof(ccGimEtc) == 0x270 ? 1 : -1];
#endif

static void ccDestGimEtc(ccEntryObj* obj);

ccGimRadiator::ccGimRadiator(ccPrimRadInfo* i, ccChar* u)
    : ccPrimRadiate(i, u)
{
}

static ccPrimRadInfo gimRadInfo[1] = { { 4, 0x20, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0 } };

void ccGimRadiator::ctrl()
{
    unsigned int hsv;
    unsigned int col0;
    unsigned int col1;
    switch (actNum) {
    case 0:







        actNum++;
        actCnt = 0;

        param[0] = 0.0f;
        param[1] = 0.0f;
        param[2] = pos[2];
    case 1:






        rot[0] += 0.18f * PC_DtScale();
        ccPiLimit(&rot[0]);









        alpha = sinf(param[0]);


        lgt->intensity = sinf(param[0]);

        setLight(pos);








        bank = 0.5f;




        length = 10.0f * sinf(param[0]) + 5.0f;
        width = 5.0f;

        center = 4.0f;
        fzoom = 0.0f;

        dpLength = 0.4f * sinf(param[0]);
        dpBank = 0.4f * sinf(param[0]);




        param[0] += 0.0628318563f * PC_DtScale();
        param[1] += 0.0314159282f * PC_DtScale();

        ccPiLimit(&param[0]);
        ccPiLimit(&param[1]);



















        hsv = 0x4080FFFF;


        col0 = ccFractionalHsv(hsv, 0.5f, 1.0f);
        col1 = ccFractionalHsv(hsv, 0.0f, 0.0f);
        setColorRadiate(col0, col1);


        break;
    case 2:



        radFlag = 0;

        delLight();
        break;
    }
}

ccChar* ccEntryGimEtc(ccEntry* ent)
{

    ccGimEtc* gw;

    return gw = new ccGimEtc(ent);
}

static void ccDestGimEtc(ccEntryObj* obj)
{
    ccGimEtc* gw;
    int i;
    gw = (ccGimEtc*)obj;







    gw->delLight();


    for (i = 0; i < 2; i++) {
        if (gw->lgt[i]) {
            delete gw->lgt[i];
        }
    }




    if (gw->gimRad) {
        delete gw->gimRad;
    }
}

ccGimEtc::ccGimEtc(ccEntry* ent)
{
    ccEntryParam* lep;
    sceVu0FVECTOR lposp;
    int i;
    ccSpcChar* lspc;

    lep = ent->ep;
    ccEntryParamCopy(&entParam, lep);


    sceVu0CopyVector(pos, lep->pos);
    ccTransPosW2P(lposp, lep->pos);
    sceVu0CopyVector(posP, lposp);
    sceVu0CopyVector(dirc, lep->dirc);


    gimId = lep->id;




    SetBaseParam(ccGetGimmickParam(gimId));



    actNum = 0;
    actCnt = 0;

    effsw = 1;






    for (i = 0; i < 2; i++) {
        lgt[i] = 0;
    }





    gimRad = 0;




    switch (gimId) {


    case 0x13:
        deleteCmnd(1);


        switch (entParam.param[2]) {
        case -1:
            break;






        case 0:
            lspc = (ccSpcChar*)entParam.param[3];

            gimRad = new ccGimRadiator(gimRadInfo, lspc);

            setGimRadPos(lspc);
            break;
        }


        break;
    case 0x14:
        initFountain(ent);
        break;

    case 0x15:
        deleteCmnd(1);
        break;
    }
}

unsigned char ccGimEtc::main()
{
    unsigned char ret;



    if (freezeFlag) {
        return 0;
    }




    if (initFlag) {
        if (effsw == 1) {

            switch (gimId) {

            case 0x13:
                switch (entParam.param[2]) {
                default:
                case -1:
                    effBossRoomEntrance(pos, &effsw);
                    break;
                case 0:
                    break;
                }



                break;


            case 0x14:
                effFountain(pos, &effsw);
                break;




            case 0x15:
                effDungeonEntrance(pos, &effsw, 2);
                break;
            }
        }


        initFlag = 0;
    }



    ccTransPosW2P(posP, pos);
    ccTransPosP2W(pos, posP);



    switch (gimId) {


    case 0x13:
        switch (entParam.param[2]) {
        default:
        case -1:
            ret = ctrlWarning();
            break;
        case 0:
            ret = ctrlGimRadiator();
            break;
        }



        break;
    case 0x14:
        ret = ctrlFountain();
        break;
    case 0x15:
        ret = ctrlEntrance();
        break;
    }
    return ret;
}

unsigned char ccGimEtc::ctrlWarning()
{
    return 0;
}

void ccGimEtc::setGimRadPos(ccSpcChar* lspc)
{
    ccObj* lhand;
    sceVu0FMATRIX lmat;
    sceVu0FVECTOR lpos;
    sceVu0FVECTOR ldirc;

    lhand = lspc->objHandR;
    sceVu0CopyMatrix(lmat, lhand->lwMatrix);

    sceVu0CopyVector(gimRad->pos, lmat[3]);

    sceVu0CopyVector(lpos, lmat[3]);
    sceVu0CopyVector(pos, lpos);




    lwmat2lmat(lmat, 1);

    lmat[3][0] = lmat[3][1] = lmat[3][2] = 0.0f;

    ccSetMat2Rot(lmat, ldirc);


    gimRad->rot[0] = ldirc[0];
    gimRad->rot[1] = ldirc[1];
    gimRad->rot[2] = ldirc[2];


    sceVu0CopyVector(dirc, ldirc);
}

unsigned char ccGimEtc::ctrlGimRadiator()
{
    ccSpcChar* lspc;


    switch (actNum) {



    case 0:
        gimRad->radFlag = 1;
        actNum++;
        break;
    }
    if ((lspc = (ccSpcChar*)gimRad->GetUser())) {


        setGimRadPos(lspc);

        if (!(*(unsigned char*)lspc->ai & 1)) {

            delete gimRad;
            return 1;
        }
    }

    gimRad->main();


    return 0;
}

void ccGimEtc::initFountain(ccEntry* ent)
{
    ccStream* lccsc;
    ccClump* lclump;
    ccAnm* lanm;
    spiritFlag = 0;



    scale[0] = scale[1] = scale[2] = scale[3] = 1.0f;
    scale0[0] = scale0[1] = scale0[2] = scale0[3] = 1.0f;
    scale1[0] = scale1[1] = scale1[2] = scale1[3] = 1.0f;


    sceVu0CopyVector(vpos, pos);
    radCnt = 0.0f;
    windowOfs = 0.0f;


    bounceCnt = 1;
    bounceOfs = 0.0f;
    bounceDeg[0] = ccRandS();
    bounceDeg[1] = ccRandS();
    bounceDeg[2] = ccRandS();
    bounceDeg[3] = ccRandS();


    springCnt = springDec = springZoom = 0.0f;









    WORDPARAM* wp = worldman->wordparam;


    ccsc = lccsc = ent->ccsc;





    if (wp->areaLevel < 4) {

        spiritType = 0;

        clump = lclump = new ccClump((ccClumpChunk*)lccsc->GetChunkAdrsF("CMP_trall1", 0));




        lanm = anm = new ccAnm;
        lanm->ApplyClump(lclump, lccsc);
        lanm->SetAnm((ccAnmChunk*)lccsc->GetChunkAdrsF("ANM_xgwater1a", 0), 0);


        lanm->SetBlendType(4);
    }
    else {
        spiritType = 1;

        clump = lclump = new ccClump((ccClumpChunk*)lccsc->GetChunkAdrsF("CMP_trall2", 0));




        lanm = anm = new ccAnm;
        lanm->ApplyClump(lclump, lccsc);
        lanm->SetAnm((ccAnmChunk*)lccsc->GetChunkAdrsF("ANM_xgwater2a", 0), 0);


        lanm->SetBlendType(4);
    }






    int i;
    for (i = 0; i < 2; i++) {
        lgt[i] = new ccOmniLight;
    }




    destFunc = ccDestGimEtc;
}

void ccGimEtc::delLight()
{

    int i;

    if (lgtFlag) {
        for (i = 0; i < 2; i++) {
            if (lgt[i]) {
                cc3d->lightGrp.DelGrp(lgt[i]);
            }
        }
        lgtFlag = 0;
    }
}

// Far fade distance
inline void SetFarDown(ccOmniLight* l, float e)
{
    l->farDownEnd = e;
    l->farDownEnd2 = e * e;
}

static inline void Bounce(ccGimEtc* e)
{
    e->bounceDeg[0] += (ccRandS() & 0xFF) + 0x345;
    e->scale0[0] = 1.2f + 0.22f * cosf(DEG2RAD(e->bounceDeg[0]));
    e->bounceDeg[1] += (ccRandS() & 0xFF) + 0x456;
    e->scale0[1] = 1.1f + 0.23f * cosf(DEG2RAD(e->bounceDeg[1]));
    e->bounceDeg[2] += (ccRandS() & 0xFF) + 0x234;
    e->scale0[2] = 1.0f + 0.12f * sinf(DEG2RAD(e->bounceDeg[2]));
    e->bounceDeg[3] += (ccRandS() & 0x7F) + 0x456;
    e->bounceOfs = 20.0f * sinf(DEG2RAD(e->bounceDeg[3]));
}

static inline void StepSpring(ccGimEtc* e)
{
    if (e->springCnt < 0.01f) {
        e->springCnt = 0.0f;
    }
    else {
        e->springCnt -= e->springDec;
        e->scale1[0] = 1.0f + e->springZoom * e->springCnt * cosf(1.5707964f + 6.2831855f * e->springCnt);
        e->scale1[2] = 1.0f + e->springZoom * e->springCnt * sinf(6.2831855f * e->springCnt);
    }
}

unsigned char ccGimEtc::ctrlFountain()
{
    int i;
    sceVu0FVECTOR effPos;
    sceVu0FVECTOR expPos;
    sceVu0FVECTOR expSpd;
    sceVu0FMATRIX lmat;
    sceVu0FVECTOR lpos;
    if (PC_IsFixedTick()) {
        PcFixedDtScope fixed;
        switch (actNum) {
        case 0:


            actCnt++;


            if (CheckStruck()) {
                actNum++;
                actCnt = 0;
            }
            break;
        case 1:




            switch (actCnt++) {
            case 0:


                ccSeOn(0x55);


                ccSeOn(0xD8);
                ccSeOn(0xD9);
                break;
            case 10:



                scFadeDef->EntryFlash2(30, 30, 0x80FFFFFF, 0.0f, 0.0f, 512.0f, 384.0f);

                break;
            case 60:



                actNum++;
                actCnt = 0;
                break;
            }



            break;
        case 2:



            switch (actCnt++) {
            case 0:




                setTransparency = transparency = 0.0f;
                fadeFlag = 1;
                fadeCnt = 10;



                dirc[2] = DEG2RAD(RAD2DEG(plDirc) + 0x7FFF + 1);


                pos[2] = -400.0f;



                SetSpring(6.0f, 0.7f, 90.0f);

                radCnt = 0.0f;


                spiritFlag = 1;


                ccSeOn(0xD7);







                for (int i = 0; i < 2; i++) {
                    lgt[i]->farDownStart = 0.0f;
                    SetFarDown(lgt[i], 1500.0f);
                    switch (spiritType) {
                    case 0:
                        ccSetColor(lgt[i]->color, 0xFF8080, 1.0f);
                        break;
                    case 1:
                        ccSetColor(lgt[i]->color, 0x8080FF, 1.0f);
                        break;
                    }
                }

                lgtFlag = 0;

                break;
            case 90:
                actNum++;
                actCnt = 0;
                break;
            }


            radCnt += 0.0349065848f;



            ccSetDist(&pos[2], 150.0f + 230.0f * sinf(2.0f * radCnt), 0.1f);


            dirc[2] += 0.6f * sinf(radCnt);
            if (dirc[2] > 3.1415927f) {
                dirc[2] -= 6.2831855f;
            }

            break;
        case 3:






            switch (actCnt++) {
            case 0:

                bounceCnt = 1;
                break;
            }






            if (!springCnt) {

                if (!(ccRand() & 7)) {



                    SetSpring((ccRand() + 1) & 3, 0.2f, 60.0f);
                }
            }

#pragma stale_hascall(0, 0, 1)

            ccSetDist(&pos[2], 150.0f, 0.1f);
            ccSetDirc(&dirc[2], plDirc, 0x80);



            if (CheckStruck()) {
                actNum++;
                actCnt = 0;
            }
            break;
        case 4:



            switch (actCnt++) {
            case 0:

                SetSpring(7.0f, 0.5f, 90.0f);



                break;
            case 30:
                actNum++;
                actCnt = 0;
                break;
            }
            break;
        case 5:


            switch (actCnt++) {
            case 0:
                break;
            }






            if (CheckStruck()) {
                actNum++;
                actCnt = 0;
            }
            break;
        case 6:




            if (actCnt++ == 0) {

                SetSpring(7.0f, 0.5f, 90.0f);


                ccSeOn(0x68);
            }






            if (actCnt < 30 && !(actCnt & 3)) {

                sceVu0CopyVector(effPos, vpos);

                effPos[2] += -100.0f + 10.0f * actCnt;

                effRemoveTrap(effPos, -1, -1);
            }



            if (actCnt < 31) {
                dirc[2] += 0.418879032f;
                if (dirc[2] > 3.1415927f) {
                    dirc[2] -= 6.2831855f;
                }
            }

            if (actCnt == 80) {
                actNum++;
                actCnt = 0;
            }

            break;
        case 7:


            switch (actCnt++) {
            case 0:
                break;
            }






            if (CheckStruck()) {
                actNum++;
                actCnt = 0;
            }
            break;
        case 8:


            switch (actCnt++) {
            case 0:

                SetSpring(7.0f, 0.5f, 90.0f);



                break;
            case 30:
                actNum++;
                actCnt = 0;
                break;
            }
            break;
        case 9:


            switch (actCnt++) {
            case 0:
                break;
            }






            if (CheckStruck()) {
                actNum++;
                actCnt = 0;
            }
            break;
        case 10:


            switch (actCnt++) {
            case 0:

                effsw = 0;

                SetSpring(3.0f, 0.9f, 180.0f);
                break;
            case 30:

                setTransparency = transparency = 1.0f;
                fadeFlag = 2;
                fadeCnt = 60;



                SetSpring(7.0f, 0.7f, 90.0f);


                ccSeOn(0xD7);

                break;
            case 90:
#pragma stale_hascall(0, 0, 1, 0, 1)
                scFadeDef->EntryFlash(10, 0x80FFFFFF, 0.0f, 0.0f, 512.0f, 384.0f);

                actNum++;
                actCnt = 0;
                break;
            }



            if (actCnt < 30) {

                ccSetDist(&pos[2], -200.0f, 0.02f);
            }
            else {

                ccSetDist(&pos[2], 1800.0f, 0.08f);


                bounceCnt = 0;

                ccSetDist(&scale0[0], 0.0f, 0.12f);
                ccSetDist(&scale0[1], 0.0f, 0.12f);
                ccSetDist(&scale0[2], 0.0f, 0.12f);
            }


            if (actCnt > 5 && actCnt < 60) {

                if ((actCnt & 3) == 2) {
                    effOpenBox(pos);
                }
            }

            break;
        case 11:



            saveData->SetFountain(worldman->wordparam->ID);

            deleteCmnd(1);



            delLight();


            return 1;
        }










        if (actNum < 10 && !(actCnt & 3)) {

            sceVu0UnitMatrix(lmat);
            sceVu0RotMatrixZ(lmat, lmat, ccRandF(3.1415927f));

            ZERO_VECTOR(expSpd);
            expSpd[0] = ccRandF(100.0f);
            sceVu0ApplyMatrix(expSpd, lmat, expSpd);
            sceVu0CopyVector(expPos, pos);

            expPos[0] += expSpd[0];
            expPos[1] += expSpd[1];
            expPos[2] = -50.0f;
#pragma stale_hascall(0, 1)



            ccEnemyEffDustRing(expPos, 3.0f, 30.0f, 4, 35, 110);
        }




































        sceVu0CopyVector(vpos, pos);
#pragma stale_hascall(0, 0, 0, 1, 0, 1)

        if (actNum < 3 || actNum > 10) {
            ccSetDist(&windowOfs, 0.0f, 0.01f);
        }
        else {
            ccSetDist(&windowOfs, 150.0f, 0.04f);
        }
        vpos[2] += windowOfs;


        if (bounceCnt) {
            Bounce(this);
            vpos[2] += bounceOfs;
        }

        if (springCnt) {
            StepSpring(this);
        }


        scale[0] = scale0[0] * scale1[0];
        scale[1] = scale0[1] * scale1[1];
        scale[2] = scale0[2] * scale1[2];
    }



    if (dispSW && spiritFlag) {

        dispSW = ccCheckCameraDeg(pos, 0x3000) != 0;
        if (dispSW) {

            anmFlag = anm->AnimateForward();
            anm->SetMatrix_PosRotZYXScale(vpos, dirc, scale);





            worldman->SetActiveLayer(6);
            anm->Draw();
            worldman->SetActiveLayer(0);










            for (i = 0; i < 2; i++) {

                sceVu0CopyVector(lpos, vpos);
                switch (i) {
                case 0:
                    lpos[2] -= 30.0f;
                    break;
                case 1:
                    lpos[2] += 100.0f;
                    break;
                }

                lgt[i]->intensity = 0.5 + (1.0f + sinf(DEG2RAD(bounceDeg[3])));










                SetFarDown(lgt[i], 1000.0f + 1000.0f * (1.0f + sinf(DEG2RAD(bounceDeg[3]))));






                lgt[i]->SetTransMatrix(lpos);

                cc3d->AddLightGrp(lgt[i]);
            }

            lgtFlag = 1;
        }
    }

















    return 0;
}

unsigned char ccGimEtc::ctrlEntrance()
{
    return 0;
}
