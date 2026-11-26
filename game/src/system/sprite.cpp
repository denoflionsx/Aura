// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 689 after 30
#pragma name_counter 1089 after 271
#include "libvu0.h"
#include "system/fade.h"
#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/sprite.h"
#include "system/sysblt.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#ifdef PC_PORT
#include "pc_render.h"
#include "pc_input.h"
#ifdef PC_PORT
// Where sprites land, for the mouse (pc_input.h): their corners, in 1/16 GS pixels.
extern int pc_hit_open; // libcc3d.cpp
extern int pc_hud_dropping; // port/game/hud_scale.cpp
int PC_HudDrops(ccLayer* l); // ... and whether a sprite in layer l goes (the map's stays for UI mods' map picture)
#define PC_HIT_SPRITE(x0, y0, x1, y1)                                                                                                                                    \
    do {                                                                                                                                                                 \
        if (pc_hit_open) {                                                                                                                                               \
            PC_HitNoteScreen((x0) / 16.0f, (y0) / 16.0f, (x1) / 16.0f, (y1) / 16.0f);                                                                                    \
        }                                                                                                                                                                \
    } while (0)
#define PC_HIT_SPRITE4(a, b, c, d)                                                                                                                                       \
    do {                                                                                                                                                                 \
        if (pc_hit_open) {                                                                                                                                               \
            PC_HitNoteScreen((a)[0] / 16.0f, (a)[1] / 16.0f, (a)[0] / 16.0f, (a)[1] / 16.0f);                                                                            \
            PC_HitNoteScreen((b)[0] / 16.0f, (b)[1] / 16.0f, (b)[0] / 16.0f, (b)[1] / 16.0f);                                                                            \
            PC_HitNoteScreen((c)[0] / 16.0f, (c)[1] / 16.0f, (c)[0] / 16.0f, (c)[1] / 16.0f);                                                                            \
            PC_HitNoteScreen((d)[0] / 16.0f, (d)[1] / 16.0f, (d)[0] / 16.0f, (d)[1] / 16.0f);                                                                            \
        }                                                                                                                                                                \
    } while (0)
#else
#define PC_HIT_SPRITE(x0, y0, x1, y1)
#define PC_HIT_SPRITE4(a, b, c, d)
#endif
#endif
#include "system/system.h"
#include "system/font.h"
#include "system/sysdl.h"

extern const ulong alphaBlendTbl[];

class ccChunkIndex;
class ccBltGrpChunk;

class ccSpriteTex {
public:
    /* 0x00 */ sceDmaTag nextTag;
    /* 0x10 */ sceGifTag giftag;
    /* 0x20 */ sceGsTest test;
    /* 0x28 */ slong testaddr;
    /* 0x30 */ sceGsZbuf zbuf;
    /* 0x38 */ slong zbufaddr;
    /* 0x40 */ sceGsTexflush texflush;
    /* 0x48 */ slong texflushaddr;
    /* 0x50 */ sceGsTex0 tex0;
    /* 0x58 */ slong tex0addr;
    /* 0x60 */ sceGsTex1 tex1;
    /* 0x68 */ slong tex1addr;
    /* 0x70 */ sceGsClamp clamp1;
    /* 0x78 */ slong clamp1addr;
    /* 0x80 */ sceGsAlpha alpha1;
    /* 0x88 */ slong alpha1addr;
}; /* size 0x90 */
#ifndef PC_PORT
typedef char check_size_ccSpriteTex[sizeof(ccSpriteTex) == 0x90 ? 1 : -1];
#endif

static const ulong ccSpriteGIFtagTF[2] = { 0x60AB400000008000, 0x0000000000535316 };
static const ulong ccSpriteGIFtagTRF[2] = { 0xA0AA400000000001, 0x0000005353535316 };
static const ulong ccSpriteGIFtagTG[2] = { 0xD0AE400000000001, 0x0005315315315316 };
static const ulong ccSpriteGIFtagTRG[2] = { 0xD0AE400000000001, 0x0005315315315316 };
static const ulong ccSpriteGIFtagF[2] = { 0x30A3400000008000, 0x0000000000000551 };
static const ulong ccSpriteGIFtagRF[2] = { 0x50A2400000000001, 0x0000000000055551 };
static const ulong ccSpriteGIFtagG[2] = { 0x80A6400000000001, 0x0000000051515151 };
static const ulong ccSpriteGIFtagRG[2] = { 0x80A6400000000001, 0x0000000051515151 };

ulong ccSpriteColorTable[24] = {
    0x80484848, 0x80801814, 0x80141880, 0x80800880, 0x80108010, 0x80808000, 0x80008080, 0x80808080, 0x80202020, 0x80600808, 0x80080860, 0x80600060,
    0x80086008, 0x80606000, 0x80006060, 0x80000000, 0x80606060, 0x80805030, 0x80383880, 0x80804080, 0x80488048, 0x80808048, 0x80488080, 0x80105080,
};

// FAKEMATCH
static double DroppedDouble(double a, double b)
{
    return a + b;
}

