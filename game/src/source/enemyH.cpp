// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 966 after 8
#pragma name_counter 900008 after 114
#pragma name_counter 1072 after 178
#pragma name_counter 900072 after 222
#pragma name_counter 1116 after 223
#include "source/enemy_entry.h"
#include "source/calc.h"
#include "system/libcc3d.h"
#include "system/libccs2.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"

class ccEnemyH : public ccEnemy {
public:
    /* 0x340 */ ccEnemyWeaponCtrl* wc;
    /* 0x344 */ ccEnemyDustCtrl* dc;
    /* 0x348 */ ccEnemyBreath* br[2];

    ccEnemyH(ccEntry* ent);
    void think();
    void action();
    void moveEH();
    void exclusive();
    void exclEHK();
    void note(ccAnmNote* note);
}; /* size 0x350 */
#ifndef PC_PORT
typedef char check_size_ccEnemyH[sizeof(ccEnemyH) == 0x350 ? 1 : -1];
#endif

ccChunkName ehx1AnmTbl[11] = {
    "ANM_ehx1atc0", "", "", "", "", "", "ANM_ehx1nut0", "ANM_ehx1mov0", "ANM_ehx1dmg0", "ANM_ehx1dmg1", "ANM_ehx1dwn0",
};

ccChunkName ehs1AnmTbl[11] = {
    "ANM_ehs1atc0", "ANM_ehs1atc1", "ANM_ehs1mag0", "ANM_ehs1mag0", "", "", "ANM_ehs1nut0", "ANM_ehs1mov0", "ANM_ehs1dmg0", "ANM_ehs1dmg1", "ANM_ehs1dwn0",
};

ccChunkName ehh1AnmTbl[11] = {
    "ANM_ehh1atc0", "ANM_ehh1atc1", "ANM_ehh1mag0", "ANM_ehh1mag0", "", "", "ANM_ehh1nut0", "ANM_ehh1mov0", "ANM_ehh1dmg0", "ANM_ehh1dmg1", "ANM_ehh1dwn0",
};

ccChunkName ehk1AnmTbl[11] = {
    "ANM_ehk1atc0", "ANM_ehk1atc1", "", "", "ANM_ehk1ski0", "", "ANM_ehk1nut0", "ANM_ehk1mov0", "ANM_ehk1dmg0", "ANM_ehk1dmg1", "ANM_ehk1dwn0",
};

ccChunkName ehkzAnmTbl[11] = {
    "ANM_ehkzatc0", "ANM_ehkzatc1", "", "", "ANM_ehkzski0", "", "ANM_ehkznut0", "ANM_ehkzmov0", "ANM_ehkzdmg0", "ANM_ehkzdmg1", "ANM_ehkzdwn0",
};

static ccEnemyBrParam ehkBrParam[1] = { { 24, 48, 108, 0, { 50.0f, 0.0f, 0.0f, 2.5f }, { -0.03f, 0.0f, 0.0f, 0.08f }, { -0.04f, 0.0f, 0.0f, -0.08f } } };

static ccEnemyBrInfo ehkBreathInfo[2] = {
    { 1, 204, 0, 0, "OBJ_neckr04", "EFF_ehk1fire", "" },
    { 1, 204, 0, 0, "OBJ_neckl04", "EFF_ehk1fire", "" },
};

