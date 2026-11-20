#ifndef SYSLAYER_H
#define SYSLAYER_H

#include "system/sysdl.h"
#include "system/sysview.h"

class _sceDmaTag;
class ccDLSortNode;
class ccTexChunk;
class ccLayer;
class ccView;

class ccDLSort {
public:
    /* 0x00 */ ccDLSortNode* root;

    ccDLSort();
    void Add(float z, _sceDmaTag* headTag, _sceDmaTag* tailTag);
    static ccDLSortNode* buffTop;
    static ccDLSortNode* buffNow;
    static ccDLSortNode* buffEnd;
}; /* size 0x4 */
#ifndef PC_PORT
typedef char check_size_ccDLSort[sizeof(ccDLSort) == 0x4 ? 1 : -1];
#endif

class ccLayer {
public:
    /* 0x00 */ ccLayer* next;
    /* 0x04 */ signed short priority;
    /* 0x06 */ signed char flipFlag;
    /* 0x08 */ ccDrawPacketCtrl packetCtrl;
    /* 0x28 */ ccDLSort sort;
    /* 0x2C */ ccView* view;
    /* 0x30 */ unsigned char viewFlag;
    /* 0x31 */ unsigned char page;
    /* 0x34 */ ccDrawPacket* dl;

    void SetFrame(float x, float y, float w, float h, float cx, float cy, float ax, float ay)
    {
        view->SetFrame(x, y, w, h, cx, cy, ax, ay);
    }

    void SetFrame(float x, float y, float w, float h)
    {
        view->SetFrame(x, y, w, h, w / 2.0f, h / 2.0f, 1.0f, 1.0f);
    }

    ccLayer();
    ccLayer(short pri, ccView* v);
    ~ccLayer();
    void Init(short pri, ccView* v);
    void Refresh();
    void OffFlipExcept();
    void OnFlipExcept();
    static void OffFlipExcept(ccLayer** tbl, int num);
    static void OnFlipExcept(ccLayer** tbl, int num);
    void Add();
    void Del();
    void MakePacketDrawBuffTrans(ccTexChunk* texChunk);
    static ccLayer* GetActive()
    {
        return active;
    }

    static void AddAll(_sceDmaTag* tag);
    static ccLayer* root;
    static ccLayer* active;
} __attribute__((aligned(16))); /* size 0x40 */
#ifndef PC_PORT
typedef char check_size_ccLayer[sizeof(ccLayer) == 0x40 ? 1 : -1];
#endif

extern ccLayer sysLayer;

class ccBufferSampling {
public:
    /* 0x00 */ sceGsClamp clamp;
    /* 0x08 */ float z;
    /* 0x0C */ float roll;
    /* 0x10 */ float sx;
    /* 0x14 */ float sy;
    /* 0x18 */ float cx;
    /* 0x1C */ float cy;
    /* 0x20 */ float ox;
    /* 0x24 */ float oy;
    /* 0x28 */ unsigned int color;
    /* 0x2C */ unsigned char page;
    /* 0x2D */ unsigned char blend;
    /* 0x2E */ unsigned char texuse;
    /* 0x30 */ signed short tbp;
    /* 0x32 */ signed short tw;
    /* 0x34 */ signed short th;
    /* 0x36 */ signed short psm;

    ccBufferSampling();
    void Init();
    void SetReflex(float scale, float r, unsigned int abgr);
    void SetShade(int blockSize, float zpos, unsigned int abgr);
    void SetShade(int _psm, int fx, int fy, int _tw, int _th, float zpos, unsigned int abgr);
    void MakePacket(ccLayer* layer);
}; /* size 0x38 */
#ifndef PC_PORT
typedef char check_size_ccBufferSampling[sizeof(ccBufferSampling) == 0x38 ? 1 : -1];
#endif

class ccDLSortNode {
public:
    /* 0x00 */ float z;
    /* 0x04 */ ccDLSortNode* front;
    /* 0x08 */ ccDLSortNode* back;
    /* 0x0C */ _sceDmaTag* headTag;
    /* 0x10 */ _sceDmaTag* tailTag;

    void StoreDLNode(ccDrawPacketCtrl* packetCtrl);

    ccDLSortNode* GetFront()
    {
        return front;
    }

    ccDLSortNode* GetBack()
    {
        return back;
    }
}; /* size 0x14 */

class ccBufferSamplingBox {
public:
    /* 0x00 */ sceGsUv uv;
    /* 0x08 */ slong uvaddr;
    /* 0x10 */ sceGsXyz xyz;
    /* 0x18 */ slong xyzaddr;
}; /* size 0x20 */

class ccBufferSamplingPacket0 {
public:
    /* 0x00 */ sceDmaTag nextTag;
    /* 0x10 */ sceGifTag giftag;
    /* 0x20 */ sceGsTexflush texflush;
    /* 0x28 */ slong texflushaddr;
    /* 0x30 */ sceGsTex0 tex0;
    /* 0x38 */ slong tex0addr;
    /* 0x40 */ sceGsTex1 tex1;
    /* 0x48 */ slong tex1addr;
    /* 0x50 */ sceGsClamp clamp1;
    /* 0x58 */ slong clamp1addr;
    /* 0x60 */ sceGsAlpha alpha1;
    /* 0x68 */ slong alpha1addr;
    /* 0x70 */ sceGsPabe pabe;
    /* 0x78 */ slong pabeaddr;
    /* 0x80 */ sceGsTexa texa;
    /* 0x88 */ slong texaaddr;
    /* 0x90 */ sceGsRgbaq rgbaq;
    /* 0x98 */ slong rgbaqaddr;
    /* 0xA0 */ sceGsFba fba1;
    /* 0xA8 */ slong fba1addr;
    /* 0xB0 */ sceGsZbuf zbuf;
    /* 0xB8 */ ulong zbufaddr;
    /* 0xC0 */ sceGsTest test;
    /* 0xC8 */ slong testaddr;
    /* 0xD0 */ ccBufferSamplingBox box[4];
}; /* size 0x150 */

