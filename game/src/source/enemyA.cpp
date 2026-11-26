// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 966 after 8
#pragma name_counter 900008 after 119
#pragma name_counter 1077 after 196
#pragma name_counter 900085 after 274
#pragma name_counter 1155 after 276
#include "source/enemy_entry.h"
#include "source/calc.h"
#include "system/libccs2.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"

class ccEnemyA : public ccEnemy {
public:
    /* 0x340 */ ccEnemyWeaponCtrl* wc;
    /* 0x344 */ ccEnemyDustCtrl* dc;

    ccEnemyA(ccEntry* ent);
    void think();
    void action();
    void exclusive();
    void note(ccAnmNote* note);
}; /* size 0x350 */
#ifdef __MWERKS__
typedef char check_size_ccEnemyA[sizeof(ccEnemyA) == 0x350 ? 1 : -1];
#endif

ccChunkName eax1AnmTbl[11] = {
    "ANM_eax1atc0", "", "", "", "", "", "ANM_eax1nut0", "ANM_eax1mov0", "ANM_eax1dmg0", "ANM_eax1dmg0", "ANM_eax1dwn0",
};

ccChunkName eag1AnmTbl[11] = {
    "ANM_eag1atc0", "ANM_eag1atc1", "", "", "", "", "ANM_eag1nut0", "ANM_eag1mov0", "ANM_eag1dmg0", "ANM_eag1dmg1", "ANM_eag1dwn0",
};

ccChunkName eagaAnmTbl[11] = {
    "ANM_eagaatc0", "ANM_eagaatc1", "", "", "ANM_eagaski0", "", "ANM_eaganut0", "ANM_eagamov0", "ANM_eagadmg0", "ANM_eagadmg1", "ANM_eagadwn0",
};

ccChunkName eagbAnmTbl[11] = {
    "ANM_eagbatc0", "ANM_eagbatc1", "", "", "ANM_eagbski0", "", "ANM_eagbnut0", "ANM_eagbmov0", "ANM_eagbdmg0", "ANM_eagbdmg1", "ANM_eagbdwn0",
};

ccChunkName eac1AnmTbl[11] = {
    "ANM_eac1atc0", "", "ANM_eac1mag0", "ANM_eac1mag0", "", "", "ANM_eac1nut0", "ANM_eac1mov0", "ANM_eac1dmg0", "ANM_eac1dmg1", "ANM_eac1dwn0",
};

ccChunkName ea11AnmTbl[11] = {
    "ANM_ea11atc0", "ANM_ea11atc1", "ANM_ea11mag0", "ANM_ea11mag0", "", "", "ANM_ea11nut0", "ANM_ea11mov0", "ANM_ea11dmg0", "ANM_ea11dmg1", "ANM_ea11dwn0",
};

ccChunkName eak1AnmTbl[11] = {
    "ANM_eak1atc0", "ANM_eak1atc1", "ANM_eak1mag0", "ANM_eak1mag0", "", "", "ANM_eak1nut0", "ANM_eak1mov0", "ANM_eak1dmg0", "ANM_eak1dmg1", "ANM_eak1dwn0",
};

static ccEnemyWpInfo eax1WpInfo[2] = {
    { "", "OBJ_eax1body", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { 100.0f, 50.0f, 100.0f, 1.0f } } },
    { "", "OBJ_eax1body", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { -100.0f, 50.0f, 100.0f, 1.0f } } },
};

static ccEnemyWpInfo eag1WpInfo[2] = {
    { "", "OBJ_eag1arm01", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, -310.0f, 1.0f } } },
    { "", "OBJ_eag1arm0", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, -310.0f, 1.0f } } },
};

static ccEnemyWpInfo eagaWpInfo[2] = {
    { "", "OBJ_eagaarm1", 0x1992, 1.2f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, -310.0f, 1.0f } } },
    { "", "OBJ_eagaarm0", 0x1992, 1.2f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, -310.0f, 1.0f } } },
};

static ccEnemyWpInfo eagbWpInfo[2] = {
    { "", "OBJ_eagbarm1", 0x1992, 1.2f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, -310.0f, 1.0f } } },
    { "", "OBJ_eagbarm0", 0x1992, 1.2f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, -310.0f, 1.0f } } },
};

