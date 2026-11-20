#include "source/fellow.h"
#include "system/thread.h"

class ccFellow06 : public ccFellow {
public:
    ccFellow06(int listNum);
}; /* size 0x250 */

static ccFellow06* fw;

static char* fellowAnimTbl[22] = {
    "ANM_cbu1nut0", "ANM_cbu1nut1", "ANM_cbu1nut2", "ANM_cbu1nut3", "ANM_cbu1nut4", "ANM_cbu1run0", "ANM_cbu1wal0", "ANM_cbu1dmg0",
    "ANM_cbu1dmg1", "ANM_cbu1dwn0", "ANM_cbu1dwn0", "ANM_cbu1nut2", "ANM_cbu1nut2", "ANM_cbu1nut2", "ANM_cbu1nut2", "ANM_cbu1atc0",
    "ANM_cbu1atc1", "ANM_cbu1mag0", "ANM_cbu1mag1", "ANM_cbu1ski2", "ANM_cbu1ski3", "ANM_cbu1ski4",
};

void ccThFellow06Delete(void*);

void ccThFellow06(void* data)
{
    ccTscb* tsm;
    int cmd;

    tsm = (ccTscb*)data;
    cmd = tsm->param[0];
    tsm->name = "SPC_06";
    tsm->func = ccThFellow06Delete;
    tsm->tmng = 0;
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

ccSpcChar* ccFellow06Start(int listNum, int cmd)
{
    ccTscb* fTscb;

    fw = new ccFellow06(listNum);
    fTscb = ccStartThread(ccThFellow06, 50, 0x1000);
    fTscb->param[0] = cmd;
    return fw;
}

void ccThFellow06Delete(void*)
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

ccFellow06::ccFellow06(int listNum)
{
    SetBaseParam(ccGetCharParam(6));
    SpcListNum = listNum;

    Initialize((char**)fellowAnimTbl);
}
