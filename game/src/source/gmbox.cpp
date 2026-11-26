// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 963 after 167
#pragma name_counter 1007 after 204
#pragma name_counter 1204 after 371
#include "libvu0.h"
#include "string.h"
#include "source/calc.h"
#include "source/effect.h"
#include "source/enesub.h"
#include "source/entctrl.h"
#include "source/gimmick.h"
#include "source/mother.h"
#include "source/player.h"
#include "source/skill.h"
#include "source/sndlib.h"
#include "source/spc.h"
#include "source/world_man.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"

class ccGimBox : public ccGimmick {
public:
    /* 0x1E0 */ ccPrimRadiate* boxRadiate;

    ccGimBox(ccEntry* ent);
    void breakObject();
    void invokeTrap();
    unsigned char boxMain();
    unsigned char objectMain();
    unsigned char virusMain();
    unsigned char main();
}; /* size 0x1f0 */
#ifdef __MWERKS__
typedef char check_size_ccGimBox[sizeof(ccGimBox) == 0x1f0 ? 1 : -1];
#endif

#pragma align(8)
const ccChunkName tboxAnimTbl[4] = { "ANM_xgbbox00", "ANM_xgbbox01", "ANM_xgbbox02", "ANM_xgbbox03" };
#pragma align

static void ccDestGimBox(ccEntryObj* obj);

ccChar* ccEntryGimBox(ccEntry* ent)
{

    ccGimBox* gw;

    gw = new ccGimBox(ent);
    return gw;
}

static void ccDestGimBox(ccEntryObj* obj)
{

    ccGimBox* gw;

    gw = (ccGimBox*)obj;

    if (gw->boxRadiate) {
        delete gw->boxRadiate;
    }
}

ccGimBox::ccGimBox(ccEntry* ent)
{
    ccEntryParam* lep;
    sceVu0FVECTOR lposp;
    ccCharBaseParam* bParam;
    ccStream* lccsc;
    ccClump* lclump;
    ccAnm* lanm;
    ccChunkName cmpName;
    ccChunkName anmName;
    ccCondition* mycon;
    lep = ent->ep;
    ccEntryParamCopy(&entParam, lep);


    sceVu0CopyVector(pos, lep->pos);
    ccTransPosW2P(lposp, lep->pos);
    sceVu0CopyVector(posP, lposp);
    sceVu0CopyVector(dirc, lep->dirc);



    gimId = lep->id;




    SetBaseParam(ccGetGimmickParam(gimId));
    bParam = GetBaseParam();



    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = bParam->width;
    bodyHit.height = bParam->height / 2.0f;
    bodyHit.type = bParam->type;
    bodyHit.SetHitSW(1);



    actNum = 0;










    switch (gimId) {
    case 0:
    case 1:

        strcpy(cmpName, "CMP_xgbbox00");
        strcpy(anmName, "ANM_xgbbox00");
        break;
    case 2:
    case 3:

        strcpy(cmpName, "CMP_xgbcont0");
        strcpy(anmName, "ANM_xgbcont0");
        break;
    case 4:
    case 5:

        strcpy(cmpName, "CMP_xgbbutt0");
        strcpy(anmName, "ANM_xgbbutt0");
        break;
    case 6:

        strcpy(cmpName, "CMP_xgvirus0");
        strcpy(anmName, "ANM_xgvirus0");
        break;
    case 7:


        strcpy(cmpName, "CMP_xgbcont0");
        strcpy(anmName, "ANM_xgbcont0");
        break;
    case 8:
        strcpy(cmpName, "CMP_xgbbutt0");
        strcpy(anmName, "ANM_xgbbutt0");
        break;
    case 9:
        strcpy(cmpName, "CMP_xgbpot1");
        strcpy(anmName, "ANM_xgbpot1");
        break;
    case 10:
        strcpy(cmpName, "CMP_xgbpot0");
        strcpy(anmName, "ANM_xgbpot0");
        break;
    case 11:
        strcpy(cmpName, "CMP_xgbske1");
        strcpy(anmName, "ANM_xgbske1");
        break;
    case 12:
        strcpy(cmpName, "CMP_xgbske0");
        strcpy(anmName, "ANM_xgbske0");
        break;
    case 13:
        strcpy(cmpName, "CMP_xgbegg0");
        strcpy(anmName, "ANM_xgbegg0");
        break;
    case 14:
        strcpy(cmpName, "CMP_xgbegg1");
        strcpy(anmName, "ANM_xgbegg1");
        break;
    }


    ccsc = lccsc = ent->ccsc;

    clump = lclump = new ccClump((ccClumpChunk*)lccsc->GetChunkAdrsF(cmpName, 0));




    ccEntryChangeCLUT(ent, lclump);


    lanm = anm = new ccAnm;
    lanm->ApplyClump(lclump, lccsc);
    lanm->SetAnm((ccAnmChunk*)lccsc->GetChunkAdrsF(anmName, 0), 0);




    switch (gimId) {
    case 1:
    case 3:
    case 5:






        switch (entParam.param[2]) {
        default:
        case -1:

            switch (ccRand() & 3) {
            case 0:
            case 1:
                entParam.param[2] = 0;
                break;
            case 2:
                entParam.param[2] = 1;
                break;
            case 3:
                entParam.param[2] = 2;
                break;
            }
            break;
        case 0:
        case 1:
        case 2:
            break;
        }
        break;
    }




    switch (entParam.param[2]) {
    case 0:



        skillID = 1;




        mycon = &condition;
        mycon->dying = 100;

        break;
    case 1:


        skillID = 0x9C;
        break;
    case 2:


        skillID = 0xA2;
        break;
    }










    setTransparency = transparency = 0.0f;
    fadeFlag = 1;
    fadeCnt = 10;




    boxRadiate = entryBoxRadiate(this);



    destFunc = ccDestGimBox;
}

