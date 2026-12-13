#ifndef SNDSYS_H
#define SNDSYS_H

#include "csl.h"
#include "types.h"
#include "pc_sound.h"

// DATA/SNDDATA.BIN offset, then part sizes; 0 = empty
class SQ_LOAD {
public:
    /* 0x00 */ int ofs;
    /* 0x04 */ int hdSize;
    /* 0x08 */ int sqSize1;
    /* 0x0C */ int sqSize2;
    /* 0x10 */ int sqSize3;
    /* 0x14 */ int bdSize;
}; /* size 0x18 */

extern int sqStatus[3];
extern sceCslCtx* msinCtxPtr;
extern unsigned short hdSynPortVol[4];

void sewordCmd(int command, u32 data);
void sewordCmd(int command, VoiceBank& bank);
void Send_PCM(int command, void* data = nullptr, int size = 0);
void ccLoad_SndModules();
void ccSoundMain(void* data);
int ccSndCmd(int command, u32 data);
int ccSndCmd3(int command, u32 data);
void ccSndInit();
int ccSndCommSeLoad();
int ccSndSQLoad(int param);
void ccSndSysWait();

#endif
