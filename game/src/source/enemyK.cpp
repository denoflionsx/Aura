// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 966 after 8
#pragma name_counter 900008 after 69
#pragma name_counter 1027 after 108
#pragma name_counter 900047 after 182
#pragma name_counter 1101 after 184
#include "source/enemy_entry.h"
#include "source/calc.h"
#include "system/libccs2.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"

class ccEnemyK : public ccEnemy {
public:
    /* 0x340 */ ccEnemyWeaponCtrl* wc;
    /* 0x344 */ ccEnemyDustCtrl* dc;

    ccEnemyK(ccEntry* ent);
    void think();
    void action();
    void exclusive();
    void note(ccAnmNote* note);
}; /* size 0x350 */
#ifdef __MWERKS__
typedef char check_size_ccEnemyK[sizeof(ccEnemyK) == 0x350 ? 1 : -1];
#endif

ccChunkName ekx1AnmTbl[11] = {
    "ANM_ekx1atc0", "", "", "", "", "", "ANM_ekx1nut0", "ANM_ekx1nut0", "ANM_ekx1dmg0", "ANM_ekx1dmg0", "ANM_ekx1dwn0",
};

ccChunkName ekd1AnmTbl[11] = {
    "ANM_ekd1atc0", "ANM_ekd1atc1", "", "", "", "", "ANM_ekd1nut0", "ANM_ekd1mov0", "ANM_ekd1dmg0", "ANM_ekd1dmg1", "ANM_ekd1dwn0",
};

ccChunkName eks1AnmTbl[11] = {
    "ANM_eks1atc0", "ANM_eks1atc1", "", "", "ANM_eks1ski0", "", "ANM_eks1nut0", "ANM_eks1nut0", "ANM_eks1dmg0", "ANM_eks1dmg1", "ANM_eks1dwn0",
};

ccChunkName eka1AnmTbl[11] = {
    "ANM_eka1atc0", "ANM_eka1atc1", "", "", "ANM_eka1ski0", "", "ANM_eka1nut0", "ANM_eka1mov0", "ANM_eka1dmg0", "ANM_eka1dmg1", "ANM_eka1dwn0",
};

static ccEnemyWpInfo ekx1WpInfo[1] = {
    { "", "OBJ_ekx1body", 0x19DE, 1.0f, 0.0f, 2, 12, 3, { { 5.0f, 0.0f, 30.0f, 1.0f }, { 5.0f, 0.0f, 83.0f, 1.0f }, { 0.0f, 0.0f, 93.0f, 1.0f } } },
};

static ccEnemyWpInfo ekd1WpInfo[3] = {
    { "",
      "OBJ_ekd1bodyr",
      0x19D6,
      0.8f,
      0.0f,
      2,
      10,
      4,
      { { 0.0f, -8.0f, 3.0f, 1.0f }, { 0.0f, -16.0f, 48.0f, 1.0f }, { 0.0f, -18.0f, 100.0f, 1.0f }, { 0.0f, 30.0f, 145.0f, 1.0f } } },
    { "",
      "OBJ_ekd1bodyl",
      0x19D6,
      0.8f,
      0.0f,
      2,
      10,
      4,
      { { 0.0f, -8.0f, 3.0f, 1.0f }, { 0.0f, -16.0f, 48.0f, 1.0f }, { 0.0f, -18.0f, 100.0f, 1.0f }, { 0.0f, 30.0f, 145.0f, 1.0f } } },
    { "",
      "OBJ_ekd1body",
      0x19D6,
      0.8f,
      0.0f,
      2,
      10,
      4,
      { { 0.0f, -8.0f, 3.0f, 1.0f }, { 0.0f, -16.0f, 48.0f, 1.0f }, { 0.0f, -18.0f, 100.0f, 1.0f }, { 0.0f, 30.0f, 145.0f, 1.0f } } },
};

