#include "system/cdvd.h"
#include "system/sysmem.h"
#include "system/syspad.h"
#include "system/system.h"
#include "system/thread.h"

#include "source/mcard.h"
#include "source/mother.h"
#include "source/sndSYS.h"

#include "mwUtils_PS2.h"

int main()
{
    ccHeap::InitFirst();

    mwInit();

    ccCdInit();

    InitCCSys();

    ccLoad_SndModules();
    ccSndInit();

    ccMcardInit();

    ccInitThread();

    ccStartThread(ccPadThread, 100, 0x800);
    ccStartThread(ccThMother, 2, 0x1000);

    mainTid = GetThreadId();

    while (1) {
        int fixed_ticks = PC_FixedTicks();
        ccThSetFixedPass(0, fixed_ticks > 0);
        WakeupThread(tscbCtrl->tid);

        SleepThread();
        if (fixed_ticks > 0) {
            PC_PadClearFixedEdges();
        }
        if (fixed_ticks > 1) {
            // Catch-up passes: the frame spans more than one game tick. The pad edges were for the pass above;
            // fixed fibers must not see them again.
            for (int p = 0; p < 2; p++) {
                ccSys->pad[p].push = 0;
                ccSys->pad[p].unpush = 0;
                ccSys->pad[p].repeat = 0;
            }
            ccThSetFixedPass(1, 1);
            for (int ft = 1; ft < fixed_ticks; ft++) {
                ccSys->count++;
                WakeupThread(tscbCtrl->tid);
                SleepThread();
            }
        }
        ccSys->Ctrl();

        ccAddPlayTime();
    }
}
