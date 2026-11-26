// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 717 after 42
#pragma name_counter 781 after 87
#include "libcdvd.h"
#include "sifrpc.h"
#include "string.h"
#include "system/cdvd.h"
#include "system/thread.h"

static upointer iop_buf;
ccCdvd* ccCd;
// Unused; retail's link dropped them
static int err;
static int cdsync;

void ccCdInit()
{



    sceSifInitRpc(0);

    sceCdInit(SCECdINIT);

    sceCdMmode(SCECdDVD);
    while (!sceSifRebootIop("cdrom0:\\IOPRP243.IMG;1")) {
    }
    while (!sceSifSyncIop()) {
    }

    sceSifInitRpc(0);
    sceCdInit(SCECdINIT);

    sceCdMmode(SCECdDVD);



    sceFsReset();



    ccCd = new ccCdvd;


    ccCd->cdMode.trycount = 0;
    ccCd->SetSpindle(SCECdSpinNom);
    ccCd->cdMode.datapattern = SCECdSecS2048;
    while (!sceCdSearchFile(&ccCd->fpSound, "\\DATA\\SNDDATA.BIN;1")) {
    }
    while (!sceCdSearchFile(&ccCd->fpData, "\\DATA\\DATA.BIN;1")) {
    }

    while (!sceCdSearchFile(&ccCd->fpStream[0], "\\STREAM\\STRCMN.BIN;1")) {
    }

    while (!sceCdSearchFile(&ccCd->fpStreamP[0], "\\STREAM\\STRCMNE.BIN;1")) {
    }

    while (!sceCdSearchFile(&ccCd->fpStream[1], "\\STREAM\\STR1.BIN;1")) {
    }

    while (!sceCdSearchFile(&ccCd->fpStreamP[1], "\\STREAM\\STR1E.BIN;1")) {
    }






























































    sceSifInitRpc(0);
    sceSifInitIopHeap();
    iop_buf = (upointer)sceSifAllocIopHeap(0x20000);














    sceSifInitRpc(0);
    ccLoadModule("sio2man.irx", 0, 0);
    ccLoadModule("padman.irx", 0, 0);
    ccLoadModule("mcman.irx", 0, 0);
    ccLoadModule("mcserv.irx", 0, 0);
    ccLoadModule("libsd.irx", 0, 0);
    ccLoadModule("sdrdrv.irx", 0, 0);
}

ccCdvd::ccCdvd()
{
    sectNum = 0;
}

int ccCdvd::Read2(unsigned int lsn, unsigned int sectSize, void* buf)
{
    int err;


    do {
        while (sceCdDiskReady(1) != 2) {
            ccBreathThread(1);
        }

        while (!sceCdRead(lsn, sectSize, buf, &ccCd->cdMode)) {
            ccBreathThread(1);
        }



        while (sceCdSync(1)) {
        }

        err = sceCdGetError();

    } while (err);

    return 1;
}

void ccLoadModule(char* name, int args, char* argp)
{
    char module[64];
    char tmp[64];

    strcpy(module, "cdrom0:\\MODULES\\");
    strcpy(tmp, name);

    strcat(tmp, ";1");
    strupr(tmp);

    strcat(module, tmp);
    while (sceSifLoadModule(module, args, argp) < 0) {
    }
}

int ccCdStRead(unsigned int sectSize, void* buf, unsigned int breath, unsigned int& readlsn, sceCdRMode& cdMode)
{
    unsigned int err;
    int ret;
    int status;

    for (;;) {




        status = sceCdStatus();


















        if (status != SCECdStatShellOpen) {
            break;
        }
        if (breath) {
            ccBreathThread(breath);
        }
    }

    for (;;) {



        ret = sceCdStRead(sectSize, (unsigned int*)buf, STMBLK, &err);

        if (ret == sectSize) {

















            switch (err) {
            case -1:
            case SCECdErCUD:
            case SCECdErNORDY:
            case SCECdErREAD:
                break;








            case SCECdErABRT:
            case SCECdErEOM:
            case SCECdErNO:
            default:



                readlsn += sectSize;
                return 1;
            }
        }

        while (!sceCdStStop()) {


































            if (breath) {
                ccBreathThread(breath);
            }
        }


        while (!sceCdStStart(readlsn, &cdMode)) {
            if (breath) {
                ccBreathThread(breath);
            }
        }
    }
}

int ccCdvd::ReadSt(unsigned int sectSize, void* buf)
{


    ccCdStRead(sectSize, buf, 1, readlsn, cdMode);
    return 1;
}

void ccCdvd::StStart(unsigned int lsn)
{
    int ret;
    int errCnt;
    errCnt = 0;
    for (;;) {


        ret = sceCdStStart(lsn, &cdMode);
        if (ret == 1) {
            break;
        }
        ccBreathThread(1);



        errCnt++;
        if (errCnt > 300) {
            errCnt = 0;
        }
    }











    readlsn = lsn;
}

void ccCdvd::StInit()
{





    sceCdDiskReady(0);































    sceCdStInit(0x40, 4, iop_buf);
}