ccSprite::ccSprite()
{
    flipFlag = 0;
    ctrl = 0;
    type = 0;

    packetNum = 0;
    packetMax = 0;
    packetSize = 0;
    packet = 0;

    cx = cy = 0.0f;
    rot = 0.0f;

    dx = dy = 0.0f;
    sx = sy = 0.0f;
    su = sv = 0;
    wu = wv = 0;
    wi = 1;
    color[0][0] = color[0][1] = color[1][0] = color[1][1] = color[2][0] = color[2][1] = color[3][0] = color[3][1] = 0x80 | ((ulong)0x80 << 32);








    transp = 1.0f;
    alphaBlendType = 0;
    layer = 0;
    bltGrp = 0;
    texChunk = 0;
    clutChunk = 0;
}

ccSprite::~ccSprite()
{
}

void ccSprite::SetPrim(int m, int t)
{
    if (m) {
        packetMax = m;
        type = t;
        switch (t) {
        case 1:
            ctrl = 0xB;
            tag[0] = ccSpriteGIFtagTRF[0];
            tag[1] = ccSpriteGIFtagTRF[1];
            nreg = 0xA;
            packetSize = m * (nreg + 1) + 1;
            break;
        case 2:
            ctrl = 0xD;
            tag[0] = ccSpriteGIFtagTG[0];
            tag[1] = ccSpriteGIFtagTG[1];
            nreg = 0xD;
            packetSize = m * (nreg + 1) + 1;
            break;
        case 3:
            ctrl = 0xF;
            tag[0] = ccSpriteGIFtagTRG[0];
            tag[1] = ccSpriteGIFtagTRG[1];
            nreg = 0xD;
            packetSize = m * (nreg + 1) + 1;
            break;
        case 5:
            ctrl = 0xA;
            tag[0] = ccSpriteGIFtagRF[0];
            tag[1] = ccSpriteGIFtagRF[1];
            nreg = 5;
            packetSize = m * (nreg + 1) + 1;
            break;
        case 6:
            ctrl = 0xC;
            tag[0] = ccSpriteGIFtagG[0];
            tag[1] = ccSpriteGIFtagG[1];
            nreg = 8;
            packetSize = m * (nreg + 1) + 1;
            break;
        case 7:
            ctrl = 0xE;
            tag[0] = ccSpriteGIFtagRG[0];
            tag[1] = ccSpriteGIFtagRG[1];
            nreg = 8;
            packetSize = m * (nreg + 1) + 1;
            break;
        // These primitives share one GIF tag across the batch.
        case 0:
            ctrl = 1;
            tag[0] = ccSpriteGIFtagTF[0];
            tag[1] = ccSpriteGIFtagTF[1];
            nreg = 6;
            packetSize = m * nreg + 2;
            break;
        case 4:
            ctrl = 0;
            tag[0] = ccSpriteGIFtagF[0];
            tag[1] = ccSpriteGIFtagF[1];
            nreg = 3;
            packetSize = m * nreg + 2;
            break;
        }
    }
}

static inline ccLayer* LayerOf(ccSprite* s)
{
    ccLayer* l = s->layer;

    if (!l) {
        l = ccLayer::GetActive();
    }

    return l;
}
#ifdef PC_PORT
// Where a point of a sprite's 2D layer lands on screen, in fractions of it (pc_input.h's), for
// screens whose items are part of a picture (the mouse's rows).
void PC_SpriteToScreen(ccSprite* s, float x, float y, float* fx, float* fy)
{
    ccLayer* l = LayerOf(s);
    float v[4] = { x, y, 0.0f, 1.0f };
    int o[4];
    l->view->ApplyLayerScreenMatrix(o, v);
    *fx = ((float)o[0] / 16.0f - (2048.0f - (float)ccSys->screenW / 2.0f)) / (float)ccSys->screenW;
    *fy = ((float)o[1] / 16.0f - (2048.0f - (float)ccSys->screenH / 2.0f)) / (float)ccSys->screenH;
}
#endif

static inline ccDma* PacketTop(ccSprite* s, ccLayer* l)
{
    if (!s->packet) {
        s->packet = (ccDma*)l->packetCtrl.GetWork((s->packetSize << 4) + 0x90);
        if (!s->packet) {
            return 0;
        }
    }

    if (s->ctrl & 8) {
        return (ccDma*)((char*)s->packet + (s->packetNum * (s->nreg + 1) << 4) + 0xA0);
    }

    return (ccDma*)((char*)s->packet + (s->packetNum * s->nreg << 4) + 0xB0);
}

