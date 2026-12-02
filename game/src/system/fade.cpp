#include <iterator>

#include "eetypes.h"
#include "libvu0.h"
#include "system/fade.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/system.h"
#include "system/font.h"
#include "system/sysdl.h"

namespace {

struct alignas(16) FadeScratch {
    ccDma rgba;
    ccDma v01;
    ccDma v02;
    ccDma v03;
    ccDma v04;
    sceVu0FVECTOR dv;
    sceVu0FVECTOR sv;
    sceVu0IVECTOR dvi;
    sceVu0IVECTOR svi;
    slong r;
    slong g;
    slong b;
    slong a;
    slong t0;
    slong t1;
};

} // namespace
#ifdef PC_PORT
#include "pc_render.h"
#endif
static inline slong ccFadeLerpCh(const ccScFadeElement* e, int shift, float ratio, int dyn)
{
    int t0 = (e->col0 >> shift) & 0xFF;
    int t1 = (e->col1 >> shift) & 0xFF;
    int d = dyn ? (int)((float)(t1 - t0) * ratio) : ((t1 - t0) * e->cnt / e->tcnt);
    return (d + t0) & 0xFF;
}

static const ulong ccFadeGIFtag[2] = { 0x80A2400000000001, 0x51515151 };
ccScFade* scFadeSys;
ccScFade* scFadeDef;

ccScFade::ccScFade()
{
    int i;

    flipFlag = 0;
    for (i = 0; i < std::ssize(elm); i++) {
        elm[i].status = 0;
    }

    layer = 0;
}

ccScFade::~ccScFade()
{
}

void ccScFade::Init()
{
    int i;

    for (i = 0; i < std::ssize(elm); i++) {
        elm[i].status = 0;
    }
}

inline ccDma* zzGetWork(ccDrawPacketCtrl* c, int size)
{
    return (ccDma*)c->GetWork(size);
}

