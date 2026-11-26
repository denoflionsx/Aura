// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 966 after 8
#pragma name_counter 900008 after 129
#pragma name_counter 1087 after 212
#pragma name_counter 900091 after 258
#pragma name_counter 1133 after 259
#include "source/enemy_entry.h"
#include "math.h"
#include "source/calc.h"
#include "system/libccs2.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"

class ccEnemyU : public ccEnemy {
public:
    /* 0x340 */ ccEnemyWeaponCtrl* wc;
    /* 0x344 */ ccEnemyDustCtrl* dc;

    ccEnemyU(ccEntry* ent);
    void think();
    void action();
    void moveEU();
    void exclusive();
    void note(ccAnmNote* note);
}; /* size 0x350 */
#ifdef __MWERKS__
typedef char check_size_ccEnemyU[sizeof(ccEnemyU) == 0x350 ? 1 : -1];
#endif

ccChunkName eux1AnmTbl[11] = {
    "ANM_eux1atc0", "", "", "", "", "", "ANM_eux1nut0", "ANM_eux1nut0", "ANM_eux1dmg0", "ANM_eux1dmg0", "ANM_eux1dwn0",
};

ccChunkName eus1AnmTbl[11] = {
    "ANM_eus1atc0", "ANM_eus1atc1", "", "", "ANM_eus1ski0", "", "ANM_eus1nut0", "ANM_eus1mov0", "ANM_eus1dmg0", "ANM_eus1dmg1", "ANM_eus1dwn0",
};

ccChunkName euz1AnmTbl[11] = {
    "ANM_euz1atc0", "ANM_euz1atc1", "ANM_euz1mag0", "ANM_euz1mag0", "", "", "ANM_euz1nut0", "ANM_euz1mov0", "ANM_euz1dmg0", "ANM_euz1dmg1", "ANM_euz1dwn0",
};

ccChunkName eud1AnmTbl[11] = {
    "ANM_eud1atc0", "ANM_eud1atc1", "ANM_eud1mag0", "ANM_eud1mag0", "", "", "ANM_eud1nut0", "ANM_eud1mov0", "ANM_eud1dmg0", "ANM_eud1dmg1", "ANM_eud1dwn0",
};

ccChunkName eug1AnmTbl[11] = {
    "ANM_eug1atc0", "ANM_eug1atc1", "", "", "ANM_eug1ski0", "ANM_eug1ski2", "ANM_eug1nut0", "ANM_eug1mov0", "ANM_eug1dmg0", "ANM_eug1dmg1", "ANM_eug1dwn0",
};

ccChunkName eugaAnmTbl[11] = {
    "ANM_eugaatc0", "ANM_eugaatc1", "", "", "ANM_eugaski0", "ANM_eugaski1", "ANM_euganut0", "ANM_eugamov0", "ANM_eugadmg0", "ANM_eugadmg1", "ANM_eugadwn0",
};

ccChunkName eugzAnmTbl[11] = {
    "ANM_eugzatc0", "ANM_eugzatc1", "ANM_eugzmag0", "ANM_eugzmag0", "ANM_eugzski0", "ANM_eugzski1",
    "ANM_eugznut0", "ANM_eugzmov0", "ANM_eugzdmg0", "ANM_eugzdmg1", "ANM_eugzdwn0",
};

ccChunkName euc1AnmTbl[11] = {
    "ANM_euc1atc0", "ANM_euc1atc1", "ANM_euc1mag0", "ANM_euc1mag0", "", "", "ANM_euc1nut0", "ANM_euc1mov0", "ANM_euc1dmg0", "ANM_euc1dmg1", "ANM_euc1dwn0",
};

