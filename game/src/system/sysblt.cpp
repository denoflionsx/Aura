#include "eekernel.h"
#include "libgraph.h"
#include "system/sysblt.h"
#include "system/sysframe.h"
#include "system/syslayer.h"
#include "system/system.h"
#include "system/sysdl.h"
#ifdef PC_PORT
#include "pc_render.h"
#endif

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
#ifdef PC_PORT
    PC_VkInvalidateTex(this);
#endif
}

void ccBltData::MakePacketLoadDataSub(ccLayer* layer, int num, _sceDmaTag* tag)
{
    int i;
    for (i = 0; i < num; i++) {
        this[i].MakePacketLoadDataSub(layer, tag);
    }
}

#ifdef PC_PORT
// The render-command layer (port/include/pc_render.h): the upload as a record in the packets'
// place (a native call), naming the data rather than sending it; 0 if memory ran out.
struct PcTexUploadPacket {
    sceDmaTag tag;
    void* call[2];
    PcTexUpload upload;
};
#endif

#ifdef PC_PORT
// The upload of blt's data as a record, after tag or at the layer's front; 0 if memory ran out.
static int PC_AddUploadRecord(ccLayer* layer, ccBltData* blt, sceDmaTag* tag)
{
    if (!PC_NativeRender()) {
        return 0;
    }
    PcTexUploadPacket* pk = (PcTexUploadPacket*)layer->packetCtrl.GetWork(sizeof(PcTexUploadPacket));
    if (!pk) {
        return 0;
    }
    *(u_long128*)&pk->tag = 0;
    pk->tag.id = 0x20;
    pk->tag.qwc = 1;
    pk->tag.p[1] = 0x0F000000; // native call: the next quadword
    pk->call[0] = (void*)PC_RenderTexUpload;
    pk->call[1] = &pk->upload;
    pk->upload.data = blt->dataAdrs;
    pk->upload.qwc = blt->dataSize;
    pk->upload.pad = PC_VkTexEpoch();
    pk->upload.bitbltbuf = *(ulong*)&blt->bitbltbuf & 0xFFFFFFFF00000000UL;
    pk->upload.trxreg = *(ulong*)&blt->trxreg;
    pk->upload.blt = blt;
    if (tag) {
        AddPacketAfter(tag, &pk->tag, &pk->tag);
    }
    else {
        AddPacketFront(&layer->packetCtrl, &pk->tag, &pk->tag);
    }
    return 1;
}
#endif

void ccBltData::MakePacketLoadDataSub(ccLayer* layer, sceDmaTag* tag)
{
    ccLoadImageDL* dl;

#ifdef PC_PORT
    if (PC_AddUploadRecord(layer, this, tag)) {
        return;
    }
#endif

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
#ifdef PC_PORT
    PC_VkInvalidateTex(this);
#endif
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

    blt = infoRoot;
    if (blt) {
        do {
#ifdef PC_PORT
            if (PC_AddUploadRecord(layer, blt, 0)) {
                continue; // (to the while: the next one)
            }
#endif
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
        } while ((blt = blt->next) != 0);
    }
}