static inline void SendTexTag(ccLayer* l, ccDma* t)
{
    t->ul64[0] = 0x20000008;
    AddPacketFront(&l->packetCtrl, &t->dmaTag, &t->dmaTag);
}
#ifdef PC_PORT
// The render-command layer (port/include/pc_render.h): the state and quads packets as one record
// in their place, with the texture's identity; 0 if its memory ran out (the packets go as before).
struct PcSpritePacket {
    sceDmaTag tag;
    void* call[2];
    PcSpriteBatch batch;
};
static PcSpritePacket* PcSpriteRecord(ccSprite* s, ccLayer* l, ccDma* quads, unsigned int quadsQwc)
{
    PcSpritePacket* pk;
    pk = (PcSpritePacket*)l->packetCtrl.GetWork(sizeof(PcSpritePacket));
    if (!pk) {
        return 0;
    }
    *(u_long128*)&pk->tag = 0;
    pk->tag.id = 0x20;
    pk->tag.qwc = 1;
    pk->tag.p[1] = 0x0F000000; // native call: the next quadword
    pk->call[0] = (void*)PC_RenderSpriteBatch;
    pk->call[1] = &pk->batch;
    pk->batch.state = &s->packet[1];
    pk->batch.stateQwc = 8;
    pk->batch.quads = quads;
    pk->batch.quadsQwc = quadsQwc;
    pk->batch.texChunk = s->texChunk;
    pk->batch.clutChunk = s->clutChunk;
    pk->batch.bltGrp = s->bltGrp;
    pk->batch.ctrl = s->ctrl;
    pk->batch.type = s->type;
    pk->batch.nreg = s->nreg;
    pk->batch.count = s->packetNum;
    return pk;
}
#endif

void ccSprite::SendPacket()
{
    ccLayer* l;
    ccDma* p;
#ifdef PC_PORT
    ccDma* quads = 0;
    unsigned int quadsQwc = 0;
    int native = PC_NativeRender();
#endif
    if (flipFlag) {
        return;
    }

    l = layer;
    if (!l) {
        l = ccLayer::GetActive();
    }



    if (packetNum && packet) {










        p = &packet[9];




        p->ul128 = 0;

        if (ctrl & 8) {
            int pn;
            pn = packetNum * (nreg + 1);


            p->ul32[2] = 0x11000000;
            p->ul32[3] = pn | 0x50000000;


            ((ccDma*)((char*)p + (pn << 4) + 16 - ((nreg + 1) << 4)))->ul64[0] |= 0x8000;

            p->ul64[0] = (unsigned int)(((unsigned int)(((pn + 1) << 4) + 15) >> 4) + 0x1FFFFFFF);
#ifdef PC_PORT
            quads = &p[1];
            quadsQwc = pn;
            if (!native)
#endif
                AddPacketFront(&l->packetCtrl, &p->dmaTag, &p->dmaTag);
        }
        else {
            int pn;
            pn = packetNum * nreg;


            p->ul32[2] = 0x11000000;
            p->ul32[3] = (pn + 1) | 0x50000000;


            p[1].ul64[0] = tag[0];
            p[1].ul64[1] = tag[1];
            p[1].ul32[0] |= packetNum;
            p->ul64[0] = (unsigned int)(((unsigned int)(((pn + 2) << 4) + 15) >> 4) + 0x1FFFFFFF);
#ifdef PC_PORT
            quads = &p[1];
            quadsQwc = pn + 1;
            if (!native)
#endif
                AddPacketFront(&l->packetCtrl, &p->dmaTag, &p->dmaTag);
        }
    }

    if (packet) {

        SetTag((ccSpriteTex*)packet);
#ifdef PC_PORT
        PcSpritePacket* rec = native ? PcSpriteRecord(this, l, quads, quadsQwc) : 0;
        if (rec) {
            AddPacketFront(&l->packetCtrl, &rec->tag, &rec->tag);
        }
        else {
            if (native && quads) {
                AddPacketFront(&l->packetCtrl, &p->dmaTag, &p->dmaTag); // (as before)
            }
            SendTexTag(l, packet);
        }
#else
        SendTexTag(l, packet);
#endif
        Trans();
    }

    packetNum = 0;
    packet = 0;
}

void ccSprite::MakePacket(int code, int t)
{
    char str[2];
    str[0] = code;
    if (!t) {
        str[1] = 0;
    }
    else {
        str[1] = -1;
    }

    MakePacketStr(str, t);
}

struct S {
    ccDma tex;
    ccDma rgba01;
    ccDma rgba02;
    ccDma rgba03;
    ccDma rgba04;
    ccDma trgba01;
    ccDma trgba02;
    ccDma trgba03;
    ccDma trgba04;
    ccDma srgba01;
    ccDma srgba02;
    ccDma srgba03;
    ccDma srgba04;
    ccDma v01;
    ccDma v02;
    ccDma v03;
    ccDma v04;
    ccDma t01;
    ccDma t02;
    ccDma t03;
    ccDma t04;
    int u;
    int v;
    int inv;
    int wu;
    int wv;
    int wi;
    unsigned int cdi;
    int bvi;
    int rlim;
    float bvf[2][2];
    sceVu0FVECTOR dv;
    sceVu0FVECTOR sv;
    sceVu0FVECTOR nxv;
    sceVu0FVECTOR nyv;
    sceVu0IVECTOR dvi;
    sceVu0IVECTOR svi;
    sceVu0FMATRIX m;
};
#ifndef PC_PORT
typedef char check_size_S[sizeof(S) == 0x230 ? 1 : -1];
#endif

