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
    int size = 0;

    rfd = sceOpen(pFilePath, SCE_RDONLY);
    if (rfd >= 0) {
        size = sceLseek(rfd, 0, SCE_SEEK_END);
        sceLseek(rfd, 0, SCE_SEEK_SET);
    }

    if (size > 0) {
        int expected = size;
        unsigned char argp[16];
        argp[0] = 0x10;
        sceDevctl("cdrom0:", 0x4382, argp, 1, 0, 0);
        size = sceRead(rfd, pAddress, size);
        if (size >= 0 && size != expected) {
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

// Clears the BSS after the loaded image, synchronizes caches, and runs overlay constructors.
static void mwStartOverlay(void** ppAddress, int size)
{
    mwOverlayHeader* hdr = (mwOverlayHeader*)*ppAddress;
    unsigned int bss = hdr->sz_bss;

    if (bss != 0) {
        *ppAddress = (char*)*ppAddress + size;
        memset(*ppAddress, 0, bss);
    }
    FlushCache(WRITEBACK_DCACHE);
    FlushCache(INVALIDATE_ICACHE);

    __initialize_cpp_rts((StaticInitializer*)hdr->_static_init, (StaticInitializer*)hdr->_static_init_end, 0, 0);
}

#ifdef DEBUG
__attribute__((noinline)) void mwOverlayNotifyToDebugger(const void* pAddress)
{
    __asm__ volatile("" : : "r"(pAddress) : "memory");
}
#endif

int mwLoadOverlay(char* pFilePath, void* pAddress)
{
    int size = mwBload(pFilePath, pAddress);
    if (size > 0) {
        mwOverlayNotifyToDebugger(pAddress);
        mwStartOverlay(&pAddress, size);
        return 1;
    }
    return 0;
}

static int mwHdlrID_VIF0 = -1;
static int mwHdlrID_VIF1 = -1;
static int mwHdlrState_VIF0;
static int mwHdlrState_VIF1;

#ifdef PC_PORT
void mwDbgVifBreak(void) // (no debugger to stop: the port never installs these handlers)
{
}
#else
__attribute__((noinline)) void mwDbgVifBreak(void)
{
    __asm__ volatile("break");
}
#endif

int mwDbgVifHandler(int ca)
{
    switch (ca) {
    case INTC_VIF0:
        if ((DGET_VIF0_STAT() & (VIF0_STAT_VIS_M | VIF0_STAT_MRK_M)) != 0) {
            tVIF_MARK mark = *(volatile tVIF_MARK*)VIF0_MARK;
            if (mark.MARK == 0x1234) {
                mwDbgVifBreak();
                *VIF0_MARK = 0;
                *VIF0_FBRST = VIF0_FBRST_STC_M;
            }
        }
        break;
    case INTC_VIF1:
        if ((DGET_VIF1_STAT() & (VIF1_STAT_VIS_M | VIF1_STAT_MRK_M)) != 0) {
            tVIF_MARK mark = *(volatile tVIF_MARK*)VIF1_MARK;
            if (mark.MARK == 0x1234) {
                mwDbgVifBreak();
                *VIF1_MARK = 0;
                *VIF1_FBRST = VIF1_FBRST_STC_M;
            }
        }
        break;
    }

    ExitHandler();
    return 0;
}

#ifdef __cplusplus
extern "C" {
#endif

int mwDbgVifBreakEnable(void)
{
    if (mwHdlrID_VIF0 == -1) {
        mwHdlrID_VIF0 = AddIntcHandler(INTC_VIF0, mwDbgVifHandler, 0);
    }
    if (mwHdlrID_VIF1 == -1) {
        mwHdlrID_VIF1 = AddIntcHandler(INTC_VIF1, mwDbgVifHandler, 0);
    }
    if (mwHdlrState_VIF0 == 0) {
        mwHdlrState_VIF0 = EnableIntc(INTC_VIF0);
    }
    if (mwHdlrState_VIF1 == 0) {
        mwHdlrState_VIF1 = EnableIntc(INTC_VIF1);
    }
    return 0;
}

int mwDbgVifBreakDisable(void)
{
    if (mwHdlrID_VIF0 != -1) {
        RemoveIntcHandler(INTC_VIF0, mwHdlrID_VIF0);
        mwHdlrID_VIF0 = -1;
    }
    if (mwHdlrID_VIF1 != -1) {
        RemoveIntcHandler(INTC_VIF1, mwHdlrID_VIF1);
        mwHdlrID_VIF1 = -1;
    }
    if (mwHdlrState_VIF0 == 1) {
        DisableIntc(0);
        mwHdlrState_VIF0 = 0;
    }
    if (mwHdlrState_VIF1 != -1) {
        DisableIntc(1);
        mwHdlrState_VIF1 = 0;
    }
    return 0;
}

int mwDbgDmaBreakEnable(void)
{
    return 0;
}

int mwDbgDmaBreakDisable(void)
{
    return 0;
}

#ifdef __cplusplus
}
#endif
