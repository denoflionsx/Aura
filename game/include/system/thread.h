#ifndef THREAD_H
#define THREAD_H

#include "eekernel.h"
#include "system/sysmem.h"
#include "pc_timestep.h"
// Fiber mask bit: woken on game ticks only. Retail uses 0x01..0x40.
#define CC_TH_FIXED 0x1000

class ccTscb {
public:
    /* 0x00 */ void (*entry)(ccTscb*) = nullptr;
    /* 0x04 */ signed short tid;
    /* 0x06 */ signed short priority;
    /* 0x08 */ volatile signed short sleep; // Shared between threads
    /* 0x0A */ char sr;
    /* 0x0B */ char del;
    /* 0x0C */ int size;
    /* 0x10 */ int mask;
    /* 0x14 */ spointer param[8]{};
    /* 0x34 */ ccTscb* link;
    /* 0x38 */ const char* name;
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

    template<typename T>
    void SetParam(int index, T* value)
    {
        param[index] = reinterpret_cast<spointer>(value);
    }

    template<typename T>
    T* GetPointer(int index) const
    {
        return reinterpret_cast<T*>(param[index]);
    }

    void Breath(int cnt);

    void Sleep()
    {
        mask |= 0x20;
        SleepThread();
        mask &= ~0x20;
        // Kernel fiber switches preserve per-fiber fixed-dt state; sync flag in case CC_TH_FIXED changed.
        PC_SetFiberFixedDt((mask & CC_TH_FIXED) != 0);
    }

    int GetParamValue(int index) const
    {
        return static_cast<int>(param[index]);
    }
}; /* size 0x54 */

extern const char* noname;
extern ccTscb* tscbCtrl;
extern int mainTid;

ccTscb* ccStartThread(void (*func)(void*), int pri, int size);

ccTscb* ccStartThread(void (*func)(ccTscb*), int pri, int size);
void ccDeleteThread(ccTscb* tscb);
void ccDeleteAllThread();
void ccSleepThread(ccTscb* tscb);
void ccSleepAllThread();
void ccSleepNoSleepThread(int mask, int compel);
void ccWakeThread(ccTscb* tscb);
void ccWakeAllThread();
void ccBreathThread(int cnt);
ccTscb* ccCheckThreadMoving(int tid);
ccTscb* ccCheckThreadMovingName(const char* n);
void ccInitThread();

void ccThControl(void*);
void ccThEndProcess(void*);
void ccThSetFixedPass(int fixedOnly, int runFixed);

#endif
