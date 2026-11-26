// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 966 after 8
#pragma name_counter 900008 after 63
#pragma name_counter 1021 after 93
#pragma name_counter 900038 after 145
#pragma name_counter 1073 after 146
#include "source/enemy_entry.h"
#include "math.h"
#include "source/calc.h"
#include "system/libccs2.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"

class ccEnemy2 : public ccEnemy {
public:
    /* 0x340 */ ccEnemyWeaponCtrl* wc;

    ccEnemy2(ccEntry* ent);
    void think();
    void action();
    void moveE2();
    void exclusive();
    void note(ccAnmNote* note);
}; /* size 0x350 */
#ifdef __MWERKS__
typedef char check_size_ccEnemy2[sizeof(ccEnemy2) == 0x350 ? 1 : -1];
#endif

ccChunkName e2x1AnmTbl[11] = {
    "ANM_e2x1atc0", "ANM_e2x1atc1", "", "", "", "", "ANM_e2x1nut0", "ANM_e2x1mov0", "ANM_e2x1dmg0", "ANM_e2x1dmg1", "ANM_e2x1dwn0",
};

ccChunkName e2k1AnmTbl[11] = {
    "ANM_e2k1atc0", "ANM_e2k1atc1", "ANM_e2k1mag0", "ANM_e2k1mag0", "ANM_e2k1ski0", "ANM_e2k1ski1",
    "ANM_e2k1nut0", "ANM_e2k1mov0", "ANM_e2k1dmg0", "ANM_e2k1dmg1", "ANM_e2k1dwn0",
};

ccChunkName e2p1AnmTbl[11] = {
    "ANM_e2p1atc0", "ANM_e2p1atc1", "ANM_e2p1mag0", "ANM_e2p1mag0", "ANM_e2p1ski0", "", "ANM_e2p1nut0", "ANM_e2p1mov0", "ANM_e2p1dmg0", "ANM_e2p1dmg1", "ANM_e2p1dwn0",
};

ccChunkName e2v1AnmTbl[11] = {
    "ANM_e2v1atc0", "ANM_e2v1atc1", "ANM_e2v1mag0", "ANM_e2v1mag0", "ANM_e2v1ski0", "ANM_e2v1ski1",
    "ANM_e2v1nut0", "ANM_e2v1mov0", "ANM_e2v1dmg0", "ANM_e2v1dmg1", "ANM_e2v1dwn0",
};

