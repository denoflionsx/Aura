#ifndef SYSDL_H
#define SYSDL_H

#include "types.h"
#include "libdma.h"

// Work-area block header; data follows
class ccDrawPacketTag {
public:
    /* 0x00 */ ccDrawPacketTag* next;
    /* 0x04 */ ccDrawPacketTag** grpRootPtr; // Owning group list; 0 = free
    /* 0x08 */ unsigned int size; // Includes this header
} __attribute__((aligned(16))); /* sizeof = 0x10 */

class ccDrawPacket {
public:
    /* 0x00 */ ccDrawPacket* next;
    /* 0x04 */ ccDrawPacketTag* searchTop;
    /* 0x08 */ ccDrawPacketTag* workTop;
    /* 0x0C */ ccDrawPacketTag* workEnd;

    ccDrawPacket()
    {
    }

    ccDrawPacket(int size)
    {
        Init(size);
    }

    void Init(int size);
    static void UnifyFreeWorkAll();
    ccDrawPacketTag* GetFreeWork(int size, ccDrawPacketTag*& grpRoot);
    static sceDmaTag* SearchFreeWork(int size, ccDrawPacketTag*& grpRoot, int csize1);

    static ccDrawPacket* root;
    // Unused tail of the last block, kept for reuse
    static unsigned char* checkAdrs;
    static int checkSize;
    static ccDrawPacketTag* checkTag;
    static ccDrawPacketTag** checkRoot;
    static unsigned short delGrpNum;
    static ccDrawPacketTag* delGrpTbl[64];
}; /* size 0x10 */

class ccDrawPacketGrp {
public:
    /* 0x00 */ ccDrawPacketTag* grpRoot;
    /* 0x04 */ sceDmaTag* dtag0;
    /* 0x08 */ sceDmaTag* dtag1;
}; /* size 0xc */

class ccDrawPacketCtrl {
public:
    /* 0x00 */ ccDrawPacketGrp* useGrp;
    /* 0x04 */ ccDrawPacketGrp* drawGrp;
    /* 0x08 */ ccDrawPacketGrp grp[2];

    ccDrawPacketCtrl();
    ~ccDrawPacketCtrl();
    void* GetWork(int size);
    void AddPacketBack(sceDmaTag*, sceDmaTag*);
}; /* size 0x20 */

// Second tag's callback runs when the chain reaches it
class ccDmaFuncTag {
public:
    /* 0x00 */ sceDmaTag dmaTag;
    /* 0x10 */ sceDmaTag dmaTag2;
}; /* size 0x20 */

// Retail's libcc3d emits no copy of this
#ifndef LIBCC3D_IMPL
inline ccDrawPacketCtrl::~ccDrawPacketCtrl()
{
    ccDrawPacketTag* tag;
    ccDrawPacketTag** root;

    for (tag = useGrp->grpRoot; tag; tag = tag->next) {
        tag->grpRootPtr = 0;
    }

    tag = drawGrp->grpRoot;
    if (tag) {
        root = &ccDrawPacket::delGrpTbl[ccDrawPacket::delGrpNum];
        *root = tag;
        for (; tag; tag = tag->next) {
            tag->grpRootPtr = root;
        }

        ccDrawPacket::delGrpNum++;
    }
}
#endif

inline void FlipPacketGroups(ccDrawPacketCtrl* ctrl)
{
    ccDrawPacketTag* tag;

    ctrl->drawGrp->dtag0 = 0;
    ctrl->drawGrp->dtag1 = 0;
    for (tag = ctrl->drawGrp->grpRoot; tag; tag = tag->next) {
        tag->grpRootPtr = 0;
    }

    ctrl->drawGrp->grpRoot = 0;
    ctrl->useGrp = ctrl->drawGrp;
    ctrl->drawGrp = ctrl->drawGrp == &ctrl->grp[0] ? &ctrl->grp[1] : &ctrl->grp[0];
}

// Needs -O2: include before optimization_level 4
inline void ccDrawPacketCtrl::AddPacketBack(sceDmaTag* head, sceDmaTag* tail)
{
    sceDmaTag* t;

    t = useGrp->dtag1;
    if (t) {
        if ((1 << (t->id >> 4)) & 0x39) {
            t = (sceDmaTag*)((char*)t + (t->qwc + 1) * 16);
        }

        t->next = head;
        useGrp->dtag1 = tail;
    }
    else {
        useGrp->dtag0 = head;
        useGrp->dtag1 = tail;
    }
}

inline void AddPacketFront(ccDrawPacketCtrl* c, _sceDmaTag* head, _sceDmaTag* tail)
{
    _sceDmaTag* t;

    if (c->useGrp->dtag0) {
        t = tail;
        if ((1 << (t->id >> 4)) & 0x39) {
            t = (_sceDmaTag*)((char*)t + (t->qwc + 1) * 16);
        }

        t->next = c->useGrp->dtag0;
        c->useGrp->dtag0 = head;
    }
    else {
        c->useGrp->dtag0 = head;
        c->useGrp->dtag1 = tail;
    }
}

#endif
