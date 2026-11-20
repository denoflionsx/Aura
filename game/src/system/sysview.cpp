#include "libvu0.h"
#include "math.h"
#include "system/libcc3d.h"
#include "system/sysview.h"
#include "system/system.h"
#ifdef PC_PORT
#include "portability.h"
#endif

ccView* ccView::root;

void ccView::GetWindowPos(int* pos)
{
    pos[0] = scissor.SCAX0 << 4;
    pos[1] = scissor.SCAY0 << 4;
    pos[2] = (scissor.SCAX1 + 1) << 4;
    pos[3] = (scissor.SCAY1 + 1) << 4;
}

void ccView::GetScreenClip(float* pos)
{
    pos[0] = bboxClipMin[0];
    pos[1] = bboxClipMin[1];
    pos[2] = bboxClipMax[0];
    pos[3] = bboxClipMax[1];
}

void ccView::GetScreenClip(int* pos)
{
    sceVu0FVECTOR vec;

    vec[0] = bboxClipMin[0];
    vec[1] = bboxClipMin[1];
    vec[2] = bboxClipMax[0];
    vec[3] = bboxClipMax[1];
    sceVu0FTOI4Vector(pos, vec);
}

inline void ccApplyMatrixFTOI0(int* ivec, float (*m)[4], float* fvec)
{
#ifdef __MWERKS__
    asm {
        lqc2 vf8, 0(fvec)
        lqc2 vf4, 0x0(m)
        lqc2 vf5, 0x10(m)
        lqc2 vf6, 0x20(m)
        lqc2 vf7, 0x30(m)
        vmulax.xyzw ACC, vf4, vf8x
        vmadday.xyzw ACC, vf5, vf8y
        vmaddaz.xyzw ACC, vf6, vf8z
        vmaddw.xyzw vf9, vf7, vf8w
        vftoi0.xyzw vf9, vf9
        sqc2 vf9, 0(ivec)
    }
#else
    int i;

    for (i = 0; i < 4; i++) {
        ivec[i] = (int)(m[0][i] * fvec[0] + m[1][i] * fvec[1] + m[2][i] * fvec[2] + m[3][i] * fvec[3]);
    }
#endif
}

void ccView::ApplyLayerScreenMatrix(int* ivec, float* fvec)
{
    ccApplyMatrixFTOI0(ivec, layer_screen, fvec);
}

#ifdef PC_PORT
extern "C" float PC_Widescreen2DScale(void); // the port's widescreen option for 2D (3/4, else 1)
float PC_HudViewScale(ccView* v);              // port/game/hud_scale.cpp: a HUD panel view's scale (1: none)
#endif

inline ulong ccScissor(ulong x0, ulong x1, ulong y0, ulong y1)
{
    return x0 | (x1 << 16) | (y0 << 32) | (y1 << 48);
}

