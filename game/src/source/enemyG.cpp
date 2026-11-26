// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 968 after 93
#pragma name_counter 900093 after 233
#pragma name_counter 1108 after 329
#pragma name_counter 1530 after 740
#pragma name_counter 1601 after 809
#include "source/enemy_entry.h"
#include "source/calc.h"
#include "source/event.h"
#include "source/gamectrl.h"
#include "source/mother.h"
#include "source/player.h"
#include "source/sndlib.h"
#include "source/vector.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"

#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libccs2.h"

#include "math.h"

class ccEnemyG : public ccEnemy {
public:
    /* 0x340 bit 0 */ unsigned short goldFlag : 1;
    /* 0x340 bit 1 */ unsigned short goldPreHold : 1;
    /* 0x340 bit 2 */ unsigned short goldDisHold : 2;
    /* 0x342 */ short goldVolume;
    /* 0x344 */ short goldType;
    /* 0x346 */ short goldCnt;
    /* 0x348 */ short goldParam[4];
    /* 0x350 */ float goldDirc;
    /* 0x354 */ float goldRotate;
    /* 0x358 */ float goldSpeed;
    /* 0x35C */ float goldAccel;
    /* 0x360 */ sceVu0FVECTOR goldEscPos;
    /* 0x370 */ int goldEscCnt;
    /* 0x374 */ ccEnemyWeaponCtrl* wc;
    /* 0x378 */ ccEnemyDustCtrl* dc;

    ccEnemyG(ccEntry* ent);
    unsigned char freeze();
    void think();
    void action();
    void moveEG();
    void moveEGG();
    void checkGold();
    void setActGold(int act);
    void thinkGold();
    void moveGold();
    void actEscapeGold(float spd);
    void exclusive();
    void note(ccAnmNote* note);
}; /* size 0x380 */
#ifndef PC_PORT
typedef char check_size_ccEnemyG[sizeof(ccEnemyG) == 0x380 ? 1 : -1];
#endif

static const float sPi = 3.1415927f;

#pragma align(8)
ccChunkName egx1AnmTbl[12] = {
    "ANM_egx1atc0", "ANM_egx1atc1", "", "", "", "", "ANM_egx1nut0", "ANM_egx1mov0", "ANM_egx1dmg0", "ANM_egx1dmg1", "ANM_egx1dwn0", "ANM_egx1nut1",
};

ccChunkName egn1AnmTbl[12] = {
    "ANM_egn1atc0", "ANM_egn1atc1", "ANM_egn1mag0", "ANM_egn1mag0", "", "", "ANM_egn1nut0", "ANM_egn1mov0",
    "ANM_egn1dmg0", "ANM_egn1dmg1", "ANM_egn1dwn0", "ANM_egn1nut1",
};

ccChunkName egf1AnmTbl[12] = {
    "ANM_egf1atc0", "ANM_egf1atc1", "ANM_egf1mag0", "ANM_egf1mag0", "", "", "ANM_egf1nut0", "ANM_egf1mov0",
    "ANM_egf1dmg0", "ANM_egf1dmg1", "ANM_egf1dwn0", "ANM_egf1nut1",
};

ccChunkName egk1AnmTbl[12] = {
    "ANM_egk1atc0", "ANM_egk1atc1", "ANM_egk1mag0", "ANM_egk1mag0", "", "", "ANM_egk1nut0", "ANM_egk1mov0",
    "ANM_egk1dmg0", "ANM_egk1dmg1", "ANM_egk1dwn0", "ANM_egk1nut1",
};

ccChunkName egmfAnmTbl[12] = {
    "ANM_egmfatc0", "ANM_egmfatc1", "ANM_egmfmag0", "ANM_egmfmag0", "", "", "ANM_egmfnut0", "ANM_egmfmov0",
    "ANM_egmfdmg0", "ANM_egmfdmg1", "ANM_egmfdwn0", "ANM_egmfnut1",
};

ccChunkName ego1AnmTbl[12] = {
    "ANM_ego1atc0", "ANM_ego1atc1", "", "", "", "", "ANM_ego1nut0", "ANM_ego1mov0", "ANM_ego1dmg0", "ANM_ego1dmg1", "ANM_ego1dwn0", "",
};

ccChunkName egg1AnmTbl[12] = {
    "ANM_egg1atc0", "ANM_egg1atc1", "", "", "ANM_egg1ski0", "", "ANM_egg1nut0", "ANM_egg1mov0", "ANM_egg1dmg0", "ANM_egg1dmg1", "ANM_egg1dwn0", "",
};
#pragma align

