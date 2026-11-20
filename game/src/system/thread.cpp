#include "eekernel.h"
#include "string.h"
#include "system/system.h"
#include "system/thread.h"

extern void* _gp;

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

    stack = (char*)ccMalloc(size = s + 0x400);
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
    while (cnt--) {
        Sleep();
    }

    while (sleep || del) {
        Sleep();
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
    if (!(tscb->mask & 1) && !tscb->del) {
        tscb->del = 1;
    }

    if (tscb->tid == GetThreadId() && !(tscb->mask & 1)) {
        tscb->Sleep();
    }
}

void ccDeleteAllThread()
{
    ccTscb* tscb;

    tscb = tscbCtrl;
    for (;;) {
        tscb = tscb->GetLink();
        if (!tscb) {
            break;
        }

        if (!(tscb->mask & 1) && !tscb->del) {
            tscb->del = 1;
        }
    }

    tscb = ccCheckThreadMoving(GetThreadId());
    if (!(tscb->mask & 1)) {
        tscb->Sleep();
    }
}

void ccSleepThread(ccTscb* tscb)
{
    if (!(tscb->mask & 2)) {
        tscb->sleep++;
    }

    if (tscb->tid == GetThreadId() && !(tscb->mask & 2)) {
        tscb->Sleep();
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
        tscb->Sleep();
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
        tscb->Sleep();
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
        tscb = tscb->GetLink();
        if (!tscb) {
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
    for (tscb = tscbCtrl; (tscb = tscb->GetLink()) != 0;) {
        if (tid == tscb->tid) {
            tscb->Breath(cnt);
            return;
        }
    }

    tscb->Sleep();
}

ccTscb* ccCheckThreadMoving(int tid)
{
    ccTscb* ret;
    ccTscb* tscb;

    ret = 0;
    if ((tscb = tscbCtrl) != 0) {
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
    if ((tscb = tscbCtrl) != 0) {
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

void ccThControl(void*)
{
    ccTscb* tscb;
    ccTscb* prev;

    for (;;) {
        SleepThread();
        prev = tscbCtrl;
        tscb = prev;
        for (;;) {
            prev = tscb;
            tscb = tscb->GetLink();
            if (!tscb) {
                break;
            }

            if (tscb->sr) {
                tscb->sr = 0;
                StartThread(tscb->tid, tscb);
                continue;
            }

            if (tscb->del) {
                tscb->del++;
            }

            if (tscb->del != 0) {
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

            if (tscb->sleep == 0 && (tscb->mask & 0x20)) {
                WakeupThread(tscb->tid);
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