static ccEnemyWpInfo eks1WpInfo[1] = {
    { "", "OBJ_egkswo1", 0x19DE, 0.5f, -1.0f, 1, 12, 3, { { -5.0f, -15.0f, 0.0f, 1.0f }, { -5.0f, -60.0f, 0.0f, 1.0f }, { 0.0f, -70.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo eka1WpInfo[2] = {
    { "",
      "OBJ_t0 l hand",
      0x19D6,
      1.5f,
      -0.5f,
      4,
      16,
      4,
      { { 35.0f, 15.0f, 0.0f, 1.0f }, { 170.0f, 45.0f, 0.0f, 1.0f }, { 220.0f, 38.0f, 0.0f, 1.0f }, { 280.0f, -40.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 r hand",
      0x19D6,
      1.5f,
      -0.5f,
      4,
      16,
      4,
      { { 35.0f, 15.0f, 0.0f, 1.0f }, { 170.0f, 45.0f, 0.0f, 1.0f }, { 220.0f, 38.0f, 0.0f, 1.0f }, { 280.0f, -40.0f, 0.0f, 1.0f } } },
};

static ccEnemyDustInfo eka1DustInfo[3] = {
    { 10, 8, 30, 8, 40, 56, 4.0f, 0.0f, { 0.0f, -100.0f, 0.0f, 1.0f } },
    { 7, 8, 30, 0, 0, 120, 3.0f, 20.0f, { 100.0f, 0.0f, 0.0f, 1.0f } },
    { 7, 8, 30, 0, 0, 120, 3.0f, 20.0f, { -100.0f, 0.0f, 0.0f, 1.0f } },
};

static void ccDestEnemyK(ccEntryObj* obj);

ccChar* ccEntryEnemyK(ccEntry* ent)
{

    ccEnemy* ew;

    ew = new ccEnemyK(ent);
    return ew;
}

static void ccDestEnemyK(ccEntryObj* obj)
{
    ccEnemyK* gw;
    ccEnemyWeaponCtrl* wc;
    gw = (ccEnemyK*)obj;






    wc = gw->wc;
    ccDeleteEnemyResource(wc);







    ccEnemyDustCtrl* dc = gw->dc;
    ccDeleteEnemyResource(dc);
}

ccEnemyK::ccEnemyK(ccEntry* ent)
{

    initEnemy(ent);


    actNum = 0;
    actCnt = 0;
    anmNumOld = -1;
    anmNum = 6;



    switch (eneId) {
    case 184:
        eneType = 0;
        break;
    case 185:
    case 186:
        eneType = 1;
        break;
    case 187:
    case 188:
    case 189:
        eneType = 2;
        break;
    case 190:
    case 191:
    case 192:
        eneType = 3;
        break;
    }





    wc = 0;
    switch (eneType) {

    case 0:
        wc = new ccEnemyWeaponCtrl(1, ekx1WpInfo, this);
        break;


    case 1:
        wc = new ccEnemyWeaponCtrl(3, ekd1WpInfo, this);
        break;

    case 2:
        wc = new ccEnemyWeaponCtrl(1, eks1WpInfo, this);
        break;


    case 3:
        wc = new ccEnemyWeaponCtrl(2, eka1WpInfo, this);
        break;
    }






    dc = 0;

    switch (eneType) {
    case 3:
        dc = new ccEnemyDustCtrl(3, eka1DustInfo, this);
        break;
    }




    destFunc = ccDestEnemyK;
}

void ccEnemyK::think()
{

    defaultThink();
}

void ccEnemyK::action()
{


    switch (actNum) {
    case 0:
        if (actCnt == 0) {
            anmNum = 6;
        }
        if (targetFlag) {
            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 2:

        if (actCnt == 0) {
            anmNum = 7;
        }
        if (!(actCnt & 0xF)) {
            ccSetRadDisperse(&targetDirc, 1.5707964f);
        }

#pragma stale_hascall(0, 0, 0, 1, 0, 1)


        switch (eneType) {
        case 0:
        case 1:
        case 2:
            actFollow(targetDirc, 0.1f, 0.5f * maxSpd, 0.06f, 1.0f);
            break;
        case 3:
            actFollow(targetDirc, 0.01f, 0.5f * maxSpd, 0.06f, 1.0f);
            break;
        }

        break;
    case 3:
#pragma stale_hascall(0, 0, 0, 1, 1)
        if (actCnt == 0) {
            anmNum = 7;
        }
        if (targetFlag) {
            actFollow(targetDirc, 0.03f, maxSpd, 0.02f, 1.0f);
        }
        break;
    case 1:


        if (actCnt == 0) {
            anmNum = 7;

            optFlag0 = ccRand() & 1;
            optFlag1 = ccRand() & 1;
        }
























        actEscape();

        break;
    case 4:

        if (actCnt == 0) {
            anmNum = 7;
        }
        actFollow(baseDirc, 0.06f, 0.5f * maxSpd, 0.1f, 1.0f);
        break;
    case 5:

        if (targetFlag) {
            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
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


        if (targetFlag) {




            switch (eneId) {
            case 184:
                if (atkCnt == 0) {
                    dirc[2] = mdirc[2] = targetDirc;
                }
                if (atkCnt < 32 && targetDist > 200.0f) {
#pragma stale_hascall(0, 0, 1, 1)
                    actFollow(targetDirc, 0.08f, 40.0f, 0.3f, 0.0f);
                }
                else {
                    actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
                }
                break;
            default:

                actFollow(targetDirc, 0.125f, 0.0f, 0.3f, 0.0f);
                break;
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

        ccSetDist(&speed, 0.0f, 0.5f);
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






    if (anmNum == 7) {
        moveFlag = 1;
    }
    else {
        moveFlag = 0;
    }
}

void ccEnemyK::exclusive()
{


    if (wc) {
        wc->ctrl(this);
    }



    if (dc) {
        dc->ctrl(this, 0);
    }
}

void ccEnemyK::note(ccAnmNote* note)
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
