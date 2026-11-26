#include "portability.h"
#include "system/libcc3d.h"
#include "system/sysdl.h"
#include "system/syslayer.h"
#include "system/sysview.h"
#include "system/sysblt.h"
#include "system/system.h"
#include "stdlib.h"
#include "source/menuwin.h"
#include "source/vector.h"
#ifdef PC_PORT
#include "pc_vk_render.h"
extern "C" unsigned int g_pc_vk_water_tbp;
extern "C" unsigned int g_pc_vk_water_frame;
extern "C" const void* g_pc_vk_water_tex_chunk;
unsigned int g_pc_vk_water_tbp = 0;
unsigned int g_pc_vk_water_frame = 0;
const void* g_pc_vk_water_tex_chunk = 0;
struct PcVkPostFxPacket {
    sceDmaTag tag;
    void* call[2];
    PcVkPostFx fx;
};
static void PC_EmitVkPostFx(ccLayer* layer, const PcVkPostFx& fx)
{
    PcVkPostFxPacket* pk = (PcVkPostFxPacket*)layer->packetCtrl.GetWork(sizeof(PcVkPostFxPacket));
    if (!pk) {
        return;
    }
    *(u_long128*)&pk->tag = 0;
    pk->tag.id = 0x20;
    pk->tag.qwc = 1;
    pk->tag.p[0] = 0;
    pk->tag.p[1] = 0x0F000000;
    pk->call[0] = (void*)PC_VkExecPostFx;
    pk->call[1] = &pk->fx;
    pk->fx = fx;
    AddPacketFront(&layer->packetCtrl, &pk->tag, &pk->tag);
}
#endif

extern const ulong alphaBlendTbl[9];

inline int ScaleY(ccLayer* layer, float y)
{
    return Ftoi0(layer->view->layer_screen[1][1] * y) >> 4;
}

class bsPacket0 {
public:
    /* 0x000 */ ccDmaFuncTag df;
    /* 0x020 */ ccBufferSamplingPacket0 bs0;
}; /* size 0x170 */
#ifndef PC_PORT
typedef char check_size_bsPacket0[sizeof(bsPacket0) == 0x170 ? 1 : -1];
#endif

class bsPacket1 {
public:
    /* 0x000 */ ccDmaFuncTag df;
    /* 0x020 */ ccBufferSamplingPacket1 bs1;
    /* 0x190 */ ccBufferSamplingPacket2 bs2;
}; /* size 0x2D0 */
#ifndef PC_PORT
typedef char check_size_bsPacket1[sizeof(bsPacket1) == 0x2D0 ? 1 : -1];
#endif

class BuffTransGif0 {
public:
    /* 0x00 */ sceGsFrame frame;
    /* 0x08 */ ulong framea;
    /* 0x10 */ sceGsScissor scissor;
    /* 0x18 */ ulong scissora;
    /* 0x20 */ sceGsXyoffset xyoffset;
    /* 0x28 */ ulong xyoffseta;
    /* 0x30 */ sceGsTest test;
    /* 0x38 */ ulong testa;
    /* 0x40 */ sceGsZbuf zbuf;
    /* 0x48 */ ulong zbufa;
    /* 0x50 */ sceGsTex0 tex0;
    /* 0x58 */ ulong tex0a;
    /* 0x60 */ sceGsTex1 tex1;
    /* 0x68 */ ulong tex1a;
    /* 0x70 */ sceGsClamp clamp;
    /* 0x78 */ ulong clampa;
    /* 0x80 */ sceGsTexflush texflush;
    /* 0x88 */ ulong texflusha;
    /* 0x90 */ sceGsRgbaq rgbaq;
    /* 0x98 */ ulong rgbaqa;
    /* 0xA0 */ sceGsUv uv0;
    /* 0xA8 */ ulong uv0a;
    /* 0xB0 */ sceGsXyz xyz0;
    /* 0xB8 */ ulong xyz0a;
    /* 0xC0 */ sceGsUv uv1;
    /* 0xC8 */ ulong uv1a;
    /* 0xD0 */ sceGsXyz xyz1;
    /* 0xD8 */ ulong xyz1a;
}; /* size 0xE0 */

class BuffTransVif0 {
public:
    /* 0x00 */ sceGifTag gif0Tag;
    /* 0x10 */ BuffTransGif0 gif0;
}; /* size 0xF0 */

class BuffTransDma0 {
public:
    /* 0x00 */ sceDmaTag nextTag;
    /* 0x10 */ unsigned int vif0Tag[4];
    /* 0x20 */ BuffTransVif0 vif0;
}; /* size 0x110 */

class BuffTransPacket {
public:
    /* 0x000 */ ccDmaFuncTag df;
    /* 0x020 */ BuffTransDma0 d0;
}; /* size 0x130 */
#ifndef PC_PORT
typedef char check_size_BuffTransPacket[sizeof(BuffTransPacket) == 0x130 ? 1 : -1];
#endif

inline void* GetLayerWork(ccLayer* layer, unsigned int size0, unsigned int size1)
{
    ccDrawPacketTag*& grpRoot = layer->packetCtrl.useGrp->grpRoot;
    int csize = ccDrawPacket::checkSize;

    if (csize == 0 || csize < static_cast<int>(size0 + size1)) {
        return ccDrawPacket::SearchFreeWork(size0 + size1, grpRoot, csize);
    }

    if (ccDrawPacket::checkRoot != &grpRoot) {
        // Tail belongs to another group; split it off
        int size;
        ccDrawPacketTag* ctag;
        ccDrawPacketTag* tag;
        unsigned char* next;

        size = size0 + size1;
        size += sizeof(ccDrawPacketTag);
        ctag = ccDrawPacket::checkTag;
        tag = reinterpret_cast<ccDrawPacketTag*>(ccDrawPacket::checkAdrs);
        csize += sizeof(ccDrawPacketTag);
        ctag->size = reinterpret_cast<unsigned char*>(tag) - reinterpret_cast<unsigned char*>(ctag);
        next = reinterpret_cast<unsigned char*>(tag) + size;
        tag->size = csize;
        csize -= size;
        tag->grpRootPtr = &grpRoot;
        tag->next = grpRoot;
        grpRoot = tag;
        if (csize <= sizeof(ccDrawPacketTag) * 2) {
            ccDrawPacket::checkSize = 0;
        }
        else {
            ccDrawPacket::checkAdrs = next;
            ccDrawPacket::checkSize = csize - sizeof(ccDrawPacketTag);
            ccDrawPacket::checkRoot = &grpRoot;
            ccDrawPacket::checkTag = tag;
        }

        return tag + 1;
    }
    else {
        unsigned char* adrs = ccDrawPacket::checkAdrs;

        ccDrawPacket::checkSize = csize - (size0 + size1);
        ccDrawPacket::checkAdrs = adrs + (size0 + size1);
        return adrs;
    }
}

inline void LinkTag(sceDmaTag* t, sceDmaTag* next)
{
    if ((1 << (t->id >> 4)) & 0x39) {
        t = (sceDmaTag*)((char*)t + (t->qwc + 1) * 16);
    }

    t->next = next;
}

