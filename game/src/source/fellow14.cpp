// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 766 after 85
#pragma name_counter 798 after 115
#include "source/fellow.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"

class ccFellow14 : public ccFellow {
public:
    ccFellow14(int listNum);
}; /* size 0x250 */

static ccFellow14* fw;

static char* fellowAnimTbl[22] = {
    "ANM_cha2nut0", "ANM_cha2nut1", "ANM_cha2nut2", "ANM_cha2nut3", "ANM_cha2nut4", "ANM_cha2run0", "ANM_cha2wal0", "ANM_cha2dmg0",
    "ANM_cha2dmg1", "ANM_cha2dwn0", "ANM_cha2dwn0", "ANM_cha2nut2", "ANM_cha2nut2", "ANM_cha2nut2", "ANM_cha2nut2", "ANM_cha2atc0",
    "ANM_cha2atc1", "ANM_cha2mag0", "ANM_cha2mag1", "ANM_cha2ski2", "ANM_cha2ski3", "ANM_cha2ski4",
};

void ccThFellow14Delete(void*);

void ccThFellow14(void* data)
{
    ccTscb* tsm;
    int cmd;


    tsm = (ccTscb*)data;
    cmd = tsm->param[0];
    tsm->name = "SPC_14";
    SetDeleteFunc(tsm, ccThFellow14Delete, 0);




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

ccSpcChar* ccFellow14Start(int listNum, int cmd)
{

    ccTscb* fTscb;

    fw = new ccFellow14(listNum);
    fTscb = ccStartThread(ccThFellow14, 50, 0x1000);
    fTscb->param[0] = cmd;

    return fw;
}

void ccThFellow14Delete(void*)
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

ccFellow14::ccFellow14(int listNum)
{



    SetBaseParam(ccGetCharParam(14));


    SpcListNum = listNum;


    Initialize((char**)fellowAnimTbl);
}
