#ifndef SPRITE_H
#define SPRITE_H

#include "libgraph.h"

class ccBltGrp;
class ccClutChunk;
class ccDma;
class ccLayer;
class ccSprite;
class ccTexChunk;

extern ulong ccSpriteColorTable[];

class ccSprite {
public:
    /* 0x00 */ int flipFlag;
    /* 0x04 */ int ctrl;
    /* 0x08 */ int type;
    /* 0x0C */ int nreg;
    /* 0x10 */ ulong tag[2];
    /* 0x20 */ int packetNum;
    /* 0x24 */ int packetMax;
    /* 0x28 */ int packetSize;
    /* 0x2C */ ccDma* packet;
    /* 0x30 */ float transp;
    /* 0x34 */ float cx;
    /* 0x38 */ float cy;
    /* 0x3C */ float rot;
    /* 0x40 */ float dx;
    /* 0x44 */ float dy;
    /* 0x48 */ float sx;
    /* 0x4C */ float sy;
    /* 0x50 */ int su;
    /* 0x54 */ int sv;
    /* 0x58 */ int wu;
    /* 0x5C */ int wv;
    /* 0x60 */ int wi;
    /* 0x68 */ ulong color[4][2];
    /* 0xA8 */ ccLayer* layer;
    /* 0xAC */ int alphaBlendType;
    /* 0xB0 */ sceGsTex0 tex0;
    /* 0xB8 */ sceGsTex1 tex1;
    /* 0xC0 */ ccBltGrp* bltGrp;
    /* 0xC4 */ ccTexChunk* texChunk;
    /* 0xC8 */ ccClutChunk* clutChunk;

    ccSprite();
    ~ccSprite();
    void SetTag(class ccSpriteTex* t);
    void CopyTex(ccSprite* m);
    void Trans();
    void SetPrim(int m, int t);
    void SetTex(char* ccs, char* chunk, int tr);
    void MakePacket(int code, int t);
    void MakePacketStr(char* str, int t);
    void SendPacket();

    void SetColor(ulong col)
    {
        color[0][0] = (col & 0xFF) | ((col & 0xFF00) << 24);
        color[0][1] = (color[0][1] & 0xFFFFFFFF00000000) | ((col & 0xFF0000) >> 16);
    }

    void SetColor(int n)
    {
        SetColor(ccSpriteColorTable[n]);
    }

    void SetAlpha(int a)
    {
        color[0][1] = (color[0][1] & 0xFF) | ((ulong)a << 32);
    }

    void SetSize(int w, int h)
    {
        sx = w;
        su = w;
        sy = h;
        sv = h;
    }

    void SetDrawSize(float w, float h)
    {
        sx = w;
        sy = h;
    }

    void SetTexelSize(int w, int h)
    {
        su = w;
        sv = h;
    }

    void SetDrawPos(int x, int y)
    {
        dx = x;
        dy = y;
    }

    void SetTexPos(int u, int v, int i)
    {
        wu = u << 4;
        wv = v << 4;
        wi = i;
    }

    void SetCenter(float x, float y)
    {
        cx = x;
        cy = y;
    }

    void Scale(float s)
    {
        sx *= s;
        sy *= s;
        cx *= s;
        cy *= s;
    }

    void SetPos(float x, float y)
    {
        dx = x;
        dy = y;
    }

    void SetRotate(float r)
    {
        rot = r;
    }

    void OnCtrl(int f)
    {
        ctrl |= f;
    }

    void OffCtrl(int f)
    {
        ctrl &= ~f;
    }

    void SetDrawLayer(ccLayer* l)
    {
        layer = l;
    }

    ccLayer* GetDrawLayer()
    {
        return layer;
    }
}; /* size 0xd0 */
#ifndef PC_PORT
typedef char check_size_ccSprite[sizeof(ccSprite) == 0xd0 ? 1 : -1];
#endif

class ccMask : public ccSprite {
public:
    /* 0xD0 */ ccSprite* msp;

    ccMask(int m, int ms);
    ~ccMask();
    void MakePacketS(int code, int t);
    void SendPacketS();
}; /* size 0xd8 */
#ifdef __MWERKS__
typedef char check_size_ccMask[sizeof(ccMask) == 0xd8 ? 1 : -1];
#endif

inline void SetAlphaBlendType(ccSprite* s, int t)
{
    s->alphaBlendType = t;
}

#endif