inline void AddLayerPacketFront(ccLayer* layer, sceDmaTag* head, sceDmaTag* tail)
{
    if (layer->packetCtrl.useGrp->dtag0) {
        LinkTag(tail, layer->packetCtrl.useGrp->dtag0);
        layer->packetCtrl.useGrp->dtag0 = head;
    }
    else {
        layer->packetCtrl.useGrp->dtag0 = head;
        layer->packetCtrl.useGrp->dtag1 = tail;
    }
}

void ccRasterNoize::Init(ccLayer* l_layer)
{
    layer = l_layer;
    y = 0;
    h = ScaleY(l_layer, 24.0f);
    color = 0x80000000;
    if (h > 32) {
        h = 32;
    }

    SetNoize(32);
}

void ccRasterNoize::SetYH(int l_y, int l_h)
{
    y = ScaleY(layer, l_y);
    h = ScaleY(layer, l_h);
    if (h > 32) {
        h = 32;
    }
}

void ccRasterNoize::SetY(int l_y)
{
    y = ScaleY(layer, l_y);
}

void ccRasterNoize::SetTex(unsigned int fx, unsigned int fy)
{
    tpsm = ccSys->fbuffType;
    tbp0 = ccGetBuffAdrs(ccSys->fbuffType, fx, fy);
}

void ccRasterNoize::SetNoize(int max)
{
    int i;

    max = Ftoi0(layer->view->layer_screen[0][0] * max);
    for (i = 0; i < h; i++) {
        ampli[i] = rand() % (max * 2) - max;
    }
}

void ccRasterNoize::MakePacket()
{
#ifdef PC_PORT
    if (PC_VkActive()) {
        int vy0 = layer->view->scissor.SCAY0;
        int vy1 = layer->view->scissor.SCAY1 + 1;
        int by0 = vy0 + y;
        int by1 = by0 + h;
        if (by0 < vy0) {
            by0 = vy0;
        }
        if (by1 > vy1) {
            by1 = vy1;
        }
        if (by1 <= by0) {
            return;
        }

        int maxAmp = 0;
        for (int i = 0; i < h && i < 32; i++) {
            int a = ampli[i] < 0 ? -ampli[i] : ampli[i];
            if (a > maxAmp) {
                maxAmp = a;
            }
        }

        PcVkPostFx fx = {};
        fx.kind = PC_VK_POSTFX_NOISE;
        fx.color = 0x80808080u;
        fx.ox = (float)maxAmp / (16.0f * 512.0f);
        fx.oy = (float)(y * 17 + h);
        fx.scissor[0] = layer->view->scissor.SCAX0;
        fx.scissor[1] = (unsigned int)by0;
        fx.scissor[2] = layer->view->scissor.SCAX1 + 1;
        fx.scissor[3] = (unsigned int)by1;
        PC_EmitVkPostFx(layer, fx);
        return;
    }
#endif
    struct packet_line0 {
        sceGsUv uv0;
        ulong uv0Adrs;
        sceGsXyz xyz0;
        ulong xyz0Adrs;
        sceGsUv uv1;
        ulong uv1Adrs;
        sceGsXyz xyz1;
        ulong xyz1Adrs;
    };
    struct packet_g0 {
        sceGsZbuf zbuf;
        ulong zbufAdrs;
        sceGsTest test;
        ulong testAdrs;
        sceGsTex0 tex0;
        ulong tex0Adrs;
        sceGsTex1 tex1;
        ulong tex1Adrs;
        sceGsClamp clamp;
        ulong clampAdrs;
        sceGsTexflush texflush;
        ulong texflushAdrs;
        sceGsRgbaq rgbaq;
        ulong rgbaqAdrs;
        packet_line0 line[0];
    };
    struct packet_v0 {
        ccGifTag gtag0;
        packet_g0 g0;
    };
    struct packet_p0 {
        sceDmaTag dtag0;
        packet_v0 v0;
    };
    unsigned int size0;
    unsigned int size1;
    unsigned int sizel0;
    packet_p0* pk0;
    sceVu0IVECTOR wpos;
    sceVu0IVECTOR spos;
    int w;
    int i;

    sizel0 = sizeof(packet_line0) * h;
    size0 = sizeof(packet_p0) + sizel0;
    size1 = 0x50 + 0x20 * h;
    pk0 = (packet_p0*)GetLayerWork(layer, size0, size1);
    if (pk0) {
        layer->view->GetWindowPos(wpos);
        layer->view->GetScreenClip(spos);
        w = wpos[2] - wpos[0];
        *(u_long128*)&pk0->dtag0 = 0;
        pk0->dtag0.id = 0x20;
        pk0->dtag0.qwc = (size0 - sizeof(sceDmaTag)) >> 4;
        pk0->dtag0.p[0] = 0x13000000;
        pk0->dtag0.p[1] = 0x51000000 | ((sizeof(packet_v0) + sizel0) >> 4);
        pk0->v0.gtag0[0] = 0x108B400000008000UL | ((sizeof(packet_g0) + sizel0) >> 4);
        pk0->v0.gtag0[1] = 14;
        *(ulong*)&pk0->v0.g0.zbuf = ccSys->zbuf_1 | ((ulong)1 << 32);
        pk0->v0.g0.zbufAdrs = 0x4E;
        *(ulong*)&pk0->v0.g0.test = 0x30000;
        pk0->v0.g0.testAdrs = 0x47;
        *(ulong*)&pk0->v0.g0.tex0 = (ulong)tbp0 | 0x20000 | ((ulong)tpsm << 20) | 0x164000000UL;
        pk0->v0.g0.tex0Adrs = 6;
        *(ulong*)&pk0->v0.g0.tex1 = 0;
        pk0->v0.g0.tex1Adrs = 0x14;
        *(ulong*)&pk0->v0.g0.clamp = 0;
        pk0->v0.g0.clampAdrs = 8;
        *(ulong*)&pk0->v0.g0.texflush = 0;
        pk0->v0.g0.texflushAdrs = 0x3F;
        *(ulong*)&pk0->v0.g0.rgbaq = (ulong)0x80808080;
        pk0->v0.g0.rgbaqAdrs = 1;
        for (i = 0; i < h; i++) {
            *(ulong*)&pk0->v0.g0.line[i].uv0 = (ulong)((y + i) << 4) << 16;
            pk0->v0.g0.line[i].uv0Adrs = 3;
            *(ulong*)&pk0->v0.g0.line[i].xyz0 = (ulong)(spos[0] + ampli[i]) | ((ulong)(spos[1] + ((y + i) << 4)) << 16) | ((ulong)-1 << 32);
            pk0->v0.g0.line[i].xyz0Adrs = 13;
            *(ulong*)&pk0->v0.g0.line[i].uv1 = (ulong)w | ((ulong)((y + i + 1) << 4) << 16);
            pk0->v0.g0.line[i].uv1Adrs = 3;
            *(ulong*)&pk0->v0.g0.line[i].xyz1 = (ulong)(spos[2] + ampli[i]) | ((ulong)(spos[1] + ((y + i + 1) << 4)) << 16) | ((ulong)-1 << 32);
            pk0->v0.g0.line[i].xyz1Adrs = 5;
        }

        AddLayerPacketFront(layer, &pk0->dtag0, &pk0->dtag0);
        wpos[1] += y << 4;
        wpos[3] = wpos[1] + 0x200;
        ccMakePacketDrawBuffTrans(tbp0, 8, tpsm, 512, 32, wpos, layer);
    }
}

ccBufferReverce::ccBufferReverce()
{
    Init();
}