void ccView::SetFrame(float x, float y, float w, float h, float cx, float cy, float ax, float ay)
{
    this->cx = cx;
    this->cy = cy;
    this->x = x;
    this->y = y;
    this->w = w;
    this->h = h;
    x *= (float)ccSys->screenW / 512.0f;
    w *= (float)ccSys->screenW / 512.0f;
    cx *= (float)ccSys->screenW / 512.0f;
    y *= (float)ccSys->screenH / 384.0f;
    h *= (float)ccSys->screenH / 384.0f;
#ifdef PC_PORT
    {
        // Widescreen: all 2D is compressed around the screen's centre (SetLayerScreen), so a
        // view narrower than the screen (a 2D panel such as a map) has its clip rectangle moved
        // and narrowed the same way. Full-width views (the 3D scene) keep theirs.
        float wide = PC_Widescreen2DScale();
        if (wide != 1.0f && w < (float)ccSys->screenW - 1.0f) {
            float mid = (float)ccSys->screenW / 2.0f;
            x = mid + (x - mid) * wide;
            w *= wide;
        }
        // The HUD scale option: a HUD panel (the map) is smaller, its top right corner where
        // it would be without widescreen's compression (the screen's top right, in 16:9).
        float hud = PC_HudViewScale(this);
        if (hud != 1.0f) {
            float mid = (float)ccSys->screenW / 2.0f;
            float right = mid + (x + w - mid) / wide;
            w *= hud;
            h *= hud;
            x = right - w;
        }
    }
#endif
    cy *= (float)ccSys->screenH / 384.0f;
    *(ulong*)&scissor = ccScissor((ulong)(0.5f + x), (ulong)(0.5f + x + w) - 1, (ulong)(0.5f + y), (ulong)(0.5f + y + h) - 1);
    x += 2048.0f - ccSys->screenW / 2;
    y += 2048.0f - ccSys->screenH / 2;
    scx = x + cx;
    scy = y + cy;
    bboxClipMin[0] = (unsigned int)(0.5f + x);
    bboxClipMin[1] = (unsigned int)(0.5f + y);
    bboxClipMax[0] = (unsigned int)(0.5f + (x + w));
    bboxClipMax[1] = (unsigned int)(0.5f + (y + h));
    SetAspect(ax, ay);
}

inline void SetLayerScreen(ccView* v)
{
    float(*s)[4][4];

    s = (float(*)[4][4])ccSys->spadAdrs;
    ccSys->spadAdrs += 0x80;
    sceVu0UnitMatrix(s[0]);
    if (v->frot != 0.0f) {
        sceVu0RotMatrixZ(s[0], s[0], v->frot);
    }

    sceVu0UnitMatrix(s[1]);
    s[1][0][0] = (float)(ccSys->screenW << 4) * v->ax / 512.0f;
    s[1][1][1] = (float)(ccSys->screenH << 4) * v->ay / 384.0f;
    s[1][3][0] = (float)(((0x1000 - ccSys->screenW + v->scissor.SCAX0 * 2) << 4) + 1) / 2.0f + 16.0f * v->fcx * (unsigned int)ccSys->screenW / 512.0f;
    s[1][3][1] = (float)(((0x1000 - ccSys->screenH + v->scissor.SCAY0 * 2) << 4) + 1) / 2.0f + 16.0f * v->fcy * (unsigned int)ccSys->screenH / 384.0f;
#ifdef PC_PORT
    {
        // The HUD scale option: a HUD panel's clip rectangle was made smaller and moved to its
        // corner (SetFrame). Its drawing is placed as without the option (from the clip
        // rectangle it had, compressed by widescreen), then scaled into the new one below.
        float hud = PC_HudViewScale(v);
        float left = (float)v->scissor.SCAX0;
        float corner = (float)(v->scissor.SCAX1 + 1); // the top right corner: now, and as it was
        float corner_was = corner;
        if (hud != 1.0f) {
            float mid = (float)(unsigned int)ccSys->screenW / 2.0f;
            corner_was = mid + (corner - mid) * PC_Widescreen2DScale();
            left = corner_was - (corner - (float)v->scissor.SCAX0) / hud;
            s[1][3][0] = ((0x1000 - (float)(unsigned int)ccSys->screenW + left * 2.0f) * 16.0f + 1.0f) / 2.0f + 16.0f * v->fcx * (unsigned int)ccSys->screenW / 512.0f;
        }
        // Widescreen: 2D layers keep their proportions, compressed around the screen's centre
        // (the same for every view, so panels and what is drawn over them stay aligned).
        float wide = PC_Widescreen2DScale();
        if (wide != 1.0f) {
            float centre = 16.0f * 2048.0f;
            float sw = (float)(unsigned int)ccSys->screenW;
            if ((float)(v->scissor.SCAX1 - v->scissor.SCAX0 + 1) < sw - 1.0f) {
                // A panel's clip rectangle was already moved in (SetFrame): place its origin
                // from where it was, so it is compressed only once, like everything else.
                float mid = sw / 2.0f;
                float x0 = mid + (left - mid) / wide;
                s[1][3][0] = ((0x1000 - sw + x0 * 2.0f) * 16.0f + 1.0f) / 2.0f + 16.0f * v->fcx * sw / 512.0f;
            }
            s[1][0][0] *= wide;
            s[1][3][0] = centre + (s[1][3][0] - centre) * wide;
        }
        // ... and shrinks toward the corner it had, which moves to where it is now.
        if (hud != 1.0f) {
            float half = 2048.0f - (float)(unsigned int)ccSys->screenW / 2.0f;
            float from16 = (half + corner_was) * 16.0f, to16 = (half + corner) * 16.0f;
            float y16 = (2048.0f - (float)(unsigned int)ccSys->screenH / 2.0f + (float)v->scissor.SCAY0) * 16.0f;
            s[1][0][0] *= hud;
            s[1][1][1] *= hud;
            s[1][3][0] = to16 + (s[1][3][0] - from16) * hud;
            s[1][3][1] = y16 + (s[1][3][1] - y16) * hud;
        }
    }
#endif
    sceVu0MulMatrix(v->layer_screen, s[1], s[0]);
    ccSys->spadAdrs = (upointer)s;
}

