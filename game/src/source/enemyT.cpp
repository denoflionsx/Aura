// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 967 after 8
#pragma name_counter 900008 after 53
#pragma name_counter 1012 after 83
#pragma name_counter 900038 after 200
#pragma name_counter 1129 after 202
#include "source/enemy_entry.h"
#include "source/calc.h"
#include "system/libccs2.h"
#include "source/enemy.h"
#include "source/enemy_cleanup.h"

class ccEnemyT : public ccEnemy {
public:
    /* 0x340 */ ccEnemyWeaponCtrl* wc;
    /* 0x344 */ ccEnemyDustCtrl* dc;

    ccEnemyT(ccEntry* ent);
    void think();
    void action();
    void exclusive();
    void note(ccAnmNote* note);
}; /* size 0x350 */
#ifdef __MWERKS__
typedef char check_size_ccEnemyT[sizeof(ccEnemyT) == 0x350 ? 1 : -1];
#endif

#pragma align(8)
ccChunkName etx1AnmTbl[13] = {
    "ANM_etx1atc0", "", "", "", "", "", "ANM_etx1nut0", "ANM_etx1nut0", "ANM_etx1dmg0", "ANM_etx1dmg0", "ANM_etx1dwn0", "", "",
};

ccChunkName etn1AnmTbl[13] = {
    "ANM_etn1atc0", "", "ANM_etn1mag0", "ANM_etn1mag0", "", "", "ANM_etn1nut0", "ANM_etn1mov0", "ANM_etn1dmg0", "ANM_etn1dmg0", "ANM_etn1dwn0", "ANM_etn1nut1",
    "ANM_etn1nut2",
};
#pragma align

static ccEnemyWpInfo etx1WpInfo[1] = {
    { "",
      "EXT_etx1bod1",
      0x1992,
      1.0f,
      0.0f,
      0,
      1,
      1,
      { { 0.0f, -50.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyWpInfo etn1WpInfo[2] = {
    { "",
      "OBJ_etn1bod1",
      0x1992,
      1.0f,
      0.0f,
      0,
      1,
      1,
      { { 0.0f, -150.0f, 80.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f } } },
    { "",
      "OBJ_etn1bod1",
      0x612,
      1.0f,
      0.0f,
      0,
      1,
      1,
      { { 0.0f, -20.0f, 80.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f } } },
};

static ccEnemyDustInfo etn1DustInfo[1] = {
    { 10, 3, 20, 1, 20, 20, 3.0f, 0.0f, { 0.0f, 100.0f, 0.0f, 1.0f } },
};

static void ccDestEnemyT(ccEntryObj* obj);

ccChar* ccEntryEnemyT(ccEntry* ent)
{

    ccEnemy* ew;

    ew = new ccEnemyT(ent);
    return ew;
}

static void ccDestEnemyT(ccEntryObj* obj)
{
    ccEnemyT* gw;
    ccEnemyWeaponCtrl* wc;
    gw = (ccEnemyT*)obj;





    wc = gw->wc;
    ccDeleteEnemyResource(wc);







    ccEnemyDustCtrl* dc = gw->dc;
    ccDeleteEnemyResource(dc);
}

ccEnemyT::ccEnemyT(ccEntry* ent)
{

    initEnemy(ent);


    actNum = 0;
    actCnt = 0;
    anmNumOld = -1;
    anmNum = 6;



    switch (eneId) {
    case 239:
        eneType = 0;
        break;
    case 240:
    case 241:
    case 242:
    case 243:
    case 244:
        eneType = 1;
        break;
    }





    wc = 0;
    switch (eneType) {


    case 0:
        wc = new ccEnemyWeaponCtrl(1, etx1WpInfo, this);
        break;


    case 1:
        wc = new ccEnemyWeaponCtrl(2, etn1WpInfo, this);
        break;
    }






    dc = 0;
    switch (eneType) {

    case 1:
        dc = new ccEnemyDustCtrl(1, etn1DustInfo, this);
        break;
    }




    destFunc = ccDestEnemyT;
}

void ccEnemyT::think()
{

    defaultThink();
}

void ccEnemyT::action()
{



    switch (actNum) {
    case 0:




        switch (eneType) {
        case 0:
            if (actCnt == 0) {
                anmNum = 6;
            }
            break;
        case 1:

            if (actCnt == 0) {
                if (anmNumOld == 7) {
                    anmNum = 12;
                }
                else {
                    anmNum = 6;
                }
            }

            if (anmNumOld == 12 && anmFlag) {
                anmNum = 6;
            }
            break;
        }

#pragma stale_hascall(0, 0, 0, 0, 0, 1)
        if (targetFlag) {
            actFollow(targetDirc, 0.08f, 0.0f, 0.3f, 0.0f);
        }
        else {
            ccSetDist(&speed, 0.0f, 0.3f);
        }
        break;
    case 2:

        switch (eneType) {
        case 0:

            if (actCnt == 0) {
                anmNum = 7;
            }
            break;
        case 1:
#pragma stale_hascall(0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1)

            if (actCnt == 0) {
                if (anmNumOld != 7) {
                    anmNum = 11;
                }
            }

            if (anmNumOld == 11 && anmFlag) {
                anmNum = 7;
            }
            break;
        }

        if (!(actCnt & 0xF)) {
            ccSetRadDisperse(&targetDirc, 1.5707964f);
        }
        actFollow(targetDirc, 0.1f, 0.5f * maxSpd, 0.06f, 1.0f);
        break;
    case 3:


        switch (eneType) {
        case 0:

            if (actCnt == 0) {
                anmNum = 7;
            }
            break;
        case 1:
#pragma stale_hascall(0, 0, 0, 0, 0, 0, 1, 1)

            if (actCnt == 0) {
                if (anmNumOld != 7) {
                    anmNum = 11;
                }
            }

            if (anmNumOld == 11 && anmFlag) {
                anmNum = 7;
            }
            break;
        }

        if (targetFlag) {
            actFollow(targetDirc, 0.03f, maxSpd, 0.02f, 1.0f);
        }
        break;
    case 1:

        switch (eneType) {
        case 0:

            if (actCnt == 0) {
                anmNum = 7;
            }
            break;
        case 1:


            if (actCnt == 0) {
                if (anmNumOld != 7) {
                    anmNum = 11;
                }
            }

            if (anmNumOld == 11 && anmFlag) {
                anmNum = 7;
            }








            if (actCnt > 48) {

                actNum = 5;
                actCnt = 0;


                return;
            }
            break;
        }














        actEscape();

        break;
    case 4:



        switch (eneType) {
        case 0:

            if (actCnt == 0) {
                anmNum = 7;
            }
            break;
        case 1:


            if (actCnt == 0) {
                if (anmNumOld != 7) {
                    anmNum = 11;
                }
            }

            if (anmNumOld == 11 && anmFlag) {
                anmNum = 7;
            }
            break;
        }

        actFollow(baseDirc, 0.06f, 0.5f * maxSpd, 0.1f, 1.0f);
        break;
    case 5:




        switch (eneType) {
        case 0:
            break;
        case 1:

            if (actCnt == 0) {
                anmNum = 12;
            }
            break;
        }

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



            actFollow(targetDirc, 0.125f, 0.0f, 0.3f, 0.0f);
        }

        break;
    case 7:

        if (actCnt == 0) {
            anmNum = 8;
            actCnt++;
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

void ccEnemyT::exclusive()
{


    if (wc) {
        wc->ctrl(this);
    }



    if (dc) {
        dc->ctrl(this, 0);
    }
}

void ccEnemyT::note(ccAnmNote* note)
{


    if (wc) {
        wc->note(this, note);
    }
}