void ccBufferReverce::Init()
{
}

void ccBufferReverce::MakePacket()
{
#ifdef PC_PORT
    if (PC_VkActive()) {
        PcVkPostFx fx = {};
        fx.kind = PC_VK_POSTFX_INVERT;
        fx.color = 0x80FFFFFFu;
        fx.scissor[0] = ccLayer::active->view->scissor.SCAX0;
        fx.scissor[1] = ccLayer::active->view->scissor.SCAY0;
        fx.scissor[2] = ccLayer::active->view->scissor.SCAX1 + 1;
        fx.scissor[3] = ccLayer::active->view->scissor.SCAY1 + 1;
        PC_EmitVkPostFx(ccLayer::active, fx);
        return;
    }
#endif
    struct packet_g0 {
        sceGsZbuf zbuf;
        ulong zbufAdrs;
        sceGsAlpha test;
        ulong testAdrs;
        sceGsAlpha alpha;
        ulong alphaAdrs;
        sceGsRgbaq rgbaq;
        ulong rgbaqAdrs;
        sceGsXyz xyz0;
        ulong xyz0Adrs;
        sceGsXyz xyz1;
        ulong xyz1Adrs;
    };
    struct packet_v0 {
        ccGifTag gtag0;
        packet_g0 g0;
    };
    struct packet_d0 {
        packet_v0 v0;
    };
    struct packet_p0 {
        sceDmaTag dtag0;
        packet_d0 d0;
    };
    ccLayer* layer;
    packet_p0* pk;
    sceVu0IVECTOR pos;

    layer = ccLayer::active;
    pk = (packet_p0*)layer->packetCtrl.GetWork(sizeof(packet_p0));
    if (pk) {
        *(u_long128*)&pk->dtag0 = 0;
        pk->dtag0.id = 0x20;
        pk->dtag0.qwc = 7;
        pk->dtag0.p[0] = 0x13000000;
        pk->dtag0.p[1] = 0x51000007;
        pk->d0.v0.gtag0[0] = 0x10A3400000008006UL;
        pk->d0.v0.gtag0[1] = 14;
        layer->view->GetScreenClip(pos);
        *(ulong*)&pk->d0.v0.g0.zbuf = ccSys->zbuf_1 | ((ulong)1 << 32);
        pk->d0.v0.g0.zbufAdrs = 0x4E;
        *(ulong*)&pk->d0.v0.g0.test = 0x1001;
        pk->d0.v0.g0.testAdrs = 0x47;
        *(ulong*)&pk->d0.v0.g0.alpha = 0x80000000A4UL;
        pk->d0.v0.g0.alphaAdrs = 0x42;
        *(ulong*)&pk->d0.v0.g0.rgbaq = 0x3F80000080FFFFFFUL;
        pk->d0.v0.g0.rgbaqAdrs = 1;
        *(ulong*)&pk->d0.v0.g0.xyz0 = (ulong)pos[0] | ((ulong)pos[1] << 16) | ((ulong)-1 << 32);
        pk->d0.v0.g0.xyz0Adrs = 13;
        *(ulong*)&pk->d0.v0.g0.xyz1 = (ulong)pos[2] | ((ulong)pos[3] << 16) | ((ulong)-1 << 32);
        pk->d0.v0.g0.xyz1Adrs = 5;
        AddPacketFront(&layer->packetCtrl, &pk->dtag0, &pk->dtag0);
    }
}

ccBufferSampling::ccBufferSampling()
{
    Init();
}

void ccBufferSampling::Init()
{
    z = 0.0f;
    sx = sy = 1.0f;
    cx = cy = 0.0f;
    ox = oy = 0.0f;
    roll = 0.0f;
    color = 0x80808080;
    page = 0;
    blend = 0;
    *(ulong*)&clamp = 5;
    texuse = 0;
    tw = 7;
    th = 7;
    tbp = ccGetBuffAdrs(0, 0x380, 0);
    psm = 0;
}

inline ccView::ccView()
{
    ClearVector(clipMin);
    ClearVector(clipMax);
    clipMax[0] = clipMax[1] = 4095.0f;
    ClearVector(bboxClipMin);
    ClearVector(bboxClipMax);
    bboxClipMax[0] = bboxClipMax[1] = 4095.0f;
    bboxClipMin[3] = 32.0f;
    clipMin[3] = 32.0f;
    bboxClipMax[3] = 1048576.0f;
    clipMax[3] = 1048576.0f;
    divZ = 1000.0f;
    bboxClipMin[3] = 8.0f;
    clipMin[3] = 8.0f;
    bboxClipMax[3] = 1048576.0f;
    clipMax[3] = 1048576.0f;
    divZ = 1000.0f;
    frot = 0.0f;
    fcx = 0.0f;
    fcy = 0.0f;
    zmin = 1.0f;
    zmax = 268435456.0f;
#pragma stale_hascall(0, 0, 1)
    SetFrame(0.0f, 0.0f, 512.0f, 384.0f);
    next = root;
    root = this;
}

void ccBufferSampling::SetReflex(float scale, float r, unsigned int abgr)
{
    *(ulong*)&clamp = 5;
    z = 0.0f;
    page = 1;
    sx = sy = scale;
    cx = cy = 0.0f;
    ox = oy = 0.0f;
    roll = r;
    color = abgr;
    blend = 0;
}

void ccBufferSampling::SetShade(int blockSize, float zpos, unsigned int abgr)
{
    *(ulong*)&clamp = 0xF | ((slong)(0x400 - blockSize) << 4) | ((slong)(blockSize >> 1) << 14) | ((slong)(0x400 - blockSize) << 24) | ((slong)(blockSize >> 1) << 34);
    z = zpos;
    page = 0;
    sx = sy = 1.0f;
    cx = cy = 0.0f;
    ox = oy = 0.0f;
    roll = 0.0f;
    color = abgr;
    blend = 0;
    texuse = 0;
}

void ccBufferSampling::SetShade(int _psm, int fx, int fy, int _tw, int _th, float zpos, unsigned int abgr)
{
    *(ulong*)&clamp = 5;
    z = zpos;
    page = 0;
    sx = sy = 1.0f;
    cx = cy = 0.0f;
    ox = oy = 0.0f;
    roll = 0.0f;
    color = abgr;
    blend = 0;
    tbp = ccGetBuffAdrs(psm, fx, fy);
    psm = _psm;
    tw = _tw;
    th = _th;
    texuse = 1;
}

inline short FBuffAdrs(ccSystem* sys, int n)
{
    n = sys->page + 1 + n;
    return sys->fbuffAdrs[n & 1];
}

static void iFuncBuffSampling0(bsPacket0* pk0)
{
    *(ulong*)&pk0->bs0.tex0 = (slong)FBuffAdrs(ccSys, *(int*)&pk0->bs0.texflush + 1) | (0x64020000 | ((slong)2 << 32));
}

static void iFuncBuffSampling1(bsPacket1* pk1)
{
    ulong tbp;

    tbp = FBuffAdrs(ccSys, *(int*)&pk1->bs1.texflush + 1);
    *(ulong*)&pk1->bs1.tex0 = tbp | (0x64020000 | ((slong)2 << 32));
    *(ulong*)&pk1->bs2.frame1 = (tbp >> 5) | 0x80000;
}

