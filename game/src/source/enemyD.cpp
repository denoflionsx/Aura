// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 966 after 8
#pragma name_counter 900008 after 95
#pragma name_counter 1053 after 152
#pragma name_counter 900065 after 208
#pragma name_counter 1109 after 209
#pragma name_counter 900066 after 284
#pragma name_counter 1184 after 285
#include "source/enemy_entry.h"
#include "source/calc.h"
#include "system/libccs2.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"

class ccEnemyD : public ccEnemy {
public:
    /* 0x340 */ ccEnemyWeaponCtrl* wc;
    /* 0x344 */ ccEnemyDustCtrl* dc;

    ccEnemyD(ccEntry* ent);
    void think();
    void action();
    void moveED();
    void moveEDD();
    void exclusive();
    void note(ccAnmNote* note);
}; /* size 0x350 */
#ifdef __MWERKS__
typedef char check_size_ccEnemyD[sizeof(ccEnemyD) == 0x350 ? 1 : -1];
#endif

ccChunkName edx1AnmTbl[11] = {
    "ANM_edx1atc0", "", "", "", "", "", "ANM_edx1nut0", "ANM_edx1nut0", "ANM_edx1dmg0", "ANM_edx1dmg0", "ANM_edx1dwn0",
};

ccChunkName edi1AnmTbl[11] = {
    "ANM_edi1atc0", "ANM_edi1atc1", "ANM_edi1mag0", "ANM_edi1mag0", "", "", "ANM_edi1nut0", "ANM_edi1mov0", "ANM_edi1dmg0", "ANM_edi1dmg1", "ANM_edi1dwn0",
};

ccChunkName edd1AnmTbl[11] = {
    "ANM_edd1atc0", "ANM_edd1atc1", "ANM_edd1mag0", "ANM_edd1mag0", "", "", "ANM_edd1nut0", "ANM_edd1mov0", "ANM_edd1dmg0", "ANM_edd1dmg1", "ANM_edd1dwn0",
};

ccChunkName edv1AnmTbl[11] = {
    "ANM_edv1atc0", "ANM_edv1atc1", "ANM_edv1mag0", "ANM_edv1mag0", "ANM_edv1ski0", "", "ANM_edv1nut0", "ANM_edv1mov0", "ANM_edv1dmg0", "ANM_edv1dmg1", "ANM_edv1dwn0",
};

ccChunkName ede1AnmTbl[11] = {
    "ANM_ede1atc0", "", "ANM_ede1mag0", "ANM_ede1mag0", "", "", "ANM_ede1nut0", "ANM_ede1mov0", "ANM_ede1dmg0", "ANM_ede1dmg1", "ANM_ede1dwn0",
};

