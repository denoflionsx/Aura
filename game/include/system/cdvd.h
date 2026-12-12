#ifndef CDVD_H
#define CDVD_H

#include "libcdvd.h"
#include "types.h"

class ccRingBufferTh;

class ccCdvd {
public:
    /* 0x00 */ sceCdRMode cdMode;
    /* 0x04 */ unsigned int sectNum;
    /* 0x08 */ unsigned int readlsn;
    /* 0x0C */ sceCdlFILE fpData;
    /* 0x30 */ sceCdlFILE fpSound;
    // One more stream file per language; it only searches the English ones.
    /* 0x54 */ sceCdlFILE fpStream[7];
    /* 0x150 */ sceCdlFILE fpStreamP[8];
    /* 0x270 */ sceCdCLOCK clock;

    ccCdvd();

    void SetSpindle(int spindl)
    {
        cdMode.spindlctrl = spindl;
    }

    int Read2(unsigned int lsn, unsigned int sectSize, void* buf);
    void* Read(const char* fname, int);
    void Read_Blocks(ccRingBufferTh& buffer, usize remaining);
    void StStart(unsigned int lsn);
    void StInit();
}; /* size 0x278 */

extern ccCdvd* ccCd;

void ccCdInit();
void ccLoadModule(const char* name, int args, char* argp);
int ccCdStRead(unsigned int sectSize, void* buf, unsigned int breath, unsigned int& readlsn, sceCdRMode& cdMode);

#endif
