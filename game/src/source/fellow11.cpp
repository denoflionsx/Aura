// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 766 after 85
#pragma name_counter 798 after 115
#include "source/fellow.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"

class ccFellow11 : public ccFellow {
public:
    ccFellow11(int listNum);
}; /* size 0x250 */

static ccFellow11* fw;

static char* fellowAnimTbl[22] = {
    "ANM_ctu2nut0", "ANM_ctu2nut1", "ANM_ctu2nut2", "ANM_ctu2nut3", "ANM_ctu2nut4", "ANM_ctu2run0", "ANM_ctu2wal0", "ANM_ctu2dmg0",
    "ANM_ctu2dmg1", "ANM_ctu2dwn0", "ANM_ctu2dwn0", "ANM_ctu2nut2", "ANM_ctu2nut2", "ANM_ctu2nut2", "ANM_ctu2nut2", "ANM_ctu2atc0",
    "ANM_ctu2atc1", "ANM_ctu2mag0", "ANM_ctu2mag1", "ANM_ctu2ski2", "ANM_ctu2ski3", "ANM_ctu2ski4",
};

void ccThFellow11Delete(void*);

void ccThFellow11(void* data)
{
    ccTscb* tsm;
    int cmd;


    tsm = (ccTscb*)data;
    cmd = tsm->param[0];
    tsm->name = "SPC_11";
    SetDeleteFunc(tsm, ccThFellow11Delete, 0);




    fw->tptr = tsm;
    for (;;) {

        tsm->Breath(1);


        if (fw->exitFlag) {
            break;
        }
        fw->Main();
    }


    expulsionSpc(fw->SpcListNum);


    ccDeleteThread(tsm);
}

ccSpcChar* ccFellow11Start(int listNum, int cmd)
{

    ccTscb* fTscb;

    fw = new ccFellow11(listNum);
    fTscb = ccStartThread(ccThFellow11, 50, 0x1000);
    fTscb->param[0] = cmd;

    return fw;
}

void ccThFellow11Delete(void*)
{
    int num;
    int del;
    int pf;
    num = fw->SpcListNum;

    pf = fw->partyFlag;

    delete fw;
    fw = 0;


    if ((del = pf) != 1) {
        ccSpcManager.DelSpc(num);
    }
}

ccFellow11::ccFellow11(int listNum)
{



    SetBaseParam(ccGetCharParam(11));


    SpcListNum = listNum;


    Initialize((char**)fellowAnimTbl);
}
