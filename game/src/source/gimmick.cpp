#include "source/gimmick.h"

ccGimmick::ccGimmick()
{


    gimId = actNum = actCnt = anmFlag = 0;





    skillID = skillStatus = 0;




    affectFunc = ccGimmickAffect;
}

ccGimmick::~ccGimmick()
{
}

void ccGimmickAffect(ccChar* p)
{
    ccGimmick* lgm;

    lgm = (ccGimmick*)p;
    lgm->affectFlag = 1;
}