#ifdef PC_PORT
// Widescreen: undoes the 2D compression for an x position and width from layer_screen (1/16
// pixel), for what must keep covering the full screen (fades, flashes).
void PC_LayerFullWidth(ccView* v, int* x16, int* w16)
{
    float wide = PC_Widescreen2DScale();
    if (wide == 1.0f) {
        return;
    }
    float centre = 16.0f * 2048.0f; // the screen's centre, as in SetLayerScreen
    *x16 = (int)(centre + ((float)*x16 - centre) / wide);
    *w16 = (int)((float)*w16 / wide);
}
#endif

void ccView::SetAspect(float _ax, float _ay)
{
    ax = _ax;
    ay = _ay;
    SetLayerScreen(this);
}

void ccView::SetLayerCenter(float _fcx, float _fcy)
{
    fcx = _fcx;
    fcy = _fcy;
    SetLayerScreen(this);
}

void ccView::SetView(const ccCam& cam, sceVu0FMATRIX mat)
{
    struct S {
        sceVu0FMATRIX m0;
        sceVu0FMATRIX m1;
        sceVu0FMATRIX m2;
    };
    S* s;
    float proj;

    s = (S*)ccSpadAlloc(sizeof(S));
    if (mat) {
        sceVu0MulMatrix(s->m0, mat, (float(*)[4])cam.matrix);
    }
    else {
        sceVu0CopyMatrix(s->m0, (float(*)[4])cam.matrix);
    }

    sceVu0CopyMatrix(world_view, s->m0);
    sceVu0UnitMatrix(s->m1);
    sceVu0RotMatrixX(s->m1, s->m1, -3.1415927f);
    sceVu0InversMatrix(s->m2, s->m0);
    sceVu0MulMatrix(fview, s->m2, s->m1);
    fview[3][0] = 0.0f;
    fview[3][1] = 0.0f;
    fview[3][2] = 0.0f;
    fview[3][3] = 1.0f;
    sceVu0ApplyMatrix(viewVector, s->m2, lightVector);

    proj = 0.017453292f * cam.viewRange / 2.0f;
    proj = (unsigned int)ccSys->screenW / (2.0f * tanf(proj));
    screenZ = proj;
    ccSetViewScreenClipMatrix(s->m1, s->m2, clip_screen, proj, ax, ay * ccSys->screenAspect, scx, scy, zmin, zmax, bboxClipMin[3], bboxClipMax[3]);
    sceVu0CopyMatrix(view_screen, s->m1);
    sceVu0MulMatrix(world_clip, s->m2, s->m0);
    sceVu0MulMatrix(world_screen, s->m1, s->m0);
    ccSys->spadAdrs = (upointer)s;
}
