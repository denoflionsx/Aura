// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 663
#include "eekernel.h"
#include "string.h"
#include "system/system.h"
#include "system/thread.h"

ccTscb* tscbCtrl;
static ccTscb* tscbEnd;
int mainTid;

char* noname = "NO NAME";
// Unused; retail's link dropped it
char* errString;

ccTscb::ccTscb(int s)
{
    mask = 0;
    sleep = 0;
    sr = 0;
    del = 0;
    link = 0;
    func = 0;
    tmng = 0;
    funcI = 0;
    tmngI = 0;
    name = noname;

    t0count = 0;
    stackOverFlag = 0;

    if (s < 0x800) {
        s = 0x800;
    }





















    size = s + 0x400;
    stack = (char*)ccMalloc(s + 0x400);
}

void ccTscb::GoThread(void (*func)(void*), int pri)
{
    ThreadParam* t;
    t = (ThreadParam*)ccSpadAlloc(sizeof(ThreadParam));

    entry = func;
    priority = pri;
#ifdef PC_PORT
    t->entry = (void*)func; // the SDK's ThreadParam::entry is a void*
#else
    t->entry = func;
#endif
    t->initPriority = pri;
    t->stackSize = size;
    t->stack = stack;
    t->gpReg = &_gp;
    tid = CreateThread(t);




    ReferThreadStatus(GetThreadId(), t);
    if (t->currentPriority <= pri) {
        StartThread(tid, this);
    }
    else {
        sr = 1;
    }





    ccSys->spadAdrs = (upointer)t;
}

void ccTscb::Breath(int cnt)
{
    if (cnt > 1) {
        // n frames is n ticks: one per wake for a fixed fiber, the frame's tick count otherwise (1 in classic).
        // Under the dynamic timestep it also spans two rendered frames (the game sleeps 2 before deleting what the
        // last display list still draws).
        unsigned int frame0 = PC_RenderFrameCount();
        while (cnt > 0 || (PC_DynamicTimestepActive() && PC_RenderFrameCount() - frame0 < 2u)) {
            Sleep();
            cnt -= (mask & CC_TH_FIXED) ? 1 : PC_FixedTicks();
        }
    }
    else {










    while (cnt--) {


        mask |= 0x20;
        SleepThread();
        mask &= ~0x20;
        }
    }


    while (sleep || del) {

        mask |= 0x20;
        SleepThread();
        mask &= ~0x20;
    }
}

ccTscb* ccStartThread(void (*func)(void*), int pri, int size)
{
    ccTscb* tscb;
    ccTscb* start;














    tscb = new ccTscb(size);




    start = tscbEnd->link;
    start->link = tscb;
    tscbEnd->link = tscb;
    tscb->GoThread(func, pri);







    return tscb;
}

void ccDeleteThread(ccTscb* tscb)
{
    if (!(tscb->mask & 1)) {
        if (!tscb->del) {
            tscb->del = 1;
        }
    }

    if (tscb->tid == GetThreadId()) {
        if (!(tscb->mask & 1)) {

            tscb->mask |= 0x20;
            SleepThread();
            tscb->mask &= ~0x20;
        }
    }
}

void ccDeleteAllThread()
{
    ccTscb* tscb;


    tscb = tscbCtrl;
    for (;;) {
        if ((tscb = tscb->GetLink()) == 0) {
            break;
        }
        if (!(tscb->mask & 1)) {
            if (!tscb->del) {
                tscb->del = 1;
            }
        }
    }

    tscb = ccCheckThreadMoving(GetThreadId());
    if (!(tscb->mask & 1)) {






        tscb->mask |= 0x20;
        SleepThread();
        tscb->mask &= ~0x20;
    }
}

void ccSleepThread(ccTscb* tscb)
{
    if (!(tscb->mask & 2)) {
        tscb->sleep++;
    }
    if (tscb->tid == GetThreadId()) {
        if (!(tscb->mask & 2)) {










            tscb->mask |= 0x20;
            SleepThread();
            tscb->mask &= ~0x20;
        }
    }
}

void ccSleepAllThread()
{
    ccTscb* tscb;


    tscb = tscbCtrl;
    for (;;) {
        tscb = tscb->GetLink();
        if (!tscb) {
            break;
        }
        if (!(tscb->mask & 2)) {
            tscb->sleep++;
        }
    }
    tscb = ccCheckThreadMoving(GetThreadId());
    if (!(tscb->mask & 2)) {










        tscb->mask |= 0x20;
        SleepThread();
        tscb->mask &= ~0x20;
    }
}

