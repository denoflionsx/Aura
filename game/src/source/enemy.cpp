// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 1156 after 279
#pragma name_counter 1668 after 719
#pragma name_counter 1896 after 920
#include "source/calc.h"
#include "source/ccSaveData.h"
#include "source/camera.h"
#include "source/effect.h"
#include "source/enemy.h"
#include "source/enetable.h"
#include "source/entctrl.h"
#include "source/event.h"
#include "source/gamectrl.h"
#include "source/hit.h"
#include "source/mother.h"
#include "source/player.h"
#include "source/skillparam.h"
#include "source/spcchar.h"
#include "source/world_man.h"
#include "math.h"
#include "string.h"
#include "system/libccs2.h"
#include "system/libhit.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/system.h"
#include "source/common.h"
#include "source/effect2.h"
#include "source/skill.h"
#include "source/sndlib.h"

static ccEnemy* ccEnemyNoteChar;

void ccEnemyInfluence(ccChar* p)
{


    ccEnemy* ew = (ccEnemy*)p;
    ew->affectFlag = 1;




    if (ew->affectEnemy()) {


        ew->drainFlag = 1;
    }
}

void ccEnemyCheckNote(ccAnmNote* note)
{
    ccEnemy* ene;
    int ctg;
    sceVu0FVECTOR lpos;

    ene = ccEnemyNoteChar;

    ctg = ccEntryRaceTbl[ene->race].seCategory;

    switch (note->event) {
    case 0x8001:
    case 0x8004:
    case 3:
        break;






    case 0x8002:
        sceVu0CopyVector(lpos, ene->pos);
        if (checkCameraShakeRange(lpos)) {

            switch (note->param) {
            case 0:
                cameraShake(0, 2, 20, 2);
                break;
            case 1:
                cameraShake(1, 2, 20, 2);
                break;
            case 2:
                cameraShake(2, 2, 20, 2);
                break;
            }
        }

        break;


    case 0x8003:
        ene->startSkill();
        break;


    case 0x8005:
        ene->affectSkill();
        break;


    case 1:
        ccSeSetParamEnemy(note->param, ene, ctg);
        break;
    case 2:
        ccSeSetParamEnemy(note->param, ene, ctg);
        break;
    }


    ene->note(note);
}

ccEnemy::ccEnemy()
{


    targetFlag = actionFlag = drainFlag = moveFlag = madFlag = virusFlag = 0;






    optFlag0 = optFlag1 = 0;




    targetPtr = 0;
    targetDirc = targetDist = crisisRate = 0.0f;





    setTransparency = transparency = 0.0f;
    fadeFlag = 1;
    fadeCnt = 30;



    hitSpd = 1.0f;
    maxSpd = speed = radCnt = 0.0f;


    hitCnt = 0;





    atkNum = 0;
    atkCnt = 0;
    atkDellay = 0;
    drainCnt = 0;
    damageCnt = 0;



    yoffs = zoffs = 0.0f;



    frameNum = 0;
    anmFlag = 0;



    lifeRate = 1.0f;



    skillId = 0;
    skillParam = 0;
    skillTarget = 0;


    clearSkillList();
}

// Returns 1 when the enemy should be deleted
unsigned char ccEnemy::main()
{
    mycon = &condition;








    if (drainCnt) {
        if (PC_IsFixedTick()) {
            drainCnt--;
        }

        if (drainCnt) {



            mycon->hold = 1;
        }
        else {
            mycon->dead = 0;
        }
    }








    if (mycon->dead == 3) {

        g_entCtrl->entryEnemyObject(this);

        return 1;
    }







    if (freeze()) {





        clearConditionEnemy();


        if (cmndFlag == 1) {

            return 1;
        }


        if (mycon->dead == 2 || mycon->dead == 3) {

            return 1;
        }


        clearTarget();
        setAct(0);

        speed = 0.0f;



        anmNum = 6;
        anmNumOld = 0;


        return 0;
    }

    if (PC_IsFixedTick()) {
        PcFixedDtScope fixed;
        routineEnemy();
        checkEnemy();
        if (drainFlag) {
            saveData->AddEnemyKill(eneId);
            saveData->SetEnemyKillArea(eneId, game->server, worldman->A, worldman->B, worldman->C);
            clearConditionEnemy();
            deleteCmnd(1);
            entryDrainEnemy();
            return 1;
        }

        think();
        interruptThink();
        action();
        condition.hold = 0;
    }

    moveEnemy();



    animEnemy();
    // Type-3 large enemies draw themselves in exclusive(); action() clears dispSW for them on ticks only.
    if (dispSW && !pcDrawsInExclusive()) {
        dispEnemy();
    }




    exclusive();

    return 0;
}

typedef void (*ccNoteFunc)(ccAnmNote*);

inline ccNoteFunc& NoteFunc(ccAnm* a)
{
    return a->funcNoteProcess;
}

void ccEnemy::initEnemyCCS(ccEntry* ent)
{
    int bid;
    ccChunkName anmName;
    ccEnemyParamData* dt;





    anmTbl = ent->anm;



    clump = new ccClump((ccClumpChunk*)ccsc->GetChunkAdrsF("CMP_trall", 0));



    ccEntryChangeCLUT(ent, clump);


    anm = new ccAnm;

    anm->ApplyClump(clump, ccsc);


    anm->SetAnm((ccAnmChunk*)GetChunk(ccsc, ent->anm[6]), 0);



    NoteFunc(anm) = ccEnemyCheckNote;










    bid = ccCheckMiddleBoss(eneId);
    if (bid >= 0) {


        ccsc2 = ent->ccsc2;




        clump2 = new ccClump((ccClumpChunk*)ccsc2->GetChunkAdrsF("CMP_trall", 0));



        anm2 = new ccAnm;
        anm2->ApplyClump(clump2, ccsc2);






        ccGetNameBossAnm(anmTbl[6], anmName);
        anm2->SetAnm((ccAnmChunk*)ccsc2->GetChunkAdrsF(anmName, 0), 0);


        anm2->SetShadowSw(0);






        ccs2Flag = 1;






        fadeFlag = 0;
        setTransparency = transparency = 1.0f;





        dt = ccGetEnemyParam(eneId);

        if (dt->maxPP != -1) {

            virusFlag = 1;
        }
    }
    else {

        ccsc2 = 0;
        clump2 = 0;
        anm2 = 0;

        ccs2Flag = 0;
    }
}