void ccScFade::SendPacket()
{
    FadeScratch* s;
    ccLayer* l;
    ccDma* p;
    ccDma* pp;
    int pn;

    if (flipFlag == 0) {
        s = (FadeScratch*)ccSpadAlloc(sizeof(FadeScratch));

        l = layer;
        if (!l) {
            l = fontLayer;
        }

        p = 0;
        pp = 0;

        pn = 0;

        for (int i = 0; i < std::ssize(elm); i++) {
            ccScFadeElement* e = &elm[i];
            if (e->status & 1) {
                pn++;
            }
        }

        if (pn) {
            pp = zzGetWork(&l->packetCtrl, (pn * 9 + 1) * 16 + 0x70);
            if (pp) {
                p = pp + 8;
            }
            int dyn = PC_DynamicTimestepActive();

            for (int i = 0; i < std::ssize(elm); i++) {
                ccScFadeElement* e = &elm[i];
                if (e->status & 1) {
                    if (p) {
                        float ratio = (dyn && e->tcnt > 0) ? e->cntF / (float)e->tcnt : 1.0f;
                        if (ratio > 1.0f) {
                            ratio = 1.0f;
                        }
                        s->r = ccFadeLerpCh(e, 0, ratio, dyn);
                        s->g = ccFadeLerpCh(e, 8, ratio, dyn);
                        s->b = ccFadeLerpCh(e, 16, ratio, dyn);
                        s->a = ccFadeLerpCh(e, 24, ratio, dyn);

                        s->rgba.ul128 = 0;
                        s->rgba.ul64[0] = (s->g << 32) | s->r;
                        s->rgba.ul64[1] = (s->a << 32) | s->b;

                        s->dv[0] = e->dx;
                        s->dv[1] = e->dy;
                        s->dv[2] = 0.0f;
                        s->dv[3] = 1.0f;
                        l->view->ApplyLayerScreenMatrix(s->dvi, s->dv);
                        s->sv[0] = e->sx * l->view->layer_screen[0][0];
                        s->sv[1] = e->sy * l->view->layer_screen[1][1];
                        s->sv[2] = 0.0f;
                        s->sv[3] = 1.0f;
                        sceVu0FTOI0Vector(s->svi, s->sv);
#ifdef PC_PORT
                        PC_LayerFullWidth(l->view, &s->dvi[0], &s->svi[0]); // fades cover the whole screen
#endif

                        s->v01.ul128 = 0;
                        s->v01.ul32[0] = s->dvi[0];
                        s->v01.ul32[1] = s->dvi[1];

                        s->v02 = s->v01;
                        s->v02.ul32[1] += s->svi[1];

                        s->v03 = s->v01;
                        s->v03.ul32[0] += s->svi[0];

                        s->v04 = s->v01;
                        s->v04.ul32[0] += s->svi[0];
                        s->v04.ul32[1] += s->svi[1];

                        p[0].ul64[0] = ccFadeGIFtag[0];
                        p[0].ul64[1] = ccFadeGIFtag[1];

                        p[1] = s->rgba;
                        p[2] = s->v01;

                        p[3] = s->rgba;
                        p[4] = s->v02;

                        p[5] = s->rgba;
                        p[6] = s->v03;

                        p[7] = s->rgba;
                        p[8] = s->v04;

                        p += 9;
                    }
                    if (dyn) {
                        e->cntF += PC_DtScale();
                        e->cnt = (signed short)e->cntF;
                    }
                    else {
                        e->cnt++;
                        e->cntF = (float)e->cnt;
                    }
                    if (e->cntF > (float)e->tcnt) {
                        if (e->status & 2) {
                            e->status = 0;
                        }
                        else if (e->status & 4) {
                            e->status &= ~4;
                            e->status |= 2;
                            e->cnt = 0;
                            e->cntF = 0.0f;
                            e->tcnt = e->tcnt1;
                            e->col0 = e->col1;
                            e->col1 &= 0xFFFFFF;
                        }
                        else if (e->status & 8) {
                            e->status &= ~8;
                            e->status |= 4;
                            e->cnt = 0;
                            e->cntF = 0.0f;
                            e->tcnt = e->tcnt2;
                            e->col0 = e->col1;
                        }
                        else {
                            e->cnt = e->tcnt;
                            e->cntF = (float)e->tcnt;
                        }
                    }
                }
            }
        }
        ccSys->spadAdrs = (upointer)s;

        if (pp) {
            p = pp + 7;

            p->ul128 = 0;

            p->ul32[2] = 0x11000000;
            p->ul32[3] = (pn * 9) | 0x50000000;

            p[(pn - 1) * 9 + 1].ul64[0] |= 0x8000;
            p->ul64[0] = (((pn * 9 + 1) * sizeof(ccDma) + 15) >> 4) - 1 + 0x20000000;
#ifdef PC_PORT
            // The render-command layer: the state and the quads as one record (pc_render.h).
            if (PC_NativeRender()) {
                struct PcFadePacket {
                    sceDmaTag tag;
                    void* call[2];
                    PcSpriteBatch batch;
                }* rec = (PcFadePacket*)l->packetCtrl.GetWork(sizeof(PcFadePacket));
                if (rec) {
                    SetTag((ccScFadeTexDL*)pp);
                    *(u_long128*)&rec->tag = 0;
                    rec->tag.id = 0x20;
                    rec->tag.qwc = 1;
                    rec->tag.p[1] = 0x0F000000;
                    rec->call[0] = (void*)PC_RenderSpriteBatch;
                    rec->call[1] = &rec->batch;
                    rec->batch.state = &pp[1];
                    rec->batch.stateQwc = 6;
                    rec->batch.quads = &p[1];
                    rec->batch.quadsQwc = pn * 9;
                    rec->batch.texChunk = 0;
                    rec->batch.clutChunk = 0;
                    rec->batch.bltGrp = 0;
                    rec->batch.ctrl = 0;
                    rec->batch.type = -1; // a screen fade: untextured quads, a tag each
                    rec->batch.nreg = 2;
                    rec->batch.count = pn;
                    AddPacketFront(&l->packetCtrl, &rec->tag, &rec->tag);
                    return;
                }
            }
#endif
            AddPacketFront(&l->packetCtrl, &p->dmaTag, &p->dmaTag);

            SetTag((ccScFadeTexDL*)pp);
            pp->ul64[0] = 0x20000006;
            AddPacketFront(&l->packetCtrl, &pp->dmaTag, &pp->dmaTag);
        }
    }
}