void ccSleepNoSleepThread(int mask, int compel)
{
    ccTscb* tscb;


    tscb = tscbCtrl;
    for (;;) {
        tscb = tscb->GetLink();
        if (!tscb) {
            break;
        }
        if (!(mask & tscb->mask)) {
            if (!tscb->sleep || compel) {
                tscb->sleep++;
            }
        }
    }
    tscb = ccCheckThreadMoving(GetThreadId());
    if (!(tscb->mask & 2)) {










        tscb->mask |= 0x20;
        SleepThread();
        tscb->mask &= ~0x20;
    }
}

void ccWakeThread(ccTscb* tscb)
{
    if (tscb->sleep) {
        tscb->sleep--;
    }
}

void ccWakeAllThread()
{
    ccTscb* tscb;

    tscb = tscbCtrl;
    for (;;) {
        if ((tscb = tscb->GetLink()) == 0) {
            break;
        }
        if (tscb->sleep) {
            tscb->sleep--;
        }
    }
}

void ccBreathThread(int cnt)
{
    int tid;
    ccTscb* tscb;




    tid = GetThreadId();
    tscb = tscbCtrl;

    while ((tscb = tscb->GetLink()) != 0) {
        if (tid == tscb->tid) {
            tscb->Breath(cnt);
            return;
        }
    }











    tscb->mask |= 0x20;
    SleepThread();
    tscb->mask &= ~0x20;
}

ccTscb* ccCheckThreadMoving(int tid)
{
    ccTscb* ret;
    ccTscb* tscb;

    ret = 0;
    tscb = tscbCtrl;
    if (tscb != 0) {
        while ((tscb = tscb->GetLink()) != 0) {
            if (tid == tscb->tid) {
                ret = tscb;
                break;
            }
        }
    }
    return ret;
}

ccTscb* ccCheckThreadMovingName(char* n)
{
    ccTscb* ret;
    ccTscb* tscb;
    ret = 0;
    tscb = tscbCtrl;
    if (tscb != 0) {
        while ((tscb = tscb->GetLink()) != 0) {
            if (strcmp(tscb->name, n) == 0) {
                ret = tscb;
                break;
            }
        }
    }
    return ret;
}

void ccInitThread()
{







    tscbCtrl = new ccTscb(0x800);
    tscbCtrl->GoThread(ccThControl, 1);

    tscbEnd = new ccTscb(0x800);
    tscbEnd->GoThread(ccThEndProcess, 0x7F);

    tscbEnd->SetLink(tscbCtrl);
}

static int g_th_fixed_only = 0;
static int g_th_run_fixed = 1;

void ccThSetFixedPass(int fixedOnly, int runFixed)
{
    g_th_fixed_only = fixedOnly;
    g_th_run_fixed = runFixed;
}

// Advances a deleting thread to its next stage and returns the stage.
static inline int AdvanceDelete(ccTscb* tscb)
{
    if (tscb->del) {
        tscb->del++;
    }

    return tscb->del;
}

void ccThControl(void*)
{
    ccTscb* tscb;
    ccTscb* prev;
    for (;;) {
        SleepThread();
        PC_SetFiberFixedDt(0);
        prev = tscbCtrl;
        tscb = prev;
        for (;;) {
            prev = tscb;
            if ((tscb = tscb->GetLink()) == 0) {
                break;
            }

            if (g_th_fixed_only && (tscb->sr || tscb->del || (tscb->mask & 8))) {
                continue; // a catch-up pass only wakes fixed fibers
            }

            if (tscb->sr) {
                tscb->sr = 0;
                StartThread(tscb->tid, tscb);
            }
            else {

                if (AdvanceDelete(tscb) != 0) {
                    if (tscb->del == 2) {
                        if (tscb->funcI) {
                            tscb->funcI(tscb->tmngI);
                        }
                    }
                    else if (tscb->del >= 3) {
                        prev->link = tscb->link;
                        if (tscb == tscbEnd->link) {
                            tscbEnd->link = prev;
                        }
                        if (tscb->func) {
                            tscb->func(tscb->tmng);
                        }












                        delete tscb;

                        tscb = prev;
                    }
                    continue;
                }

                if (tscb->mask & 8) {
                    tscb->mask &= ~8;
                    ResumeThread(tscb->tid);

                    continue;
                }

                if (tscb->sleep == 0 && (tscb->mask & 0x20) && ((tscb->mask & CC_TH_FIXED) ? g_th_run_fixed : !g_th_fixed_only)) {
                    WakeupThread(tscb->tid);
                }
            }
        }
    }
}

void ccThEndProcess(void*)
{
    for (;;) {































        WakeupThread(mainTid);
    }
}