void ccEnemy::initEnemy(ccEntry* ent)
{
    ccEntryParam* lep;
    sceVu0FVECTOR lpos;
    sceVu0FVECTOR lposP;


    lep = ent->ep;

    ccEntryParamCopy(&entParam, lep);






    eneId = lep->id;

    ccGetEnemyRace(eneId, &race, &raceId);
    enePart = lep->param[3];
    ccsc = ent->ccsc;



    sceVu0CopyVector(lpos, lep->pos);









    sceVu0CopyVector(pos, lpos);

    ccTransPosW2P(lposP, lpos);
    sceVu0CopyVector(posP, lposP);

    sceVu0CopyVector(bpos, lpos);


    sceVu0CopyVector(dirc, lep->dirc);

    sceVu0CopyVector(mdirc, lep->dirc);


    clearTarget();



    SetBaseParam(ccGetEnemyParam(eneId), &eParam);





    bParam = base;

    tParam = &enemyTbl[eneId].think;

    sParam = &enemyTbl[eneId].skill;












    atkDellay = (ccRand() & 0x3F) + 32;















    initEnemyCCS(ent);



    sceVu0CopyVector(bodyHit.pos, pos);
    bodyHit.radius = bParam->width;
    bodyHit.height = bParam->height / 2.0f;
    bodyHit.type = bParam->type;
    bodyHit.mask2 = 0x40000002;
    bodyHit.SetHitSW(1);



    affectFunc = ccEnemyInfluence;



    initSkillList();



    eneSmoke = ccCheckDustColor(this);




    eneRand = ccRand();
}

void ccEnemy::setAct(int act)
{
    short actNumOld;



    actNumOld = actNum;

    switch (act) {
    case 6:


        if (selectAttack()) {
            actNum = 6;
        }











        else if (targetDist > tParam->atkRangeB) {

            actNum = 3;
        }
        else {
            actNum = 0;
        }

        break;
    case 1:




        if (eventMng->puppetShow) {

            if (!atkDellay && selectAttack()) {
                actNum = 6;
            }
            else {
                actNum = 0;
            }
        }













        else if (raceId > 0 && !atkDellay && selectAttack()) {
            actNum = 6;
        }
        else {
            actNum = 1;
        }

        break;
    default:

        actNum = act;
        break;
    }

    if (actNum != actNumOld) {
        actCnt = 0;
    }
}

void ccEnemy::clearConditionEnemy()
{
    ClearCondition(&eParam);
    ClearConditionEffect();
}

#pragma dont_inline on
void ccEnemy::checkCrisisRate()
{
    if (0.0f != tParam->atkRangeA) {


        if (eventMng->puppetShow) {
            crisisRate = 0.0f;
        }
        else {





















            crisisRate = targetDist / tParam->atkRangeA;
            if (crisisRate > 1.0f) {
                crisisRate = 1.0f;
            }
            if (crisisRate < 0.0f) {
                crisisRate = 0.0f;
            }
            crisisRate = 1.0f - crisisRate;


            if (crisisRate < 0.1f) {
                crisisRate = 0.1f;
            }
            if (crisisRate > 1.0f) {
                crisisRate = 0.99f;
            }
        }
    }
}
#pragma dont_inline reset

inline unsigned char ccEnemy::checkSkillTarget(ccChar* t)
{
    if (ccCheckTarget(t) == 0) {
        return 0;
    }

    if (skillId != 180 && t->condition.dead) {
        return 0;
    }

    return 1;
}

// Updates base and target direction and distance
void ccEnemy::checkEnemy()
{
    sceVu0FVECTOR mp;
    sceVu0FVECTOR tp;
    ccChar* ltg;
    ccCharBaseParam* lbp;


    ccTransPosW2P(posP, pos);
    ccTransPosP2W(pos, posP);

    sceVu0CopyVector(mp, posP);




    ccTransPosW2P(tp, bpos);

    baseDirc = ccGetDirc(mp, tp);
    baseDist = ccGetDist(mp, tp) - bParam->width;











    if (targetFlag) {










        if (actNum == 6 && skillTarget && skillTarget != this) {
            ltg = skillTarget;
        }
        else {
            ltg = targetPtr;
        }


        if (checkSkillTarget(ltg) == 0) {
            clearTarget();
            return;
        }





        if (ltg == this) {



            if (!(actCnt & 4)) {
                switch (ccCheckObjectSize(this)) {
                case 4:
                    ccSetRadDisperse(&targetDirc, 1.5707964f);
                    break;
                case 3:
                    ccSetRadDisperse(&targetDirc, 0.7853982f);
                    break;
                case 1:
                    ccSetRadDisperse(&targetDirc, 0.31415927f);
                    break;
                }
            }
            targetDist = 0.0f;
            crisisRate = 0.5f;







            return;
        }
        sceVu0CopyVector(tp, ltg->posP);
        targetDirc = ccGetDirc(mp, tp);
        targetDist = ccGetDist(mp, tp);

        lbp = ltg->base;
        targetDist -= bParam->width + lbp->width;



        checkCrisisRate();
    }
}

void ccEnemy::routineEnemy()
{
    float lhp;
    float lmh;


    CalcReal(0);



    lhp = GetHP();
    lmh = GetMaxHP();
    lifeRate = lhp / lmh;



    maxSpd = mycon->speedValue * (tParam->maxSpd * hitSpd);



    if (atkDellay > 0) {
        atkDellay--;
    }


    if (eventMng->puppetShow) {
        if (atkDellay > 0) {
            atkDellay--;
        }
    }




    if (actNum != 7 && damageCnt > 0) {
        damageCnt--;
    }
}

// Returns 1 for affect 13 (drain)
unsigned char ccEnemy::affectEnemy()
{
    signed short nhp;
    signed short mhp;
    signed short nsp;
    signed short msp;
    signed short afp;
    sceVu0FVECTOR dpos;
    ccChar* afc;
    signed short lsid;
    int lexd;
    ccEnemyParamData* lep;
    ccBattleAbility* tbt;
    ccBattleAbility* tbtElm;
    nhp = HP;
    mhp = MaxHPOf(this);
    nsp = SP;
    msp = this->GetMaxSP();
    afp = Param0Of(this);


    switch (affectType) {
    case 13:


        return 1;
    case 7:
    case 9:




        nhp += afp;
        if (nhp > mhp) {
            nhp = mhp;
        }

        sceVu0CopyVector(dpos, pos);
        ccEntryFlyFontNew(20, afp, dpos, this, 1.0f, 1.0f);
        break;
    case 1:
    case 3:






        sceVu0CopyVector(dpos, pos);
        ccEntryFlyFontNew(2, afp, dpos, this, 1.0f, 1.0f);


        ccHitMarkDisp(this, GetAffectPerson());







        if (afp >= 0) {





            afc = GetAffectPerson();
            if (afc->base->type & 4) {
                if (!((ccSpcChar*)afc)->partyFlag) {


                    afp = 0;
                }
            }






            if (virusFlag) {




                afp = (short)((int)afp / 10);

                nhp -= afp;

                if (nhp < mhp / 2) {
                    nhp = mhp / 2;
                }
            }
            else {
                nhp -= afp;
                if (nhp < 0) {
                    nhp = 0;
                }
            }
        }









        selectTarget();

        break;
    case 10:


        nsp += afp;
        if (nsp > msp) {
            nsp = msp;
        }

        sceVu0CopyVector(dpos, pos);
        ccEntryFlyFontNew(5, afp, dpos, this, 1.0f, 1.0f);
        break;
    case 4:


        nsp -= afp;
        if (nsp < 0) {
            nsp = 0;
        }

        sceVu0CopyVector(dpos, pos);
        ccEntryFlyFontNew(3, afp, dpos, this, 1.0f, 1.0f);
        break;
    case 20:



        if (mycon->dead == 2) {

            nhp = mhp;
            nsp = 0;
        }
        break;
    case 0:
    default:
        break;
    }



    HP = nhp;
    SP = nsp;













    switch (affectType) {
    case 1:



        lep = ccGetEnemyParam(eneId);

        tbt = &eParam.real.battleAbility;

        tbtElm = &lep->elm.battleAbility;

        lexd = lep->Exdefense;




        lsid = affectParam[1];

        switch (ccSkillCheckType(lsid)) {
        case 0:
        default:






            if ((lexd & 1) && tbt->pDef >= tbtElm->pDef) {

                effResistantShield(this, 0, -1);
            }
            break;
        case 1:




            if ((lexd & 2) && tbt->mDef >= tbtElm->mDef) {

                effResistantShield(this, 1, -1);
            }
            break;
        }
        break;
    }


    return 0;
}