void ccBufferSampling::MakePacket(ccLayer* layer)
{
    struct S {
        sceVu0IVECTOR wpos;
        sceVu0FVECTOR spos;
        sceVu0FMATRIX m0;
        sceVu0FVECTOR v0;
        sceVu0FVECTOR v1;
        sceVu0FVECTOR v2;
        sceVu0FVECTOR v3;
        sceVu0IVECTOR i0;
    };
    ccView* view;

    view = layer->view;
#ifdef PC_PORT
    if (PC_VkActive()) {
        PcVkPostFx fx = {};
        fx.blendType = blend;
        fx.page = page;
        fx.color = color;
        fx.zPos = z;
        fx.cx = cx;
        fx.cy = cy;
        fx.sx = sx;
        fx.sy = sy;
        fx.ox = ox;
        fx.oy = oy;
        fx.roll = roll;
        {
            ccView* pview = (view->view_screen[3][2] != 0.0f) ? view : sysLayer.view;
            fx.projA = pview->view_screen[2][2] / 268435456.0f;
            fx.projB = pview->view_screen[3][2] / 268435456.0f;
        }
        fx.scissor[0] = view->scissor.SCAX0;
        fx.scissor[1] = view->scissor.SCAY0;
        fx.scissor[2] = view->scissor.SCAX1 + 1;
        fx.scissor[3] = view->scissor.SCAY1 + 1;
        if (texuse || z > 1.0f) {
            fx.kind = PC_VK_POSTFX_DOF;
        }
        else {
            fx.kind = PC_VK_POSTFX_REFLEX;
        }
        PC_EmitVkPostFx(layer, fx);
        return;
    }
#endif
    if (texuse) {
        bsPacket1* pk1;
        ccBufferSamplingPacket1* bs1;
        ccBufferSamplingPacket2* bs2;
        S* s;
        int iw;
        int ih;
        float w;
        float h;
        int thw;

        pk1 = (bsPacket1*)layer->packetCtrl.GetWork(sizeof(bsPacket1));
        if (pk1) {
            *(u_long128*)&pk1->bs2.nextTag = 0;
            pk1->bs2.nextTag.id = 0x20;
            pk1->bs2.nextTag.qwc = 0x13;
            AddLayerPacketFront(layer, &pk1->bs2.nextTag, &pk1->bs2.nextTag);
            *(u_long128*)&pk1->bs1.nextTag = 0;
            pk1->bs1.nextTag.id = 0x20;
            pk1->bs1.nextTag.qwc = 0x16;
            AddLayerPacketFront(layer, &pk1->bs1.nextTag, &pk1->bs1.nextTag);
            s = (S*)ccSpadAlloc(sizeof(S));
            view->GetWindowPos(s->wpos);
            view->GetScreenClip(s->spos);
            pk1->bs1.box[0].uv.U = pk1->bs1.box[2].uv.U = s->wpos[0];
            pk1->bs1.box[1].uv.U = pk1->bs1.box[3].uv.U = s->wpos[2];
            pk1->bs1.box[0].uv.V = pk1->bs1.box[1].uv.V = s->wpos[1];
            pk1->bs1.box[2].uv.V = pk1->bs1.box[3].uv.V = s->wpos[3];
            pk1->bs1.box[0].uvaddr = pk1->bs1.box[1].uvaddr = pk1->bs1.box[2].uvaddr = pk1->bs1.box[3].uvaddr = 3;
            iw = (1 << tw) << 4;
            ih = (1 << th) << 4;
            pk1->bs1.box[0].xyz.Z = pk1->bs1.box[1].xyz.Z = pk1->bs1.box[2].xyz.Z = pk1->bs1.box[3].xyz.Z = 0xFFFFFFFF;
            pk1->bs1.box[0].xyz.X = pk1->bs1.box[2].xyz.X = 8;
            pk1->bs1.box[1].xyz.X = pk1->bs1.box[3].xyz.X = iw + 8;
            pk1->bs1.box[0].xyz.Y = pk1->bs1.box[1].xyz.Y = 8;
            pk1->bs1.box[2].xyz.Y = pk1->bs1.box[3].xyz.Y = ih + 8;
            pk1->bs1.box[0].xyzaddr = pk1->bs1.box[1].xyzaddr = 13;
            pk1->bs1.box[2].xyzaddr = pk1->bs1.box[3].xyzaddr = 5;
            pk1->bs2.box[0].uv.U = pk1->bs2.box[2].uv.U = 0;
            pk1->bs2.box[1].uv.U = pk1->bs2.box[3].uv.U = iw;
            pk1->bs2.box[0].uv.V = pk1->bs2.box[1].uv.V = 0;
            pk1->bs2.box[2].uv.V = pk1->bs2.box[3].uv.V = ih;
            pk1->bs2.box[0].uvaddr = pk1->bs2.box[1].uvaddr = pk1->bs2.box[2].uvaddr = pk1->bs2.box[3].uvaddr = 3;
            bs1 = &pk1->bs1;
            bs2 = &pk1->bs2;
            sceVu0UnitMatrix(s->m0);
            w = s->spos[2] - s->spos[0];
            h = s->spos[3] - s->spos[1];
            s->m0[0][0] = 8.0f * (sx * w);
            s->m0[1][1] = 8.0 * (sy * h);
            sceVu0RotMatrixZ(s->m0, s->m0, roll);
            s->m0[3][0] = 8.0f * (s->spos[2] + s->spos[0]) + w * ox;
            s->m0[3][1] = 8.0f * (s->spos[3] + s->spos[1]) + h * oy;
            s->v0[0] = s->v2[0] = -1.0f - cx;
            s->v1[0] = s->v3[0] = 1.0f - cx;
            s->v0[1] = s->v1[1] = -1.0f - cy;
            s->v2[1] = s->v3[1] = 1.0f - cy;
            s->v0[2] = s->v1[2] = s->v2[2] = s->v3[2] = 0.0f;
            s->v0[3] = s->v1[3] = s->v2[3] = s->v3[3] = 1.0f;
            sceVu0ApplyMatrix(s->v0, s->m0, s->v0);
            sceVu0ApplyMatrix(s->v1, s->m0, s->v1);
            sceVu0ApplyMatrix(s->v2, s->m0, s->v2);
            sceVu0ApplyMatrix(s->v3, s->m0, s->v3);
            sceVu0FTOI0Vector(s->i0, s->v0);
            bs2->box[0].xyz.X = s->i0[0] - 8;
            bs2->box[0].xyz.Y = s->i0[1] - 8;
            sceVu0FTOI0Vector(s->i0, s->v1);
            bs2->box[1].xyz.X = s->i0[0] - 8;
            bs2->box[1].xyz.Y = s->i0[1] - 8;
            sceVu0FTOI0Vector(s->i0, s->v2);
            bs2->box[2].xyz.X = s->i0[0] - 8;
            bs2->box[2].xyz.Y = s->i0[1] - 8;
            sceVu0FTOI0Vector(s->i0, s->v3);
            bs2->box[3].xyz.X = s->i0[0] - 8;
            bs2->box[3].xyz.Y = s->i0[1] - 8;
            s->v0[0] = 0.0f;
            s->v0[1] = 0.0f;
            s->v0[2] = z;
            s->v0[3] = 1.0f;
            sceVu0ApplyMatrix(s->v0, view->view_screen, s->v0);
            s->v0[2] /= s->v0[3];
            sceVu0FTOI4Vector(s->i0, s->v0);
            bs2->box[0].xyz.Z = bs2->box[1].xyz.Z = bs2->box[2].xyz.Z = bs2->box[3].xyz.Z = s->i0[2];
            ccSys->spadAdrs = (upointer)s;
            bs2->box[0].xyzaddr = bs2->box[1].xyzaddr = 13;
            bs2->box[2].xyzaddr = bs2->box[3].xyzaddr = 5;
            thw = (1 << tw) >> 6;
            if (thw == 0) {
                thw = 1;
            }

            bs1->nextTag.p[0] = 0x11000000;
            bs1->nextTag.p[1] = 0x50000000 | bs1->nextTag.qwc;
            *(ulong*)&bs1->giftag = 0x118A400000008000UL | (slong)(bs1->nextTag.qwc - 1);
            ((ulong*)&bs1->giftag)[1] = 14;
            *(ulong*)&bs1->pabe = 0;
            bs1->pabeaddr = 0x49;
            *(ulong*)&bs1->fba1 = 1;
            bs1->fba1addr = 0x4B;
            *(ulong*)&bs1->texa = 0x810000807FUL;
            bs1->texaaddr = 0x3B;
            *(ulong*)&bs1->texflush = page;
            bs1->texflushaddr = 0x3F;
            *(ulong*)&bs1->tex0 = (slong)FBuffAdrs(ccSys, page) | 0x264020000UL;
            bs1->tex0addr = 7;
            *(ulong*)&bs1->tex1 = 0x60;
            bs1->tex1addr = 0x15;
            *(ulong*)&bs1->clamp1 = 5;
            bs1->clamp1addr = 9;
            *(ulong*)&bs1->test = 0;
            bs1->testaddr = 0x48;
            *(ulong*)&bs1->rgbaq = 0x3F80000080808080UL;
            bs1->rgbaqaddr = 1;
            *(ulong*)&bs1->xyoffs = 0x1000000010UL;
            bs1->xyoffsaddr = 0x19;
            *(ulong*)&bs1->scissor = ((slong)((1 << tw) - 1) << 16) | ((slong)((1 << th) - 1) << 48);
            bs1->scissoraddr = 0x41;
            *(ulong*)&bs1->zbuf = (ulong)1 << 32;
            bs1->zbufaddr = 0x4F;
            *(ulong*)&bs1->frame1 = (slong)(tbp / 32) | ((slong)thw << 16) | ((slong)psm << 24);
            bs1->frame1addr = 0x4D;
            bs2->nextTag.p[0] = 0x11000000;
            bs2->nextTag.p[1] = 0x50000000 | bs2->nextTag.qwc;
            *(ulong*)&bs2->giftag = 0x10AA400000008000UL | (slong)(bs2->nextTag.qwc - 1);
            ((ulong*)&bs2->giftag)[1] = 14;
            *(ulong*)&bs2->fba1 = 1;
            bs2->fba1addr = 0x4A;
            *(ulong*)&bs2->texflush = 0;
            bs2->texflushaddr = 0x3F;
            *(ulong*)&bs2->tex0 = (slong)tbp | ((slong)thw << 14) | ((slong)psm << 20) | ((slong)tw << 26) | ((slong)th << 30);
            bs2->tex0addr = 6;
            *(ulong*)&bs2->tex1 = 0x60;
            bs2->tex1addr = 0x14;
            *(ulong*)&bs2->clamp1 = *(ulong*)&clamp;
            bs2->clamp1addr = 8;
            *(ulong*)&bs2->alpha1 = alphaBlendTbl[blend];
            bs2->alpha1addr = 0x42;
            *(ulong*)&bs2->test = 0x51001;
            bs2->testaddr = 0x47;
            *(ulong*)&bs2->rgbaq = color | 0x3F80000000000000UL;
            bs2->rgbaqaddr = 1;
            *(ulong*)&bs2->zbuf = ccSys->zbuf_1 | ((ulong)1 << 32);
            bs2->zbufaddr = 0x4E;
            *(ulong*)&bs2->frame1 = (slong)(FBuffAdrs(ccSys, page) / 32) | 0x80000;
            bs2->frame1addr = 0x7F;
            *(u_long128*)&pk1->df.dmaTag = 0;
            pk1->df.dmaTag.id = 0x70;
            pk1->df.dmaTag.qwc = 0;
            *(u_long128*)&pk1->df.dmaTag2 = 0;
            pk1->df.dmaTag2.id = 0x20;
            pk1->df.dmaTag2.qwc = 0;
            pk1->df.dmaTag.next = (sceDmaTag*)1;
            pk1->df.dmaTag2.p[0] = (upointer)iFuncBuffSampling1;
            pk1->df.dmaTag2.p[1] = (upointer)pk1;
            AddLayerPacketFront(layer, &pk1->df.dmaTag, &pk1->df.dmaTag2);
        }
    }
    else {
        bsPacket0* pk0;
        ccBufferSamplingPacket0* bs0;
        S* s;
        float w;
        float h;

        pk0 = (bsPacket0*)layer->packetCtrl.GetWork(sizeof(bsPacket0));
        if (pk0) {
            *(u_long128*)&pk0->bs0.nextTag = 0;
            pk0->bs0.nextTag.id = 0x20;
            pk0->bs0.nextTag.qwc = 0x14;
            AddLayerPacketFront(layer, &pk0->bs0.nextTag, &pk0->bs0.nextTag);
            bs0 = &pk0->bs0;
            s = (S*)ccSpadAlloc(sizeof(S));
            view->GetWindowPos(s->wpos);
            view->GetScreenClip(s->spos);
            bs0->box[0].uv.U = bs0->box[2].uv.U = s->wpos[0];
            bs0->box[1].uv.U = bs0->box[3].uv.U = s->wpos[2];
            bs0->box[0].uv.V = bs0->box[1].uv.V = s->wpos[1];
            bs0->box[2].uv.V = bs0->box[3].uv.V = s->wpos[3];
            sceVu0UnitMatrix(s->m0);
            w = s->spos[2] - s->spos[0];
            h = s->spos[3] - s->spos[1];
            s->m0[0][0] = 8.0f * (sx * w);
            s->m0[1][1] = 8.0 * (sy * h);
            sceVu0RotMatrixZ(s->m0, s->m0, roll);
            s->m0[3][0] = 8.0f * (s->spos[2] + s->spos[0]) + w * ox;
            s->m0[3][1] = 8.0f * (s->spos[3] + s->spos[1]) + h * oy;
            s->v0[0] = s->v2[0] = -1.0f - cx;
            s->v1[0] = s->v3[0] = 1.0f - cx;
            s->v0[1] = s->v1[1] = -1.0f - cy;
            s->v2[1] = s->v3[1] = 1.0f - cy;
            s->v0[2] = s->v1[2] = s->v2[2] = s->v3[2] = 0.0f;
            s->v0[3] = s->v1[3] = s->v2[3] = s->v3[3] = 1.0f;
            sceVu0ApplyMatrix(s->v0, s->m0, s->v0);
            sceVu0ApplyMatrix(s->v1, s->m0, s->v1);
            sceVu0ApplyMatrix(s->v2, s->m0, s->v2);
            sceVu0ApplyMatrix(s->v3, s->m0, s->v3);
            sceVu0FTOI0Vector(s->i0, s->v0);
            bs0->box[0].xyz.X = s->i0[0] - 8;
            bs0->box[0].xyz.Y = s->i0[1] - 8;
            sceVu0FTOI0Vector(s->i0, s->v1);
            bs0->box[1].xyz.X = s->i0[0] - 8;
            bs0->box[1].xyz.Y = s->i0[1] - 8;
            sceVu0FTOI0Vector(s->i0, s->v2);
            bs0->box[2].xyz.X = s->i0[0] - 8;
            bs0->box[2].xyz.Y = s->i0[1] - 8;
            sceVu0FTOI0Vector(s->i0, s->v3);
            bs0->box[3].xyz.X = s->i0[0] - 8;
            bs0->box[3].xyz.Y = s->i0[1] - 8;
            s->v0[0] = 0.0f;
            s->v0[1] = 0.0f;
            s->v0[2] = z;
            s->v0[3] = 1.0f;
            sceVu0ApplyMatrix(s->v0, view->view_screen, s->v0);
            s->v0[2] /= s->v0[3];
            sceVu0FTOI4Vector(s->i0, s->v0);
            bs0->box[0].xyz.Z = bs0->box[1].xyz.Z = bs0->box[2].xyz.Z = bs0->box[3].xyz.Z = s->i0[2];
            ccSys->spadAdrs = (upointer)s;
            bs0->nextTag.p[0] = 0x11000000;
            bs0->nextTag.p[1] = 0x50000000 | bs0->nextTag.qwc;
            *(ulong*)&bs0->giftag = 0x10AA400000008000UL | (slong)(bs0->nextTag.qwc - 1);
            ((ulong*)&bs0->giftag)[1] = 14;
            bs0->texflushaddr = 0x3F;
            bs0->tex0addr = 6;
            bs0->tex1addr = 0x14;
            bs0->clamp1addr = 8;
            *(ulong*)&bs0->texflush = page;
            *(ulong*)&bs0->tex0 = (slong)FBuffAdrs(ccSys, page) | 0x264020000UL;
            *(ulong*)&bs0->tex1 = 0x60;
            *(ulong*)&bs0->clamp1 = *(ulong*)&clamp;
            bs0->alpha1addr = 0x42;
            bs0->pabeaddr = 0x49;
            bs0->texaaddr = 0x3B;
            bs0->fba1addr = 0x4A;
            *(ulong*)&bs0->alpha1 = alphaBlendTbl[blend];
            *(ulong*)&bs0->pabe = 0;
            *(ulong*)&bs0->texa = 0x810000807FUL;
            *(ulong*)&bs0->fba1 = 1;
            bs0->rgbaqaddr = 1;
            *(ulong*)&bs0->rgbaq = color | 0x3F80000000000000UL;
            bs0->testaddr = 0x47;
            *(ulong*)&bs0->test = 0x51001;
            bs0->zbufaddr = 0x4E;
            *(ulong*)&bs0->zbuf = ccSys->zbuf_1 | ((ulong)1 << 32);
            bs0->box[0].uvaddr = bs0->box[1].uvaddr = bs0->box[2].uvaddr = bs0->box[3].uvaddr = 3;
            bs0->box[0].xyzaddr = bs0->box[1].xyzaddr = 13;
            bs0->box[2].xyzaddr = bs0->box[3].xyzaddr = 5;
            *(u_long128*)&pk0->df.dmaTag = 0;
            pk0->df.dmaTag.id = 0x70;
            pk0->df.dmaTag.qwc = 0;
            *(u_long128*)&pk0->df.dmaTag2 = 0;
            pk0->df.dmaTag2.id = 0x20;
            pk0->df.dmaTag2.qwc = 0;
            pk0->df.dmaTag.next = (sceDmaTag*)1;
            pk0->df.dmaTag2.p[0] = (upointer)iFuncBuffSampling0;
            pk0->df.dmaTag2.p[1] = (upointer)pk0;
            AddLayerPacketFront(layer, &pk0->df.dmaTag, &pk0->df.dmaTag2);
        }
    }
}

