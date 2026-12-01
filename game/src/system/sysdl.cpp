#include "system/sysdl.h"
#include "imoq/vector.h"
#include <iterator>

ccDrawPacket* ccDrawPacket::root;
unsigned char* ccDrawPacket::checkAdrs;
int ccDrawPacket::checkSize;
ccDrawPacketTag* ccDrawPacket::checkTag;
ccDrawPacketTag** ccDrawPacket::checkRoot;
int ccDrawPacket::delGrpNum;

// Groups freed this frame. Tags point at their slot, so slots live in blocks that never move.
static constexpr int delGrpBlockSize = 64;
static imoq::Vector<ccDrawPacketTag**> delGrpBlocks;

ccDrawPacketTag** ccDrawPacket::NewDelGrpSlot()
{
    const int block = delGrpNum / delGrpBlockSize;
    if (block == static_cast<int>(delGrpBlocks.size())) {
        delGrpBlocks.push_back(new ccDrawPacketTag*[delGrpBlockSize]);
    }
    return &delGrpBlocks[block][delGrpNum++ % delGrpBlockSize];
}

void ccDrawPacket::Init(int size)
{
    ccDrawPacket* p;

    workTop = (ccDrawPacketTag*)ccMalloc(size);
    workTop->size = size;
    workTop->next = 0;
    workTop->grpRootPtr = 0;

    workEnd = (ccDrawPacketTag*)((unsigned char*)workTop + size);

    searchTop = workTop;

    if (root) {
        for (p = root; p->next; p = p->next) {
        }
        next = 0;
        p->next = this;
    }
    else {
        next = root;
        root = this;
    }
}

inline void ReturnCheck()
{
    unsigned int size = ccDrawPacket::checkSize + sizeof(ccDrawPacketTag);
    ccDrawPacketTag* tag;

    ccDrawPacket::checkTag->size -= size;
    tag = (ccDrawPacketTag*)ccDrawPacket::checkAdrs;
    tag->size = size;
    tag->grpRootPtr = 0;
    ccDrawPacket::checkSize = 0;
    ccDrawPacket::checkTag = 0;
}

inline void Unify(ccDrawPacket* p)
{
    ccDrawPacketTag* tag;
    ccDrawPacketTag* ntag;
    ccDrawPacketTag** use;
    ccDrawPacketTag** nuse;
    int f;

    tag = p->workTop;
    use = tag->grpRootPtr;
    for (ntag = (ccDrawPacketTag*)((unsigned char*)tag + tag->size); ntag != p->workEnd; ntag = (ccDrawPacketTag*)((unsigned char*)ntag + ntag->size)) {
        nuse = ntag->grpRootPtr;
        f = (spointer)use | (spointer)nuse;
        if (f == 0) {
            tag->size += ntag->size;
        }
        else {
            use = nuse;
            tag = ntag;
        }
    }
}

void ccDrawPacket::UnifyFreeWorkAll()
{
    int i;
    int delNum;
    ccDrawPacketTag* ntag;
    ccDrawPacket* now;

    delNum = delGrpNum;
    for (i = 0; i < delNum; i++) {
        for (ntag = delGrpBlocks[i / delGrpBlockSize][i % delGrpBlockSize]; ntag; ntag = ntag->next) {
            ntag->grpRootPtr = 0;
        }
    }

    delGrpNum = 0;
    if (checkSize) {
        i = checkSize + sizeof(ccDrawPacketTag);

        checkTag->size -= i;

        ntag = (ccDrawPacketTag*)checkAdrs;
        ntag->size = i;
        ntag->grpRootPtr = 0;
        checkSize = 0;

        checkTag = 0;
    }

    for (now = root; now; now = now->next) {
        Unify(now);
    }
}

ccDrawPacketTag* ccDrawPacket::GetFreeWork(int size, ccDrawPacketTag*& grpRoot)
{
    ccDrawPacketTag* ctag = checkTag;
    ccDrawPacketTag* tag;
    ccDrawPacketTag* stag;

    stag = searchTop;
    tag = stag;
    while (tag != workEnd) {
        if (tag->size > static_cast<unsigned int>(size) && tag->grpRootPtr == 0 && tag != ctag) {
            goto found;
        }

        tag = (ccDrawPacketTag*)((unsigned char*)tag + tag->size);
    }

    tag = workTop;
    while (tag != stag) {
        if (tag->size > static_cast<unsigned int>(size) && tag->grpRootPtr == 0 && tag != ctag) {
            goto found;
        }

        tag = (ccDrawPacketTag*)((unsigned char*)tag + tag->size);
    }

    return 0;

found:
    stag = (ccDrawPacketTag*)((unsigned char*)tag + tag->size);
    searchTop = stag == workEnd ? stag : workTop;
    return tag;
}