// On collision, retries narrower and turned, then steers away
void ccEnemy::moveEnemy()
{
    int correctRate;
    float overSpeed;
    float ff;
    float ss;
    float mm;
    sceVu0FVECTOR mvec;
    sceVu0FVECTOR lpos;
    sceVu0FVECTOR lposP;
    int result;
    int retry;
    correctRate = 128;













    overSpeed = speed / 30.0f;
    if (overSpeed > 1.0f) {


        bodyHit.radius *= 0.6f + overSpeed;
        if (bodyHit.radius > 600.0f) {
            bodyHit.radius = 600.0f;
        }

        correctRate = 32;
    }

    ss = speed * PC_DtScale();
    ff = mdirc[2];


    for (retry = 0; retry < 6; retry++) {







        ZERO_VECTOR(mvec);
        mvec[0] = ss * sinf(ff);
        mvec[1] = -(ss * cosf(ff));




        ccTransPosW2P(lposP, pos);
        sceVu0AddVector(lposP, lposP, mvec);
        lposP[3] = 1.0f;
        ccTransPosP2W(lpos, lposP);







        lpos[2] -= zoffs;

        lpos[2] = lposP[2] = zoffs + ccLandHitCheck(lpos, 0x20000002);




        sceVu0CopyVector(bodyHit.pos, lpos);
        result = bodyHit.CollisionDetection();

        if (!result) {
            break;
        }


        sceVu0AddVector(lpos, mvec, bodyHit.offset);
        sceVu0AddVector(lpos, lpos, pos);
        lpos[3] = 1.0f;

        mm = ccGetDirc(pos, lpos);
        {
            PcFixedDtScope fixed;
            ccSetDirc(&ff, mm, correctRate);
        }
        ss *= 1.0f - 0.0005f * bParam->width;









        if (retry == 4 && bodyHit.radius > 200.0f) {



            bodyHit.radius = 200.0f;
            {
                PcFixedDtScope fixed;
                ccSetDirc(&ff, mdirc[2], correctRate >> 1);
            }
            ss *= 2.0f;

            correctRate >>= 2;
        }
        else {

            bodyHit.radius *= 0.9f;
        }







        if (bParam->height >= 300.0f) {

            bodyHit.height *= 0.9f;
        }
    }

    {
        sceVu0FVECTOR hp1;
        sceVu0FVECTOR ap;
        sceVu0FVECTOR bp;
        float lf;





        sceVu0CopyVector(hp1, lpos);

        ccTransPosW2P(lposP, pos);
        ccTransPosP2W(lpos, lposP);

        sceVu0CopyVector(ap, lpos);
        sceVu0CopyVector(bp, hp1);


        lf = bParam->height / 2.0f;
        ap[2] += lf;
        bp[2] += lf;



        lf = ccHitCheckLM2(ap, bp, 0x40000002);



        if (-1.0f != lf) {
























            *(u_long128*)mvec = 0;
        }
        else {
            sceVu0SubVector(mvec, hp1, lpos);
        }
    }
    sceVu0AddVector(lpos, lpos, mvec);
    sceVu0AddVector(lposP, lposP, mvec);
    {
        float lcc;
        float lcd;
        float lcs;
        int cRateA;
        int cRateB;
        int i;
        if (retry) {


















            if (result > 1) {






                ccSetDist(&speed, 0.0f, 0.1f);














                sceVu0ScaleVector(mvec, mvec, 0.5f);
                sceVu0SubVector(lpos, lpos, mvec);
                sceVu0SubVector(lposP, lposP, mvec);
            }




















            lcc = ccGetDircChgF(ff, mm, correctRate);

            lcd = 0.1308997f * retry;
            if (lcc < 0.0f) {
                lcd *= -1.0f;
            }






            lcs = speed / maxSpd;

            if (lcs > 1.0f) {
                lcs = 1.0f;
            }
            lcd *= lcs;










            lcs = 1.0f + 0.05f * hitCnt;


            lcd *= lcs;
            cRateB = correctRate;




            switch (ccCheckObjectSize(this)) {
            case 4:
                cRateA = cRateB >> 2;

                break;
            case 3:
                cRateA = cRateB >> 1;
                cRateB <<= 1;
                break;
            case 1:
            default:



                cRateA = cRateB << 2;
                cRateB <<= 4;
                break;
            }




            lcd = ccPiLimit(mdirc[2] + lcd);




            if (speed) {









                ccSetDirc(&mdirc[2], ff, cRateA);

                ccSetDirc(&mdirc[2], lcd, cRateB);
            }
        }
































        if (!retry) {
            hitCnt = 0;
            if (PC_IsFixedTick()) {
                optFlag1 = ccRand() & 1;
            }
        }
        else if (PC_IsFixedTick()) {
            hitCnt++;
        }










        if (retry) {
            for (i = 0; i < retry; i++) {
#pragma stale_hascall(0, 0, 0, 1)
                ccSetDist(&hitSpd, 0.8f, 0.06f);
            }
        }
        else {
            ccSetDist(&hitSpd, 1.0f, 0.06f);
        }
    }












    bodyHit.radius = bParam->width;
    bodyHit.height = bParam->height / 2.0f;


    sceVu0CopyVector(pos, lpos);
    sceVu0CopyVector(posP, lposP);
    sceVu0CopyVector(bodyHit.pos, pos);
}