ccDLSortNode* ccDLSort::buffTop;
ccDLSortNode* ccDLSort::buffNow;
ccDLSortNode* ccDLSort::buffEnd;

#pragma dont_inline on
void ccDLSortNode::StoreDLNode(ccDrawPacketCtrl* packetCtrl)
{
    if (front) {
        front->StoreDLNode(packetCtrl);
    }

    packetCtrl->AddPacketBack(headTag, tailTag);
    if (back) {
        back->StoreDLNode(packetCtrl);
    }
}
#pragma dont_inline reset

void ccDLSort::Add(float z, _sceDmaTag* headTag, _sceDmaTag* tailTag)
{
    ccDLSortNode* now;
    ccDLSortNode* nxt;
    ccDLSortNode* node;

    if (buffNow < buffEnd) {
        node = buffNow++;
        node->z = z;
        node->front = 0;
        node->back = 0;
        node->headTag = headTag;
        node->tailTag = tailTag;
        for (nxt = root; nxt;) {
            now = nxt;
            if (z > nxt->z) {
                nxt = nxt->GetBack();
                if (nxt == 0) {
                    now->back = node;
                    return;
                }
            }
            else {
                nxt = nxt->GetFront();
                if (nxt == 0) {
                    now->front = node;
                    return;
                }
            }
        }

        root = node;
        return;
    }
}

