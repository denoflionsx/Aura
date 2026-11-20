#include "eekernel.h"
#include "libgraph.h"
#include "system/sysblt.h"
#include "system/sysframe.h"
#include "system/syslayer.h"
#include "system/system.h"
#include "system/sysdl.h"

inline void AddPacketAfter(sceDmaTag* tag, sceDmaTag* head, sceDmaTag* tail)
{
    if ((1 << (tag->id >> 4)) & 0x39) {
        tag = (sceDmaTag*)((char*)tag + (tag->qwc + 1) * 16);
    }

    if ((1 << (tail->id >> 4)) & 0x39) {
        tail = (sceDmaTag*)((char*)tail + (tail->qwc + 1) * 16);
    }

    tail->next = tag->next;
    tag->next = head;
}

void ccBltData::Init(unsigned char type, unsigned char psm, unsigned short w, unsigned short h)
{
    unsigned short bw;

    bw = ccGetTexTransW(psm, w);
    this->type = type;
    dataSize = ccGetTexTransSize(psm, w, h);
    buffSize = ccGetTexBuffSizeSub(psm, w, h);
    dataAdrs = (u_long128*)ccMalloc(dataSize << 4);
    flag = 0;
    dupFlag = 1;
    *(ulong*)&bitbltbuf = ((ulong)bw << 16) | ((ulong)psm << 24) | ((ulong)bw << 48) | ((ulong)psm << 56);
    *(ulong*)&trxreg = (ulong)w | ((ulong)h << 32);
}

void ccBltData::MakePacketLoadDataSub(ccLayer* layer, int num, _sceDmaTag* tag)
{
    int i;

    for (i = 0; i < num; i++) {
        this[i].MakePacketLoadDataSub(layer, tag);
    }
}

void ccBltData::MakePacketLoadDataSub(ccLayer* layer, sceDmaTag* tag)
{
    ccLoadImageDL* dl;

    dl = (ccLoadImageDL*)layer->packetCtrl.GetWork(sizeof(ccLoadImageDL));
    if (dl) {
        *(u_long128*)&dl->dmaTag0 = 0;
        dl->dmaTag0.qwc = 6;
        dl->dmaTag0.id = 0x10;
        dl->dmaTag0.p[0] = 0x13000000;
        dl->dmaTag0.p[1] = 0x51000006;
        *(u_long128*)&dl->gifTag0 = 0;
        dl->gifTag0.NLOOP = 4;
        dl->gifTag0.EOP = 1;
        dl->gifTag0.NREG = 1;
        dl->gifTag0.REGS0 = 14;
        *(ulong*)&dl->bitbltbuf = *(ulong*)&bitbltbuf & 0xFFFFFFFF00000000UL;
        dl->bitbltbufAdrs = 0x50;
        *(ulong*)&dl->trxpos = 0;
        dl->trxposAdrs = 0x51;
        *(ulong*)&dl->trxreg = *(ulong*)&trxreg;
        dl->trxregAdrs = 0x52;
        *(ulong*)&dl->trxdir = 0;
        dl->trxdirAdrs = 0x53;
        *(u_long128*)&dl->gifTag1 = 0;
        dl->gifTag1.NLOOP = dataSize;
        dl->gifTag1.EOP = 1;
        dl->gifTag1.FLG = 2;
        *(u_long128*)&dl->dmaTag1 = 0;
        dl->dmaTag1.qwc = dataSize;
        dl->dmaTag1.next = (sceDmaTag*)dataAdrs;
        dl->dmaTag1.id = 0x30;
        dl->dmaTag1.p[1] = dataSize | 0x51000000;
        *(u_long128*)&dl->dmaTag2 = 0;
        dl->dmaTag2.id = 0x20;
        if (tag) {
            AddPacketAfter(tag, &dl->dmaTag0, &dl->dmaTag2);
        }
        else {
            AddPacketFront(&layer->packetCtrl, &dl->dmaTag0, &dl->dmaTag2);
        }
    }
}

void ccBltData::LoadData()
{
    sceGsLoadImage gsLdImage;

    sceGsSetDefLoadImage(&gsLdImage, bitbltbuf.DBP, bitbltbuf.DBW, bitbltbuf.DPSM, 0, 0, trxreg.RRW, trxreg.RRH);
    FlushCache(0);
    sceGsExecLoadImage(&gsLdImage, dataAdrs);
    sceGsSyncPath(0, 0);
}

void ccBltData::SetDataAdrs(u_long128* dataAdrs)
{
    if (dupFlag) {
        ccFree(this->dataAdrs);
    }

    dupFlag = 0;
    this->dataAdrs = dataAdrs;
}

ccBltGrp::ccBltGrp()
{
    infoRoot = 0;
    infoEnd = 0;
}

ccBltGrp::~ccBltGrp()
{
    ccBltData* now;
    ccBltData* nxt;

    for (now = infoRoot; now; now = nxt) {
        nxt = now->next;
        delete now;
    }
}

void ccBltGrp::SetBuffAdrs(short adrs)
{
    ccBltData* now;

    for (now = infoRoot; now; now = now->next) {
        now->bitbltbuf.DBP = now->bitbltbuf.SBP = adrs;
        adrs += now->buffSize;
    }
}

void ccBltGrp::AddBltInfo(ccBltData* blt)
{
    if (!infoRoot) {
        infoRoot = blt;
    }
    else {
        infoEnd->next = blt;
    }

    infoEnd = blt;
    blt->next = 0;
}

void ccBltGrp::AddLoadImageDL(ccLayer* layer)
{
    ccBltData* blt;
    ccLoadImageDL* dl;

    FlushCache(0);
    for (blt = infoRoot; blt; blt = blt->next) {
        dl = (ccLoadImageDL*)layer->packetCtrl.GetWork(sizeof(ccLoadImageDL));
        if (dl) {
            *(u_long128*)&dl->dmaTag0 = 0;
            dl->dmaTag0.qwc = 6;
            dl->dmaTag0.id = 0x10;
            dl->dmaTag0.p[0] = 0x13000000;
            dl->dmaTag0.p[1] = 0x51000006;
            *(u_long128*)&dl->gifTag0 = 0;
            dl->gifTag0.NLOOP = 4;
            dl->gifTag0.EOP = 1;
            dl->gifTag0.NREG = 1;
            dl->gifTag0.REGS0 = 14;
            *(ulong*)&dl->bitbltbuf = *(ulong*)&blt->bitbltbuf & 0xFFFFFFFF00000000UL;
            dl->bitbltbufAdrs = 0x50;
            *(ulong*)&dl->trxpos = 0;
            dl->trxposAdrs = 0x51;
            *(ulong*)&dl->trxreg = *(ulong*)&blt->trxreg;
            dl->trxregAdrs = 0x52;
            *(ulong*)&dl->trxdir = 0;
            dl->trxdirAdrs = 0x53;
            *(u_long128*)&dl->gifTag1 = 0;
            dl->gifTag1.NLOOP = blt->dataSize;
            dl->gifTag1.EOP = 1;
            dl->gifTag1.FLG = 2;
            *(u_long128*)&dl->dmaTag1 = 0;
            dl->dmaTag1.qwc = blt->dataSize;
            dl->dmaTag1.next = (sceDmaTag*)blt->dataAdrs;
            dl->dmaTag1.id = 0x30;
            dl->dmaTag1.p[1] = blt->dataSize | 0x51000000;
            *(u_long128*)&dl->dmaTag2 = 0;
            dl->dmaTag2.id = 0x20;
            AddPacketFront(&layer->packetCtrl, &dl->dmaTag0, &dl->dmaTag2);
        }
    }
}