static ccEnemyWpInfo e2x1WpInfo[1] = {
    { "", "OBJ_e2x1wood", 0x19DE, 0.6f, 0.0f, 2, 12, 2, { { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, -120.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo e2k1WpInfo[2] = {
    { "", "OBJ_t0 l forearm", 0x1FDE, 0.6f, 0.0f, 2, 12, 3, { { 0.0f, 10.0f, 0.0f, 1.0f }, { 60.0f, 15.0f, 0.0f, 1.0f }, { 80.0f, 5.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r forearm", 0x1FDE, 0.6f, 0.0f, 2, 12, 3, { { 0.0f, 10.0f, 0.0f, 1.0f }, { 65.0f, 15.0f, 0.0f, 1.0f }, { 80.0f, 5.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo e2p1WpInfo[3] = {
    { "",
      "OBJ_t0 l hand",
      0x1FD6,
      1.2f,
      -0.2f,
      5,
      12,
      4,
      { { 20.0f, 0.0f, -40.0f, 1.0f }, { 60.0f, 0.0f, -170.0f, 1.0f }, { 40.0f, 0.0f, -240.0f, 1.0f }, { -10.0f, 0.0f, -300.0f, 1.0f } } },
    { "",
      "OBJ_t0 r hand",
      0x1FD6,
      1.2f,
      -0.2f,
      5,
      12,
      4,
      { { 20.0f, 0.0f, 40.0f, 1.0f }, { 60.0f, 0.0f, 170.0f, 1.0f }, { 40.0f, 0.0f, 240.0f, 1.0f }, { -10.0f, 0.0f, 300.0f, 1.0f } } },
    { "DMY_xdummy_w05", "OBJ_t0", 0x1992, 1.2f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, -400.0f, 1.0f } } },
};

static ccEnemyWpInfo e2v1WpInfo[1] = {
    { "",
      "OBJ_halberd01",
      0x1FD6,
      0.8f,
      0.0f,
      3,
      12,
      4,
      { { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, -60.0f, 0.0f, 1.0f }, { -12.0f, -80.0f, 0.0f, 1.0f }, { -3.0f, -120.0f, 0.0f, 1.0f } } },
};

static void ccDestEnemy2(ccEntryObj* obj);

ccChar* ccEntryEnemy2(ccEntry* ent)
{

    ccEnemy* ew;

    ew = new ccEnemy2(ent);
    return ew;
}

static void ccDestEnemy2(ccEntryObj* obj)
{
    ccEnemy2* gw;
    ccEnemyWeaponCtrl* wc;







    gw = (ccEnemy2*)obj;
    wc = gw->wc;
    ccDeleteEnemyResource(wc);
}

ccEnemy2::ccEnemy2(ccEntry* ent)
{

    initEnemy(ent);


    actNum = 0;
    actCnt = 0;
    anmNumOld = -1;
    anmNum = 6;



    switch (eneId) {
    case 13:
        eneType = 0;
        break;
    case 14:
    case 15:
        eneType = 1;
        break;
    case 16:
    case 17:
    case 18:
        eneType = 2;
        break;
    case 19:
    case 20:
    case 21:
        eneType = 3;
        break;
    }




    wc = 0;
    switch (eneType) {

    case 0:
        wc = new ccEnemyWeaponCtrl(1, e2x1WpInfo, this);
        break;


    case 1:
        wc = new ccEnemyWeaponCtrl(2, e2k1WpInfo, this);
        break;


    case 2:
        wc = new ccEnemyWeaponCtrl(3, e2p1WpInfo, this);
        break;

    case 3:
        wc = new ccEnemyWeaponCtrl(1, e2v1WpInfo, this);
        break;
    }




    destFunc = ccDestEnemy2;
}

void ccEnemy2::think()
{

    defaultThink();
}

void ccEnemy2::action()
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







    moveE2();




    if (anmNum == 7) {
        moveFlag = 1;
    }
    else {
        moveFlag = 0;
    }








    switch (eneType) {
    case 0:
    case 1:
    case 3:



        if (moveFlag == 1) {
            float dd;
            dd = fabs(ccPiLimit(mdirc[2] - dirc[2]));

            if (dd > 0.7853982f) {

                dd = 0.1f * (dd / 1.4137167f);

                ccSetDist(&speed, 0.0f, dd);

                ccSetRad(&dirc[2], mdirc[2], dd);
            }
        }
        break;
    }
}

void ccEnemy2::moveE2()
{
    float ls;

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
#pragma stale_hascall(0, 0, 0, 0, 1, 1)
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








        switch (eneType) {
        case 0:
        case 1:
        case 3:


            if (actCnt == 0) {

                optFlag0 = ccRand() & 1;
            }

            ls = 0.8f;

            switch (optFlag0) {
            case 0:
                actEscape(0, ls);
                break;
            case 1:
                actEscape(2, ls);
                break;
            }
            break;
        case 2:



            actEscape();
            break;
        }





        break;
    case 4:
#pragma stale_hascall(0, 1, 1)



        actFollow(baseDirc, 0.06f, 0.5f * maxSpd, 0.1f, 1.0f);
        break;
    case 5:
#pragma stale_hascall(1, 0, 0, 1)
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


        ccSetDist(&speed, 0.0f, 0.5f);
        break;
    case 9:
        break;
    }
}

void ccEnemy2::exclusive()
{


    if (wc) {
        wc->ctrl(this);
    }
}

void ccEnemy2::note(ccAnmNote* note)
{


    if (wc) {
        wc->note(this, note);
    }
}