ccLayer* ccLayer::root;
ccLayer* ccLayer::active;

ccLayer sysLayer;

void ccLayer::Init(short pri, ccView* view)
{
    if (view) {
        this->view = view;
        viewFlag = 0;
    }
    else {
        this->view = new ccView;
        viewFlag = 1;
    }

    priority = pri;
    flipFlag = 0;
    Add();
    page = 1;
    Refresh();
}

ccLayer::~ccLayer()
{
    Del();
    if (active == this) {
        active = &sysLayer;
    }

    if (viewFlag) {
        delete view;
    }
}

void ccLayer::Refresh()
{
    sort.root = 0;
    if (flipFlag == 0) {
        page = (page + 1) & 1;
    }
}

#ifdef PC_PORT
int PC_LayerHidden(ccLayer* layer); // port/game/hud_scale.cpp
int PC_LayerMapTagged(ccLayer* layer); // port/game/hud_scale.cpp: the map layer while a UI mod wants its picture

// The Vulkan renderer's tags around a layer's packets (UI mods' map picture): call PC_VkMapTag at
// the chain's front with a non-null argument, at its back with null.
static void PC_EmitMapTags(ccLayer* layer)
{
    struct Tag {
        sceDmaTag tag;
        void* call[2];
    };
    Tag* t[2];
    for (int i = 0; i < 2; i++) {
        t[i] = (Tag*)GetWorkSub(sizeof(Tag), layer->packetCtrl.useGrp->grpRoot, ccDrawPacket::checkSize);
        if (!t[i]) {
            return;
        }
        *(u_long128*)&t[i]->tag = 0;
        t[i]->tag.id = 0x20;
        t[i]->tag.qwc = 1;
        t[i]->tag.p[0] = 0;
        t[i]->tag.p[1] = 0x0F000000;
        t[i]->call[0] = (void*)PC_VkMapTag;
        t[i]->call[1] = i == 0 ? (void*)layer : 0;
    }
    AddPacketFront(&layer->packetCtrl, &t[0]->tag, &t[0]->tag);
    layer->packetCtrl.AddPacketBack(&t[1]->tag, &t[1]->tag);
}
#endif

