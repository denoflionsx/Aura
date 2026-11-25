#ifndef FADE_H
#define FADE_H

#include "eetypes.h"
#include "libdma.h"
#include "libgraph.h"
#include "system/system.h"

class ccDma {
public:
    union {
        /* 0x00 */ u_long128 ul128;
        /* 0x00 */ ulong ul64[2];
        /* 0x00 */ unsigned int ul32[4];
        /* 0x00 */ sceDmaTag dmaTag;
        /* 0x00 */ sceGifTag gifTag;
    };
}; /* size 0x10 */
#ifndef PC_PORT
typedef char check_size_ccDma[sizeof(ccDma) == 0x10 ? 1 : -1];
#endif

class ccScFadeElement {
public:
    /* 0x00 */ signed short status;
    /* 0x02 */ signed short cnt;
    /* 0x04 */ signed short tcnt;
    /* 0x06 */ signed short tcnt1;
    /* 0x08 */ signed short tcnt2;
    /* 0x0C */ float dx;
    /* 0x10 */ float dy;
    /* 0x14 */ float sx;
    /* 0x18 */ float sy;
    /* 0x1C */ int col0;
    /* 0x20 */ int col1;
#ifdef PC_PORT
    float cntF;
#endif
}; /* size 0x24 */
#ifndef PC_PORT
typedef char check_size_ccScFadeElement[sizeof(ccScFadeElement) == 0x24 ? 1 : -1];
#endif

class ccScFadeTexDL {
public:
    /* 0x00 */ sceDmaTag nextTag;
    /* 0x10 */ sceGifTag giftag;
    /* 0x20 */ sceGsTest test;
    /* 0x28 */ slong testaddr;
    /* 0x30 */ sceGsZbuf zbuf;
    /* 0x38 */ slong zbufaddr;
    /* 0x40 */ sceGsAlpha alpha1;
    /* 0x48 */ slong alpha1addr;
    /* 0x50 */ sceGsPabe pabe;
    /* 0x58 */ slong pabeaddr;
    /* 0x60 */ sceGsFba fba1;
    /* 0x68 */ slong fba1addr;
}; /* size 0x70 */
#ifndef PC_PORT
typedef char check_size_ccScFadeTexDL[sizeof(ccScFadeTexDL) == 0x70 ? 1 : -1];
#endif

class ccScFade {
public:
    /* 0x00 */ int flipFlag;
    /* 0x04 */ ccScFadeElement elm[4];
    /* 0x94 */ ccLayer* layer;

    ccScFade();
    ~ccScFade();
    void Init();
    void SendPacket();
#pragma stale_hascall(0, 0, 1)
    int EntryFlash(int t, int c0, float dx = 0.0f, float dy = 0.0f, float sx = 512.0f, float sy = 384.0f);
    int EntryFlash2(int t0, int t1, int c0, float dx = 0.0f, float dy = 0.0f, float sx = 512.0f, float sy = 384.0f);
    int EntryFlash3(int t0, int t1, int t2, int c0, float dx = 0.0f, float dy = 0.0f, float sx = 512.0f, float sy = 384.0f);
#pragma stale_hascall(0, 0, 0, 1)
    int EntryFade(int t, int c0, int c1, float dx = 0.0f, float dy = 0.0f, float sx = 512.0f, float sy = 448.0f);
    void ContinueFade(int en, int t, int c1);
    int CheckFade(int pn);
    void DeleteFade(int pn);
    void SetTag(ccScFadeTexDL* t);

    void SetDrawLayer(ccLayer* l)
    {
        layer = l;
    }
}; /* size 0x98 */
#ifndef PC_PORT
typedef char check_size_ccScFade[sizeof(ccScFade) == 0x98 ? 1 : -1];
#endif

extern ccScFade* scFadeSys;
extern ccScFade* scFadeDef;

inline void DeleteFadeOf(int id)
{
    scFadeDef->DeleteFade(id);
}

inline int CheckFadeOf(int id)
{
    return scFadeDef->CheckFade(id);
}

#endif