// Animation speed in 1/256 frame units
void ccEnemy::animEnemy()
{
    ccChunkName anmName1;
    ccChunkName anmName2;
    float lspf;
    unsigned short lspd;
    float lcr;
    signed short lact;
    if (anmNumOld != anmNum) {
        strcpy((char*)anmName1, anmTbl[anmNum]);

        anm->SetAnm((ccAnmChunk*)ccsc->GetChunkAdrsF(anmName1, 0), 0);




        if (ccs2Flag) {

            ccGetNameBossAnm(anmName1, anmName2);
            anm2->SetAnm((ccAnmChunk*)ccsc2->GetChunkAdrsF(anmName2, 0), 0);
        }
    }











    lspd = 256;



    if (1.0f != (lcr = tParam->anmSpd)) {
        switch (moveFlag) {
        case 0:
        default:




            if (!mycon->dead && actNum != 6) {









                lspf = 256.0f * (1.0f + crisisRate);
                lspd = lspf;
            }
            break;
        case 1:







            lspf = lcr * (256.0f * (speed / maxSpd));
            lspd = lspf;
            break;
        case 2:













            lact = actNum;
            actNum = 0;

            selectTarget(0);


            lcr = targetDist / 400.0f;
            if (lcr > 1.0f) {
                lcr = 1.0f;
            }
            if (lcr < 0.0f) {
                lcr = 0.0f;
            }
            lcr = 1.0f - lcr;



            lspf = 256.0f + 512.0f * lcr;
            lspd = lspf;


            actNum = lact;

            selectTarget();
            break;
        }
    }



    if (lspd < 64) {
        lspd = 64;
    }


    anm->frameSpd = lspd;
    if (ccs2Flag) {
        anm2->frameSpd = lspd;
    }























































    frameNum = anm->frameNow;
    anmFlag = anm->AnimateForward();

    noteEnemy();
    anmNumOld = anmNum;
    if (ccs2Flag) {
        anm2->AnimateForward();
    }
}

void ccEnemy::noteEnemy()
{

    ccEnemyNoteChar = this;

    anm->NoteProcess();
}

void ccEnemy::dispEnemy()
{
    class S {
    public:
        sceVu0FMATRIX m1;
        sceVu0FVECTOR v1;
        sceVu0FVECTOR r1;
        sceVu0FVECTOR p1;
    };
    sceVu0FVECTOR lofs;
    sceVu0FMATRIX lmat;
    S* s;
    float ltrans;





    sceVu0UnitMatrix(lmat);
    sceVu0RotMatrixZ(lmat, lmat, DEG2RAD(-0x4000));
    ClearVector(lofs);
    lofs[0] = yoffs;
    sceVu0ApplyMatrix(lofs, lmat, lofs);











    s = (S*)ccSpadAlloc(sizeof(S));

    sceVu0UnitMatrix(s->m1);

    sceVu0RotMatrix(s->m1, s->m1, dirc);

    sceVu0CopyVector(s->v1, lofs);
    sceVu0ApplyMatrix(s->v1, s->m1, s->v1);

    sceVu0CopyVector(s->p1, pos);
    sceVu0AddVector(s->p1, s->v1, s->p1);
    s->p1[3] = 1.0f;








    sceVu0TransMatrix(anm->matrix, s->m1, s->p1);
    anm->matCalcSW = 1;

    if (ccs2Flag) {
        sceVu0TransMatrix(anm2->matrix, s->m1, s->p1);
        anm2->matCalcSW = 1;
    }
    ccSys->spadAdrs = (upointer)s;












    if (ccs2Flag) {
#pragma stale_hascall(0, 1)
        ltrans = ccGetCameraTransparency(pos, bParam->width, bParam->height, 7000.0f, 600.0f);








        ltrans *= setTransparency;
        anm2->localtp = ltrans;
    }








    if (ccs2Flag) {


        worldman->SetActiveLayer(5);
        anm2->Draw();
        worldman->SetActiveLayer(0);
    }


    Draw();
}

void ccEnemy::defaultThink()
{






    if (0.0f != tParam->atkRangeA && (actCnt & 3) == 1 && actNum != 6) {












        selectTarget(0);
        if (targetDist > tParam->atkRangeA) {

            selectTarget();
        }
    }





    switch (actNum) {
    case 0:


        actCnt++;











        if (mycon->paralysis || mycon->sleep || (mycon->hold && eventMng->puppetShow)) {
            break;
        }





        if (mycon->hold) {

            if (damageCnt && !atkDellay && targetFlag && targetDist < tParam->atkRangeC && raceId) {










                setAct(6);
            }










            break;
        }

        if (targetFlag) {

            if (targetDist > tParam->atkRangeC) {




                if (actCnt > 30) {
                    setAct(3);
                }
            }
            else if (tParam->atkRangeA && targetDist < tParam->atkRangeA) {

                setAct(1);
            }

            else if (!atkDellay) {

                setAct(6);
            }
        }

        else if (selectTarget()) {
            setAct(3);
        }




        else if ((actCnt & 0x3F) == 0x3F) {



            if (ccRand() & 1) {
                setAct(2);
            }
        }




        break;
    case 1:


        actCnt++;


        if (targetFlag) {








            if (targetDist > tParam->atkRangeB && actCnt > 16) {





                if (!raceId) {

                    setAct(6);
                }





                else if (!atkDellay || lifeRate < 0.5f || (ccRand() & 1)) {







                    setAct(6);
                }
                else {
                    atkDellay >>= 1;
                    setAct(5);
                }
            }
































            if (actCnt > 240 || (actCnt > 90 && hitCnt > 90)) {








                setAct(6);

                if (actNum == 6) {

                    hitCnt = 0;
                }
            }


















            if (!atkDellay && raceId && actCnt > 16) {
                if (!mycon->hold) {









                    if (selectAttack()) {
                        setAct(6);
                    }
                }

                else if (damageCnt) {
                    setAct(6);
                }
            }
        }
        else {
            setAct(5);
        }
        break;
    case 2:












        actCnt++;



        if (!(actCnt & 0xFF)) {
            if (ccRand() & 3) {
                setAct(5);
            }
        }


        if (selectTarget()) {

            setAct(3);
        }
        break;
    case 3:


        actCnt++;


        if (targetFlag) {

            if (targetDist < tParam->atkRangeB) {

                setAct(5);
            }
        }
        else {
            setAct(5);
        }















        if (actCnt > 240) {
            if (!(ccRand() & 7)) {

                setAct(5);
            }
        }

        break;
    case 4:


        actCnt++;

        if (baseDist > tParam->territory) {


            if (actCnt > 240) {











                if (!(actCnt & 0x1F)) {
                    if (ccRand() & 1) {

                        setAct(5);
                    }
                }
            }
        }
        else {
            setAct(5);
        }
        break;
    case 5:


        actCnt++;


        if (speed < 1.0f) {
            speed = 0.0f;
            setAct(0);
        }
        break;
    case 6:




        if (!actCnt) {
            actionFlag = 0;
        }
        actCnt++;





        if (atkNum == 4 || atkNum == 5) {


            if (ccSkillRangeCheck(skillParam, targetDist)) {

                targetPtr->EntryAffect(this, 5, 0, 0, 0);
            }
        }









        if (actionFlag || actCnt > 240) {
            setAct(0);
            actionFlag = 0;


            setInterval();
        }














        break;
    case 7:



        if (!actCnt) {
            actionFlag = 0;
        }
        actCnt++;



        damageCnt++;



        if (actionFlag) {






            if (mycon->paralysis || mycon->sleep || (mycon->hold && eventMng->puppetShow)) {



                setAct(0);
            }











            else if (0.0f != tParam->atkRangeA) {
                if (!raceId || lifeRate < 0.5f || !(ccRand() & 3)) {















                    selectTarget(ccRand() % 3);



                    setAct(1);
                }
                else {
                    setAct(0);
                }
            }

            else if (!atkDellay && selectTarget()) {
                setAct(6);
            }
            else {
                setAct(0);
            }











            actionFlag = 0;
        }
        else if (actCnt > 240) {

            setAct(0);
        }
        break;
    case 8:
    case 9:



        actCnt++;
        break;
    }
}