static ccEnemyWpInfo eux1WpInfo[1] = {
    { "",
      "OBJ_eux1bdy1",
      0x1992,
      1.0f,
      0.0f,
      0,
      1,
      1,
      { { 0.0f, -50.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo eus1WpInfo[1] = {
    { "",
      "OBJ_t0 r hand",
      0x19D6,
      0.5f,
      -1.0f,
      2,
      12,
      4,
      { { 25.0f, 0.0f, 15.0f, 1.0f }, { 25.0f, 0.0f, 50.0f, 1.0f }, { 25.0f, 0.0f, 75.0f, 1.0f }, { 15.0f, 0.0f, 90.0f, 1.0f } } },
};

static ccEnemyWpInfo euz1WpInfo[1] = {
    { "", "OBJ_euz1han1", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, -70.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo eud1WpInfo[3] = {
    { "",
      "OBJ_eud1swol",
      0xD6,
      1.0f,
      -1.0f,
      2,
      12,
      4,
      { { 15.0f, -75.0f, 0.0f, 1.0f }, { 15.0f, -150.0f, 0.0f, 1.0f }, { 15.0f, -230.0f, 0.0f, 1.0f }, { 0.0f, -265.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r toe0", 0x112, 1.0f, 0.0f, 0, 1, 1, { { 20.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x612, 1.0f, 0.0f, 0, 1, 1, { { 50.0f, -30.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo eug1WpInfo[3] = {
    { "",
      "OBJ_t0 l hand",
      0x18D6,
      1.5f,
      0.0f,
      2,
      16,
      4,
      { { 0.0f, 0.0f, 0.0f, 1.0f }, { 132.0f, -55.0f, 0.0f, 1.0f }, { 210.0f, -70.0f, 0.0f, 1.0f }, { 310.0f, -120.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 r hand",
      0x18D6,
      1.5f,
      0.0f,
      2,
      16,
      4,
      { { 0.0f, 0.0f, 0.0f, 1.0f }, { 132.0f, -55.0f, 0.0f, 1.0f }, { 210.0f, -70.0f, 0.0f, 1.0f }, { 310.0f, -120.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r toe0", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { 50.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo eugaWpInfo[4] = {
    { "", "OBJ_t0 l hand", 0x1992, 1.2f, 0.0f, 0, 1, 1, { { 160.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r hand", 0x1992, 1.2f, 0.0f, 0, 1, 1, { { 160.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r toe0", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 r foot",
      0x1056,
      1.5f,
      0.0f,
      2,
      16,
      4,
      { { -100.0f, -50.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f }, { 50.0f, 50.0f, 0.0f, 1.0f }, { 100.0f, 100.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo eugzWpInfo[6] = {
    { "",
      "OBJ_t0 l forearm",
      0xED6,
      2.0f,
      0.0f,
      2,
      12,
      4,
      { { 255.0f, 0.0f, -50.0f, 1.0f }, { 320.0f, 0.0f, -40.0f, 1.0f }, { 390.0f, 0.0f, -30.0f, 1.0f }, { 460.0f, 0.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 l2 forearm",
      0xED6,
      2.0f,
      0.0f,
      2,
      12,
      4,
      { { 255.0f, -50.0f, 0.0f, 1.0f }, { 320.0f, -40.0f, 0.0f, 1.0f }, { 390.0f, -30.0f, 0.0f, 1.0f }, { 460.0f, 0.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 r forearm",
      0xED6,
      2.0f,
      0.0f,
      2,
      12,
      4,
      { { 255.0f, 0.0f, 50.0f, 1.0f }, { 320.0f, 0.0f, 40.0f, 1.0f }, { 390.0f, 0.0f, 30.0f, 1.0f }, { 460.0f, 0.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_t0 r2 forearm",
      0xED6,
      2.0f,
      0.0f,
      2,
      12,
      4,
      { { 255.0f, -50.0f, 0.0f, 1.0f }, { 320.0f, -40.0f, 0.0f, 1.0f }, { 390.0f, -30.0f, 0.0f, 1.0f }, { 460.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 l toe0", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { 50.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r toe0", 0x1992, 1.0f, 0.0f, 0, 1, 1, { { 50.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo euc1WpInfo[4] = {
    { "", "OBJ_t0 head", 0x1992, 1.2f, 0.0f, 0, 1, 1, { { 20.0f, 100.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 r hand", 0x1992, 1.2f, 0.0f, 0, 1, 1, { { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x612, 0.5f, 0.0f, 0, 1, 1, { { 48.0f, 80.0f, -18.0f, 1.0f } } },
    { "", "OBJ_t0 head", 0x612, 0.5f, 0.0f, 0, 1, 1, { { 48.0f, 80.0f, 18.0f, 1.0f } } },
};

static ccEnemyDustInfo eus1DustInfo[1] = {
    { 10, 8, 30, 8, 48, 56, 2.0f, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo euz1DustInfo[2] = {
    { 10, 8, 30, 8, 16, 32, 2.0f, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
    { 0, 8, 30, 8, 40, 48, 3.0f, 0.0f, { 0.0f, -200.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo eud1DustInfo[2] = {
    { 7, 6, 30, 0, 0, 30, 2.0f, 10.0f, { -60.0f, -100.0f, 0.0f, 1.0f } },
    { 7, 6, 30, 0, 30, 60, 2.0f, 10.0f, { 60.0f, -100.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo eug1DustInfo[3] = {
    { 10, 8, 30, 8, 56, 72, 4.0f, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
    { 7, 6, 30, 0, 0, 60, 3.0f, 10.0f, { 80.0f, -140.0f, 0.0f, 1.0f } },
    { 7, 6, 30, 0, 60, 120, 3.0f, 10.0f, { -80.0f, -140.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo eugzDustInfo[7] = {
    { 10, 8, 30, 8, 56, 72, 4.0f, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },       { 5, 8, 20, 8, 26, 34, 3.0f, 0.0f, { -60.0f, -200.0f, 0.0f, 1.0f } },
    { 5, 8, 20, 8, 39, 48, 3.0f, 0.0f, { -60.0f, -200.0f, 0.0f, 1.0f } },   { 5, 8, 20, 4, 106, 114, 4.0f, 0.0f, { -80.0f, -270.0f, 0.0f, 1.0f } },
    { 5, 8, 20, 4, 106, 114, 4.0f, 0.0f, { 80.0f, -270.0f, 0.0f, 1.0f } },  { 7, 6, 30, 0, 0, 60, 3.0f, 10.0f, { 80.0f, -140.0f, 0.0f, 1.0f } },
    { 7, 6, 30, 0, 60, 120, 3.0f, 10.0f, { -80.0f, -140.0f, 0.0f, 1.0f } },
};

static ccEnemyDustInfo euc1DustInfo[3] = {
    { 10, 8, 30, 8, 60, 76, 4.0f, 0.0f, { 0.0f, 0.0f, 0.0f, 1.0f } },
    { 7, 6, 30, 0, 0, 60, 3.0f, 10.0f, { 180.0f, -220.0f, 0.0f, 1.0f } },
    { 7, 6, 30, 0, 60, 120, 3.0f, 10.0f, { -180.0f, -220.0f, 0.0f, 1.0f } },
};

static void ccDestEnemyU(ccEntryObj* obj);

ccChar* ccEntryEnemyU(ccEntry* ent)
{
    ccEnemy* ew;





    ew = new ccEnemyU(ent);
    return ew;
}

static void ccDestEnemyU(ccEntryObj* obj)
{
    ccEnemyU* gw;
    ccEnemyWeaponCtrl* wc;
    gw = (ccEnemyU*)obj;





    wc = gw->wc;
    ccDeleteEnemyResource(wc);







    ccEnemyDustCtrl* dc = gw->dc;
    ccDeleteEnemyResource(dc);
}

ccEnemyU::ccEnemyU(ccEntry* ent)
{

    initEnemy(ent);


    actNum = 0;
    actCnt = 0;
    anmNumOld = -1;
    anmNum = 6;



    switch (eneId) {
    case 245:
        eneType = 0;
        break;
    case 246:
    case 247:
    case 248:
        eneType = 1;
        break;
    case 249:
    case 250:
    case 251:
        eneType = 2;
        break;
    case 252:
    case 253:
    case 254:
    case 255:
    case 256:
    case 257:
        eneType = 3;
        break;
    case 258:
    case 259:
    case 260:
    case 261:
        eneType = 4;
        break;

    case 262:
        eneType = 5;
        break;

    case 263:
    case 264:
    case 265:
    case 266:
        eneType = 6;
        break;
    }





    wc = 0;
    switch (eneType) {


    case 0:
        wc = new ccEnemyWeaponCtrl(1, eux1WpInfo, this);
        break;


    case 1:
        wc = new ccEnemyWeaponCtrl(1, eus1WpInfo, this);
        break;


    case 2:
        wc = new ccEnemyWeaponCtrl(1, euz1WpInfo, this);
        break;



    case 3:
        wc = new ccEnemyWeaponCtrl(3, eud1WpInfo, this);
        break;


    case 4:
        switch (eneId) {



        case 258:
        case 260:
        case 261:
            wc = new ccEnemyWeaponCtrl(3, eug1WpInfo, this);
            break;



        case 259:
            wc = new ccEnemyWeaponCtrl(4, eugaWpInfo, this);
            break;
        }
        break;



    case 5:
        wc = new ccEnemyWeaponCtrl(6, eugzWpInfo, this);
        break;



    case 6:
        wc = new ccEnemyWeaponCtrl(4, euc1WpInfo, this);
        break;
    }






    dc = 0;
    switch (eneType) {
    case 1:
        dc = new ccEnemyDustCtrl(1, eus1DustInfo, this);
        break;
    case 2:
        dc = new ccEnemyDustCtrl(2, euz1DustInfo, this);
        break;
    case 3:
        dc = new ccEnemyDustCtrl(2, eud1DustInfo, this);
        break;
    case 4:
        dc = new ccEnemyDustCtrl(3, eug1DustInfo, this);
        break;
    case 5:
        dc = new ccEnemyDustCtrl(7, eugzDustInfo, this);
        break;
    case 6:
        dc = new ccEnemyDustCtrl(3, euc1DustInfo, this);
        break;
    }




    destFunc = ccDestEnemyU;
}

void ccEnemyU::think()
{

    defaultThink();
}

void ccEnemyU::action()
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








    moveEU();




    if (anmNum == 7) {
        moveFlag = 1;
    }
    else {
        moveFlag = 0;
    }
}

void ccEnemyU::moveEU()
{
    int* ldircP;
    int ldirc;
    int lrnd;
    int le;
    float ls;
    float ldo;
    float lmd;
    float ldd;
    float lsp;
    float lrd;
    ldircP = (int*)&targetDirc;
    ldirc = *ldircP;

    lrnd = ccRand() & 3;


    ldirc >>= lrnd + 18;
    ldirc <<= lrnd + 18;

    *ldircP = ldirc;






    switch (actNum) {
    case 0:
#pragma stale_hascall(0, 0, 0, 1, 0, 1)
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

#pragma stale_hascall(0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1, 1)



        switch (eneType) {
        case 0:
        case 1:
            actFollow(targetDirc, 0.05f, 0.5f * maxSpd, 0.03f, 1.0f);
            break;
        case 2:
        case 3:
            actFollow(targetDirc, 0.02f, 0.5f * maxSpd, 0.03f, 0.8f);
            break;
        case 4:
        case 5:
        case 6:
            actFollow(targetDirc, 0.005f, 0.5f * maxSpd, 0.03f, 0.6f);
            break;
        }

        ccSetRad(&dirc[2], mdirc[2], 0.05f);

        break;
    case 3:

        if (targetFlag) {
            actFollow(targetDirc, 0.03f, maxSpd, 0.02f, 1.0f);
        }
        break;
    case 1:






        switch (eneType) {
        case 0:
        case 1:
        case 2:


            actEscape();
            break;
        case 3:
        case 4:
        case 5:
        case 6:







            if (actCnt == 0) {
                optFlag0 = ccRand() & 1;
                optFlag1 = ccRand() & 1;
            }
            if (optFlag0 == 0) {

                le = 2;
                ls = 0.8f;








                if (actCnt == 0) {

                    lmd = mdirc[2];
                    ldd = dirc[2];
                    lsp = speed;
                    actEscape(le, ls);


                    if (mdirc[2] > lmd) {
                        lrd = 1.0f;
                    }
                    else {
                        lrd = -1.0f;
                    }

                    mdirc[2] = lmd;
                    dirc[2] = ldd;
                    speed = lsp;


                    ldo = ccRandF(2.3561945f, 2.3561945f);
                    if (ldo < 0.0f) {
                        ldo *= -1.0f;
                    }

                    ldo *= lrd;

                    mdirc[2] = ccPiLimit(mdirc[2] + ldo);
                }
            }
            else {
                le = 1;
                ls = 0.8f;
            }
            actEscape(le, ls);
            break;
        }


        break;
    case 4:


        actFollow(baseDirc, 0.06f, 0.5f * maxSpd, 0.1f, 1.0f);
        break;
    case 5:


        if (targetFlag) {
#pragma stale_hascall(0, 1)
            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 1.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 6:


        if (targetFlag) {





            switch (eneId) {
            case 245:
                if (atkCnt == 0) {
                    dirc[2] = mdirc[2] = targetDirc;
                }



                if (atkCnt < 32 && targetDist > tParam->atkRangeA) {

                    actFollow(targetDirc, 0.08f, 1.5f * maxSpd, 0.3f, 0.0f);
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






    switch (eneId) {
    case 245:
        switch (actNum) {
        case 6:




            if (atkNum == 0 || atkNum == 1) {

                radCnt = DEG2RAD(RAD2DEG(radCnt) + 0x123);
            }
            break;
        case 8:
        case 9:



            ccSetDist(&zoffs, 0.0f, 0.08f);
            break;
        default:


            radCnt = DEG2RAD(RAD2DEG(radCnt) + 0x248);
            zoffs = 80.0f + 30.0f * sinf(radCnt);
            break;
        }
        break;
    }
}

void ccEnemyU::exclusive()
{


    if (wc) {
        wc->ctrl(this);
    }



    if (dc) {
        dc->ctrl(this, 0);
    }
}

void ccEnemyU::note(ccAnmNote* note)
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
