#ifndef SYSBLT_H
#define SYSBLT_H

#include "eetypes.h"
#include "libdma.h"
#include "libgraph.h"
#include "system/sysmem.h"
#ifdef PC_PORT
#include "pc_vk_render.h"
#endif

class ccLayer;

class ccBltData;

class ccBltData {
public:
    /* 0x00 */ ccBltData* next;
    /* 0x04 */ u_long128* dataAdrs;
    /* 0x08 */ unsigned int dataSize;
    /* 0x0C */ signed short buffSize;
    /* 0x0E */ unsigned char type;
    /* 0x0F */ unsigned char flag;
    /* 0x10 */ sceGsBitbltbuf bitbltbuf;
    /* 0x18 */ sceGsTrxreg trxreg;
    /* 0x20 */ unsigned char dupFlag;

    ccBltData()
    {
    }

    ccBltData(unsigned char type, unsigned char psm, unsigned short w, unsigned short h)
    {
        Init(type, psm, w, h);
    }

    ~ccBltData()
    {
#ifdef PC_PORT
        PC_VkInvalidateTex(this);
#endif
        if (dupFlag) {
            ccFree(dataAdrs);
        }
    }

    void SetBuffAdrs(short adrs)
    {
        bitbltbuf.DBP = bitbltbuf.SBP = adrs;
    }

    // Skips data already in VRAM
    void MakePacketLoadData(ccLayer* layer, int num, _sceDmaTag* tag)
    {
        if (~flag & 2) {
            MakePacketLoadDataSub(layer, num, tag);
        }
    }

    void MakePacketLoadData(ccLayer* layer, _sceDmaTag* tag)
    {
        if (~flag & 2) {
            MakePacketLoadDataSub(layer, tag);
        }
    }

    void Init(unsigned char type, unsigned char psm, unsigned short w, unsigned short h);
    void MakePacketLoadDataSub(ccLayer* layer, int num, _sceDmaTag* tag);
    void MakePacketLoadDataSub(ccLayer* layer, _sceDmaTag* tag);
    void LoadData();
    void SetDataAdrs(u_long128* dataAdrs);
}; /* size 0x28 */
#ifndef PC_PORT
typedef char check_size_ccBltData[sizeof(ccBltData) == 0x28 ? 1 : -1];
#endif

class ccBltGrp {
public:
    /* 0x00 */ ccBltData* infoRoot;
    /* 0x04 */ ccBltData* infoEnd;

    ccBltGrp();
    ~ccBltGrp();
    void SetBuffAdrs(short adrs);
    void AddBltInfo(ccBltData* blt);
    void AddLoadImageDL(ccLayer* layer);
}; /* size 0x8 */
#ifndef PC_PORT
typedef char check_size_ccBltGrp[sizeof(ccBltGrp) == 0x8 ? 1 : -1];
#endif

class ccLoadImageDL {
public:
    /* 0x00 */ sceDmaTag dmaTag0;
    /* 0x10 */ sceGifTag gifTag0;
    /* 0x20 */ sceGsBitbltbuf bitbltbuf;
    /* 0x28 */ slong bitbltbufAdrs;
    /* 0x30 */ sceGsTrxpos trxpos;
    /* 0x38 */ slong trxposAdrs;
    /* 0x40 */ sceGsTrxreg trxreg;
    /* 0x48 */ slong trxregAdrs;
    /* 0x50 */ sceGsTrxdir trxdir;
    /* 0x58 */ slong trxdirAdrs;
    /* 0x60 */ sceGifTag gifTag1;
    /* 0x70 */ sceDmaTag dmaTag1;
    /* 0x80 */ sceDmaTag dmaTag2;
}; /* size 0x90 */
#ifndef PC_PORT
typedef char check_size_ccLoadImageDL[sizeof(ccLoadImageDL) == 0x90 ? 1 : -1];
#endif

#endif
