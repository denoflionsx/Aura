#include "system/syspcm.h"
#include "system/thread.h"
#include "source/sndSYS.h"
#include "ccinterrupt.h"
#include "system/libccs2.h"

class ccStream;

ccPcmSound sysPcmSound;
ccPcmSound* ccPcmSound::active = &sysPcmSound;
// Unused
unsigned char ccPcmSound::pcmFlag;
int ccPcmSound::sbuff[16] __attribute__((aligned(64)));

static int pcmSetData;

static inline void ResetPcmWriteCount()
{
    if (pcmSetData) {
        pcmSetData = 0;
    }
}

// Thread flags in tscb->param[1]
enum {
    PCM_START = 1,
    PCM_END = 2,
    PCM_CLOSE = 4,
};

void ccPcmSound::Open(int voice)
{
    SemaParam semaParam;
    pcmSetData = 0;

    pcmTransStream = 0;
    pcmBuffCnt = 0;
    pcmBuffWNum = 0;
    pcmBuffRNum = 0;
    pcmBuffCntNext = -1;
    pcmErr0 = 0;
    pcmBuff = (char*)ccMemalign(0x80, 0x40000);
    this->voice = voice;

    semaParam.initCount = 0;
    semaParam.maxCount = 0;
    pcmSema = CreateSema(&semaParam);

    tscb = ccStartThread(ccPsmSoundPlayTh, thPri, 0x800);
    tscb->name = "PCM";
    tscb->param[0] = (spointer)this;
    tscb->param[1] = 0;
    tscb->param[2] = 0;
    tscb->mask |= 0x40;
}

void ccPcmSound::StartPlay()
{
    ResetPcmWriteCount();

    if (tscb) {
        tscb->param[1] |= PCM_START;
        SignalSema(pcmSema);
    }
}

void ccPcmSound::NextData()
{
    int f;
    ResetPcmWriteCount();

    if (tscb) {
        f = DIntr();
        if (pcmBuffCntNext < 0) {
            pcmBuffCntNext = pcmBuffCnt;
        }
        RestoreInterrupts(f);
    }
}

void ccPcmSound::EndPlay()
{
    ResetPcmWriteCount();

    if (tscb) {
        tscb->param[1] |= PCM_END;
        SignalSema(pcmSema);
    }
}

ccPcmSound::~ccPcmSound()
{
    Close();
}

void ccPcmSound::Close()
{
    pcmTransStream = 0;
    if (tscb) {
        tscb->param[1] |= PCM_CLOSE;
        tscb = 0;
        SignalSema(pcmSema);
    }
}

// Returns 0 when the ring is full (counted in pcmErr0)
char* ccPcmSound::GetWriteBlock()
{
    if (tscb == 0) {
        return 0;
    }

    if (pcmBuff == 0 || pcmBuffCnt == 256) {
        pcmErr0++;
        return 0;
    }
    return pcmBuff + pcmBuffWNum * 1024;
}

// Marks GetWriteBlock's block as filled
void ccPcmSound::SetWriteBlock()
{
    int f;
    if (tscb) {
        pcmSetData++;

        f = DIntr();
        pcmBuffWNum = (pcmBuffWNum + 1) % 256;
        pcmBuffCnt++;
        RestoreInterrupts(f);
        SignalSema(pcmSema);
    }
}

void ccPcmSound::PlayThread(ccTscb* tsm)
{
    int playflag;
    void* data;
    int f;

    while (rpc3called == 1) {
        tsm->Breath(1);
    }

    sewordCmd(0x120, 0);
    sbuff[0] = 0x100;
    sbuff[1] = 8;
    sewordCmd2(0x200, sbuff, 0x40);
    playflag = 0;
    for (;;) {
        WaitSema(pcmSema);
        f = tsm->GetParamValue(1);
        tsm->param[1] = 0;
        data = (void*)tsm->param[2];
        if (data) {
            tsm->param[2] = 0;
            sewordCmd2a(0x250, (spointer)data);
        }

        if (playflag) {
            if (f & PCM_END) {
                playflag = 0;
                sewordCmd2(0x240, sbuff, 0x40);
            }
            else if (f & PCM_CLOSE) {
                pcmBuffWNum = 0;
                pcmBuffRNum = 0;
                pcmBuffCnt = 0;
                sewordCmd2(0x240, sbuff, 0x40);
                break;
            }
        }
        else {
            if (f & PCM_CLOSE) {
                break;
            }

            if (f & PCM_START) {
                playflag = 1;
                sewordCmd2(0x230, sbuff, 0x40);
            }
        }

        while (pcmBuffCnt) {
            if (pcmBuffCntNext == 0) {
                sewordCmd2a(0x260, 0);
            }

            sewordCmd2(0x220, pcmBuff + pcmBuffRNum * 1024, 0x400);
            f = DIntr();
            pcmBuffRNum = (pcmBuffRNum + 1) % 256;
            pcmBuffCnt--;
            if (pcmBuffCntNext >= 0) {
                pcmBuffCntNext = pcmBuffCntNext - 1;
            }

            RestoreInterrupts(f);
        }
    }

    sewordCmd2a(0x210, 0);
    DeleteSema(pcmSema);
    pcmSema = -1;
    ccFree(pcmBuff);
    pcmBuff = 0;
    ccDeleteThread(tsm);
    tsm->Breath(1);
}

void ccPsmSoundPlayTh(ccTscb* tsm)
{
    ((ccPcmSound*)tsm->param[0])->PlayThread(tsm);
}