void ccLayer::AddAll(_sceDmaTag* tag)
{
    ccLayer* now;
    ccLayer_Packet* pk;

    for (now = root; now; now = now->next) {
        if (now->sort.root) {
            now->sort.root->StoreDLNode(&now->packetCtrl);
        }

        if (now->flipFlag == 0) {
            pk = (ccLayer_Packet*)GetWorkSub(sizeof(ccLayer_Packet), now->packetCtrl.useGrp->grpRoot, ccDrawPacket::checkSize);
            if (pk) {
                *(u_long128*)&pk->d0.nextTag = 0;
                pk->d0.nextTag.id = 0x20;
                pk->d0.nextTag.qwc = 2;
                pk->d0.nextTag.p[0] = 0x11000000;
                pk->d0.nextTag.p[1] = 0x50000002;

                // GIF tag: one packed A+D register, EOP
                ((ulong*)&pk->d0.gifTag)[1] = 14;
                *(ulong*)&pk->d0.gifTag = 0x1000000000008001UL;
                pk->d0.g0.scissorAdrs = 0x40;
                pk->d0.g0.scissor = now->view->scissor;
                AddPacketFront(&now->packetCtrl, &pk->d0.nextTag, &pk->d0.nextTag);
            }
#ifdef PC_PORT
            if (PC_LayerMapTagged(now)) {
                PC_EmitMapTags(now);
            }
#endif

            FlipPacketGroups(&now->packetCtrl);
        }

#ifdef PC_PORT
        if (PC_LayerHidden(now)) {
            continue; // (a UI mod hides it: port/game/hud_scale.cpp, the map)
        }
#endif
        if (now->packetCtrl.drawGrp->dtag0) {
            AddPacketAfter(tag, now->packetCtrl.drawGrp->dtag0, now->packetCtrl.drawGrp->dtag1);
        }
    }
}

inline void ccLayer::OffFlipExcept(ccLayer** tbl, int num)
{
    ccLayer* now;
    ccLayer** p;

    for (now = root; now; now = now->next) {
        for (p = tbl; p < tbl + num; p++) {
            if (now == *p) {
                goto next;
            }
        }

        if (++now->flipFlag > 0x7E) {
            now->flipFlag = 0x7E;
        }
    next:;
    }
}

void ccLayer::OffFlipExcept()
{
    ccLayer* tbl[1];

    tbl[0] = this;
    OffFlipExcept(tbl, 1);
}

inline void ccLayer::OnFlipExcept(ccLayer** tbl, int num)
{
    ccLayer* now;
    ccLayer** p;

    for (now = root; now; now = now->next) {
        for (p = tbl; p < tbl + num; p++) {
            if (now == *p) {
                goto next;
            }
        }

        if (--now->flipFlag < 0) {
            now->flipFlag = 0;
        }
    next:;
    }
}

void ccLayer::OnFlipExcept()
{
    ccLayer* tbl[1];

    tbl[0] = this;
    OnFlipExcept(tbl, 1);
}

void ccLayer::Add()
{
#ifdef PC_PORT
    // By priority, through the links themselves (retail took the list head for a ccLayer whose next
    // is its first field: ((ccLayer*)&root)->next is root).
    ccLayer** link = &root;
    ccLayer* now;

    for (now = root; now; now = now->next) {
        if (now->priority < priority) {
            break;
        }

        link = &now->next;
    }

    next = *link;
    *link = this;
#else
    ccLayer* old;
    ccLayer* now;

    old = (ccLayer*)&root;
    for (now = old->next; now; now = now->next) {
        if (now->priority < priority) {
            break;
        }

        old = now;
    }

    next = old->next;
    old->next = this;
#endif
}

void ccLayer::Del()
{
#ifdef PC_PORT
    for (ccLayer** link = &root; *link; link = &(*link)->next) { // (as Add)
        if (*link == this) {
            *link = next;
            return;
        }
    }
#else
    ccLayer* old;
    ccLayer* now;

    old = (ccLayer*)&root;
    for (now = old->next; now; now = now->next) {
        if (now == this) {
            old->next = now->next;
            return;
        }

        old = now;
    }
#endif
}

static void iFuncDrawBuffTrans(BuffTransPacket* pk)
{
    *(ulong*)&pk->d0.vif0.gif0.tex0 = (slong)FBuffAdrs(ccSys, 1) | 0x20000 | ((slong)ccSys->fbuffType << 20) | (0x64000000 | ((slong)2 << 32));
}

void* ccMakePacketDrawBuffTrans(unsigned int tbp0, unsigned int tbw, unsigned int tpsm, unsigned int texw, unsigned int texh, int* wpos, ccLayer* layer)
{
    BuffTransPacket* pk;

    pk = (BuffTransPacket*)GetWorkSub(sizeof(BuffTransPacket), layer->packetCtrl.useGrp->grpRoot, ccDrawPacket::checkSize);
    if (pk) {
        *(unsigned __int128*)&pk->d0.nextTag = 0;
        pk->d0.nextTag.id = 0x20;
        pk->d0.nextTag.qwc = 0x10;
        AddPacketFront(&layer->packetCtrl, &pk->d0.nextTag, &pk->d0.nextTag);
        *(unsigned __int128*)&pk->df.dmaTag = 0;
        pk->df.dmaTag.id = 0x70;
        pk->df.dmaTag.qwc = 0;
        *(unsigned __int128*)&pk->df.dmaTag2 = 0;
        pk->df.dmaTag2.id = 0x20;
        pk->df.dmaTag2.qwc = 0;
        pk->df.dmaTag.next = (sceDmaTag*)1;
        pk->df.dmaTag2.p[0] = (upointer)iFuncDrawBuffTrans;
        pk->df.dmaTag2.p[1] = (upointer)pk;
        AddPacketFront(&layer->packetCtrl, &pk->df.dmaTag, &pk->df.dmaTag2);
        pk->d0.nextTag.p[0] = 0;
        pk->d0.nextTag.p[1] = 0;
        pk->d0.vif0Tag[0] = 0;
        pk->d0.vif0Tag[1] = 0;
        pk->d0.vif0Tag[2] = 0x13000000;
        pk->d0.vif0Tag[3] = 0x5100000F;
        ((ulong*)&pk->d0.vif0.gif0Tag)[1] = 0xEEEEEEEEEEEEEEEEUL;
        *(ulong*)&pk->d0.vif0.gif0Tag = 0xE18B400000008001UL;
        *(ulong*)&pk->d0.vif0.gif0.frame = (ulong)(tbp0 >> 5) | ((ulong)tbw << 16) | ((ulong)tpsm << 24);
        pk->d0.vif0.gif0.framea = 0x4D;
        *(ulong*)&pk->d0.vif0.gif0.scissor = ((ulong)(texw - 1) << 16) | ((ulong)(texh - 1) << 48);
        pk->d0.vif0.gif0.scissora = 0x41;
        *(ulong*)&pk->d0.vif0.gif0.xyoffset = 0;
        pk->d0.vif0.gif0.xyoffseta = 0x19;
        *(ulong*)&pk->d0.vif0.gif0.test = 0x30000;
        pk->d0.vif0.gif0.testa = 0x48;
        *(ulong*)&pk->d0.vif0.gif0.zbuf = ccSys->zbuf_1 | ((ulong)1 << 32);
        pk->d0.vif0.gif0.zbufa = 0x4F;
        *(ulong*)&pk->d0.vif0.gif0.tex0 = (slong)FBuffAdrs(ccSys, 0) | 0x20000 | ((slong)ccSys->fbuffType << 20) | (0x64000000 | ((slong)2 << 32));
        pk->d0.vif0.gif0.tex0a = 0x7;
        *(ulong*)&pk->d0.vif0.gif0.tex1 = 0;
        pk->d0.vif0.gif0.tex1a = 0x15;
        *(ulong*)&pk->d0.vif0.gif0.clamp = 5;
        pk->d0.vif0.gif0.clampa = 0x9;
        *(ulong*)&pk->d0.vif0.gif0.texflush = 0;
        pk->d0.vif0.gif0.texflusha = 0x3F;
        *(ulong*)&pk->d0.vif0.gif0.rgbaq = 0x3F80000080808080UL;
        pk->d0.vif0.gif0.rgbaqa = 0x1;
        *(ulong*)&pk->d0.vif0.gif0.uv0 = (ulong)wpos[0] | ((ulong)wpos[1] << 16);
        pk->d0.vif0.gif0.uv0a = 0x3;
        *(ulong*)&pk->d0.vif0.gif0.xyz0 = 0;
        pk->d0.vif0.gif0.xyz0a = 0xD;
        *(ulong*)&pk->d0.vif0.gif0.uv1 = (ulong)wpos[2] | ((ulong)wpos[3] << 16);
        pk->d0.vif0.gif0.uv1a = 0x3;
        *(ulong*)&pk->d0.vif0.gif0.xyz1 = (ulong)(texw << 4) | ((ulong)(texh << 4) << 16);
        pk->d0.vif0.gif0.xyz1a = 0x5;
    }

    return pk;
}