void ccSprite::MakePacketStr(char* str, int t)
{
    ccLayer* l;
    ccDma* p;
    S* s;
    ulong a;
    int nl;
    int i;













    if (flipFlag) {
        return;
    }
    if (!fontTex) {
        return;
    }
#ifdef PC_PORT
    if (pc_hud_dropping && PC_HudDrops(LayerOf(this))) {
        return; // (between PC_HudBegin and PC_HudEnd of a part a UI mod hides: hud_scale.cpp)
    }
#endif

    l = layer;
    if (!l) {
        l = ccLayer::GetActive();
    }


    p = PacketTop(this, LayerOf(this));
    if (!p) {
        return;
    }


    s = (S*)ccSpadAlloc(sizeof(S));


    if (ctrl & 1) {
        s->tex.ul128 = 0;
        s->tex.ul64[0] = *(ulong*)&tex0;
        s->u = su << 4;
        s->v = sv << 4;
        s->inv = (1 << tex0.TH) << 4;
        s->wu = wu;
        s->wv = wv;
        s->wi = wi;
    }



    if (ctrl & 2) {
        sceVu0UnitMatrix(s->m);
        sceVu0RotMatrixZ(s->m, s->m, -rot);

        s->nxv[0] = sx;
        s->nxv[1] = 0.0f;
        s->nxv[2] = 0.0f;
        s->nxv[3] = 1.0f;
        sceVu0ApplyMatrix(s->nxv, s->m, s->nxv);

        s->nyv[0] = 0.0f;
        s->nyv[1] = sy;
        s->nyv[2] = 0.0f;
        s->nyv[3] = 1.0f;
        sceVu0ApplyMatrix(s->nyv, s->m, s->nyv);

        s->dv[0] = cx;
        s->dv[1] = cy;
        s->dv[2] = 0.0f;
        s->dv[3] = 1.0f;
        sceVu0ApplyMatrix(s->dv, s->m, s->dv);

        s->dv[0] += dx;
        s->dv[1] += dy;
        s->dv[2] = 0.0f;
        s->dv[3] = 1.0f;

        s->bvf[0][0] = s->dv[0];
        s->bvf[0][1] = s->dv[1];
        s->bvf[1][0] = dx;
        s->bvf[1][1] = dy;
    }
    else {
        s->dv[0] = dx + cx;
        s->dv[1] = dy + cy;
        s->dv[2] = 0.0f;
        s->dv[3] = 1.0f;
        l->view->ApplyLayerScreenMatrix(s->dvi, s->dv);

        s->sv[0] = sx * l->view->layer_screen[0][0];
        s->sv[1] = sy * l->view->layer_screen[1][1];
        s->sv[2] = 0.0f;
        s->sv[3] = 1.0f;
        sceVu0FTOI0Vector(s->svi, s->sv);

        s->bvi = s->dvi[0];
        s->bvf[1][0] = dx;
    }



    a = (color[0][1] >> 32) & 0xFF;
    a = (ulong)((float)a * transp);
    s->trgba01.ul64[0] = color[0][0];
    s->trgba01.ul64[1] = (color[0][1] & 0xFF) | (a << 32);

    if (ctrl & 4) {
        a = (color[1][1] >> 32) & 0xFF;
        a = (ulong)((float)a * transp);
        s->trgba02.ul64[0] = color[1][0];
        s->trgba02.ul64[1] = (color[1][1] & 0xFF) | (a << 32);

        a = (color[2][1] >> 32) & 0xFF;
        a = (ulong)((float)a * transp);
        s->trgba03.ul64[0] = color[2][0];
        s->trgba03.ul64[1] = (color[2][1] & 0xFF) | (a << 32);

        a = (color[3][1] >> 32) & 0xFF;
        a = (ulong)((float)a * transp);
        s->trgba04.ul64[0] = color[3][0];
        s->trgba04.ul64[1] = (color[3][1] & 0xFF) | (a << 32);
    }

    if (ctrl & 0x10) {

        a = (color[0][1] >> 32) & 0xFF;
        a = (ulong)((float)a * transp);
        s->srgba01.ul64[0] = 0x10 | ((ulong)0x10 << 32);
        s->srgba01.ul64[1] = 0x10 | (a << 32);

        if (ctrl & 4) {
            a = (color[1][1] >> 32) & 0xFF;
            a = (ulong)((float)a * transp);
            s->srgba02.ul64[0] = 0x10 | ((ulong)0x10 << 32);
            s->srgba02.ul64[1] = 0x10 | (a << 32);

            a = (color[2][1] >> 32) & 0xFF;
            a = (ulong)((float)a * transp);
            s->srgba03.ul64[0] = 0x10 | ((ulong)0x10 << 32);
            s->srgba03.ul64[1] = 0x10 | (a << 32);

            a = (color[3][1] >> 32) & 0xFF;
            a = (ulong)((float)a * transp);
            s->srgba04.ul64[0] = 0x10 | ((ulong)0x10 << 32);
            s->srgba04.ul64[1] = 0x10 | (a << 32);
        }
    }
    while (1) {


        s->cdi = *str;
        str++;
        s->cdi &= 0xFF;

        nl = 0;
        if (!t) {
            if (s->cdi == 0) {
                break;
            }
            if (s->cdi == 10) {
                nl = 1;
            }
            if (s->cdi <= 32 || s->cdi >= 0x80) {
                goto advance;
            }
            s->cdi -= 32;
        }
        else {
            if (s->cdi == 0xFF) {
                break;
            }
            if (s->cdi == 0xFE) {
                nl = 1;
            }
        }

        if (nl) {
            if (ctrl & 2) {
                s->bvf[0][0] += s->nyv[0];
                s->bvf[0][1] += s->nyv[1];
                s->dv[0] = s->bvf[0][0];
                s->dv[1] = s->bvf[0][1];
                dx = s->bvf[1][0] + s->nyv[0];
                dy = s->bvf[1][1] + s->nyv[1];
            }
            else {
                s->dvi[0] = s->bvi;
                s->dvi[1] += s->svi[1];
                dx = s->bvf[1][0];
                dy += sy;
            }
            continue;
        }

        for (i = 0; i < 2; i++) {
            if (packetNum >= packetMax) {
                goto end;
            }

            if (i == 0) {
                if (!(ctrl & 0x10)) {
                    continue;
                }

                if (ctrl & 2) {
                    s->dv[0] += l->view->layer_screen[0][0];
                    s->dv[1] += l->view->layer_screen[1][1];
                }
                else {
                    s->dvi[0] += l->view->layer_screen[0][0];
                    s->dvi[1] += l->view->layer_screen[1][1];
                }
                s->rgba01.ul128 = s->srgba01.ul128;
                s->rgba02.ul128 = s->srgba02.ul128;
                s->rgba03.ul128 = s->srgba03.ul128;
                s->rgba04.ul128 = s->srgba04.ul128;
            }
            else {
                if (ctrl & 0x10) {

                    if (ctrl & 2) {
                        s->dv[0] -= l->view->layer_screen[0][0];
                        s->dv[1] -= l->view->layer_screen[1][1];
                    }
                    else {
                        s->dvi[0] -= l->view->layer_screen[0][0];
                        s->dvi[1] -= l->view->layer_screen[1][1];
                    }
                }
                s->rgba01.ul128 = s->trgba01.ul128;
                s->rgba02.ul128 = s->trgba02.ul128;
                s->rgba03.ul128 = s->trgba03.ul128;
                s->rgba04.ul128 = s->trgba04.ul128;
            }

            if (ctrl & 8) {
                if (ctrl & 1) {
                    s->t01.ul128 = 0;
                    s->t01.ul32[0] = s->u * (s->cdi % s->wi) + s->wu;
                    s->t01.ul32[1] = s->inv - s->wv - s->v * (s->cdi / s->wi) - 1;

                    s->t02.ul128 = s->t01.ul128;
                    s->t02.ul32[1] -= s->v - 1;

                    s->t03.ul128 = s->t01.ul128;
                    s->t03.ul32[0] += s->u;

                    s->t04.ul128 = s->t01.ul128;
                    s->t04.ul32[0] += s->u;
                    s->t04.ul32[1] -= s->v - 1;

                    if (ctrl & 0x20) {
                        s->v01.ul128 = s->t01.ul128;
                        s->t01.ul128 = s->t03.ul128;
                        s->t03.ul128 = s->v01.ul128;
                        s->v01.ul128 = s->t02.ul128;
                        s->t02.ul128 = s->t04.ul128;
                        s->t04.ul128 = s->v01.ul128;
                        s->t01.ul32[0]--;
                        s->t02.ul32[0]--;
                        s->t03.ul32[0]--;
                        s->t04.ul32[0]--;
                    }
                    if (ctrl & 0x40) {
                        s->v01.ul128 = s->t01.ul128;
                        s->t01.ul128 = s->t02.ul128;
                        s->t02.ul128 = s->v01.ul128;
                        s->v01.ul128 = s->t03.ul128;
                        s->t03.ul128 = s->t04.ul128;
                        s->t04.ul128 = s->v01.ul128;
                    }
                }





                if (ctrl & 2) {
                    s->rlim = 0;

                    l->view->ApplyLayerScreenMatrix(s->dvi, s->dv);

                    if (s->dvi[0] > 0x9000 || s->dvi[0] + s->svi[0] < 0x7000 || s->dvi[1] > 0x8E00 || s->dvi[1] + s->svi[1] < 0x7200) {

                        s->rlim++;
                    }
                    s->v01.ul128 = 0;
                    s->v01.ul32[0] = s->dvi[0];
                    s->v01.ul32[1] = s->dvi[1];

                    s->sv[0] = s->dv[0] + s->nyv[0];
                    s->sv[1] = s->dv[1] + s->nyv[1];
                    s->sv[2] = 0.0f;
                    s->sv[3] = 1.0f;
                    l->view->ApplyLayerScreenMatrix(s->dvi, s->sv);

                    if (s->dvi[0] > 0x9000 || s->dvi[0] + s->svi[0] < 0x7000 || s->dvi[1] > 0x8E00 || s->dvi[1] + s->svi[1] < 0x7200) {

                        s->rlim++;
                    }
                    s->v02.ul128 = 0;
                    s->v02.ul32[0] = s->dvi[0];
                    s->v02.ul32[1] = s->dvi[1];

                    s->sv[0] = s->dv[0] + s->nxv[0];
                    s->sv[1] = s->dv[1] + s->nxv[1];
                    s->sv[2] = 0.0f;
                    s->sv[3] = 1.0f;
                    l->view->ApplyLayerScreenMatrix(s->dvi, s->sv);

                    if (s->dvi[0] > 0x9000 || s->dvi[0] + s->svi[0] < 0x7000 || s->dvi[1] > 0x8E00 || s->dvi[1] + s->svi[1] < 0x7200) {

                        s->rlim++;
                    }
                    s->v03.ul128 = 0;
                    s->v03.ul32[0] = s->dvi[0];
                    s->v03.ul32[1] = s->dvi[1];

                    s->sv[0] = s->nyv[0] + (s->dv[0] + s->nxv[0]);
                    s->sv[1] = s->nyv[1] + (s->dv[1] + s->nxv[1]);
                    s->sv[2] = 0.0f;
                    s->sv[3] = 1.0f;
                    l->view->ApplyLayerScreenMatrix(s->dvi, s->sv);

                    if (s->dvi[0] > 0x9000 || s->dvi[0] + s->svi[0] < 0x7000 || s->dvi[1] > 0x8E00 || s->dvi[1] + s->svi[1] < 0x7200) {

                        s->rlim++;
                    }
                    s->v04.ul128 = 0;
                    s->v04.ul32[0] = s->dvi[0];
                    s->v04.ul32[1] = s->dvi[1];
                    PC_HIT_SPRITE4(s->v01.ul32, s->v02.ul32, s->v03.ul32, s->v04.ul32);

                    if (s->rlim >= 4) {
                        continue;
                    }
                }
                else {

                    if (s->dvi[0] > 0x9000 || s->dvi[0] + s->svi[0] < 0x7000 || s->dvi[1] > 0x8E00 || s->dvi[1] + s->svi[1] < 0x7200) {
                        continue;
                    }




                    s->v01.ul128 = 0;
                    s->v01.ul32[0] = s->dvi[0];
                    s->v01.ul32[1] = s->dvi[1];

                    PC_HIT_SPRITE(s->dvi[0], s->dvi[1], s->dvi[0] + s->svi[0], s->dvi[1] + s->svi[1]);
                    s->v02.ul128 = s->v01.ul128;
                    s->v02.ul32[1] += s->svi[1];

                    s->v03.ul128 = s->v01.ul128;
                    s->v03.ul32[0] += s->svi[0];

                    s->v04.ul128 = s->v01.ul128;
                    s->v04.ul32[0] += s->svi[0];
                    s->v04.ul32[1] += s->svi[1];
                }

                p[0].ul64[0] = tag[0];
                p[0].ul64[1] = tag[1];

                switch (type) {
                case 1:
                    p[1].ul128 = s->tex.ul128;
                    p[2].ul128 = s->rgba01.ul128;

                    p[3].ul128 = s->t01.ul128;
                    p[4].ul128 = s->v01.ul128;

                    p[5].ul128 = s->t02.ul128;
                    p[6].ul128 = s->v02.ul128;

                    p[7].ul128 = s->t03.ul128;
                    p[8].ul128 = s->v03.ul128;

                    p[9].ul128 = s->t04.ul128;
                    p[10].ul128 = s->v04.ul128;
                    break;
                case 2:
                case 3:
                    p[1].ul128 = s->tex.ul128;

                    p[2].ul128 = s->rgba01.ul128;
                    p[3].ul128 = s->t01.ul128;
                    p[4].ul128 = s->v01.ul128;

                    p[5].ul128 = s->rgba02.ul128;
                    p[6].ul128 = s->t02.ul128;
                    p[7].ul128 = s->v02.ul128;

                    p[8].ul128 = s->rgba03.ul128;
                    p[9].ul128 = s->t03.ul128;
                    p[10].ul128 = s->v03.ul128;

                    p[11].ul128 = s->rgba04.ul128;
                    p[12].ul128 = s->t04.ul128;
                    p[13].ul128 = s->v04.ul128;
                    break;
                case 5:
                    p[1].ul128 = s->rgba01.ul128;

                    p[2].ul128 = s->v01.ul128;
                    p[3].ul128 = s->v02.ul128;
                    p[4].ul128 = s->v03.ul128;
                    p[5].ul128 = s->v04.ul128;
                    break;
                case 6:
                case 7:
                    p[1].ul128 = s->rgba01.ul128;
                    p[2].ul128 = s->v01.ul128;

                    p[3].ul128 = s->rgba02.ul128;
                    p[4].ul128 = s->v02.ul128;

                    p[5].ul128 = s->rgba03.ul128;
                    p[6].ul128 = s->v03.ul128;

                    p[7].ul128 = s->rgba04.ul128;
                    p[8].ul128 = s->v04.ul128;
                    break;
                }
                packetNum++;
                p += nreg + 1;
            }
            else {

                if (s->dvi[0] > 0x9000 || s->dvi[0] + s->svi[0] < 0x7000 || s->dvi[1] > 0x8E00 || s->dvi[1] + s->svi[1] < 0x7200) {
                    continue;
                }
#ifdef PC_PORT
                {
                    float shOff = (i == 0 && (ctrl & 0x10)) ? 1.0f : 0.0f;
                    sceVu0FVECTOR p0;
                    sceVu0FVECTOR p1;
                    int i0[4];
                    int i1[4];
                    p0[0] = dx + cx + shOff;
                    p0[1] = dy + cy + shOff;
                    p0[2] = 0.0f;
                    p0[3] = 1.0f;
                    p1[0] = dx + cx + sx + shOff;
                    p1[1] = dy + cy + sy + shOff;
                    p1[2] = 0.0f;
                    p1[3] = 1.0f;
                    l->view->ApplyLayerScreenMatrix(i0, p0);
                    l->view->ApplyLayerScreenMatrix(i1, p1);
                    PC_HIT_SPRITE(i0[0], i0[1], i1[0], i1[1]); // (where it lands, for the mouse: as the PS2 path notes it)
                    s->v01.ul128 = 0;
                    s->v01.ul32[0] = i0[0];
                    s->v01.ul32[1] = i0[1];
                    s->v02.ul128 = 0;
                    s->v02.ul32[0] = i1[0];
                    s->v02.ul32[1] = i1[1];
                }
#else




                s->v01.ul128 = 0;
                s->v01.ul32[0] = s->dvi[0];
                s->v01.ul32[1] = s->dvi[1];

                PC_HIT_SPRITE(s->dvi[0], s->dvi[1], s->dvi[0] + s->svi[0], s->dvi[1] + s->svi[1]);
                s->v02.ul128 = s->v01.ul128;
                s->v02.ul32[0] += s->svi[0];
                s->v02.ul32[1] += s->svi[1];
#endif

                if (ctrl & 1) {
                    s->t01.ul128 = 0;
                    s->t01.ul32[0] = s->u * (s->cdi % s->wi) + s->wu;
                    s->t01.ul32[1] = s->inv - s->wv - s->v * (s->cdi / s->wi) - 1;

                    s->t02.ul128 = s->t01.ul128;
                    s->t02.ul32[0] += s->u;
                    s->t02.ul32[1] -= s->v - 1;

                    if (ctrl & 0x20) {
                        s->v03.ul32[0] = s->t01.ul32[0];
                        s->t01.ul32[0] = s->t02.ul32[0];
                        s->t02.ul32[0] = s->v03.ul32[0];
                        s->t01.ul32[0]--;
                        s->t02.ul32[0]--;
                    }
                    if (ctrl & 0x40) {
                        s->v03.ul32[1] = s->t01.ul32[1];
                        s->t01.ul32[1] = s->t02.ul32[1];
                        s->t02.ul32[1] = s->v03.ul32[1];
                    }



                    p[0].ul128 = s->tex.ul128;
                    p[1].ul128 = s->rgba01.ul128;

                    p[2].ul128 = s->t01.ul128;
                    p[3].ul128 = s->v01.ul128;

                    p[4].ul128 = s->t02.ul128;
                    p[5].ul128 = s->v02.ul128;
                }
                else {
                    p[0].ul128 = s->rgba01.ul128;

                    p[1].ul128 = s->v01.ul128;
                    p[2].ul128 = s->v02.ul128;
                }
                packetNum++;
                p += nreg;
            }
        }
    advance:
        if (ctrl & 2) {
            s->dv[0] += s->nxv[0];
            s->dv[1] += s->nxv[1];
            dx += s->nxv[0];
            dy += s->nxv[1];
        }
        else {
            s->dvi[0] += s->svi[0];
            dx += sx;
        }
    }
end:

    ccSys->spadAdrs = (upointer)s;
}

