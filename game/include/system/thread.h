#ifndef THREAD_H
#define THREAD_H

#include "eekernel.h"
#include "system/sysmem.h"
#ifdef PC_PORT
#include "pc_timestep.h"
// Fiber mask bit: woken on game ticks only. Retail uses 0x01..0x40.
#define CC_TH_FIXED 0x1000
#endif

class ccTscb {
public:
    /* 0x00 */ void (*entry)(void*);
    /* 0x04 */ signed short tid;
    /* 0x06 */ signed short priority;
    /* 0x08 */ volatile signed short sleep; // Shared between threads
    /* 0x0A */ char sr;
    /* 0x0B */ char del;
    /* 0x0C */ int size;
    /* 0x10 */ int mask;
    /* 0x14 */ spointer param[8]; // Owner-defined
    /* 0x34 */ ccTscb* link;
    /* 0x38 */ char* name;
    /* 0x3C */ void* tmng;
    /* 0x40 */ void (*func)(void*);
    /* 0x44 */ void* tmngI;
    /* 0x48 */ void (*funcI)(void*);
    /* 0x4C */ char* stack;
    /* 0x50 */ signed short t0count;
    /* 0x52 */ unsigned char stackOverFlag;

    ccTscb(int s);

    ~ccTscb()
    {
        TerminateThread(tid);
        DeleteThread(tid);
        ccFree(stack);
    }

    void GoThread(void (*func)(void*), int pri);

    void SetLink(ccTscb* l)
    {
        link = l;
    }

    ccTscb* GetLink()
    {
        return link;
    }

    void SetParam(int index, spointer value)
    {
        param[index] = value;
    }

    void Breath(int cnt);

    void Sleep()
    {
        mask |= 0x20;
#ifdef PC_PORT
        PC_SetFiberFixedDt(0);
        // A PcFixedDtScope open across this yield is this fiber's: not the fibers' that run next.
        int pcDepth = PC_SwapFixedDtDepth(0);
#endif
        SleepThread();
        mask &= ~0x20;
#ifdef PC_PORT
        PC_SwapFixedDtDepth(pcDepth);
        if (mask & CC_TH_FIXED) {
            PC_SetFiberFixedDt(1);
        }
#endif
    }

    int GetParamValue(int index)
    {
        return param[index];
    }
}; /* size 0x54 */

extern char* noname;
extern ccTscb* tscbCtrl;
extern int mainTid;

ccTscb* ccStartThread(void (*func)(void*), int pri, int size);

inline ccTscb* ccStartThread(void (*func)(ccTscb*), int pri, int size)
{
    return ccStartThread((void (*)(void*))func, pri, size);
}

void ccDeleteThread(ccTscb* tscb);
void ccDeleteAllThread();
void ccSleepThread(ccTscb* tscb);
void ccSleepAllThread();
void ccSleepNoSleepThread(int mask, int compel);
void ccWakeThread(ccTscb* tscb);
void ccWakeAllThread();
void ccBreathThread(int cnt);
ccTscb* ccCheckThreadMoving(int tid);
ccTscb* ccCheckThreadMovingName(char* n);
void ccInitThread();

void ccThControl(void*);
void ccThEndProcess(void*);
#ifdef PC_PORT
void ccThSetFixedPass(int fixedOnly, int runFixed);
#endif

#endif
