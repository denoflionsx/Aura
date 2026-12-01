#ifndef SYSPCM_H
#define SYSPCM_H

#include "types.h"

class ccTscb;

// Ring of 256 1 KB blocks for the sound thread
class ccPcmSound {
public:
    /* 0x00 */ char* pcmBuff;
    /* 0x04 */ int pcmSema;
    /* 0x08 */ ccTscb* tscb;
    /* 0x0C */ signed short pcmBuffCnt; // Filled blocks
    /* 0x0E */ signed short pcmBuffWNum; // Next block to write
    /* 0x10 */ signed short pcmBuffRNum; // Next block to send
    /* 0x12 */ volatile signed short pcmBuffCntNext; // Shared; written under DIntr/EIntr
    /* 0x14 */ signed short pcmBuffMax;
    /* 0x16 */ signed short thPri;
    /* 0x18 */ int pcmErr0; // Writes refused (ring full)
    /* 0x1C */ int voice; // Save data voice setting given to Open

    ccPcmSound()
    {
        pcmBuff = 0;
        pcmBuffCnt = 0;
        pcmBuffWNum = 0;
        pcmBuffRNum = 0;
        pcmBuffCntNext = -1;
        thPri = 5;
        pcmSema = -1;
        tscb = 0;
        voice = 0;
    }

    ~ccPcmSound();
    void Open(int voice);
    void StartPlay();
    void NextData();
    void EndPlay();
    void Close();
    char* GetWriteBlock();
    void SetWriteBlock();
    void PlayThread(ccTscb* tsm);

    static ccPcmSound* GetActive()
    {
        return active;
    }

    static ccPcmSound* active;
    static unsigned char pcmFlag;
    static int sbuff[16];
}; /* size 0x20 */

void ccPsmSoundPlayTh(ccTscb* tsm);

extern ccPcmSound sysPcmSound;

#endif