static ccEnemyWpInfo eac1WpInfo[2] = {
    { "", "OBJ_t0 r hand", 0x1F92, 1.5f, 0.0f, 0, 1, 1, { { 100.0f, -40.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 l hand", 0x1F92, 1.5f, 0.0f, 0, 1, 1, { { 100.0f, -40.0f, -0.0f, 1.0f } } },
};

static ccEnemyWpInfo ea11WpInfo[2] = {
    { "",
      "OBJ_t0 l hand",
      0x1FD6,
      1.0f,
      -1.0f,
      2,
      12,
      4,
      { { 5.0f, 0.0f, 10.0f, 1.0f }, { 36.0f, 0.0f, 23.0f, 1.0f }, { 187.0f, 0.0f, 12.0f, 1.0f }, { 210.0f, 0.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 r hand",
      0x1FD6,
      1.0f,
      -1.0f,
      2,
      12,
      4,
      { { 5.0f, 0.0f, 10.0f, 1.0f }, { 36.0f, 0.0f, 23.0f, 1.0f }, { 187.0f, 0.0f, 12.0f, 1.0f }, { 210.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo eak1WpInfo[6] = {
    { "",
      "OBJ_eak1dri01",
      0xDE,
      1.5f,
      -1.0f,
      2,
      24,
      4,
      { { 150.0f, 0.0f, -100.0f, 1.0f }, { 225.0f, 80.0f, 0.0f, 1.0f }, { 300.0f, 0.0f, 40.0f, 1.0f }, { 550.0f, -20.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_eak1dri0",
      0xDE,
      1.5f,
      -1.0f,
      2,
      24,
      4,
      { { -150.0f, 0.0f, 100.0f, 1.0f }, { -225.0f, 80.0f, 0.0f, 1.0f }, { -300.0f, 0.0f, 40.0f, 1.0f }, { -550.0f, -20.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_eak1spi0",
      0x15E,
      1.5f,
      -0.5f,
      2,
      64,
      4,
      { { 230.0f, 230.0f, 100.0f, 1.0f }, { -200.0f, 120.0f, -120.0f, 1.0f }, { -100.0f, 70.0f, -260.0f, 1.0f }, { 0.0f, 0.0f, -420.0f, 1.0f } } },
    { "",
      "OBJ_eak1spi1",
      0x12E,
      1.5f,
      0.0f,
      3,
      14,
      4,
      { { -450.0f, 450.0f, -90.0f, 1.0f }, { -300.0f, 300.0f, -200.0f, 1.0f }, { -150.0f, 150.0f, -310.0f, 1.0f }, { 0.0f, 0.0f, -420.0f, 1.0f } } },
    { "",
      "OBJ_eak1dri01",
      0x65E,
      1.5f,
      -1.0f,
      2,
      24,
      4,
      { { 150.0f, 0.0f, -80.0f, 1.0f }, { 320.0f, 50.0f, 0.0f, 1.0f }, { 540.0f, 0.0f, 0.0f, 1.0f }, { 560.0f, 0.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_eak1dri0",
      0x65E,
      1.5f,
      -1.0f,
      2,
      24,
      4,
      { { -150.0f, 0.0f, -80.0f, 1.0f }, { -320.0f, 50.0f, 0.0f, 1.0f }, { -540.0f, 0.0f, 0.0f, 1.0f }, { -560.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyDustInfo eag1DustInfo[3] = {
    { 10, 8, 30, 8, 8, 24, 4.0f, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
    { 7, 8, 30, 0, 0, 30, 3.0f, 40.0f, { 140.0f, -180.0f, 0.0f, 1.0f } },
    { 7, 8, 30, 0, 30, 60, 3.0f, 40.0f, { -140.0f, -180.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo eac1DustInfo[4] = {
    { 10, 8, 30, 4, 24, 30, 4.0f, 0.0f, { 0.0f, 200.0f, 0.0f, 1.0f } },
    { 0, 8, 20, 2, 26, 28, 3.0f, 10.0f, { 0.0f, -750.0f, 0.0f, 1.0f } },
    { 7, 6, 30, 0, 0, 50, 3.0f, 30.0f, { -140.0f, -180.0f, 0.0f, 1.0f } },
    { 7, 6, 30, 0, 50, 100, 3.0f, 30.0f, { 140.0f, -180.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo ea11DustInfo[1] = {
    { 10, 8, 30, 8, 24, 39, 4.0f, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo eak1DustInfo[4] = {
    { 10, 8, 30, 8, 56, 96, 4.0f, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
    { 0, 6, 20, 8, 8, 48, 3.0f, 0.0f, { 100.0f, -350.0f, 0.0f, 1.0f } },
    { 0, 6, 20, 8, 8, 48, 3.0f, 0.0f, { -100.0f, -350.0f, 0.0f, 1.0f } },
    { 1, 8, 20, 8, 24, 88, 3.0f, 10.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
};

static void ccDestEnemyA(ccEntryObj* obj);

ccChar* ccEntryEnemyA(ccEntry* ent)
{

    ccEnemy* ew;

    ew = new ccEnemyA(ent);
    return ew;
}

static void ccDestEnemyA(ccEntryObj* obj)
{
    ccEnemyA* gw;
    ccEnemyWeaponCtrl* wc;
    gw = (ccEnemyA*)obj;





    wc = gw->wc;
    ccDeleteEnemyResource(wc);







    ccEnemyDustCtrl* dc = gw->dc;
    ccDeleteEnemyResource(dc);
}

ccEnemyA::ccEnemyA(ccEntry* ent)
{

    initEnemy(ent);


    actNum = 0;
    actCnt = 0;

    anmNumOld = -1;
    anmNum = 6;
    anmFlag = 1;
    frameNum = 0xFFFF;



    switch (eneId) {
    case 48:
        eneType = 0;
        break;
    case 49:
    case 50:
    case 51:
        eneType = 1;
        break;
    case 52:
    case 53:
    case 54:
    case 55:
        eneType = 2;
        break;
    case 56:
    case 57:
    case 58:
    case 59:
    case 60:
        eneType = 3;
        break;
    case 61:
    case 62:
    case 63:
    case 64:
    case 65:
        eneType = 4;
        break;
    }





























    wc = 0;
    switch (eneId) {



    case 48:
        wc = new ccEnemyWeaponCtrl(2, eax1WpInfo, this);
        break;



    case 49:
        wc = new ccEnemyWeaponCtrl(2, eag1WpInfo, this);
        break;



    case 50:
        wc = new ccEnemyWeaponCtrl(2, eagaWpInfo, this);
        break;



    case 51:
        wc = new ccEnemyWeaponCtrl(2, eagbWpInfo, this);
        break;



    case 52:
    case 53:
    case 54:
    case 55:
        wc = new ccEnemyWeaponCtrl(2, eac1WpInfo, this);
        break;



    case 56:
    case 57:
    case 58:
    case 59:
    case 60:
        wc = new ccEnemyWeaponCtrl(2, ea11WpInfo, this);
        break;



    case 61:
    case 62:
    case 63:
    case 64:
    case 65:
        wc = new ccEnemyWeaponCtrl(6, eak1WpInfo, this);
        break;
    }






    dc = 0;
    switch (eneType) {
    case 1:
        dc = new ccEnemyDustCtrl(3, eag1DustInfo, this);
        break;
    case 2:
        dc = new ccEnemyDustCtrl(4, eac1DustInfo, this);
        break;
    case 3:
        dc = new ccEnemyDustCtrl(1, ea11DustInfo, this);
        break;
    case 4:
        dc = new ccEnemyDustCtrl(4, eak1DustInfo, this);
        break;
    }




    destFunc = ccDestEnemyA;
}

void ccEnemyA::think()
{

    defaultThink();
}

void ccEnemyA::action()
{
    int le;
    float ls;


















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

            ccSetRadDisperse(&targetDirc, 0.7853982f);
        }
        actFollow(targetDirc, 0.01f, 0.6f * maxSpd, 0.06f, 1.0f);
        break;
    case 3:



        if (actCnt == 0) {
            anmNum = 7;
        }

        if (targetFlag) {

            actFollow(targetDirc, 0.03f, maxSpd, 0.02f, 1.5f);
        }
        break;
    case 1:


        if (actCnt == 0) {
            anmNum = 7;

            optFlag0 = ccRand() & 1;
            optFlag1 = ccRand() & 1;
        }






        if (eneType == 0) {

            actEscape();
        }
        else {



            switch (eneType) {
            case 1:
                if (!optFlag0) {
                    le = 0;
                }
                else {
                    le = 2;
                }
                ls = 0.8f;
                break;
            case 2:
                if (!optFlag0) {
                    le = 0;
                }
                else {
                    le = 2;
                }
                ls = 0.6f;
                break;
            case 3:

                if (!optFlag0) {
                    le = 1;
                }
                else {
                    le = 2;
                }
                ls = 0.8f;
                break;
            case 4:






                le = 1;
                ls = 1.0f;
                break;
            }

            actEscape(le, ls);
        }

        break;
    case 4:

        if (actCnt == 0) {
            anmNum = 7;
        }

#pragma stale_hascall(0, 1)

        actFollow(baseDirc, 0.01f, 0.6f * maxSpd, 0.06f, 0.0f);
        break;
    case 5:
#pragma stale_hascall(0, 0, 0, 1)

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
#pragma stale_hascall(0, 0, 1)
            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
        }
        break;
    case 7:


        if (actCnt == 0) {

            anmNum = (ccRand() & 1) + 8;
        }

        if (anmFlag) {

            actionFlag = 1;
        }
#pragma stale_hascall(0, 1)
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

void ccEnemyA::exclusive()
{


    if (wc) {
        wc->ctrl(this);
    }



    if (dc) {
        dc->ctrl(this, 0);
    }
}

void ccEnemyA::note(ccAnmNote* note)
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