// Overrides the action for range, conditions, damage, death
void ccEnemy::interruptThink()
{























    if (targetFlag && actNum != 6 && targetDist > tParam->viewRange) {



        clearTarget();

        speed = 0.0f;
        setAct(0);
    }


    if (baseDist > tParam->area) {
        switch (actNum) {
        case 0:
            clearTarget();
            setAct(4);
            break;
        case 1:
        case 2:
        case 3:
            clearTarget();
            setAct(4);
            break;
        }
    }
























    if (!madFlag) {

        if (mycon->charm || mycon->confusion) {
            madFlag = 1;
        }
    }

    else if (!mycon->charm && !mycon->confusion) {
        madFlag = 0;

        selectTarget();
    }


    if (madFlag) {

        selectTarget();


        if (targetPtr == this) {

            if (atkDellay > 0) {
                atkDellay--;
            }



            if (actNum == 1 || actNum == 3) {



                if (!atkDellay) {

                    setAct(6);
                }
            }
        }
    }































    if (mycon->hold || mycon->paralysis || mycon->sleep) {


        speed = 0.0f;
    }



    if (mycon->paralysis || mycon->sleep || (mycon->hold && eventMng->puppetShow)) {




        if (actNum != 6 && actNum != 7 && actNum != 8 && actNum != 9) {






            clearTarget();

            setAct(0);
        }
    }






















    if (affectFlag) {

        switch (affectType) {



        case 1:
            if (HP > 0) {



                if (base->level > 30) {
                    if (!damageCnt && affectParam[0] > 0 && actNum != 6 && actNum != 7) {





                        setAct(7);
                    }
                }

                else if (affectParam[0] > 0 && actNum != 6 && actNum != 7) {




                    setAct(7);
                }
            }
            else {
                setAct(8);
            }
            break;



        case 3:
            if (HP <= 0) {
                setAct(8);
            }
            break;
        case 7:
        case 9:
        case 4:
        case 10:
            break;



























        case 20:
            if (mycon->dead == 2) {

                mycon->dead = 0;

                setAct(0);
            }
            break;
        case 0:
            break;
        }


        affectFlag = 0;
    }










    if (HP <= 0 && actNum < 8) {
        setAct(8);
    }






    switch (actNum) {



    case 8:
        if (!actCnt) {

            mycon->dead = 2;


            clearConditionEnemy();
        }









        if (actCnt > 90) {
            setAct(9);



            clearConditionEnemy();



            deleteCmnd(1);






            ccExpDistributor(base->level);


            fadeFlag = 2;
            fadeCnt = 30;



            saveData->AddEnemyKill(eneId);

            saveData->SetEnemyKillArea(eneId, game->server, worldman->A, worldman->B, worldman->C);
        }











        break;







    case 9:
        if (actCnt > 30) {

            mycon->dead = 3;
        }
        break;
    }
}

void ccEnemy::entryDrainEnemy()
{
    ccChar* ch;
    ccEntry* ent;
    ccEntryParam ep;
    int lid;
    ccCondition* lc;
    short dc;
    lid = ccGetDrainId(eneId);






    // Unused
    ent = &enemyTbl[lid].entry;
    ccEntryParamCopy(&ep, &entParam);






    sceVu0CopyVector(ep.pos, pos);
    sceVu0CopyVector(ep.dirc, dirc);







    ep.type = 0;
    ep.id = lid;




    ch = g_entCtrl->entryObject(&ep, 1);



    SetTransparencyOf(ch, 1.0f);

    fadeFlag = 0;
    lc = &ch->condition;










    lc->dead = 1;








    dc = ccCheckDrainEnemy(lid) ? 60 : 30;

    ((ccEnemy*)ch)->drainCnt = dc;





    effAfterDrain(ch, -1);
}

void ccEnemy::startSkill()
{
































    if (atkNum != 0 && atkNum != 1) {

        effSkillStart(this, skillParam, 0, 0);

        switch (atkNum) {

        case 2:
        case 3:
            ccSkillRequest(this, skillTarget, skillId);
            break;



        case 4:
        case 5:
            ccSkillCostConsume(this, skillParam);
            break;
        }
    }
}

void ccEnemy::affectSkill()
{


    if (checkSkillTarget(skillTarget) != 0) {




        if (ccSkillRangeCheck(skillParam, targetDist)) {

            ccSkillDamage(this, (ccChar*)skillTarget, skillParam, 0);
        }
    }
}

void ccEnemy::clearSkillList()
{
    ccEnemySkill* lst;
    int i;

    for (i = 0; i < 6; i++) {
        lst = &skillList[i];
        lst->atkFlag = 0;
        lst->intFlag = 0;
        lst->rangeFlag = 0;
        lst->costFlag = 0;

        lst->atkId = -1;
        lst->skiId = -1;

        lst->percentage = 0.0f;

        lst->skiParam = 0;
        lst->skiTarget = 0;
    }

    skillNum = 0;
}

