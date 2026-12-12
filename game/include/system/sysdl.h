#ifndef SYSDL_H
#define SYSDL_H

#include "types.h"
#include "libdma.h"
#include "pc_render.h"

template <class Packet> inline void Set_Render_Call(Packet* packet, PcRenderOp operation, void* argument)
{
    packet->tag = {};
    packet->tag.id = 0x20;
    packet->tag.qwc = 1;
    packet->tag.p[1] = 0x0F000000;
    packet->call = { operation, argument };
}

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
    static int delGrpNum;
    static ccDrawPacketTag** NewDelGrpSlot();
};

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

// The DMA chain stops at the first tag. The host runs the callback and resumes at the second tag's link.
class ccDmaFuncTag {
public:
    sceDmaTag dmaTag;
    sceDmaTag dmaTag2;
    void (*Callback)(void*);
    void* Data;
};

inline ccDrawPacketCtrl::~ccDrawPacketCtrl()
{
    ccDrawPacketTag* tag;
    ccDrawPacketTag** root;

    for (tag = useGrp->grpRoot; tag; tag = tag->next) {
        tag->grpRootPtr = 0;
    }

    tag = drawGrp->grpRoot;
    if (tag) {
        root = ccDrawPacket::NewDelGrpSlot();
        *root = tag;
        for (; tag; tag = tag->next) {
            tag->grpRootPtr = root;
        }
    }
}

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

inline sceDmaTag* Packet_Link(sceDmaTag* tag)
{
    // REFE, REF, REFS and CALL reserve the address for the transfer.
    if ((1 << (tag->id >> 4)) & 0x39) {
        return tag + tag->qwc + 1;
    }
    return tag;
}

inline void Insert_Packets_After(sceDmaTag* previous, sceDmaTag* head, sceDmaTag* tail)
{
    auto* link = Packet_Link(previous);
    Packet_Link(tail)->next = link->next;
    link->next = head;
}

inline void ccDrawPacketCtrl::AddPacketBack(sceDmaTag* head, sceDmaTag* tail)
{
    if (useGrp->dtag1) {
        Packet_Link(useGrp->dtag1)->next = head;
    }
    else {
        useGrp->dtag0 = head;
    }
    useGrp->dtag1 = tail;
}

inline void AddPacketFront(ccDrawPacketCtrl* control, sceDmaTag* head, sceDmaTag* tail)
{
    auto* group = control->useGrp;
    if (group->dtag0) {
        Packet_Link(tail)->next = group->dtag0;
    }
    else {
        group->dtag1 = tail;
    }
    group->dtag0 = head;
}

#endif