class ccBufferSamplingPacket1 {
public:
    /* 0x00 */ sceDmaTag nextTag;
    /* 0x10 */ sceGifTag giftag;
    /* 0x20 */ sceGsPabe pabe;
    /* 0x28 */ slong pabeaddr;
    /* 0x30 */ sceGsFba fba1;
    /* 0x38 */ slong fba1addr;
    /* 0x40 */ sceGsTexa texa;
    /* 0x48 */ slong texaaddr;
    /* 0x50 */ sceGsTexflush texflush;
    /* 0x58 */ slong texflushaddr;
    /* 0x60 */ sceGsTex0 tex0;
    /* 0x68 */ slong tex0addr;
    /* 0x70 */ sceGsTex1 tex1;
    /* 0x78 */ slong tex1addr;
    /* 0x80 */ sceGsClamp clamp1;
    /* 0x88 */ slong clamp1addr;
    /* 0x90 */ sceGsTest test;
    /* 0x98 */ slong testaddr;
    /* 0xA0 */ sceGsRgbaq rgbaq;
    /* 0xA8 */ slong rgbaqaddr;
    /* 0xB0 */ sceGsXyoffset xyoffs;
    /* 0xB8 */ slong xyoffsaddr;
    /* 0xC0 */ sceGsScissor scissor;
    /* 0xC8 */ slong scissoraddr;
    /* 0xD0 */ sceGsZbuf zbuf;
    /* 0xD8 */ ulong zbufaddr;
    /* 0xE0 */ sceGsFrame frame1;
    /* 0xE8 */ slong frame1addr;
    /* 0xF0 */ ccBufferSamplingBox box[4];
}; /* size 0x170 */

class ccBufferSamplingPacket2 {
public:
    /* 0x00 */ sceDmaTag nextTag;
    /* 0x10 */ sceGifTag giftag;
    /* 0x20 */ sceGsFba fba1;
    /* 0x28 */ slong fba1addr;
    /* 0x30 */ sceGsTexflush texflush;
    /* 0x38 */ slong texflushaddr;
    /* 0x40 */ sceGsTex0 tex0;
    /* 0x48 */ slong tex0addr;
    /* 0x50 */ sceGsTex1 tex1;
    /* 0x58 */ slong tex1addr;
    /* 0x60 */ sceGsClamp clamp1;
    /* 0x68 */ slong clamp1addr;
    /* 0x70 */ sceGsAlpha alpha1;
    /* 0x78 */ slong alpha1addr;
    /* 0x80 */ sceGsTest test;
    /* 0x88 */ slong testaddr;
    /* 0x90 */ sceGsRgbaq rgbaq;
    /* 0x98 */ slong rgbaqaddr;
    /* 0xA0 */ sceGsZbuf zbuf;
    /* 0xA8 */ ulong zbufaddr;
    /* 0xB0 */ sceGsFrame frame1;
    /* 0xB8 */ slong frame1addr;
    /* 0xC0 */ ccBufferSamplingBox box[4];
}; /* size 0x140 */

// The typedef name is ours
typedef ulong ccGifTag[2];

class ccLayer_g0 {
public:
    /* 0x00 */ sceGsScissor scissor;
    /* 0x08 */ ulong scissorAdrs;
}; /* size 0x10 */

class ccLayer_d0 {
public:
    /* 0x00 */ sceDmaTag nextTag;
    /* 0x10 */ sceGifTag gifTag;
    /* 0x20 */ ccLayer_g0 g0;
}; /* size 0x30 */

class ccLayer_Packet {
public:
    /* 0x00 */ ccLayer_d0 d0;
}; /* size 0x30 */
#ifndef PC_PORT
typedef char check_size_ccLayer_Packet[sizeof(ccLayer_Packet) == 0x30 ? 1 : -1];
#endif

inline ccDLSort::ccDLSort()
{
    root = 0;
}

inline ccLayer::ccLayer()
{
}

inline ccLayer::ccLayer(short pri, ccView* v)
{
    Init(pri, v);
}

class ccBufferReverce {
public:
    ccBufferReverce();
    void Init();
    void MakePacket();
}; /* size 0x1 */

void* ccMakePacketDrawBuffTrans(unsigned int tbp0, unsigned int tbw, unsigned int tpsm, unsigned int texw, unsigned int texh, int* wpos, ccLayer* layer);

inline void DecFlip(ccLayer* l)
{
    if (--l->flipFlag < 0) {
        l->flipFlag = 0;
    }
}

inline void SetActiveView(const ccCam& cam)
{
    ccLayer::active->view->SetView(cam, 0);
}

inline void SetFrameOf(ccLayer* l, float x, float y, float w, float h, float cx, float cy, float sx, float sy)
{
    l->view->SetFrame(x, y, w, h, cx, cy, sx, sy);
}

inline void SetFrameOf(float x, float y, float w, float h, float cx, float cy, float ax, float ay, ccLayer* l)
{
    l->view->SetFrame(x, y, w, h, cx, cy, ax, ay);
}

#endif