void ccEnemy::initSkillList()
{
    int num;
    char* lanm;
    int aflag;
    int sflag;
    ccEnemySkill* lst;
    int sid;
    ccSkillParam* spp;

    skillNum = 0;

    for (num = 0; num < 6; num++) {



        lanm = anmTbl[num];
        if (*lanm) {
            aflag = 1;
        }
        else {
            aflag = 0;
        }




        switch (num) {
        case 0:
        case 1:
        case 4:
        case 5:

            sid = -1;




            switch (num) {
            case 0:
                spp = &sParam->atc0;
                break;
            case 1:
                spp = &sParam->atc1;
                break;
            case 4:
                spp = &sParam->ski0;
                break;
            case 5:
                spp = &sParam->ski1;
                break;
            }


            if (spp->type == -1) {
                sflag = 0;
            }
            else {
                sflag = 1;
            }
            break;


        case 2:







            sid = sParam->mag0;
            spp = ccGetSkillParam(sid);

            if (!sid) {
                sflag = 0;
            }
            else {
                sflag = 1;
            }
            break;
        case 3:







            sid = sParam->mag1;
            spp = ccGetSkillParam(sid);

            if (!sid) {
                sflag = 0;
            }
            else {
                sflag = 1;
            }
            break;
        }




        if (aflag && sflag) {
            lst = &skillList[skillNum];
            lst->atkId = num;

            lst->skiId = sid;
            lst->skiParam = spp;
            skillNum++;
        }
    }


    setSkillRate();
}

void ccEnemy::setSkillRate()
{
    ccEnemySkill* lst;
    float lrate[6];
    float ltotal;
    int i;









    ltotal = 0.0f;
    for (i = 0; i < skillNum; i++) {

        lrate[i] = 1.0f / skillNum;

        lst = &skillList[i];


        switch (lst->skiId) {


        case 0x9C:
        case 0x9D:
        case 0x9E:
        case 0x9F:
        case 0xA0:
        case 0xA1:
        case 0xA2:


            lrate[i] *= 1.3f;
            break;





        case 0xAF:
        case 0xB0:
        case 0xB1:
            lrate[i] *= 1.5f;
            break;


        case 0x96:
        case 0x97:
        case 0x98:
        case 0x99:
        case 0x9A:
        case 0x9B:
        case 0xB4:
            lrate[i] *= 0.0f;
            break;
        }
        ltotal += lrate[i];
    }

    for (i = 0; i < skillNum; i++) {
        lst = &skillList[i];
        lst->percentage = lrate[i] / ltotal;
    }
}

// Returns the usable entry count
int ccEnemy::checkSkillList()
{
    ccEnemySkill* lst;
    int sid;
    ccSkillParam* spp;
    ccChar* ltg;
    int i;
    int lsnum;


    lsnum = 0;

    for (i = 0; i < skillNum; i++) {


        lst = &skillList[i];
        switch (lst->atkId) {
        case 0:


            sid = -1;



            spp = lst->skiParam;



            break;
        case 1:
            sid = -1;

            spp = lst->skiParam;



            break;
        case 2:



















            sid = lst->skiId;



            spp = ccGetSkillParam(sid);
            break;
        case 3:

















            sid = lst->skiId;



            spp = ccGetSkillParam(sid);
            break;


        case 4:
            sid = -1;

            spp = lst->skiParam;



            break;
        case 5:
            sid = -1;

            spp = lst->skiParam;
            break;
        }





        if (sid == 180) {

            lst->intFlag = 1;

            ltg = ccSearchNearPerson(this, 0x60, 2, spp->triggerRange);






            if (ltg) {
                lst->rangeFlag = 1;
            }
            else {
                lst->rangeFlag = 0;
            }
        }
        else if (spp->type & 0x40000) {

            lst->intFlag = 1;

            ltg = selectSkillTarget(sid, spp);
            if (ltg) {
                lst->rangeFlag = 1;
            }
            else {
                lst->rangeFlag = 0;
            }
        }
        else if (spp->type & 0x20000) {

            lst->intFlag = 0;

            ltg = selectSkillTarget(sid, spp);
            if (ltg) {
                lst->rangeFlag = 1;
            }
            else {
                lst->rangeFlag = 0;
            }
        }
        else if (spp->type & 0x10000) {

            lst->intFlag = 0;

            ltg = selectSkillTarget(sid, spp);
            if (ltg) {
                lst->rangeFlag = 1;
            }
            else {
                lst->rangeFlag = 0;
            }
        }
        else {
            lst->intFlag = 0;


            ltg = targetPtr;
            if (ccSkillRangeCheck(spp, targetDist)) {

                lst->rangeFlag = 1;
            }
            else {
                lst->rangeFlag = 0;
            }
        }




        if (ccSkillCostCheck(this, spp)) {

            lst->costFlag = 1;
        }
        else {
            lst->costFlag = 0;
        }


        if (lst->rangeFlag && lst->costFlag) {

            lst->atkFlag = 1;
            lst->skiId = sid;
            lst->skiParam = spp;
            lst->skiTarget = ltg;

            lsnum++;
        }
        else {
            lst->atkFlag = 0;
        }
    }

    return lsnum;
}

unsigned char ccEnemy::checkSkillRange(ccChar* ch, float range)
{
    class S0 {
    public:
        float dist;
        sceVu0FVECTOR pos0;
        sceVu0FVECTOR pos1;
    };
    S0* s0;
    unsigned char ret;

    ret = 0;

    s0 = (S0*)ccSpadAlloc(sizeof(S0));


    sceVu0CopyVector(s0->pos0, posP);


    if (!ch->condition.dead) {



        if (ch == this) {
            ret = 1;
        }
        else {

            sceVu0CopyVector(s0->pos1, ch->posP);
            sceVu0SubVector(s0->pos1, s0->pos1, s0->pos0);
            s0->pos1[2] = 0.0f;
            s0->pos1[3] = 1.0f;
            s0->dist = sqrtf(sceVu0InnerProduct(s0->pos1, s0->pos1));
            if (s0->dist < range) {
                ret = 1;
            }
        }
    }
    ccSys->spadAdrs = (upointer)s0;
    return ret;
}

// Weakest enemy under half life, first eligible, or least tolerant PC
ccChar* ccEnemy::selectSkillTarget(int sid, ccSkillParam* spp)
{
    ccChar* cmnd;
    ccChar* ret;
    float per;
    float perMin;
    ret = 0;


    perMin = -1.0f;


    if (sid == -1) {
        return 0;
    }

    ccTolerance* tot;

    if (spp->type & 0x40000) {

        cmnd = cmndEneRoot;
        while (cmnd) {
            if (checkSkillRange(cmnd, spp->triggerRange)) {


                per = ((ccEnemy*)cmnd)->lifeRate;







                if (per < 0.5f) {

                    if (perMin > per || perMin == -1.0f) {
                        ret = cmnd;
                        perMin = per;
                    }
                }
            }
            cmnd = cmnd->GetCmndLink();
        }
    }
    else if (spp->type & 0x10000) {

        cmnd = cmndEneRoot;
        while (cmnd) {

            if (checkSkillRange(cmnd, spp->triggerRange)) {


                if (!ccCheckTargetConditionBySkill(cmnd, sid)) {


                    return cmnd;
                }
            }
            cmnd = cmnd->GetCmndLink();
        }
    }
    else if (spp->type & 0x20000) {

        cmnd = cmndPcRoot;
        while (cmnd) {
            if (checkSkillRange(cmnd, spp->triggerRange)) {


                if (!ccCheckTargetConditionBySkill(cmnd, sid)) {














                    if (ccCheckConditionSkillSuccess(cmnd, sid)) {








                        if (((ccEntryObj*)cmnd)->ccs2Flag) {


                            per = 2000.0f;
                        }
                        else {
                            tot = &((ccSpcParam*)cmnd->personality)->real.tolerance;


                            per = tot->body + tot->spirit;
                        }


                        if (perMin > per || perMin == -1.0f) {
                            ret = cmnd;
                            perMin = per;
                        }
                    }
                }
            }










            cmnd = cmnd->GetCmndLink();
        }
    }

































    return ret;
}