// Reuses the largest unused tail; frees the smaller remainder
sceDmaTag* ccDrawPacket::SearchFreeWork(int size, ccDrawPacketTag*& grpRoot, int csize1)
{
    ccDrawPacket* now;
    ccDrawPacketTag* tag;
    unsigned char* cadrs1;
    unsigned char* cadrs2;
    int csize2;

    for (now = root; now; now = now->next) {
        if ((tag = now->GetFreeWork(size + sizeof(ccDrawPacketTag), grpRoot))) {
            tag->grpRootPtr = &grpRoot;
            tag->next = grpRoot;
            grpRoot = tag;
            size += sizeof(ccDrawPacketTag);
            csize1 += sizeof(ccDrawPacketTag);
            cadrs1 = checkAdrs;

            cadrs2 = (unsigned char*)tag + size;
            csize2 = tag->size - size;

            if (csize2 < csize1) {
                if (csize2 > static_cast<int>(sizeof(ccDrawPacketTag) * 2)) {
                    tag->size = size;

                    ((ccDrawPacketTag*)cadrs2)->size = csize2;
                    ((ccDrawPacketTag*)cadrs2)->grpRootPtr = 0;
                }
            }
            else {
                checkAdrs = cadrs2;
                checkSize = csize2 - sizeof(ccDrawPacketTag);
                checkTag = tag;
                checkRoot = &grpRoot;

                if (csize1 != sizeof(ccDrawPacketTag)) {
                    ((ccDrawPacketTag*)cadrs1)->size = csize1;
                    ((ccDrawPacketTag*)cadrs1)->grpRootPtr = 0;
                }
            }

            return (sceDmaTag*)(tag + 1);
        }
    }

    return 0;
}

ccDrawPacketCtrl::ccDrawPacketCtrl()
{
    grp[0].grpRoot = 0;
    grp[0].dtag0 = 0;
    grp[0].dtag1 = 0;
    grp[1].grpRoot = 0;
    grp[1].dtag0 = 0;
    grp[1].dtag1 = 0;
    useGrp = &grp[0];
    drawGrp = &grp[1];
}

inline void* GetWorkSub(int size, ccDrawPacketTag*& grpRoot, int csize)
{
    if (csize == 0 || csize < size) {
        return ccDrawPacket::SearchFreeWork(size, grpRoot, csize);
    }

    if (ccDrawPacket::checkRoot != &grpRoot) {
        // Tail belongs to another group; split it off
        ccDrawPacketTag* ctag;
        ccDrawPacketTag* tag;
        unsigned char* next;

        size += sizeof(ccDrawPacketTag);
        ctag = ccDrawPacket::checkTag;
        tag = (ccDrawPacketTag*)ccDrawPacket::checkAdrs;
        csize += sizeof(ccDrawPacketTag);
        ctag->size = (unsigned char*)tag - (unsigned char*)ctag;
        next = (unsigned char*)tag + size;
        tag->size = csize;
        csize -= size;
        tag->grpRootPtr = &grpRoot;
        tag->next = grpRoot;
        grpRoot = tag;
        if (csize <= static_cast<int>(sizeof(ccDrawPacketTag) * 2)) {
            ccDrawPacket::checkSize = 0;
        }
        else {
            ccDrawPacket::checkAdrs = next;
            ccDrawPacket::checkSize = csize - sizeof(ccDrawPacketTag);
            ccDrawPacket::checkTag = tag;
            ccDrawPacket::checkRoot = &grpRoot;
        }

        return tag + 1;
    }
    else {
        unsigned char* adrs = ccDrawPacket::checkAdrs;

        ccDrawPacket::checkSize = csize - size;
        ccDrawPacket::checkAdrs = adrs + size;
        return adrs;
    }
}

#ifdef PC_PORT
extern "C" void ps2_log(const char* fmt, ...);
#endif
void* ccDrawPacketCtrl::GetWork(int size)
{
#ifdef PC_PORT
    void* work = GetWorkSub(size, useGrp->grpRoot, ccDrawPacket::checkSize);
    if (!work) {
        // the draw that asked is dropped (and what follows it in that model): say so, a few times
        static int logged;
        if (logged < 8) {
            logged++;
            ps2_log("[packet] draw packet memory is full (%d bytes asked): a draw was dropped", size);
        }
    }
    return work;
#else
    return GetWorkSub(size, useGrp->grpRoot, ccDrawPacket::checkSize);
#endif
}
