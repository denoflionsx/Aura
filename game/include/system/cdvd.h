#ifndef CDVD_H
#define CDVD_H

#include "libcdvd.h"

class ccCdvd {
public:
    /* 0x00 */ sceCdRMode cdMode;
    /* 0x04 */ unsigned int sectNum;
    /* 0x08 */ unsigned int readlsn;
    /* 0x0C */ sceCdlFILE fpData;
    /* 0x30 */ sceCdlFILE fpSound;
    /* 0x54 */ sceCdlFILE fpStream[5];
    /* 0x108 */ sceCdlFILE fpStreamP[5];
    /* 0x1BC */ sceCdCLOCK clock;

    ccCdvd();

    void SetSpindle(int spindl)
    {
        cdMode.spindlctrl = spindl;
    }

    int Read2(unsigned int lsn, unsigned int sectSize, void* buf);
    int ReadSt(unsigned int sectSize, void* buf);
    void StStart(unsigned int lsn);
    void StInit();
}; /* size 0x1c4 */
#ifndef PC_PORT
typedef char check_size_ccCdvd[sizeof(ccCdvd) == 0x1c4 ? 1 : -1];
#endif

extern ccCdvd* ccCd;

void ccCdInit();
void ccLoadModule(char* name, int args, char* argp);
int ccCdStRead(unsigned int sectSize, void* buf, unsigned int breath, unsigned int& readlsn, sceCdRMode& cdMode);

#endif