void ccGimBox::breakObject()
{
    ccCharBaseParam* bParam;
    sceVu0FVECTOR lpos;





    sceVu0CopyVector(lpos, pos);
    bParam = base;
    lpos[2] += bParam->height / 2.0f;

    switch (gimId) {




    case 2:
    case 4:
    case 7:
    case 8:
        ccSeOn3D(0x56, pos);

        effCrushBarrel(lpos, 0);
        break;

    case 9:
    case 10:
        ccSeOn3D(0x57, pos);

        effCrushPot(lpos, 0);
        break;

    case 11:
    case 12:
        ccSeOn3D(0x58, pos);

        effCrushCorpse(lpos, 0);
        break;

    case 13:
    case 14:
        ccSeOn3D(0x59, pos);

        effCrushEgg(lpos, 0);
        break;
    }
}

inline void TrapDamage(ccGimBox* g, ccChar* t)
{
    int d = g->CalcBattleDamage(t, g->skillID, 1.0f, -1);

    t->EntryAffect(g, 1, d, 0, 0);
}

void ccGimBox::invokeTrap()
{
    ccChar* ltg;
    int smokeCol;
    ccCharBaseParam* bParam;
    sceVu0FVECTOR lpos;

    ccSpcMessageOpenTrapBox();


    ltg = GetAffectPerson();



    switch (entParam.param[2]) {

    case 0:
        TrapDamage(this, ltg);





        smokeCol = 0;
        break;


    case 1:
        ccItemSkillRequest(this, ltg, skillID, 0);

        smokeCol = 3;
        break;


    case 2:
        ccItemSkillRequest(this, ltg, skillID, 0);

        smokeCol = 4;
        break;
    }










    ccSeOn3D(0x27, pos);









    sceVu0CopyVector(lpos, pos);
    bParam = base;
    lpos[2] += bParam->height / 2.0f;

    switch (gimId) {

    case 1:
        effOpenTrapBox(lpos, 0, smokeCol);
        break;

    case 3:
    case 5:
        effOpenTrapBox(lpos, 1, smokeCol);
        break;
    }
}

unsigned char ccGimBox::boxMain()
{
    char* anmName;
    ccEntryParam ep;
    ccChar* ch;











    if (affectFlag) {
        affectFlag = 0;

        switch (affectType) {



        case 11:
            actNum = 2;
            actCnt = 0;
            break;




        case 12:
            switch (gimId) {
            case 0:
                break;










            case 1:
                ccEntryParamCopy(&ep, &entParam);








                sceVu0CopyVector(ep.pos, pos);
                sceVu0CopyVector(ep.dirc, dirc);
                ep.id = 0;








                ep.param[2] = 3;


                ch = g_entCtrl->entryObject(&ep);



                SetTransparencyOf(ch, 1.0f);

                fadeFlag = 0;


                deleteCmnd(1);


                effRemoveTrap(pos, -1, -1);


                ccSeOn(0x68);


                return 1;
            }
            break;
        case 0:
            break;
        }
    }





    ccTransPosW2P(posP, pos);
    ccTransPosP2W(pos, posP);

    switch (actNum) {


    case 0:
        switch (entParam.entRoot) {










        case 1:
        case 2:
        case 3:
            if (game->inBattle == 0) {
                if (actCnt++ > 900) {
                    actNum = 1;
                    actCnt = 0;
                }
            }
            break;
        case -1:
        case 0:
            break;
        }



        break;



    case 1:
        if (actCnt++ == 0) {

            deleteCmnd(1);




            fadeFlag = 2;
            fadeCnt = 30;
        }









        if (actCnt > 30) {
            return 1;
        }
        break;








    case 2:
        switch (actCnt++) {




        case 0:
            if (gimId == 1) {
                invokeTrap();
            }



            deleteCmnd(1);


            if (entParam.param[1] != -1) {

                g_entCtrl->deleteEventEntry(&entParam);
            }


            anmName = (char*)tboxAnimTbl[2];
            anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmName, 0), 0);
            anmFlag = 0;


            ccSeOn3D(0x49, pos);



            effOpenBox(pos);



            boxRadiate->radFlag = 1;
            break;
        }



        if (anmFlag && actCnt > 30) {
            actNum = 3;
            actCnt = 0;
        }
        break;



    case 3:
        if (actCnt++ == 0) {


            fadeFlag = 2;
            fadeCnt = 30;
        }









        if (actCnt > 30) {
            return 1;
        }
        break;
    }






    sceVu0CopyVector(bodyHit.pos, pos);












    return 0;
}