void ccSprite::SetTag(ccSpriteTex* t)
{
    *(u_long128*)&t->nextTag = 0;
    ((unsigned int*)&t->nextTag)[2] = 0x11000000;
    ((unsigned int*)&t->nextTag)[3] = 0x50000008;


    *(u_long128*)&t->giftag = 0;
    t->giftag.NLOOP = 7;
    t->giftag.EOP = 1;
    t->giftag.NREG = 1;
    t->giftag.REGS0 = 0xE;







    t->testaddr = 0x47;
    *(ulong*)&t->test = 0x30000;


    t->zbufaddr = 0x4E;
    *(ulong*)&t->zbuf = ccSys->zbuf_1 | ((ulong)1 << 32);



    t->texflushaddr = 0x3F;

    *(ulong*)&t->texflush = 0;

    t->tex0addr = 6;
    t->tex0 = tex0;

    t->tex1addr = 0x14;
    t->tex1 = tex1;
    t->tex1.MXL = 0;


    t->clamp1addr = 8;
    *(ulong*)&t->clamp1 = 0;


    t->alpha1addr = 0x42;
    *(ulong*)&t->alpha1 = alphaBlendTbl[alphaBlendType];
}

static inline void CopyTexTo(ccSprite* d, ccSprite* m)
{
    sceGsTex0 tex0;
    sceGsTex1 tex1;

    tex0 = m->tex0;
    d->tex0 = tex0;
    tex1 = m->tex1;
    d->tex1 = tex1;
}