int ccScFade::EntryFlash(int t, int c0, float dx, float dy, float sx, float sy)
{
    ccScFadeElement* e;
    int pn;
    int i;

    pn = -1;

    for (i = 0; i < std::ssize(elm); i++) {
        e = &elm[i];
        if (e->status == 0) {
            e->status = 3;
            e->tcnt = t;
            e->cnt = 0;
            e->cntF = 0.0f;
            e->col0 = c0;
            e->col1 = c0 & 0xFFFFFF;
            e->dx = dx;
            e->dy = dy;
            e->sx = sx;
            e->sy = sy;
            pn = i;
            break;
        }
    }
    return pn;
}

int ccScFade::EntryFlash2(int t0, int t1, int c0, float dx, float dy, float sx, float sy)
{
    ccScFadeElement* e;
    int pn;
    int i;

    pn = -1;

    for (i = 0; i < std::ssize(elm); i++) {
        e = &elm[i];
        if (e->status == 0) {
            e->status = 5;
            e->tcnt = t0;
            e->tcnt1 = t1;
            e->cnt = 0;
            e->cntF = 0.0f;
            e->col0 = c0 & 0xFFFFFF;
            e->col1 = c0;
            e->dx = dx;
            e->dy = dy;
            e->sx = sx;
            e->sy = sy;
            pn = i;
            break;
        }
    }
    return pn;
}

int ccScFade::EntryFlash3(int t0, int t1, int t2, int c0, float dx, float dy, float sx, float sy)
{
    ccScFadeElement* e;
    int pn;
    int i;

    pn = -1;

    for (i = 0; i < std::ssize(elm); i++) {
        e = &elm[i];
        if (e->status == 0) {
            e->status = 9;
            e->tcnt = t0;
            e->tcnt1 = t1;
            e->tcnt2 = t2;
            e->cnt = 0;
            e->cntF = 0.0f;
            e->col0 = c0 & 0xFFFFFF;
            e->col1 = c0;
            e->dx = dx;
            e->dy = dy;
            e->sx = sx;
            e->sy = sy;
            pn = i;
            break;
        }
    }
    return pn;
}

int ccScFade::EntryFade(int t, int c0, int c1, float dx, float dy, float sx, float sy)
{
    ccScFadeElement* e;
    int pn;
    int i;

    pn = -1;

    for (i = 0; i < std::ssize(elm); i++) {
        e = &elm[i];
        if (e->status == 0) {
            e->status = 1;
            e->tcnt = t;
            e->cnt = 0;
            e->cntF = 0.0f;
            e->col0 = c0;
            e->col1 = c1;
            e->dx = dx;
            e->dy = dy;
            e->sx = sx;
            e->sy = sy;
            pn = i;
            break;
        }
    }
    return pn;
}

void ccScFade::ContinueFade(int en, int t, int c1)
{
    ccScFadeElement* e;

    e = &elm[en];

    e->status = 1;
    e->tcnt = t;
    e->cnt = 0;
    e->cntF = 0.0f;
    e->col0 = e->col1;
    e->col1 = c1;
}

int ccScFade::CheckFade(int pn)
{
    ccScFadeElement* e;

    e = &elm[pn];

    return (unsigned char)(e->cnt >= e->tcnt ? 0 : 1);
}

void ccScFade::DeleteFade(int pn)
{
    elm[pn].status = 0;
}

void ccScFade::SetTag(ccScFadeTexDL* t)
{
    *(u_long128*)&t->nextTag = 0;
    t->nextTag.p[0] = 0x11000000;
    t->nextTag.p[1] = 0x50000006;

    *(u_long128*)&t->giftag = 0;
    t->giftag.NLOOP = 5;
    t->giftag.EOP = 1;
    t->giftag.NREG = 1;
    t->giftag.REGS0 = 0xE;

    t->testaddr = 0x47;
    *(ulong*)&t->test = 0x30000;

    t->zbufaddr = 0x4E;
    *(ulong*)&t->zbuf = ccSys->zbuf_1 | ((ulong)1 << 32);

    t->alpha1addr = 0x42;
    *(ulong*)&t->alpha1 = 0x44;
    t->pabeaddr = 0x49;
    *(ulong*)&t->pabe = 0;
    t->fba1addr = 0x4A;
    *(ulong*)&t->fba1 = 0;
}

class ccScFadeZbufDL {
public:
    /* 0x00 */ sceDmaTag nextTag;
    /* 0x10 */ sceGifTag giftag;
    /* 0x20 */ sceGsZbuf zbuf;
    /* 0x28 */ slong zbufaddr;
}; /* size 0x30 */