static ccEnemyWpInfo edx1WpInfo[1] = {
    { "", "OBJ_edx1bod1", 0x1F92, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, -100.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo edi1WpInfo[2] = {
    { "",
      "OBJ_ediaxe0",
      0x19D6,
      1.0f,
      0.0f,
      2,
      16,
      4,
      { { -12.0f, 72.0f, 0.0f, 1.0f }, { -60.0f, -40.0f, 0.0f, 1.0f }, { -70.0f, -120.0f, 0.0f, 1.0f }, { -50.0f, -180.0f, 0.0f, 1.0f } } },
    { "", "OBJ_edi1shld", 0x1F92, 0.8f, 0.0f, 0, 1, 1, { { 0.0f, -35.0f, -17.0f, 1.0f } } },
};

static ccEnemyWpInfo edd1WpInfo[4] = {
    { "",
      "OBJ_wingl6",
      0x1FDE,
      1.5f,
      -0.5f,
      3,
      12,
      4,
      { { -70.0f, 0.0f, 145.0f, 1.0f }, { -15.0f, 0.0f, 60.0f, 1.0f }, { -15.0f, 0.0f, -60.0f, 1.0f }, { -70.0f, 0.0f, -145.0f, 1.0f } } },
    { "",
      "OBJ_wingr6",
      0x1FDE,
      1.5f,
      -0.5f,
      3,
      12,
      4,
      { { 70.0f, 0.0f, -145.0f, 1.0f }, { 15.0f, 0.0f, -60.0f, 1.0f }, { 15.0f, 0.0f, 60.0f, 1.0f }, { 70.0f, 0.0f, 145.0f, 1.0f } } },
    { "",
      "OBJ_wingl6",
      0x1FC6,
      1.0f,
      -0.5f,
      3,
      12,
      4,
      { { -330.0f, 0.0f, 100.0f, 1.0f }, { -230.0f, 0.0f, 50.0f, 1.0f }, { -130.0f, 0.0f, 0.0f, 1.0f }, { -70.0f, 0.0f, -145.0f, 1.0f } } },
    { "",
      "OBJ_wingr6",
      0x1FC6,
      1.0f,
      -0.5f,
      3,
      12,
      4,
      { { 330.0f, 0.0f, -100.0f, 1.0f }, { 230.0f, 0.0f, -50.0f, 1.0f }, { 130.0f, 0.0f, 0.0f, 1.0f }, { 70.0f, 0.0f, 145.0f, 1.0f } } },
};

static ccEnemyWpInfo edv1WpInfo[3] = {
    { "", "OBJ_t0 l hand", 0x1F92, 1.0f, 0.0f, 0, 1, 1, { { 20.0f, 20.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r hand", 0x1F92, 1.0f, 0.0f, 0, 1, 1, { { 20.0f, 20.0f, 0.0f, 1.0f } } },
    { "", "OBJ_edv1coff", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, -270.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo ede1WpInfo[6] = {
    { "", "OBJ_ede1body", 0x1992, 2.0f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 150.0f, 1.0f } } },
    { "", "OBJ_ede1body", 0x612, 2.0f, 0.0f, 0, 1, 1, { { 0.0f, 510.0f, 300.0f, 1.0f } } },
    { "", "OBJ_ede1body", 0x612, 1.5f, 0.0f, 0, 1, 1, { { -120.0f, 220.0f, 150.0f, 1.0f } } },
    { "", "OBJ_ede1body", 0x612, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, 120.0f, 120.0f, 1.0f } } },
    { "",
      "OBJ_dummy02",
      0x61E,
      2.0f,
      -1.0f,
      2,
      24,
      4,
      { { -300.0f, 0.0f, 0.0f, 1.0f }, { -200.0f, 0.0f, 0.0f, 1.0f }, { -100.0f, 0.0f, 0.0f, 1.0f }, { 100.0f, 0.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_dummy03",
      0x61E,
      2.0f,
      -1.0f,
      2,
      24,
      4,
      { { -300.0f, 0.0f, 0.0f, 1.0f }, { -200.0f, 0.0f, 0.0f, 1.0f }, { -100.0f, 0.0f, 0.0f, 1.0f }, { 100.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyDustInfo edi1DustInfo[2] = {
    { 10, 8, 30, 8, 20, 28, 2.0f, 0.0f, { 0.0f, 100.0f, 0.0f, 1.0f } },
    { 0, 3, 20, 2, 30, 34, 2.5f, 0.0f, { 0.0f, -300.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo edd1DustInfo[3] = {
    { 10, 8, 30, 4, 32, 39, 5.0f, 0.0f, { 0.0f, 200.0f, 0.0f, 1.0f } },
    { 6, 8, 20, 0, 0, 40, 3.5f, 80.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
    { 7, 8, 20, 0, 0, 40, 3.5f, 80.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo edv1DustInfo[1] = {
    { 1, 3, 20, 2, 38, 40, 4.0f, 0.0f, { 0.0f, -200.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo ede1DustInfo[6] = {
    { 10, 8, 30, 4, 40, 48, 4.0f, 0.0f, { -10.0f, 280.0f, 0.0f, 1.0f } }, { 10, 8, 8, 4, 88, 92, 5.0f, 0.0f, { 56.0f, -100.0f, 0.0f, 1.0f } },
    { 0, 8, 30, 4, 38, 46, 4.5f, 0.0f, { 0.0f, -350.0f, 0.0f, 1.0f } },   { 6, 8, 25, 2, 42, 44, 4.0f, 100.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
    { 6, 8, 25, 2, 113, 115, 4.0f, 100.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },  { 7, 12, 30, 0, 0, 60, 4.0f, 100.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
};

static void ccDestEnemyD(ccEntryObj* obj);

ccChar* ccEntryEnemyD(ccEntry* ent)
{

    ccEnemy* ew;

    ew = new ccEnemyD(ent);
    return ew;
}

static void ccDestEnemyD(ccEntryObj* obj)
{
    ccEnemyD* gw;
    ccEnemyWeaponCtrl* wc;
    gw = (ccEnemyD*)obj;





    wc = gw->wc;
    ccDeleteEnemyResource(wc);







    ccEnemyDustCtrl* dc = gw->dc;
    ccDeleteEnemyResource(dc);
}

ccEnemyD::ccEnemyD(ccEntry* ent)
{

    initEnemy(ent);


    actNum = 0;
    actCnt = 0;
    anmNumOld = -1;
    anmNum = 6;



    switch (eneId) {
    case 89:
        eneType = 0;
        break;
    case 90:
    case 91:
    case 92:
        eneType = 1;
        break;
    case 93:
    case 94:
    case 95:
    case 96:
        eneType = 2;
        break;
    case 97:
    case 98:
    case 99:
        eneType = 3;
        break;
    case 100:
    case 101:
    case 102:
    case 103:
        eneType = 4;
        break;
    }





    wc = 0;
    switch (eneType) {



    case 0:
        wc = new ccEnemyWeaponCtrl(1, edx1WpInfo, this);
        break;



    case 1:
        wc = new ccEnemyWeaponCtrl(2, edi1WpInfo, this);
        break;




    case 2:
        wc = new ccEnemyWeaponCtrl(4, edd1WpInfo, this);
        break;



    case 3:
        wc = new ccEnemyWeaponCtrl(3, edv1WpInfo, this);
        break;


    case 4:
        wc = new ccEnemyWeaponCtrl(6, ede1WpInfo, this);
        break;
    }






    dc = 0;
    switch (eneType) {

    case 1:
        dc = new ccEnemyDustCtrl(2, edi1DustInfo, this);
        break;

    case 2:
        dc = new ccEnemyDustCtrl(3, edd1DustInfo, this);
        break;

    case 3:
        dc = new ccEnemyDustCtrl(1, edv1DustInfo, this);
        break;

    case 4:
        dc = new ccEnemyDustCtrl(6, ede1DustInfo, this);
        break;
    }




    destFunc = ccDestEnemyD;
}

void ccEnemyD::think()
{

    defaultThink();
}

void ccEnemyD::action()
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







    switch (eneType) {
    default:
    case 0:
    case 1:
    case 3:
        moveED();
        break;
    case 2:
    case 4:


        moveEDD();
        break;
    }




    if (anmNum == 7) {
        moveFlag = 1;
    }



    else if (eneType == 0 && anmNum == 0) {
        moveFlag = 2;
    }
    else {
        moveFlag = 0;
    }
}

void ccEnemyD::moveED()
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
#pragma stale_hascall(0, 0, 0, 0, 0, 1)
        if (!(actCnt & 0xF)) {
            ccSetRadDisperse(&targetDirc, 1.5707964f);
        }
        actFollow(targetDirc, 0.01f, 0.5f * maxSpd, 0.06f, 1.0f);
        break;
    case 3:
#pragma stale_hascall(0, 1)
        if (targetFlag) {
            actFollow(targetDirc, 0.03f, maxSpd, 0.02f, 1.0f);
        }
        break;
    case 1:

































        actEscape();

        break;
    case 4:
#pragma stale_hascall(0, 0, 1, 1)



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




            switch (eneId) {
            case 89:
#pragma stale_hascall(0, 0, 1, 0, 1, 0, 0, 0, 1)





                if (atkCnt < 48 && targetDist > 200.0f) {
                    actFollow(targetDirc, 0.08f, 30.0f, 0.3f, 0.0f);
                }
                else {
                    actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
                }
                break;
            default:
#pragma stale_hascall(0, 0, 1)
                actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
                break;
            }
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

void ccEnemyD::moveEDD()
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
#pragma stale_hascall(0, 0, 0, 0, 0, 1)
        if (!(actCnt & 0xF)) {
            ccSetRadDisperse(&targetDirc, 1.5707964f);
        }
        actFollow(targetDirc, 0.004f, 0.6f * maxSpd, 0.2f, 1.0f);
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

        switch (optFlag0) {
        case 0:
            ls = 0.8f;
            actEscape(2, ls);
            break;
        case 1:
            ls = 0.8f;
            actEscape(1, ls);
            break;
        }


        break;
    case 4:

        actFollow(baseDirc, 0.04f, 0.6f * maxSpd, 0.3f, 1.0f);
        break;
    case 5:
#pragma stale_hascall(1, 0, 0, 1)
        if (targetFlag) {
            actFollow(targetDirc, 0.125f, 0.0f, 0.3f, 0.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 6:

        if (targetFlag) {
            actFollow(targetDirc, 0.125f, 0.0f, 0.3f, 0.0f);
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

void ccEnemyD::exclusive()
{


    if (wc) {
        wc->ctrl(this);
    }



    if (dc) {
        dc->ctrl(this, 0);
    }







    switch (eneType) {
    case 3:
        switch (actNum) {
        case 8:
        case 9:

#pragma stale_hascall(0, 1)
            ccSetDist(&zoffs, -50.0f, 0.08f);
            break;


        default:
            ccSetDist(&zoffs, 0.0f, 0.2f);
            break;
        }
        break;
    }
}

void ccEnemyD::note(ccAnmNote* note)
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