void ccSprite::CopyTex(ccSprite* m)
{
    tex0 = m->tex0;
    tex1 = m->tex1;
}

void ccSprite::Trans()
{
    ccLayer* l = GetDrawLayer();
    if (!l) {
        l = ccLayer::GetActive();
    }

    if (texChunk) {
        if (texChunk->bltData) {
            texChunk->bltData->MakePacketLoadData(l, texChunk->mipmap + 1, 0);
        }
        if (clutChunk) {
            if (clutChunk->bltData) {
                clutChunk->bltData->MakePacketLoadData(l, 0);
            }
        }
    }
    else if (bltGrp) {
        bltGrp->AddLoadImageDL(l);
    }
}

static inline ccClutChunk* ClutOf(ccChunkIndex* i)
{
    if (!(i->chunk == 0 || i->chunk == (ccChunkBasis*)4)) {
        return static_cast<ccClutChunk*>(i->chunk);
    }

    return 0;
}

static inline ulong Tex0Of(ccClutChunk* cc)
{
    return *(ulong*)&cc->tex0;
}

static inline ulong Tex0Of(ccTexChunk* tc)
{
    if (ClutOf(tc->clutIndex)) {
        return Tex0Of(ClutOf(tc->clutIndex)) | *(ulong*)&tc->tex0;
    }

    return *(ulong*)&tc->tex0;
}