unsigned char ccGimBox::objectMain()
{
    ccEntryParam ep;
    ccChar* ch;


    if (affectFlag) {
        affectFlag = 0;

        switch (affectType) {



        case 11:
            actNum = 1;
            actCnt = 0;
            break;




        case 12:
            switch (gimId) {
            case 2:
            case 4:
                break;










            case 3:
            case 5:
                ccEntryParamCopy(&ep, &entParam);








                sceVu0CopyVector(ep.pos, pos);
                sceVu0CopyVector(ep.dirc, dirc);









                ep.param[2] = 3;


                switch (gimId) {
                case 3:
                    ep.id = 2;
                    break;
                case 5:
                    ep.id = 4;
                    break;
                }

                ch = g_entCtrl->entryObject(&ep);

                SetTransparencyOf(ch, 1.0f);


                deleteCmnd(1);


                effRemoveTrap(pos, -1, -1);


                ccSeOn(0x68);


                return 1;
            }
            break;
        case 0:
            break;
        }
    }





    ccTransPosW2P(posP, pos);
    ccTransPosP2W(pos, posP);

    switch (actNum) {
    case 0:
        break;






    case 1:
        if (actCnt++ == 0) {




            switch (gimId) {
            case 3:
            case 5:
                invokeTrap();
                break;
            default:
                breakObject();
                break;
            }



            deleteCmnd(1);


            if (entParam.param[1] != -1) {

                g_entCtrl->deleteEventEntry(&entParam);
            }


            fadeFlag = 2;
            fadeCnt = 5;
        }

        if (actCnt > 5) {
            actNum = 2;
            actCnt = 0;
        }

        break;


    case 2:
        if (actCnt == 0) {

            return 1;
        }
        break;
    }


    sceVu0CopyVector(bodyHit.pos, pos);











    return 0;
}

unsigned char ccGimBox::virusMain()
{
    sceVu0FVECTOR effPos;



    if (affectFlag) {
        affectFlag = 0;
        switch (affectType) {

        case 11:
            actNum = 1;
            actCnt = 0;
            break;
        case 0:
            break;
        }
    }





    ccTransPosW2P(posP, pos);
    ccTransPosP2W(pos, posP);

    switch (actNum) {
    case 0:
        break;




    case 1:
        if (actCnt++ == 0) {

            deleteCmnd(1);


            if (entParam.param[1] != -1) {

                g_entCtrl->deleteEventEntry(&entParam);
            }
        }
        if (actCnt > 28) {
            actNum = 2;
            actCnt = 0;
        }
        break;


    case 2:
        if (actCnt++ == 0) {



            fadeFlag = 2;
            fadeCnt = 30;


            ccSeOn(0x4B);





            sceVu0CopyVector(effPos, pos);
            effPos[2] += 100.0f;
            effVirusCrystal(effPos);
        }


        if (actCnt > 30) {
            return 1;
        }
        break;
    }


    sceVu0CopyVector(bodyHit.pos, pos);











    return 0;
}

unsigned char ccGimBox::main()
{
    unsigned char ret;
    int layer;
    float rate;
    float limit;
    limit = 7000.0f;
    if (freezeFlag) {

        if (entParam.entRoot != -1 && entParam.entRoot != 0) {


            return 1;
        }

        return 0;
    }




    boxRadiate->main();
    ret = 0;
    switch (gimId) {
    case 0:
    case 1:
        if (PC_IsFixedTick()) {
            PcFixedDtScope fixed;
            ret = boxMain();
        }
        layer = 5;
        break;

    case 2:
    case 3:
    case 4:
    case 5:
    case 7:
    case 8:
    case 9:
    case 10:
    case 11:
    case 12:
    case 13:
    case 14:
        if (PC_IsFixedTick()) {
            PcFixedDtScope fixed;
            ret = objectMain();
        }
        layer = 5;
        break;
    case 6:
        if (PC_IsFixedTick()) {
            PcFixedDtScope fixed;
            ret = virusMain();
        }
        layer = 3;
        break;
    }


    anmFlag = anm->AnimateForward();






    if (dispSW) {

        dispSW = ccCheckCameraDeg(pos, 0x3000) != 0;
        if (dispSW) {






            rate = ccGetCameraTransparency(pos, 0.0f, 0.0f, 7000.0f, 600.0f);







            rate *= setTransparency;

            (ccDrawEnv::active)->SetShadowAlpha(rate);

            limit = base->height + 2.0f * base->height;
            ccDrawEnv::active->shadowLength = limit;

            anm->localtp = rate;

            worldman->SetActiveLayer(layer);
            anm->SetMatrix_PosRotZYX(pos, dirc);
            anm->Draw();
            worldman->SetActiveLayer(0);

            (ccDrawEnv::active)->ResetShadowAlpha(0x80);
        }
    }


    return ret;
}
