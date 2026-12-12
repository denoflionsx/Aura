#include "cchalt.h"
#include "libcdvd.h"
#include "sifrpc.h"
#include "string.h"
#include "system/cdvd.h"
#include "system/ringbuff.h"
#include "system/sysmem.h"
#include "system/thread.h"
#include "imoq/text.h"
#include <algorithm>
#include <iterator>

static int iop_buf;
ccCdvd* ccCd;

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
    ccCd->SetSpindle(SCECdSpinMax);
    ccCd->cdMode.datapattern = SCECdSecS2048;
    while (!sceCdSearchFile(&ccCd->fpSound, "\\DATA\\SNDDATA.BIN;1")) {
    }
    while (!sceCdSearchFile(&ccCd->fpData, "\\DATA\\DATA.BIN;1")) {
    }

    // Cutscene banks, indexed by STREAMDATA::type: the retail English and dual-audio banks (0-5)
    // and the Japanese Vol 1/2 banks (6, 7)
    while (!sceCdSearchFile(&ccCd->fpStreamP[0], "\\STREAM\\STRCMNE.BIN;1")) {
    }

    while (!sceCdSearchFile(&ccCd->fpStreamP[1], "\\STREAM\\STR1E.BIN;1")) {
    }

    while (!sceCdSearchFile(&ccCd->fpStreamP[2], "\\STREAM\\STR2E.BIN;1")) {
    }

    while (!sceCdSearchFile(&ccCd->fpStreamP[5], "\\STREAM\\STRSUBE.BIN;1")) {
    }

    while (!sceCdSearchFile(&ccCd->fpStreamP[3], "\\STREAM\\STR3E.BIN;1")) {
    }

    while (!sceCdSearchFile(&ccCd->fpStreamP[4], "\\STREAM\\STR4E.BIN;1")) {
    }

    // The Japanese banks are built from Infection's and Mutation's voices (the Super-ROM's
    // repack): without them, the English ones play (strtbl.cpp, ccGetStreamData).
    if (!sceCdSearchFile(&ccCd->fpStreamP[6], "\\STREAM\\STR1.BIN;1")) {
        ccCd->fpStreamP[6].size = 0;
    }
    if (!sceCdSearchFile(&ccCd->fpStreamP[7], "\\STREAM\\STR2.BIN;1")) {
        ccCd->fpStreamP[7].size = 0;
    }

    sceSifInitRpc(0);
    sceSifInitIopHeap();
    iop_buf = sceSifAllocIopHeap(0x20000);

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

void* ccCdvd::Read(const char* fname, int)
{
    sceCdlFILE fp;
    void* buf;

    if (!sceCdSearchFile(&fp, fname)) {
        return 0;
    }

    buf = ccMalloc((fp.size + 0x7FF) & ~0x7FF);
    sceCdRead(fp.lsn, (fp.size + 0x7FF) / 0x800, buf, &cdMode);
    sceCdSync(0);
    return buf;
}

void ccLoadModule(const char* name, int args, char* argp)
{
    char module[64];
    char tmp[64];

    imoq::CopyText(module, "cdrom0:\\MODULES\\");
    imoq::CopyText(tmp, name);

    imoq::AppendText(tmp, ";1");
    strupr(tmp);

    imoq::AppendText(module, tmp);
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

        if (ret == static_cast<int>(sectSize)) {
            switch (err) {
            case 0xFFFFFFFFu:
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

void ccCdvd::Read_Blocks(ccRingBufferTh& buffer, usize remaining)
{
    constexpr usize sector_size = 0x800;
    while (remaining && !buffer.CheckCancelWriteBlock()) {
        char* address;
        const usize capacity = buffer.CheckWriteBlock(&address);
        if (!capacity || capacity % sector_size) {
            ccHalt();
        }
        const usize size = std::min(capacity, remaining);
        const u32 sectors = static_cast<u32>(1 + (size - 1) / sector_size);
        ccCdStRead(sectors, address, 1, readlsn, cdMode);
        buffer.SetWriteBlock(size);
        remaining -= size;
    }
    buffer.EndWriteBlock();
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