static inline ccClutChunk* ClutOf(ccChunkIndex* i)
{
    if (i->chunk == 0 || i->chunk == (ccChunkBasis*)4) {
        goto none;
    }

    return static_cast<ccClutChunk*>(i->chunk);
none:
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

void ccLayer::MakePacketDrawBuffTrans(ccTexChunk* texChunk)
{
#ifdef PC_PORT
    if (PC_VkActive()) {
        if (texChunk) {
            g_pc_vk_water_tbp = (unsigned int)(Tex0Of(texChunk) & 0x3FFF);
            g_pc_vk_water_tex_chunk = texChunk;
            g_pc_vk_water_frame = PC_RenderFrameCount();
        }
        PcVkPostFx fx = {};
        fx.kind = PC_VK_POSTFX_SCENE_COPY;
        PC_EmitVkPostFx(this, fx);
        return;
    }
#endif
    BuffTransPacket* pk;
    sceGsTex0 tex0;
    int wpos[4];

    pk = (BuffTransPacket*)GetWorkSub(sizeof(BuffTransPacket), packetCtrl.useGrp->grpRoot, ccDrawPacket::checkSize);
    if (pk) {
        *(unsigned __int128*)&pk->d0.nextTag = 0;
        pk->d0.nextTag.id = 0x20;
        pk->d0.nextTag.qwc = 0x10;
        AddPacketFront(&packetCtrl, &pk->d0.nextTag, &pk->d0.nextTag);
        *(unsigned __int128*)&pk->df.dmaTag = 0;
        pk->df.dmaTag.id = 0x70;
        pk->df.dmaTag.qwc = 0;
        *(unsigned __int128*)&pk->df.dmaTag2 = 0;
        pk->df.dmaTag2.id = 0x20;
        pk->df.dmaTag2.qwc = 0;
        pk->df.dmaTag.next = (sceDmaTag*)1;
        pk->df.dmaTag2.p[0] = (upointer)iFuncDrawBuffTrans;
        pk->df.dmaTag2.p[1] = (upointer)pk;
        AddPacketFront(&packetCtrl, &pk->df.dmaTag, &pk->df.dmaTag2);
        pk->d0.nextTag.p[0] = 0;
        pk->d0.nextTag.p[1] = 0;
        pk->d0.vif0Tag[0] = 0;
        pk->d0.vif0Tag[1] = 0;
        pk->d0.vif0Tag[2] = 0x13000000;
        pk->d0.vif0Tag[3] = 0x5100000F;
        ((ulong*)&pk->d0.vif0.gif0Tag)[1] = 0xEEEEEEEEEEEEEEEEUL;
        *(ulong*)&pk->d0.vif0.gif0Tag = 0xE18B400000008001UL;
        *(ulong*)&tex0 = Tex0Of(texChunk);
        *(ulong*)&pk->d0.vif0.gif0.frame = (slong)((int)tex0.TBP0 / 32) | ((ulong)tex0.TBW << 16) | ((ulong)tex0.PSM << 24);
        pk->d0.vif0.gif0.framea = 0x4D;
        *(ulong*)&pk->d0.vif0.gif0.scissor = ((slong)(texChunk->w - 1) << 16) | ((slong)(texChunk->h - 1) << 48);
        pk->d0.vif0.gif0.scissora = 0x41;
        *(ulong*)&pk->d0.vif0.gif0.xyoffset = 0;
        pk->d0.vif0.gif0.xyoffseta = 0x19;
        *(ulong*)&pk->d0.vif0.gif0.test = 0x30000;
        pk->d0.vif0.gif0.testa = 0x48;
        *(ulong*)&pk->d0.vif0.gif0.zbuf = ccSys->zbuf_1 | ((ulong)1 << 32);
        pk->d0.vif0.gif0.zbufa = 0x4F;
        *(ulong*)&pk->d0.vif0.gif0.tex0 = (slong)FBuffAdrs(ccSys, 0) | 0x20000 | ((slong)ccSys->fbuffType << 20) | (0x64000000 | ((slong)2 << 32));
        pk->d0.vif0.gif0.tex0a = 0x7;
        *(ulong*)&pk->d0.vif0.gif0.tex1 = 0;
        pk->d0.vif0.gif0.tex1a = 0x15;
        *(ulong*)&pk->d0.vif0.gif0.clamp = 5;
        pk->d0.vif0.gif0.clampa = 0x9;
        *(ulong*)&pk->d0.vif0.gif0.texflush = 0;
        pk->d0.vif0.gif0.texflusha = 0x3F;
        view->GetWindowPos(wpos);
        *(ulong*)&pk->d0.vif0.gif0.rgbaq = 0x3F80000080808080UL;
        pk->d0.vif0.gif0.rgbaqa = 0x1;
        *(ulong*)&pk->d0.vif0.gif0.uv0 = (slong)wpos[0] | ((slong)wpos[1] << 16);
        pk->d0.vif0.gif0.uv0a = 0x3;
        *(ulong*)&pk->d0.vif0.gif0.xyz0 = 0;
        pk->d0.vif0.gif0.xyz0a = 0xD;
        *(ulong*)&pk->d0.vif0.gif0.uv1 = (slong)wpos[2] | ((slong)wpos[3] << 16);
        pk->d0.vif0.gif0.uv1a = 0x3;
        *(ulong*)&pk->d0.vif0.gif0.xyz1 = (slong)(texChunk->w << 4) | ((slong)(texChunk->h << 4) << 16);
        pk->d0.vif0.gif0.xyz1a = 0x5;
    }
}