static ccEnemyWpInfo egx1WpInfo[2] = {
    { "", "OBJ_dummy06", 0x92, 1.0f, 0.0f, 0, 1, 1, { { 100.0f, -50.0f, -60.0f, 1.0f } } },
    { "", "OBJ_dummy12", 0x112, 1.0f, 0.0f, 0, 1, 1, { { -70.0f, -50.0f, -10.0f, 1.0f } } },
};

static ccEnemyWpInfo egn1WpInfo[1] = {
    { "",
      "OBJ_egn1swor",
      0x1FD6,
      0.5f,
      0.0f,
      1,
      16,
      4,
      { { -5.0f, 20.0f, 0.0f, 1.0f }, { 0.0f, 50.0f, 0.0f, 1.0f }, { 5.0f, 60.0f, 0.0f, 1.0f }, { 20.0f, 70.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo egf1WpInfo[1] = {
    { "",
      "OBJ_egf1club",
      0x1FD6,
      0.5f,
      0.0f,
      1,
      16,
      4,
      { { -5.0f, -20.0f, 0.0f, 1.0f }, { -15.0f, -60.0f, 0.0f, 1.0f }, { -15.0f, -80.0f, 0.0f, 1.0f }, { 0.0f, -100.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo egk1WpInfo[1] = {
    { "",
      "OBJ_egk1swor",
      0x1FD6,
      0.5f,
      0.0f,
      1,
      16,
      4,
      { { -3.0f, -20.0f, 0.0f, 1.0f }, { -3.0f, -40.0f, 0.0f, 1.0f }, { -3.0f, -70.0f, 0.0f, 1.0f }, { 0.0f, -75.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo egm1WpInfo[1] = {
    { "",
      "OBJ_egmfrrod",
      0x1FD6,
      0.5f,
      0.0f,
      1,
      16,
      4,
      { { 0.0f, 20.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, -40.0f, 0.0f, 1.0f }, { 7.0f, -75.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo ego1WpInfo[1] = {
    { "",
      "OBJ_hammer",
      0x19DE,
      1.5f,
      0.0f,
      2,
      16,
      4,
      { { 0.0f, 75.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, -120.0f, 0.0f, 1.0f }, { 0.0f, -235.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo egg1WpInfo[3] = {
    { "",
      "OBJ_t0 l hand",
      0x856,
      1.5f,
      0.0f,
      2,
      16,
      4,
      { { -170.0f, 0.0f, 0.0f, 1.0f }, { -20.0f, 0.0f, 0.0f, 1.0f }, { 100.0f, 0.0f, 0.0f, 1.0f }, { 160.0f, 0.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 r hand",
      0x8D6,
      1.5f,
      0.0f,
      2,
      16,
      4,
      { { -170.0f, 0.0f, 0.0f, 1.0f }, { -20.0f, 0.0f, 0.0f, 1.0f }, { 100.0f, 0.0f, 0.0f, 1.0f }, { 160.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r toe0", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyDustInfo egn1DustInfo[1] = {
    { 10, 8, 30, 1, 35, 35, 2.0f, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo ego1DustInfo[3] = {
    { 0, 8, 20, 1, 19, 20, 3.0f, 10.0f, { 50.0f, -450.0f, 0.0f, 1.0f } },
    { 7, 6, 30, 0, 0, 30, 2.0f, 5.0f, { -40.0f, -100.0f, 0.0f, 1.0f } },
    { 7, 6, 30, 0, 30, 60, 2.0f, 5.0f, { 40.0f, -100.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo egg1DustInfo[5] = {
    { 10, 8, 30, 8, 56, 72, 4.0f, 80.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },      { 0, 8, 20, 4, 44, 48, 4.0f, 30.0f, { 0.0f, -480.0f, 0.0f, 1.0f } },
    { 4, 8, 20, 4, 90, 98, 4.0f, 80.0f, { 0.0f, -280.0f, 0.0f, 1.0f } },    { 7, 6, 30, 0, 0, 50, 3.0f, 10.0f, { 70.0f, -180.0f, 0.0f, 1.0f } },
    { 7, 6, 30, 0, 50, 100, 3.0f, 10.0f, { -70.0f, -180.0f, 0.0f, 1.0f } },
};

static void ccDestEnemyG(ccEntryObj* obj);

ccChar* ccEntryEnemyG(ccEntry* ent)
{

    ccEnemy* ew;

    ew = new ccEnemyG(ent);
    return ew;
}

static void ccDestEnemyG(ccEntryObj* obj)
{


    ccEnemyG* gw = (ccEnemyG*)obj;
    ccEnemyWeaponCtrl* wc;
    ccEnemyDustCtrl* dc;




    wc = gw->wc;
    ccDeleteEnemyResource(wc);







    dc = gw->dc;
    ccDeleteEnemyResource(dc);
}

ccEnemyG::ccEnemyG(ccEntry* ent)
{
    ccMaterialChunk* mater;
    ccClutChunk* clut;
    ccEnemySkill* lst;
    int i;
    initEnemy(ent);



    if (eneId >= 154 && eneId < 158) {




        mater = reinterpret_cast<ccMaterialChunk*>(ccsc->GetChunkAdrsF("MAT_clut2", 0));
        clut = reinterpret_cast<ccClutChunk*>(ccsc->GetChunkAdrsF("CLT_egmfrod1c1", 0));
        clump->Duplicate(0x2000);
        clump->ChangeClut(clut, mater);
    }


    actNum = 0;
    actCnt = 0;

    anmNumOld = -1;
    anmNum = 6;
    anmFlag = 1;
    frameNum = 0;



    goldFlag = 0;
    goldPreHold = 0;
    goldDisHold = 0;

    goldVolume = 0;
    goldType = 0;
    goldCnt = 0;

    goldParam[0] = goldParam[1] = goldParam[2] = goldParam[3] = 0;




    goldDirc = goldRotate = goldSpeed = goldAccel = 0.0f;





    goldEscCnt = 0;
    ZERO_VECTOR(goldEscPos);




    switch (eneId) {
    case 129:
        eneType = 0;
        break;
    case 131:
    case 132:
    case 133:
    case 134:
    case 135:
    case 136:
    case 137:
    case 138:


        goldFlag = 1;
    case 130:

        eneType = 1;
        break;
    case 140:
    case 141:
    case 142:
    case 143:


        goldFlag = 1;
    case 139:

        eneType = 2;
        break;
    case 147:
    case 148:
    case 149:
    case 150:


        goldFlag = 1;
    case 144:
    case 145:
    case 146:

        eneType = 3;
        break;
    case 154:
    case 155:
    case 156:
    case 157:


        goldFlag = 1;
    case 151:
    case 152:
    case 153:

        eneType = 4;
        break;
    case 158:
    case 159:
    case 160:


        eneType = 5;
        break;
    case 161:
    case 162:
    case 163:
    case 164:
    case 165:
    case 166:


        eneType = 6;
        break;
    }


    if (goldFlag) {
        checkGold();
    }





    wc = 0;
    switch (eneType) {
    case 0:



        wc = new ccEnemyWeaponCtrl(2, egx1WpInfo, this);
        break;
    case 1:


        wc = new ccEnemyWeaponCtrl(1, egn1WpInfo, this);
        break;
    case 2:


        wc = new ccEnemyWeaponCtrl(1, egf1WpInfo, this);
        break;
    case 3:


        wc = new ccEnemyWeaponCtrl(1, egk1WpInfo, this);
        break;
    case 4:


        wc = new ccEnemyWeaponCtrl(1, egm1WpInfo, this);
        break;
    case 5:


        wc = new ccEnemyWeaponCtrl(1, ego1WpInfo, this);
        break;
    case 6:



        wc = new ccEnemyWeaponCtrl(3, egg1WpInfo, this);
        break;
    }






    dc = 0;
    switch (eneType) {
    case 1:
    case 2:
    case 3:
    case 4:
        dc = new ccEnemyDustCtrl(1, egn1DustInfo, this);
        break;
    case 5:
        dc = new ccEnemyDustCtrl(3, ego1DustInfo, this);
        break;
    case 6:
        dc = new ccEnemyDustCtrl(5, egg1DustInfo, this);
        break;
    }











    switch (eneType) {
    case 4:

        for (i = 0; i < skillNum; i++) {
            lst = &skillList[i];
            switch (i) {
            case 0:
            case 1:
                lst->percentage = 0.1f;
                break;
            case 2:
            case 3:
                lst->percentage = 0.4f;
                break;
            }
        }
        break;
    }




    destFunc = ccDestEnemyG;
}

unsigned char ccEnemyG::freeze()
{








    if (freezeFlag) {


        if (goldFlag) {

            freezeFlag = 0;

            if (!cmndFlag) {
                ccEntryCmnd(this);
            }
            return 0;
        }
        return 1;
    }
    return 0;
}

void ccEnemyG::think()
{
    if (goldFlag) {

        thinkGold();
    }
    else {
        defaultThink();
    }
}

void ccEnemyG::action()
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
        }
        break;
    case 9:
        break;
    }






    if (goldFlag) {

        moveGold();


        if (anmNum == 7) {
            moveFlag = 1;
        }
        else if (actNum == 6) {
            moveFlag = 2;
        }
        else {
            moveFlag = 0;
        }
    }
    else {
        switch (eneType) {
        case 5:
        case 6:


            moveEGG();
            break;
        default:


            moveEG();
            break;
        }

        if (anmNum == 7) {
            moveFlag = 1;
        }
        else {
            moveFlag = 0;
        }
    }
}

void ccEnemyG::moveEG()
{
    int* ldircP;
    int ldirc;






    ldircP = (int*)&targetDirc;
    ldirc = *ldircP;
    ldirc &= 0xFFE00000;


    *ldircP = ldirc;



    switch (actNum) {
    case 0:

        if (targetFlag) {


            actFollow(targetDirc, 0.125f, 0.0f, 0.0f, 0.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 2:

        if (!(actCnt & 0xF)) {
            ccSetRadDisperse(&targetDirc, 1.5707964f);
        }

        actFollow(targetDirc, 0.05f, 0.5f * maxSpd, 0.02f, 1.0f);
        break;
    case 3:
#pragma stale_hascall(1, 0, 1)
        if (targetFlag) {
            actFollow(targetDirc, 0.0625f, maxSpd, 0.03f, 1.0f);
        }
        break;
    case 1:


        actEscape();
        break;
    case 4:

        actFollow(baseDirc, 0.04f, 0.5f * maxSpd, 0.03f, 1.0f);
        break;
    case 5:
#pragma stale_hascall(0, 0, 0, 0, 0, 1)
        if (targetFlag) {
            actFollow(targetDirc, 0.125f, 0.0f, 0.3f, 0.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 6:

        if (targetFlag) {







            actFollow(targetDirc, 0.125f, 0.0f, 0.08f, 0.0f);
        }
        break;
    case 7:
#pragma stale_hascall(0, 1)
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

void ccEnemyG::moveEGG()
{
    int le;
    float ls;
    float dd;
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

        if (!(actCnt & 0xF)) {
            ccSetRadDisperse(&targetDirc, 1.5707964f);
        }

#pragma stale_hascall(0, 0, 0, 0, 0, 0, 0, 1, 0, 1)


        switch (eneType) {
        case 5:
        default:
            actFollow(targetDirc, 0.02f, 0.5f * maxSpd, 0.03f, 0.8f);
            break;
        case 6:
            actFollow(targetDirc, 0.01f, 0.5f * maxSpd, 0.03f, 0.6f);

            break;
        }
        break;
    case 3:
#pragma stale_hascall(0, 1)
        if (targetFlag) {
            actFollow(targetDirc, 0.0625f, maxSpd, 0.3f, 1.0f);
        }
        break;
    case 1:






        if (actCnt == 0) {
            optFlag0 = ccRand() & 1;
        }




        switch (eneType) {
        case 5:
            if (!optFlag0) {
                le = 0;
            }
            else {
                le = 2;
            }
            ls = 0.8f;
            break;
        case 6:

            if (!optFlag0) {
                le = 0;
            }
            else {
                le = 1;
            }


            ls = 0.7f;
            break;
        }

        actEscape(le, ls);


        break;
    case 4:
#pragma stale_hascall(0, 1, 1)
        actFollow(baseDirc, 0.04f, 0.6f * maxSpd, 0.3f, 1.0f);
        break;
    case 5:

        if (targetFlag) {
#pragma stale_hascall(0, 0, 0, 0, 0, 1)

            actFollow(targetDirc, 0.05f, 0.0f, 0.3f, 0.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 6:

        if (targetFlag) {


            actFollow(targetDirc, 0.05f, 0.0f, 0.3f, 0.0f);
        }
        break;
    case 7:
#pragma stale_hascall(0, 1)
        ccSetDist(&speed, 0.0f, 0.5f);
        break;
    case 8:
#pragma stale_hascall(0, 1)

        ccSetDist(&speed, 0.0f, 0.5f);
        break;
    case 9:
        break;
    }












    if (moveFlag == 1) {
        dd = fabs(ccPiLimit(mdirc[2] - dirc[2]));
        if (dd > 0.7853982f) {
            dd = 0.1f * (dd / 1.4137167f);



            ccSetRad(&dirc[2], mdirc[2], dd);
        }
    }
}

void ccEnemyG::checkGold()
{


    switch (eneId) {

    case 0x83:
    case 0x84:
    case 0x8C:
    case 0x93:
    case 0x9A:
        goldVolume = 1;
        break;

    case 0x85:
    case 0x86:
    case 0x8D:
    case 0x94:
    case 0x9B:
        goldVolume = 2;
        break;

    case 0x87:
    case 0x88:
    case 0x8E:
    case 0x95:
    case 0x9C:
        goldVolume = 3;
        break;

    case 0x89:
    case 0x8A:
    case 0x8F:
    case 0x96:
    case 0x9D:
        goldVolume = 4;
        break;
    }


    switch (eneType) {
    case 1:
        switch (eneId) {

        case 0x83:
        case 0x85:
        case 0x87:
        case 0x89:
            goldType = 1;
            break;

        case 0x84:
        case 0x86:
        case 0x88:
        case 0x8A:
            goldType = 2;
            break;
        }
        break;

    case 2:
        goldType = 3;
        break;

    case 3:
        goldType = 4;
        break;

    case 4:
        goldType = 5;
        break;
    }






    switch (goldVolume) {
    case 3:
    case 4:
        tParam->area = 50000.0f;
        tParam->territory = 50000.0f;
        tParam->viewRange = 50000.0f;
        break;
    }































    switch (goldVolume) {


    case 1:
        goldParam[0] = 0;
        goldParam[1] = 0;
        goldParam[2] = 80;
        goldParam[3] = 80;
        break;


    case 2:
        switch (goldType) {
        case 1:
            goldParam[0] = 1;
            goldParam[1] = 1;
            goldParam[2] = 120;
            goldParam[3] = 120;
            break;
        case 2:
            goldParam[0] = 2;
            goldParam[1] = 1;
            goldParam[2] = 150;
            goldParam[3] = 150;
            break;
        case 3:
            goldParam[0] = 2;
            goldParam[1] = 1;
            goldParam[2] = 150;
            goldParam[3] = 150;
            break;
        case 4:
            goldParam[0] = 2;
            goldParam[1] = 1;
            goldParam[2] = 160;
            goldParam[3] = 160;
            break;
        case 5:
            goldParam[0] = 2;
            goldParam[1] = 1;
            goldParam[2] = 140;
            goldParam[3] = 140;
            break;
        }
        break;








    case 3:
        switch (goldType) {
        case 1:
            goldParam[0] = enePart & 1;
            goldParam[1] = enePart & 1;
            goldParam[2] = ccRandS() % 30 + 180;
            goldParam[3] = ccRandS() % 20 + 180;
            break;
        case 2:
            goldParam[0] = enePart % 3;
            goldParam[1] = enePart & 1;
            goldParam[2] = ccRandS() % 30 + 200;
            goldParam[3] = ccRandS() % 20 + 200;
            break;
        case 3:
            goldParam[0] = (ccRandS() & 1) + 1;
            goldParam[1] = (enePart & 1) + 1;
            goldParam[2] = ccRandS() % 30 + 160;
            goldParam[3] = ccRandS() % 20 + 160;
            break;
        case 4:
            goldParam[0] = ccRandS() % 3;
            goldParam[1] = (enePart & 1) + 1;
            goldParam[2] = ccRandS() % 30 + 170;
            goldParam[3] = ccRandS() % 20 + 170;
            break;
        case 5:
            goldParam[0] = (ccRandS() & 1) + 1;
            goldParam[1] = (enePart & 1) + 1;
            goldParam[2] = ccRandS() % 30 + 170;
            goldParam[3] = ccRandS() % 20 + 170;
            break;
        }
        break;





    case 4:
        switch (goldType) {
        case 1:
            goldParam[0] = enePart & 1;
            goldParam[1] = enePart & 1;
            goldParam[2] = ccRandS() % 30 + 200;
            goldParam[3] = ccRandS() % 20 + 210;
            break;
        case 2:
            goldParam[0] = enePart % 3;
            goldParam[1] = enePart & 1;
            goldParam[2] = ccRandS() % 30 + 220;
            goldParam[3] = ccRandS() % 20 + 230;
            break;
        case 3:
            goldParam[0] = (ccRandS() & 1) + 1;
            goldParam[1] = (enePart & 1) + 1;
            goldParam[2] = ccRandS() % 30 + 180;
            goldParam[3] = ccRandS() % 20 + 190;
            break;
        case 4:
            goldParam[0] = ccRandS() % 3;
            goldParam[1] = (enePart & 1) + 1;
            goldParam[2] = ccRandS() % 30 + 190;
            goldParam[3] = ccRandS() % 20 + 200;
            break;
        case 5:
            goldParam[0] = (ccRandS() & 1) + 1;
            goldParam[1] = (enePart & 1) + 1;
            goldParam[2] = ccRandS() % 30 + 190;
            goldParam[3] = ccRandS() % 20 + 200;
            break;
        }
        break;
    }
}

void ccEnemyG::setActGold(int act)
{




    short actNumOld = actNum;

    switch (act) {


    case 6:
        if (selectAttack()) {
            actNum = 6;
        }
        else {

            actNum = 0;
        }
        break;


    case 1:
        if (eventMng->puppetShow) {
            actNum = 0;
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

void ccEnemyG::thinkGold()
{
    short dtime;


    selectTarget(0);
    if (targetDist > tParam->atkRangeA) {

        selectTarget();
    }






    if (mycon->sleep || mycon->confusion || mycon->charm || mycon->paralysis) {








        switch (goldVolume) {
        case 1:

            dtime = 0;
            break;
        case 2:

            dtime = 2;
            break;
        case 3:

            dtime = 3;
            break;
        case 4:

            dtime = 4;
            break;
        }


        if (mycon->sleep > 0) {
            mycon->sleep -= dtime;
            if (mycon->sleep < 0) {
                mycon->sleep = 0;
            }
        }

        if (mycon->confusion > 0) {
            mycon->confusion -= dtime;
            if (mycon->confusion < 0) {
                mycon->confusion = 0;
            }
        }

        if (mycon->charm > 0) {
            mycon->charm -= dtime;
            if (mycon->charm < 0) {
                mycon->charm = 0;
            }
        }

        if (mycon->paralysis > 0) {
            mycon->paralysis -= dtime;
            if (mycon->paralysis < 0) {
                mycon->paralysis = 0;
            }
        }
    }



















    switch (goldDisHold) {
    case 0:
        break;
    case 1:






        game->SetInBattleDist(-2.0f);


        deleteCmnd(0);


        goldDisHold = 2;
        break;
    case 2:




        game->SetInBattleDist(2200.0f);



        if (!cmndFlag) {
            ccEntryCmnd(this);
        }

        goldDisHold = 3;
        break;
    case 3:



        goldDisHold = 0;
        break;
    }













    if (goldVolume > 1) {




        if (affectFlag && mycon->hold && !mycon->paralysis && !mycon->sleep && !eventMng->puppetShow) {






            switch (affectType) {
            case 1:
            case 3:

                goldDisHold = 1;
                break;
            }
        }






        else if (goldVolume > 2) {






            if (mycon->hold) {

                if (!goldPreHold) {

                    if (!goldEscCnt) {
                        goldEscCnt = 1;
                    }

                    sceVu0CopyVector(goldEscPos, pos);
                }
                else {
                    if (goldEscCnt) {
                        goldEscCnt++;
                    }

                    ccTransPosFW2LW(goldEscPos, goldEscPos);

                    if (ccGetDist(pos, goldEscPos) > 500.0f) {
                        if (!goldDisHold) {
                            goldDisHold = 1;
                        }
                    }
                }
            }
            else {
                if (goldEscCnt) {
                    goldEscCnt--;
                }
            }
        }
        else {






            if (!mycon->hold && goldPreHold == 1) {
                if (!goldDisHold) {
                    goldDisHold = 1;
                }
            }
        }
    }
    goldPreHold = mycon->hold;




    switch (actNum) {
    case 0:

        actCnt++;



        if (mycon->hold) {

            if (!eventMng->puppetShow) {



                setActGold(1);
            }
        }
        else {

            if (targetFlag) {

                if (targetDist > tParam->atkRangeC) {
                    setActGold(3);
                }
                else if (targetDist < tParam->atkRangeA) {
                    setActGold(1);
                }
                else {

                    if (!atkDellay) {

                        setActGold(6);
                    }
                    else {
                        setActGold(1);
                    }
                }
            }
            else if (selectTarget()) {

                setActGold(3);
            }
            else {
                if (!(actCnt & 0x3F)) {
                    if (ccRand() & 1) {
                        setActGold(2);
                    }
                }
            }
        }

        break;
    case 1:

        actCnt++;


        if (targetFlag) {





            if (targetDist > tParam->atkRangeB && actCnt > 16) {

                setActGold(5);
            }
        }
        else {
            setActGold(5);
        }
        break;
    case 2:

        actCnt++;


        if (!(actCnt & 0xFF)) {
            if (ccRand() & 3) {
                setActGold(5);
            }
        }


        if (selectTarget()) {
            setActGold(3);
        }
        break;
    case 3:

        actCnt++;


        if (targetFlag) {

            if (targetDist < tParam->atkRangeB) {


                setActGold(0);
            }
        }
        else {
            setActGold(5);
        }
        break;
    case 4:

        actCnt++;

        if (baseDist < tParam->territory) {
            setActGold(5);
        }
        break;
    case 5:

        actCnt++;

        if (speed < 1.0f) {
            speed = 0.0f;
            setActGold(0);
        }

        if (actCnt > 32 && !(ccRand() & 3)) {
            switch (ccRand() & 3) {
            case 0:

                setActGold(3);
                break;
            case 1:

                setActGold(1);
                break;
            case 2:
            case 3:

                speed = 0.0f;
                setActGold(0);
                break;
            }
        }
        break;
    case 6:






        if (!actCnt) {
            actionFlag = 0;
        }
        actCnt++;



        if (actionFlag || actCnt > 300) {
            setActGold(0);
            actionFlag = 0;


            setInterval();
        }

        if (!targetFlag) {

            setActGold(0);
        }
        break;
    case 7:


        if (!actCnt) {
            actionFlag = 0;
        }
        actCnt++;


        if (actionFlag) {
            setActGold(0);
            actionFlag = 0;
        }
        break;
    case 8:
    case 9:



        actCnt++;
        break;
    }
}

void ccEnemyG::moveGold()
{


    switch (actNum) {
    case 0:

        if (targetFlag) {
#pragma stale_hascall(0, 1, 1)
            actFollow(targetDirc, 0.125f, 0.0f, 0.2f, 1.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 2:

        if (!(actCnt & 0xF)) {
            ccSetRadDisperse(&targetDirc, 1.5707964f);
        }


        actFollow(targetDirc, 0.05f, 0.5f * maxSpd, 0.02f, 1.0f);
        break;
    case 3:
#pragma stale_hascall(0, 0, 1)
        if (targetFlag) {
            actFollow(targetDirc, 0.0625f, maxSpd, 0.03f, 1.0f);
        }
        break;
    case 1:

        if (mycon->hold) {
            float lep;
            float ldg;
            float lcr;






















            lep = goldParam[3] / 100.0f;
            switch (goldVolume) {
            case 1:
            case 2:
            default:








                ldg = 2.5f;

                if (lep > 2.5f) {
                    lep = 2.5f;
                }
                break;
            case 3:
            case 4:






                ldg = 2.5f;


                lcr = targetDist / 500.0f;


















                if (lcr < 1.0f) {



                    ldg += lcr * lcr / 30.0f / goldEscCnt;
                }
                else {
                    ldg -= lcr / 30.0f * goldEscCnt;
                }



                lcr = 1.0f - lcr;



                if (lcr < 0.7f) {
                    lcr = 0.7f;
                }



                crisisRate = lcr + ccRandF(0.1f);
                break;
            }

            lep -= ldg;

            actEscapeGold(lep);
        }
        else {
            float lep;






            lep = goldParam[2] / 100.0f;

            actEscapeGold(lep);
        }

        break;
    case 4:

#pragma stale_hascall(1, 0, 0, 1)



        actMove(baseDirc, 0.05f, mdirc[2], 0.2f, goldSpeed, goldAccel, 1.0f);









        break;
    case 5:





        if (targetFlag) {

            actFollow(targetDirc, 0.125f, 0.0f, 0.05f, 1.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 6: {
        float lep;











        lep = goldParam[2] / 100.0f;

        if (lep > 1.6f) {
            lep = 1.6f;
        }
        lep -= 1.6f;

        actEscapeGold(lep);

        break;
    }
    case 7:



        if (mycon->paralysis || mycon->sleep || (mycon->hold && eventMng->puppetShow)) {




            ccSetDist(&speed, 0.0f, 0.5f);
        }
        else {


            switch (goldVolume) {
            case 1:
#pragma stale_hascall(0, 1)
                ccSetDist(&speed, 0.0f, 0.5f);
                break;
            case 2:
            default:

                actEscapeGold(-0.8f);
                break;
            case 3:
            case 4: {
                float lep;













                lep = goldParam[3] / 100.0f;

                if (lep > 3.0f) {
                    lep = 3.0f;
                }
                lep -= 1.5f;


                crisisRate = 0.8f;

                actEscapeGold(lep);


                if (actCnt == 0) {

                    if (goldDisHold == 0) {
                        goldDisHold = 1;
                    }
                }
                break;
            }
            }
        }
































        break;
    case 8:


        ccSetDist(&speed, 0.0f, 0.5f);
        break;
    case 9:
        break;
    }
}

#pragma opt_lifetimes on
void ccEnemyG::actEscapeGold(float zoom)
{
    float lraise;
    float lp;
    float crisisDirc;
    float crisisRotate;
    float crazyParam;
    float crisisSpeed;
    float crisisAccel;

    switch (goldParam[0]) {



    case 0:
        crisisDirc = ccPiLimit(sPi + targetDirc);

        crisisDirc += ccRandF(0.9424779f * (1.0f - crisisRate));
        break;



    case 1:
        crisisDirc = ccPiLimit(sPi + targetDirc);

        crisisDirc += ccRandF(3.1415927f * (1.0f - crisisRate), 0.31415927f * (1.0f - crisisRate));


        break;





    case 2:
    default:
        crisisDirc = ccPiLimit(sPi + targetDirc);

        if (crisisRate < 0.3f) {

            lraise = ccRandF(0.31415927f);

            if ((eneRand >> 1) & 1) {
                lraise = -lraise;
            }
        }
        else if (crisisRate < 0.7f) {



            if (!((eneRand >> 1) & 1)) {
                lraise = 0.0f;
            }
            // FAKEMATCH
            lraise = lraise;
        }
        break;
    }

    if ((actCnt & 3) == 2) {
        goldDirc = crisisDirc;
    }








    switch (goldParam[1]) {



    case 0:
        lp = ccRandF(0.2f * (1.0f - crisisRate));
        crisisRotate = lp + 0.5f * lp;
        break;























    case 1:
    default:
        crazyParam = 0.1f + ccRandF(0.1f);


        crisisRotate = crisisRate / 5.0f;





        if (targetDist < 1200.0f) {

            crisisRotate -= crazyParam + ccRandF(crazyParam * crisisRate);
        }
        else {

            crisisRotate -= 0.1f * crazyParam + ccRandF(crazyParam * crisisRate);
        }
        break;
    }








    if (mycon->hold) {
        crisisRotate *= 0.25f;
    }



    if ((actCnt & 3) == 1) {
        goldRotate = crisisRotate;
    }









    switch (goldVolume) {


    case 1:
        if (zoom >= 0.0f) {



            crisisSpeed = maxSpd + zoom * (maxSpd * crisisRate);
        }
        else {




            crisisSpeed = maxSpd + zoom * (maxSpd * (1.1f - crisisRate));
        }
        break;







    default:
        lp = 2.0f;




        lp = 10.0f * crisisRate * lp;
        lp = lp * lp / 400.0f;



        crisisSpeed = maxSpd + zoom * (maxSpd * lp);
        break;
    }



    goldSpeed = crisisSpeed;









    switch (goldVolume) {


    case 1:
        crisisAccel = crisisRate / 10.0f;
        break;



    default:
        lp = 2.0f;

        lp = 10.0f * crisisRate * lp;
        crisisAccel = lp * lp / 400.0f;
        break;
    }


    goldAccel = crisisAccel;




    actMove(goldDirc, goldRotate, mdirc[2], 0.2f, goldSpeed, goldAccel, 1.0f);
}
#pragma opt_lifetimes reset

void ccEnemyG::exclusive()
{


    if (wc) {
        wc->ctrl(this);
    }



    if (dc) {
        dc->ctrl(this, 0);
    }

    if (PC_IsFixedTick() && goldFlag && anmNum == 7) {
        sceVu0FVECTOR lpos;
        float spdper;
        float lsc;
        int lbr;
        spdper = speed / tParam->maxSpd;
        if (spdper < 0.5f) {
            lbr = 5;
            lsc = 2.0f;
        }
        else if (spdper < 0.8f) {
            lbr = 3;
            lsc = 3.0f;
        }
        else if (spdper <= 1.0f) {

            if (!(actCnt & 0xF) && !(ccRand() & 7)) {
                ccSeOn3D(0xA1, pos);
            }
            lbr = 2;
            lsc = 4.0f;
        }
        else {

            if (!(actCnt & 0xF) && !(ccRand() & 3)) {
                switch (ccRand() & 3) {
                case 0:
                    ccSeOn3D(0xA1, pos);
                    break;
                case 1:
                    ccSeOn3D(0xA0, pos);
                    break;
                case 2:
                    ccSeOn3D(0x3C, pos);
                    break;
                case 3:
                    ccSeOn3D(0xB1, pos);
                    break;
                }
            }
            lbr = 1;
            lsc = 5.0f;
        }
        if (actCnt % lbr == 0) {
            sceVu0CopyVector(lpos, pos);
            ccTransPosFW2LW(lpos, lpos);

            ccEnemyEffDust(lpos, 1, lsc, 6, eneSmoke);
        }
    }
}

void ccEnemyG::note(ccAnmNote* note)
{


    if (wc) {
        wc->note(this, note);
    }



    switch (note->event) {



    case 1:
    case 2:
        if (dc) {
            dc->ctrl(this, 1);
        }
        break;
    }
}