void ccSprite::SetTex(char* ccs, char* chunk, int tr)
{
    ccStream* ccsc;
    ccTexChunk* tc;
    ccClutChunk* cc;
    ccsc = ccStream::GetCCSAdrs(ccs);
    tc = (ccTexChunk*)ccsc->GetChunkAdrsF(chunk, 0);
    cc = 0;

    if (tc) {
        cc = ClutOf(tc->clutIndex);
        if (cc) {

            *(ulong*)&tex0 = Tex0Of(tc) | Tex0Of(cc);
            tex1 = tc->tex1;
        }
        else {
            *(ulong*)&tex0 = Tex0Of(tc);
            tex1 = tc->tex1;
        }
    }
    else {
        *(ulong*)&tex0 = 0;
        *(ulong*)&tex1 = 0;
    }
    if (tr) {
        texChunk = tc;
        clutChunk = cc;
    }
}

ccMask::ccMask(int m, int ms)
{
    SetPrim(m, 0);
    msp = 0;
    if (ms) {
        msp = new ccSprite;
        msp->SetPrim(ms, 1);
    }
}

ccMask::~ccMask()
{
    if (msp) {
        delete msp;
    }
}

static inline ccDma* PacketTopS(ccSprite* s, ccLayer* l)
{
    if (!s->packet) {
        s->packet = (ccDma*)l->packetCtrl.GetWork((s->packetSize << 4) + 0x90);
        if (!s->packet) {
            goto fail;
        }
    }

    return (s->ctrl & 8) ? (ccDma*)((char*)s->packet + (s->packetNum * (s->nreg + 1) << 4) + 0xA0) : (ccDma*)((char*)s->packet + (s->packetNum * s->nreg << 4) + 0xB0);
fail:
    return 0;
}

