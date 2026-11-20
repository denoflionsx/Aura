#ifndef SHADOW_H
#define SHADOW_H

#include "libdma.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "system/system.h"

class ccMmatChunk;
class ccStreamReader;
class ccVertexMinMum;

class ccView;

class ccShadowChunk : public ccChunkBasis {
public:
    /* 0x08 */ signed short pri;
    /* 0x0A */ unsigned short buffx;
    /* 0x0C */ unsigned short buffy;
    /* 0x0E */ unsigned short buffw;
    /* 0x10 */ unsigned short buffh;
    /* 0x12 */ unsigned short zbuffx;
    /* 0x14 */ unsigned short zbuffy;
    /* 0x16 */ unsigned char multi;
    /* 0x17 */ unsigned char shift;
    /* 0x18 */ float length;

    ccShadowChunk();
}; /* size 0x1c */

class ccShadowPacketList {
public:
    /* 0x00 */ ccShadowPacketList* next;
    /* 0x04 */ unsigned char alpha;
    /* 0x08 */ sceDmaTag* tags;
    /* 0x0C */ sceDmaTag* tage;
}; /* size 0x10 */
#ifndef PC_PORT
typedef char check_size_ccShadowPacketList[sizeof(ccShadowPacketList) == 0x10 ? 1 : -1];
#endif

class ccShadowPacket {
public:
    /* 0x000 */ ccShadowPacket* next;
    /* 0x010 */ ccLayer layer;
    /* 0x050 */ ccShadowPacketList plistTbl[16];
    /* 0x150 */ ccShadowPacketList* plistRoot;
    /* 0x154 */ signed short plistNum;
    /* 0x156 */ signed short buffAdrs;
    /* 0x158 */ signed short zbuffAdrs;
    /* 0x15A */ unsigned char buffTw;
    /* 0x15B */ unsigned char buffTh;
    /* 0x15C */ unsigned char type;
    /* 0x15D */ unsigned char alpha;
    /* 0x15E */ unsigned char multi;
    /* 0x15F */ unsigned char shift;

    ccShadowPacket(short pri, ccView* view);
    ccShadowPacket(ccShadowChunk* chunk, ccView* view);
    ~ccShadowPacket();
    void SetShadowGSReg(ccLayer* layer, short tbp0, short zbp0, short tpsm, unsigned char tw, unsigned char th);
    void TransShadowTex(int flag);
    void FillShadowBuff(unsigned char alpha);
    void SetShadowPacket();
    static void SetShadowPacketAll();
    ccShadowPacketList* GetPacketList(int alpha);
    void AddPacket(int alpha, void* tag1, void* tag2);
    void SetBuffer(int x, int y, int w, int h);
    void SetZBuffer(unsigned char type, short x, short y)
    {
        zbuffAdrs = ccGetPageAdrs(type, x, y) << 5;
    }

    void SetShift(unsigned char value)
    {
        shift = value;
    }

    void SetAlpha(unsigned char value)
    {
        alpha = value;
    }

    void SetMulti(unsigned char value)
    {
        multi = value;
    }

    static ccShadowPacket* root;
}; /* size 0x160 */
#ifndef PC_PORT
typedef char check_size_ccShadowPacket[sizeof(ccShadowPacket) == 0x160 ? 1 : -1];
#endif

int DecodeShadowModel(ccMmatChunk* mmat, ccChunkIndex* index, ccStreamReader* readBuff, ccVertexMinMum& vmm);

#endif
