#ifndef SYSVIEW_H
#define SYSVIEW_H

#include "libvu0.h"
#include "libgraph.h"

class ccChunkIndex;
class ccLayer;
class ccObj;

class ccCamChunk;

class ccCam {
public:
    /* 0x00 */ ccChunkIndex* index;
    /* 0x04 */ ccCam* next;
    /* 0x08 */ ccObj* parent;
    /* 0x0C */ float viewRange;
    /* 0x10 */ sceVu0FMATRIX matrix;

#ifndef LIBCC3D_IMPL
    // Not in libcc3d's view: it never constructs defaultCamera
    ccCam()
    {
        Init(0);
    }

    ccCam(ccCamChunk* chunk)
    {
        Init(chunk);
    }

#endif
    ~ccCam()
    {
    }

    void Init(ccCamChunk* chunk);
    void SetMatrix_PosRotXYZDebug(float* pos, float* rot, float (*debugMat)[4]);
    void SetMatrix_PosRotXYZ(float* pos, float* rot);
    void SetMatrix_PosTarget(float* pos, float* target);
}; /* size 0x50 */
#ifndef PC_PORT
typedef char check_size_ccCam[sizeof(ccCam) == 0x50 ? 1 : -1];
#endif

extern ccCam defaultCamera;

class ccView {
public:
    /* 0x00 */ ccView* next;
    /* 0x10 */ sceVu0FMATRIX fview;
    /* 0x50 */ sceVu0FMATRIX world_view;
    /* 0x90 */ sceVu0FMATRIX view_screen;
    /* 0xD0 */ sceVu0FMATRIX world_screen;
    /* 0x110 */ sceVu0FMATRIX world_clip;
    /* 0x150 */ sceVu0FMATRIX clip_screen;
    /* 0x190 */ sceVu0FMATRIX layer_screen;
    /* 0x1D0 */ sceVu0FVECTOR bboxClipMin;
    /* 0x1E0 */ sceVu0FVECTOR bboxClipMax;
    /* 0x1F0 */ sceVu0FVECTOR clipMin;
    /* 0x200 */ sceVu0FVECTOR clipMax;
    /* 0x210 */ sceVu0FVECTOR viewVector;
    /* 0x220 */ sceGsScissor scissor;
    /* 0x228 */ float scx;
    /* 0x22C */ float scy;
    /* 0x230 */ float ax;
    /* 0x234 */ float ay;
    /* 0x238 */ float cx;
    /* 0x23C */ float cy;
    /* 0x240 */ float x;
    /* 0x244 */ float y;
    /* 0x248 */ float w;
    /* 0x24C */ float h;
    /* 0x250 */ float zmin;
    /* 0x254 */ float zmax;
    /* 0x258 */ float viewRange;
    /* 0x25C */ float divZ;
    /* 0x260 */ float screenZ;
    /* 0x264 */ float nearClip;
    /* 0x268 */ float farClip;
    /* 0x26C */ float frot;
    /* 0x270 */ float fcx;
    /* 0x274 */ float fcy;

    ccView();
    ~ccView();
    void GetWindowPos(int* pos);
    void GetScreenClip(float* pos);
    void GetScreenClip(int* pos);
    void ApplyLayerScreenMatrix(int* ivec, float* fvec);
    void SetFrame(float x, float y, float w, float h, float cx, float cy, float ax, float ay);
    void SetFrame(float x, float y, float w, float h)
    {
        SetFrame(x, y, w, h, w / 2.0f, h / 2.0f, 1.0f, 1.0f);
    }

    void SetAspect(float _ax, float _ay);
    void SetLayerCenter(float _fcx, float _fcy);
    void SetView(const ccCam& cam, float (*mat)[4]);

    static ccView* root;
}; /* size 0x280 */
#ifndef PC_PORT
typedef char check_size_ccView[sizeof(ccView) == 0x280 ? 1 : -1];
#endif

inline ccView::~ccView()
{
    ccView* now;
    ccView* prev;

    prev = 0;
    for (now = root; now; now = now->next) {
        if (this == now) {
            if (prev) {
                prev->next = now->next;
            }
            else {
                root = now->next;
            }
            break;
        }

        prev = now;
    }
}

#ifdef PC_PORT
void PC_LayerFullWidth(ccView* v, int* x16, int* w16);
#endif
void ccSetViewScreenClipMatrix(
    float (*m)[4],
    float (*mc)[4],
    float (*mcs)[4],
    float scrz,
    float ax,
    float ay,
    float cx,
    float cy,
    float zmin,
    float zmax,
    float nearz,
    float farz
);

#endif
