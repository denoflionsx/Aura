#include "mwUtils_PS2.h"
#include "eekernel.h"
#include "eeregs.h"
#include "sifdev.h"
#include "string.h"

void mwInit(void)
{
    __initialize_cpp_rts(__static_init, __static_init_end, __exception_table_start__, __exception_table_end__);
}

// Returns bytes read; -1 error, 0 empty or unreadable
int mwBload(char* pFilePath, void* pAddress)
{
    int rfd;
    void* pBuffer;
    int size;
    int size2;
    unsigned char argp[16];

    size = 0;
    rfd = sceOpen(pFilePath, SCE_RDONLY);
    if (rfd >= 0) {
        size = sceLseek(rfd, 0, SCE_SEEK_END);
        sceLseek(rfd, 0, SCE_SEEK_SET);
    }

    if (size > 0) {
        size2 = size;
        *(unsigned char*)argp = 0x10;
        sceDevctl("cdrom0:", 0x4382, argp, 1, 0, 0);
        pBuffer = pAddress;
        size = sceRead(rfd, pBuffer, size);
        if (size >= 0 && size != size2) {
            size = -1;
        }
    }

    if (rfd >= 0) {
        sceClose(rfd);
    }

    return size;
}

typedef struct {
    /* 0x00 */ unsigned char identifier[3];
    /* 0x03 */ unsigned char version;
    /* 0x04 */ unsigned int id;
    /* 0x08 */ unsigned int address;
    /* 0x0C */ unsigned int sz_text;
    /* 0x10 */ unsigned int sz_data;
    /* 0x14 */ unsigned int sz_bss;
    /* 0x18 */ unsigned int _static_init;
    /* 0x1C */ unsigned int _static_init_end;
    /* 0x20 */ unsigned char name[32];
} mwOverlayHeader; /* size 0x40 */

// Clears the BSS after the image and runs the overlay's constructors
static void mwStartOverlay(void** ppAddress, int size)
{
    mwOverlayHeader* hdr;
    int bss;

    hdr = (mwOverlayHeader*)*ppAddress;
    bss = hdr->sz_bss;
    FlushCache(2);
    if (bss) {
        *ppAddress = (char*)*ppAddress + size;
        memset(*ppAddress, 0, bss);
    }

    __initialize_cpp_rts((StaticInitializer*)hdr->_static_init, (StaticInitializer*)hdr->_static_init_end, 0, 0);
}

int mwLoadOverlay(char* pFilePath, void* pAddress)
{
    int size;
    int result;

    result = 0;
    size = mwBload(pFilePath, pAddress);
    if (size > 0) {
        mwStartOverlay(&pAddress, size);
        result = 1;
    }

    return result;
}

// Unused; retail's link dropped them
static int mwHdlrID_VIF0;
static int mwHdlrID_VIF1;
static int mwHdlrState_VIF0;
static int mwHdlrState_VIF1;

// FAKEMATCH
int mwDbgVifHandler(int ca)
{
    tVIF_MARK mark;

    *(unsigned int*)&mark = *(volatile unsigned int*)0x10003C30;
    mwHdlrState_VIF1 = mark.MARK;
    return 0;
}

// FAKEMATCH
static void DroppedDbgVif(void)
{
    mwHdlrID_VIF1 = AddIntcHandler(5, mwDbgVifHandler, 0);
}

static int mwHdlrID_DMAC_VIF0;
static int mwHdlrID_DMAC_VIF1;
static int mwHdlrID_DMAC_GIF;
static int mwHdlrID_DMAC_FROM_IPU;
static int mwHdlrID_DMAC_TO_IPU;
static int mwHdlrID_DMAC_FROM_SPR;
static int mwHdlrID_DMAC_TO_SPR;
static int mwHdlrState_DMAC_VIF0;
static int mwHdlrState_DMAC_VIF1;
static int mwHdlrState_DMAC_GIF;