// Charm/confusion force the basic attack; interrupts first
unsigned char ccEnemy::selectAttack()
{
    ccEnemySkill* lst;
    int i;
    int lsnum;
    float lper;
    float lsp[6];
    float lpt;
    int lsi;
    if (mycon->paralysis || mycon->sleep) {
        return 0;
    }




    lsnum = checkSkillList();





    if (mycon->charm || mycon->confusion) {
        lst = &skillList[0];

        if (lst->atkFlag) {

            skillId = -1;
            skillParam = lst->skiParam;

            skillTarget = targetPtr;
            atkNum = anmNum = lst->atkId;
        }
        else {
            return 0;
        }
        return 1;
    }



    if (!lsnum) {
        return 0;
    }




    for (i = 0; i < skillNum; i++) {
        lst = &skillList[i];


        if (lst->intFlag && lst->atkFlag) {
            skillId = lst->skiId;
            skillParam = lst->skiParam;
            skillTarget = lst->skiTarget;

            atkNum = anmNum = lst->atkId;
            return 1;
        }
    }













    lpt = 0.0f;
    for (i = 0; i < skillNum; i++) {
        lst = &skillList[i];
        if (lst->atkFlag) {
            lpt += lst->percentage;
        }
    }


    for (i = 0; i < skillNum; i++) {
        lst = &skillList[i];
        if (lst->atkFlag) {

            lsp[i] = lst->percentage / lpt;
        }
        else {
            lsp[i] = 0.0f;
        }
    }









    lper = 0.5f + ccRandF(0.5f);

    lpt = 0.0f;
    for (lsi = 0; lsi < skillNum; lsi++) {
        if (lsp[lsi]) {
            lpt += lsp[lsi];
            if (lper < lpt) {
                i = lsi;

                goto found;
            }
        }
    }

    return 0;
found:

    lst = &skillList[i];

    if (lst->atkFlag) {

        skillId = lst->skiId;
        skillParam = lst->skiParam;
        skillTarget = lst->skiTarget;

        atkNum = anmNum = lst->atkId;
        return 1;
    }


    return 0;
}

void ccEnemy::setInterval()
{












    atkDellay = tParam->attackDelay + ccCheckActiveEnemy() * 8;
}

void ccEnemy::clearTarget()
{
    targetFlag = 0;

    targetDirc = mdirc[2] = dirc[2];
}

inline ccChar* NextPc(ccChar* c)
{
    return c->cmndLink;
}

// lttype 0: nearest in view; 1: lowest HP; 2: lowest level
unsigned char ccEnemy::selectTarget(int lttype)
{
    class S1 {
    public:
        float dist;
        signed short hp;
        signed short level;
        signed short patk;
        signed short pdef;
        signed short matk;
        signed short mdef;
    };
    class S0 {
    public:
        sceVu0FVECTOR tp;
        sceVu0FVECTOR ep;
        sceVu0FVECTOR mp;
        S1 s1[6];
    };
    S0* s0;
    S1* sw;
    ccChar* tt;
    ccBattleAbility* tba;
    ccCondition* tcon;
    int index;
    int pcnum;
    int min_index;
    int alivenum;
    float fmin;
    float fart;
    signed short min;
    signed short art;
    fart = 0.0f; // UNUSED: for DWARF
    tt = cmndPcRoot;
    pcnum = 0;

    alivenum = 0;

    while (tt) {
        tcon = &tt->condition;



        if (!tcon->dead) {
            alivenum++;
        }

        pcnum++;
        tt = NextPc(tt);
    }

    if (pcnum > 6) {
        pcnum = 6;
    }














    if ((!alivenum || !pcnum) && !actNum) {





        clearTarget();




        clearConditionEnemy();




        if (!pgRideFlag) {



            actCnt = 1;
        }

        return 0;
    }



























    if (mycon->charm) {
        tt = ccSearchNearPerson(this, 0x60, 0, tParam->viewRange);





        if (tt) {
            targetFlag = 1;
            targetPtr = tt;
            return 1;
        }
    }


    if (mycon->confusion) {
        tt = ccSearchNearPerson(this, 0x63, 0, tParam->viewRange);





        if (tt) {
            targetFlag = 1;
            targetPtr = tt;
            return 1;
        }
    }








    s0 = (S0*)ccSpadAlloc(sizeof(S0));



    sceVu0CopyVector(s0->mp, pos);



    tt = cmndPcRoot;
    for (index = 0; index < pcnum; index++) {
        sw = &s0->s1[index];

        sceVu0CopyVector(s0->ep, tt->pos);
        sw->dist = ccGetDist(s0->mp, s0->ep);
        sw->hp = tt->HP;


        if (!tt->condition.dead && sw->dist < tParam->viewRange) {






            if (((ccEntryObj*)tt)->ccs2Flag && pcnum != 1) {




                sw->dist = 0.0f;
            }


            sw->level = tt->base->level;


            tba = &((ccSpcParam*)tt->personality)->real.battleAbility;

            sw->patk = tba->pAtk;
            sw->pdef = tba->pDef;
            sw->matk = tba->mAtk;
            sw->mdef = tba->mDef;
        }
        else {
            sw->dist = 0.0f;
        }

        tt = tt->cmndLink;
    }




    if (!lttype) {





























        fmin = tParam->viewRange;
        min_index = -1;
        for (index = 0; index < pcnum; index++) {
            sw = &s0->s1[index];
            if ((fart = sw->dist)) {


                if (fart < fmin) {
                    fmin = fart;
                    min_index = index;
                }
            }
        }
    }
    else {







        min = 0x7FFF;
        min_index = -1;


        for (index = 0; index < pcnum; index++) {
            sw = &s0->s1[index];

            if (sw->dist) {
                switch (lttype) {
                case 0:
                    break;
                case 1:
                    art = sw->hp;
                    break;
                case 2:
                    art = sw->level;
                    break;
                }















                if (art < min) {
                    min = art;
                    min_index = index;
                }
            }
        }
    }


    if (min_index < 0) {






        tt = ccSearchNearPerson(this, 3, 0, tParam->viewRange);





        if (tt) {
            targetFlag = 1;
            targetPtr = tt;
        }
    }
    else {
        targetFlag = 1;
        tt = cmndPcRoot;

        for (index = 0; index < min_index; index++) {

            tt = tt->cmndLink;
        }

        targetPtr = tt;
    }






    ccSys->spadAdrs = (upointer)s0;




    if (targetFlag) {

        checkEnemy();
        return 1;
    }
    return 0;
}

