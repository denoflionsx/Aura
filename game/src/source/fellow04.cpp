// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 766 after 85
#pragma name_counter 798 after 115
#include "source/fellow.h"
#include "system/thread.h"
#include "system/thread_cleanup.h"

class ccFellow04 : public ccFellow {
public:
    ccFellow04(int listNum);
}; /* size 0x250 */

static ccFellow04* fw;

static char* fellowAnimTbl[22] = {
    "ANM_chb2nut0", "ANM_chb2nut1", "ANM_chb2nut2", "ANM_chb2nut3", "ANM_chb2nut4", "ANM_chb2run0", "ANM_chb2wal0", "ANM_chb2dmg0",
    "ANM_chb2dmg1", "ANM_chb2dwn0", "ANM_chb2dwn0", "ANM_chb2nut2", "ANM_chb2nut2", "ANM_chb2nut2", "ANM_chb2nut2", "ANM_chb2atc0",
    "ANM_chb2atc1", "ANM_chb2mag0", "ANM_chb2mag1", "ANM_chb2ski2", "ANM_chb2ski3", "ANM_chb2ski4",
};

void ccThFellow04Delete(void*);

void ccThFellow04(void* data)
{
    ccTscb* tsm;
    int cmd;


    tsm = (ccTscb*)data;
    cmd = tsm->param[0];
    tsm->name = "SPC_04";
    SetDeleteFunc(tsm, ccThFellow04Delete, 0);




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

ccSpcChar* ccFellow04Start(int listNum, int cmd)
{

    ccTscb* fTscb;

    fw = new ccFellow04(listNum);
    fTscb = ccStartThread(ccThFellow04, 50, 0x1000);
    fTscb->param[0] = cmd;

    return fw;
}

void ccThFellow04Delete(void*)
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

ccFellow04::ccFellow04(int listNum)
{



    SetBaseParam(ccGetCharParam(4));


    SpcListNum = listNum;


    Initialize((char**)fellowAnimTbl);
}
