// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 766 after 85
#pragma name_counter 798 after 115
#include "source/fellow.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"

class ccFellow02 : public ccFellow {
public:
    ccFellow02(int listNum);
}; /* size 0x250 */

static ccFellow02* fw;

static char* fellowAnimTbl[22] = {
    "ANM_cbu4nut0", "ANM_cbu4nut1", "ANM_cbu4nut2", "ANM_cbu4nut3", "ANM_cbu4nut4", "ANM_cbu4run0", "ANM_cbu4wal0", "ANM_cbu4dmg0",
    "ANM_cbu4dmg1", "ANM_cbu4dwn0", "ANM_cbu4dwn0", "ANM_cbu4nut2", "ANM_cbu4nut2", "ANM_cbu4nut2", "ANM_cbu4nut2", "ANM_cbu4atc0",
    "ANM_cbu4atc1", "ANM_cbu4mag0", "ANM_cbu4mag1", "ANM_cbu4ski2", "ANM_cbu4ski3", "ANM_cbu4ski4",
};

void ccThFellow02Delete(void*);

void ccThFellow02(void* data)
{
    ccTscb* tsm;
    int cmd;


    tsm = (ccTscb*)data;
    cmd = tsm->param[0];
    tsm->name = "SPC_02";
    SetDeleteFunc(tsm, ccThFellow02Delete, 0);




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

ccSpcChar* ccFellow02Start(int listNum, int cmd)
{

    ccTscb* fTscb;

    fw = new ccFellow02(listNum);
    fTscb = ccStartThread(ccThFellow02, 50, 0x1000);
    fTscb->param[0] = cmd;

    return fw;
}

void ccThFellow02Delete(void*)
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

ccFellow02::ccFellow02(int listNum)
{



    SetBaseParam(ccGetCharParam(2));


    SpcListNum = listNum;


    Initialize((char**)fellowAnimTbl);
}