unsigned char ccEnemy::selectTarget()
{
    return selectTarget(tParam->targetType);
}

void ccEnemy::actMove(float targetMd, float paramMd, float targetDd, float paramDd, float targetSpd, float paramSpd, float paramReduce)
{
    float rad0;
    float rad1;
    float radS;



    if (paramReduce) {
        rad0 = mdirc[2];





        rad1 = mdirc[2];














        if (paramMd < 0.0f) {
            ccSetRad(&rad1, targetMd, -0.3f);
        }
        else {
            ccSetRad(&rad1, targetMd, 0.3f);
        }



        radS = rad1 - rad0;


        if (radS > 3.1415927f) {
            radS -= 6.2831855f;
        }
        if (radS < -3.1415927f) {
            radS += 6.2831855f;
        }

















        if (radS < 0.0f) {
            radS = -radS;
        }
        targetSpd -= targetSpd * (radS / (3.1415927f * paramReduce));

        if (targetSpd < 0.0f) {
            targetSpd = 0.0f;
        }
    }


    if (paramSpd) {
        ccSetDist(&speed, targetSpd, paramSpd);
    }



    if (paramMd) {
        ccSetRad(&mdirc[2], targetMd, paramMd);
    }



    if (paramDd) {
        ccSetRad(&dirc[2], targetDd, paramDd);
    }
}

void ccEnemy::actFollow(float tMd, float pMd, float tSpd, float pSpd, float pRed)
{

    actMove(tMd, pMd, tMd, pMd, tSpd, pSpd, pRed);
}

void ccEnemy::actSlide(float tMd, float pMd, float tSpd, float pSpd, float pRed)
{


    actMove(dirc[2], pMd, tMd, pMd, tSpd, pSpd, pRed);
}

void ccEnemy::actEscape()
{
    int escType;
    float escReduce;



    if (!raceId) {
        actEscapeX();


        return;
    }





    switch (ccCheckObjectSize(this)) {

    case 4:
        escReduce = 1.0f;
        break;

    case 3:
        escReduce = 0.8f;
        break;

    case 1:
    default:
        escReduce = 0.4f;
        break;
    }



    if (!actCnt) {

        optFlag0 = ccRand() & 1;
        optFlag1 = ccRand() & 1;
    }
    switch (optFlag0) {
    case 0:
        escType = 0;
        break;
    case 1:
        switch (optFlag1) {
        case 0:
            escType = 1;
            break;
        case 1:
            escType = 2;
            break;
        }
        break;
    }


    actEscape(escType, escReduce);
}

// escType selects the damping
void ccEnemy::actEscape(int escType, float escReduce)
{
    float crisisDirc;
    float crisisSpeed;
    float crisisRaise;
    float escapeParam;
    float lp;



    if (tParam->atkRangeA < 100.0f) {

        crisisRate = 0.8f;
    }




    if (!raceId) {
        actEscapeX();
        return;
    }


    if (mycon->hold) {

        escReduce /= 1.5f;
    }








    crisisRaise = 1.0f;

    escapeParam = 10.0f * crisisRate;
    escapeParam = crisisRaise * (escapeParam * escapeParam) / 100.0f;
    crisisSpeed = maxSpd + maxSpd * escapeParam;








    crisisDirc = ccPiLimit(3.1415927f + targetDirc);

    if (crisisRate < 0.4f) {

        lp = 1.2566371f * (1.0f - crisisRate) + ccRandF(0.31415927f);

        if ((eneRand >> 1) & 1) {
            lp *= -1.0f;
        }
    }
    else if (crisisRate < 0.8f) {

        lp = 1.2566371f * crisisRate;

        if (!((eneRand >> 1) & 1)) {
            lp *= -1.0f;
        }
    }
    else {
        lp = 0.0f;
    }

    crisisDirc = ccPiLimit(crisisDirc + lp);




    switch (escType) {




    case 0:
    default:
#pragma stale_hascall(0, 1)
        actMove(crisisDirc, crisisRate / 5.0f * escReduce, crisisDirc, 0.1f * escReduce, crisisSpeed, crisisRate / 10.0f * escReduce, escReduce);


















        break;


    case 1:
        actMove(crisisDirc, crisisRate / 5.0f * escReduce, targetDirc, 0.05f * escReduce, crisisSpeed, crisisRate / 10.0f * escReduce, escReduce);




















        break;


    case 2:
        actSlide(crisisDirc, 0.05f * escReduce, crisisSpeed, crisisRate / 10.0f * escReduce, escReduce);
        break;
    }
}

// Escape for raceId 0
void ccEnemy::actEscapeX()
{
    float crisisDirc;
    float crisisSpeed;
    float crisisParam;
    float crisisRaise;
    float escapeParam;
    float lp;



















    if (actCnt > 60) {

        if (selectAttack()) {
            setAct(6);

#pragma stale_hascall(0, 0, 0, 1)
            actFollow(targetDirc, 0.3f, 0.0f, 0.3f, 0.0f);
        }
        else {
            setAct(5);
        }

        return;
    }










#pragma stale_hascall(0, 1)
    escapeParam = 1.1f + ccRandF(0.2f);


    crisisParam = 10.0f * crisisRate;
    crisisParam = escapeParam * (crisisParam * crisisParam) / 100.0f;
    crisisSpeed = maxSpd + maxSpd * crisisParam;








    crisisDirc = ccPiLimit(3.1415927f + targetDirc);

    if (crisisRate < 0.4f) {

        lp = 1.2566371f * (1.0f - crisisRate) + ccRandF(0.31415927f);

        if ((eneRand >> 1) & 1) {
            lp *= -1.0f;
        }
    }
    else if (crisisRate < 0.8f) {

        lp = 1.2566371f * crisisRate;

        if (!((eneRand >> 1) & 1)) {
            lp *= -1.0f;
        }
    }
    else {
        lp = 0.0f;
    }

    crisisDirc = ccPiLimit(crisisDirc + lp);












    crisisRaise = 0.2f;






#pragma stale_hascall(0, 1)
    actMove(crisisDirc, crisisRaise, crisisDirc, 0.5f, crisisSpeed, crisisRate, 2.0f);
}
