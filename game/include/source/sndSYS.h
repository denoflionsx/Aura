#ifndef SNDSYS_H
#define SNDSYS_H

#include "csl.h"
#include "types.h"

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

extern unsigned char rpc3called;
extern unsigned char rpc4called;
extern int sqStatus[3];
extern sceCslCtx* msinCtxPtr;
extern unsigned short hdSynPortVol[4];

int sewordCmd(int command, spointer data);
int sewordCmd2(int command, void* dataAdrs, int dataSize);
int sewordCmd2a(int command, spointer data);
void ccLoad_SndModules();
void ccSoundMain(void* data);
int ccSndCmd(int command, spointer data);
int ccSndCmd3(int command, spointer data);
void ccSndInit();
int ccSndCommSeLoad();
int ccSndSQLoad(int param);
void ccSndSysWait();
void ccSndGetStatus();

#endif