static inline void SendIf(ccSprite* p)
{
    if (p) {
        p->SendPacket();
    }
}

// Preserves the packet reloads
#pragma optimization_level 1
void ccMask::SendPacketS()
{
    SendIf(msp);
    if (!packetNum) {
        (void)PacketTopS(this, LayerOf(this));
    }
    SendPacket();
}
#pragma optimization_level reset

static inline void SetPosOf(ccSprite* s, float x, float y)
{
    s->dx = x;
    s->dy = y;
}

static inline ulong ColorOf(ccSprite* s)
{
    return (s->color[0][0] & 0xFF) | ((s->color[0][0] & 0xFF00000000) >> 24) | ((s->color[0][1] & 0xFF) << 16) | ((s->color[0][1] & 0xFF00000000) >> 8);
}

static inline void SetCtrl(ccSprite* s, int on, int bit)
{
    if (on) {
        s->ctrl |= bit;
    }
    else {
        s->ctrl &= ~bit;
    }
}

void ccMask::MakePacketS(int code, int t)
{


    CopyTexTo(msp, this);
    msp->SetDrawLayer(layer);
    msp->SetTexPos(wu >> 4, wv >> 4, wi);
    msp->SetTexelSize(su, (int)sy);
    msp->SetDrawSize(sx, sy);
    SetPosOf(msp, dx, dy);
    msp->SetColor(ColorOf(this));
    msp->SetAlpha((color[0][1] >> 32) & 0xFF);
    msp->transp = transp;
    msp->rot = rot;
    msp->SetCenter(cx, cy);
    SetCtrl(msp, ctrl & 0x10, 0x10);
    SetCtrl(msp, ctrl & 0x20, 0x20);
    SetCtrl(msp, ctrl & 0x40, 0x40);
    msp->MakePacket(code, t);
}

class ccSpriteZbuf {
public:
    /* 0x00 */ sceDmaTag nextTag;
    /* 0x10 */ sceGifTag giftag;
    /* 0x20 */ sceGsZbuf zbuf;
    /* 0x28 */ slong zbufaddr;
}; /* size 0x30 */

// FAKEMATCH
static void DroppedZbuf(ccSpriteZbuf* z)
{
    z->zbufaddr = 0x4E;
}
