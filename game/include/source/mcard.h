#ifndef MCARD_H
#define MCARD_H

#include "libmc.h"

class MC_INFO {
public:
    /* 0x00 */ int slot;
    /* 0x04 */ int type;
    /* 0x08 */ int free;
    /* 0x0C */ int format;
    /* 0x10 */ int result;
}; /* size 0x14 */
#ifndef PC_PORT
typedef char check_size_MC_INFO[sizeof(MC_INFO) == 0x14 ? 1 : -1];
#endif

class ccMcard {
public:
    /* 0x000 */ char dirName[64];
    /* 0x040 */ sceMcIconSys icon;
    /* 0x404 */ MC_INFO port[2];

    ccMcard();
    int getInfo(int portNum, int slot);
    int Format(int portNum, int slot);
    int MakeDir(int portNum, int slot);
    int DataWrite(int portNum, int slot, int fileNum, void* buf, int size);
    int SaveSys(int portNum, int slot, void* buf, int size);
    int DataRead(int portNum, int slot, int fileNum, void* buf, int size, int vol);
    int ReadSys(int portNum, int slot, void* buf, int size, int vol);
    int CheckPort(int portNum, int slot);
    void errorCheck(int, int);
}; /* size 0x42c */
#ifndef PC_PORT
typedef char check_size_ccMcard[sizeof(ccMcard) == 0x42c ? 1 : -1];
#endif

extern ccMcard* ccMc;

void ccMcardInit();

#endif