static ccEnemyWpInfo ehx1WpInfo[1] = {
    { "", "OBJ_t0 head", 0x1F92, 1.0f, 0.0f, 0, 1, 1, { { 100.0f, 100.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo ehs1WpInfo[4] = {
    { "", "OBJ_t0 l foot", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { 60.0f, 120.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r foot", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { 60.0f, 120.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 l finger0", 0x1F92, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r finger0", 0x1F92, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo ehh1WpInfo[3] = {
    { "", "OBJ_t0 head", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { 20.0f, 80.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x1F92, 0.5f, 0.0f, 0, 1, 1, { { 40.0f, 30.0f, 20.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x1F92, 0.5f, 0.0f, 0, 1, 1, { { 40.0f, 30.0f, -20.0f, 1.0f } } },
};

static ccEnemyWpInfo ehk1WpInfo[3] = {
    { "", "OBJ_neckl3", 0x192, 1.2f, 0.0f, 0, 1, 1, { { 140.0f, 0.0f, -30.0f, 1.0f } } },
    { "", "OBJ_neckr3", 0x192, 1.2f, 0.0f, 0, 1, 1, { { 140.0f, 0.0f, -30.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x192, 1.2f, 0.0f, 0, 1, 1, { { 0.0f, 150.0f, 0.0f, 1.0f } } },
};

static ccEnemyDustInfo ehh1DustInfo[1] = {
    { 10, 8, 30, 8, 32, 40, 3.0f, 5.0f, { 100.0f, 0.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo ehk1DustInfo[1] = {
    { 10, 8, 30, 8, 28, 40, 4.0f, 50.0f, { 0.0f, -180.0f, 0.0f, 1.0f } },
};

static void ccDestEnemyH(ccEntryObj* obj);

ccChar* ccEntryEnemyH(ccEntry* ent)
{

    ccEnemy* ew;

    ew = new ccEnemyH(ent);
    return ew;
}

static void ccDestEnemyH(ccEntryObj* obj)
{
    ccEnemyH* gw;
    int i;
    ccEnemyWeaponCtrl* wc;
    gw = (ccEnemyH*)obj;






    wc = gw->wc;
    ccDeleteEnemyResource(wc);







    ccEnemyDustCtrl* dc = gw->dc;
    ccDeleteEnemyResource(dc);






    ccEnemyBreath* br;
    for (i = 0; i < 2; i++) {
        br = gw->br[i];
        ccDeleteEnemyResource(br);
    }
}

ccEnemyH::ccEnemyH(ccEntry* ent)
{
    ccEnemyBrInfo* bi;
    initEnemy(ent);


    actNum = 0;
    actCnt = 0;
    anmNumOld = -1;
    anmNum = 6;




    switch (eneId) {
    case 167:
        eneType = 0;
        break;
    case 168:
    case 169:
    case 170:
        eneType = 1;
        break;
    case 171:
    case 172:
    case 173:
        eneType = 2;
        break;
    case 174:
    case 175:
    case 177:
        eneType = 3;
        break;

    case 176:
        eneType = 4;
        break;
    }








    int i;
    for (i = 0; i < 2; i++) {
        br[i] = 0;
    }


    if (eneType == 3 || eneType == 4) {

        for (i = 0; i < 2; i++) {

            br[i] = new ccEnemyBreath;
            if (br[i]) {
                bi = &ehkBreathInfo[i];


                bi->objp = (ccObj*)clump->GetObjAdrsF(bi->objName, 0, 0);
                bi->ccsc = ccsc;



                br[i]->initBreath(bi);
            }
        }
    }







    wc = 0;
    switch (eneType) {


    case 0:
        wc = new ccEnemyWeaponCtrl(1, ehx1WpInfo, this);
        break;


    case 1:
        wc = new ccEnemyWeaponCtrl(4, ehs1WpInfo, this);
        break;


    case 2:
        wc = new ccEnemyWeaponCtrl(3, ehh1WpInfo, this);
        break;



    case 3:
    case 4:
        wc = new ccEnemyWeaponCtrl(3, ehk1WpInfo, this);
        break;
    }






    dc = 0;
    switch (eneType) {
    case 2:
        dc = new ccEnemyDustCtrl(1, ehh1DustInfo, this);
        break;
    case 3:
    case 4:
        dc = new ccEnemyDustCtrl(1, ehk1DustInfo, this);
        break;
    }




    destFunc = ccDestEnemyH;
}

void ccEnemyH::think()
{

    defaultThink();
}

void ccEnemyH::action()
{


    switch (actNum) {
    case 0:

        if (actCnt == 0) {
            anmNum = 6;
        }
        break;
    case 2:

        if (actCnt == 0) {
            anmNum = 7;
        }
        break;
    case 3:

        if (actCnt == 0) {
            anmNum = 7;
        }
        break;
    case 1:

        if (actCnt == 0) {
            anmNum = 7;
        }
        break;
    case 4:

        if (actCnt == 0) {
            anmNum = 7;
        }
        break;
    case 6:




        if (actCnt == 0) {
            atkCnt = 0;
        }
        else {
            atkCnt++;
            if (anmFlag) {

                actionFlag = 1;
            }
        }
        break;
    case 7:

        if (actCnt == 0) {

            anmNum = (ccRand() & 1) + 8;
        }
        if (anmFlag) {

            actionFlag = 1;
        }
        break;
    case 8:


        if (actCnt == 0) {
            anmNum = 10;

            speed = 0.0f;
        }
        break;
    case 9:
        break;
    }







    moveEH();




    if (anmNum == 7) {
        moveFlag = 1;
    }
    else {
        moveFlag = 0;
    }
}

void ccEnemyH::moveEH()
{


    switch (actNum) {
    case 0:
#pragma stale_hascall(0, 0, 1, 1)
        if (targetFlag) {
            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 2:
#pragma stale_hascall(0, 0, 0, 1, 1, 1)
        if (!(actCnt & 0xF)) {
            ccSetRadDisperse(&targetDirc, 1.5707964f);
        }
        actFollow(targetDirc, 0.01f, 0.5f * maxSpd, 0.06f, 1.0f);
        break;
    case 3:

        if (targetFlag) {
#pragma stale_hascall(0, 1)
            actFollow(targetDirc, 0.03f, maxSpd, 0.02f, 1.5f);
        }
        break;
    case 1:

        actEscape();
        break;
    case 4:

#pragma stale_hascall(0, 0, 1)


        actFollow(baseDirc, 0.06f, 0.5f * maxSpd, 0.1f, 1.0f);
        break;
    case 5:
#pragma stale_hascall(0, 1)
        if (targetFlag) {
            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 1.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 6:

        if (targetFlag) {

            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
        }
        break;
    case 7:


        ccSetDist(&speed, 0.0f, 0.5f);
        break;
    case 8:
#pragma stale_hascall(0, 1)

        ccSetDist(&speed, 0.0f, 0.5f);
        break;
    case 9:
        break;
    }
}

void ccEnemyH::exclusive()
{


    if (wc) {
        wc->ctrl(this);
    }



    if (dc) {
        dc->ctrl(this, 0);
    }


    switch (eneType) {

    case 3:
    case 4:
        exclEHK();
        break;
    }
}

void ccEnemyH::exclEHK()
{
    ccEnemyBrParam* bp;
    int i;
    if (dispSW) {









        for (i = 0; i < 2; i++) {
            br[i]->ctrlBreath();
        }



        if (targetFlag && actNum == 6 && atkNum == 4) {




            bp = ehkBrParam;







            br[actCnt & 1]->setBreath(bp, this);
        }
    }
}

void ccEnemyH::note(ccAnmNote* note)
{


    if (wc) {
        wc->note(this, note);
    }
}
