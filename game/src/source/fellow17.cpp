// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 767 after 85
#pragma name_counter 798 after 114
#include "source/fellow.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"

class ccFellow17 : public ccFellow {
public:
    ccFellow17(int listNum);
}; /* size 0x250 */

static ccFellow17* fw;

static char* fellowAnimTbl[22] = {
    "ANM_cwm2nut0", "ANM_cwm2nut1", "ANM_cwm2nut2", "ANM_cwm2nut3", "ANM_cwm2nut4", "ANM_cwm2run0", "ANM_cwm2wal0", "ANM_cwm2dmg0",
    "ANM_cwm2dmg1", "ANM_cwm2dwn0", "ANM_cwm2dwn0", "ANM_cwm2nut2", "ANM_cwm2nut2", "ANM_cwm2nut2", "ANM_cwm2nut2", "ANM_cwm2atc0",
    "ANM_cwm2atc1", "ANM_cwm2mag0", "ANM_cwm2mag1", "ANM_cwm2mag2", "ANM_cwm2mag3", "ANM_cwm2mag3",
};

void ccThFellow17Delete(void*);

void ccThFellow17(void* data)
{
    ccTscb* tsm;
    int cmd;


    tsm = (ccTscb*)data;
    cmd = tsm->param[0];
    tsm->name = "SPC_17";
    SetDeleteFunc(tsm, ccThFellow17Delete, 0);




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

ccSpcChar* ccFellow17Start(int listNum, int cmd)
{

    ccTscb* fTscb;

    fw = new ccFellow17(listNum);
    fTscb = ccStartThread(ccThFellow17, 50, 0x1000);
    fTscb->param[0] = cmd;

    return fw;
}

void ccThFellow17Delete(void*)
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

ccFellow17::ccFellow17(int listNum)
{



    SetBaseParam(ccGetCharParam(17));


    SpcListNum = listNum;


    Initialize((char**)fellowAnimTbl);
}
