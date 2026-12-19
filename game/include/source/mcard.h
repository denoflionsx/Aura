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

class ccMcard {
public:
    /* 0x000 */ char dirName[64];
    /* 0x040 */ sceMcIconSys icon;
    /* 0x404 */ MC_INFO port[2];

    ccMcard();
    int getInfo(int portNum, int slot);
    int Format(int portNum, int slot);
    int MakeDir(int portNum, int slot);
    int SaveSys(int portNum, int slot, void* buf, int size);
    int ReadSys(int portNum, int slot, void* buf, int size, int vol);
    int CheckPort(int portNum, int slot, bool check_space = true);

    // Files of a save slot: the base save (dhdataNN) and its extension (dhextNN). SlotRead returns
    // the byte count, kSlotMissing when the file does not exist, or kSlotError; SlotWrite (which
    // requires the whole buffer to be written) and SlotDelete return 0 on success. `vol` selects a
    // volume's save directory; only the unified directory has extension files.
    static constexpr int kSlotBase = 0;
    static constexpr int kSlotExt = 1;
    static constexpr int kSlotPort = 2; // (the port's: UI mods' data, dhmodNN; port/ps2/savedata.h)
    static constexpr int kSlotMissing = -2;
    static constexpr int kSlotError = -1;
    int SlotRead(int portNum, int fileNum, int file, void* buf, int size, int vol = 4);
    int SlotWrite(int portNum, int fileNum, int file, const void* buf, int size);
    int SlotDelete(int portNum, int fileNum, int file);
    void errorCheck(int, int);
}; /* size 0x42c */

extern ccMcard* ccMc;

void ccMcardInit();

#endif
