#include "libvu0.h"
#include "math.h"
#include "system/libcc3d.h"
#include "system/sysview.h"
#include "system/system.h"

namespace {

struct alignas(16) ViewMatrixScratch {
    sceVu0FMATRIX m0;
    sceVu0FMATRIX m1;
    sceVu0FMATRIX m2;
};

} // namespace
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
    GetScreenClip(vec);
    sceVu0FTOI4Vector(pos, vec);
}

// ivec = (int)(layer_screen * fvec) using VU0 macro instructions.
void ccView::ApplyLayerScreenMatrix(int* ivec, float* fvec)
{
#ifdef PC_PORT
    for (int i = 0; i < 4; i++) {
        ivec[i] = (int)(layer_screen[0][i] * fvec[0] + layer_screen[1][i] * fvec[1] + layer_screen[2][i] * fvec[2] + layer_screen[3][i] * fvec[3]);
    }
#else
    __asm__ volatile("lqc2 $vf8, 0(%[src])\n"
                     "lqc2 $vf4, 0x0(%[mat])\n"
                     "lqc2 $vf5, 0x10(%[mat])\n"
                     "lqc2 $vf6, 0x20(%[mat])\n"
                     "lqc2 $vf7, 0x30(%[mat])\n"
                     "vmulax.xyzw $ACC, $vf4, $vf8x\n"
                     "vmadday.xyzw $ACC, $vf5, $vf8y\n"
                     "vmaddaz.xyzw $ACC, $vf6, $vf8z\n"
                     "vmaddw.xyzw $vf9, $vf7, $vf8w\n"
                     "vftoi0.xyzw $vf9, $vf9\n"
                     "sqc2 $vf9, 0(%[dst])\n"
                     :
                     : [dst] "r"(ivec), [src] "r"(fvec), [mat] "r"(layer_screen)
                     : "memory");
#endif
}

#ifdef PC_PORT
extern "C" float PC_Widescreen2DScale(void); // the port's widescreen option for 2D
int PC_HudViewLayout(ccView* v, float* out_dx, float* out_dy, float* out_scale, int* out_anchor); // port/game/hud_scale.cpp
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

    x *= (float)ccSys->screenW / SCREEN_W;
    w *= (float)ccSys->screenW / SCREEN_W;
    cx *= (float)ccSys->screenW / SCREEN_W;
    y *= (float)ccSys->screenH / SCREEN_H;
    h *= (float)ccSys->screenH / SCREEN_H;
#ifdef PC_PORT
    {
        float sw = (float)ccSys->screenW;
        float sh = (float)ccSys->screenH;
        float wide = PC_Widescreen2DScale();
        // Exempt sysLayer.view (3D scene, e.g. Game Over StretchTV_X) from 2D panel scissor compression.
        if (wide != 1.0f && w < sw - 1.0f && this != sysLayer.view) {
            float mid = sw / 2.0f;
            x = mid + (x - mid) * wide;
            w *= wide;
        }
        float hud_dx = 0.0f, hud_dy = 0.0f, hud_s = 1.0f;
        int hud_anchor = 0;
        if (PC_HudViewLayout(this, &hud_dx, &hud_dy, &hud_s, &hud_anchor)) {
            float right = (hud_anchor && wide != 1.0f) ? (sw / 2.0f + (x + w - sw / 2.0f) / wide) : (x + w);
            w *= hud_s;
            h *= hud_s;
            x = right - w + hud_dx * sw;
            y += hud_dy * sh;
            if (x < 0.0f) {
                x = 0.0f;
            }
            if (y < 0.0f) {
                y = 0.0f;
            }
            if (x + w > sw) {
                x = sw - w;
            }
            if (y + h > sh) {
                y = sh - h;
            }
        }
    }
#endif
    cy *= (float)ccSys->screenH / SCREEN_H;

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
    float (*s)[4][4];

    s = (float (*)[4][4])ccSys->spadAdrs;
    ccSys->spadAdrs += 0x80;
    sceVu0UnitMatrix(s[0]);
    if (v->frot != 0.0f) {
        sceVu0RotMatrixZ(s[0], s[0], v->frot);
    }

    sceVu0UnitMatrix(s[1]);
    s[1][0][0] = (float)(ccSys->screenW << 4) * v->ax / SCREEN_W;
    s[1][1][1] = (float)(ccSys->screenH << 4) * v->ay / SCREEN_H;
    s[1][3][0] = (float)(((0x1000 - ccSys->screenW + v->scissor.SCAX0 * 2) << 4) + 1) / 2.0f + 16.0f * v->fcx * (unsigned int)ccSys->screenW / SCREEN_W;
    s[1][3][1] = (float)(((0x1000 - ccSys->screenH + v->scissor.SCAY0 * 2) << 4) + 1) / 2.0f + 16.0f * v->fcy * (unsigned int)ccSys->screenH / SCREEN_H;
#ifdef PC_PORT
    {
        float hud_dx = 0.0f, hud_dy = 0.0f, hud = 1.0f;
        int hud_anchor = 0;
        int is_hud = PC_HudViewLayout(v, &hud_dx, &hud_dy, &hud, &hud_anchor);
        float wide = PC_Widescreen2DScale();
        float sw = (float)(unsigned int)ccSys->screenW;
        float sh = (float)(unsigned int)ccSys->screenH;
        if (is_hud) {
            // Map local (0..w, 0..h) directly onto the final clamped scissor rect [SCAX0..SCAX1+1, SCAY0..SCAY1+1].
            s[1][0][0] *= wide * hud;
            s[1][1][1] *= hud;
            s[1][3][0] = ((4096.0f - sw + (float)v->scissor.SCAX0 * 2.0f) * 16.0f + 1.0f) / 2.0f + 16.0f * v->fcx * sw * wide * hud / 512.0f;
            s[1][3][1] = ((4096.0f - sh + (float)v->scissor.SCAY0 * 2.0f) * 16.0f + 1.0f) / 2.0f + 16.0f * v->fcy * sh * hud / 384.0f;
        }
        else if (wide != 1.0f) {
            float left = (float)v->scissor.SCAX0;
            float centre = 16.0f * 2048.0f;
            if ((float)(v->scissor.SCAX1 - v->scissor.SCAX0 + 1) < sw - 1.0f && v != sysLayer.view) {
                float mid = sw / 2.0f;
                float x0 = mid + (left - mid) / wide;
                s[1][3][0] = ((0x1000 - sw + x0 * 2.0f) * 16.0f + 1.0f) / 2.0f + 16.0f * v->fcx * sw / 512.0f;
            }
            s[1][0][0] *= wide;
            s[1][3][0] = centre + (s[1][3][0] - centre) * wide;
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
    ViewMatrixScratch* s;
    float proj;
    s = (ViewMatrixScratch*)ccSpadAlloc(sizeof(ViewMatrixScratch));

    if (mat) {
        sceVu0MulMatrix(s->m0, mat, (float (*)[4])cam.matrix);
    }
    else {
        sceVu0CopyMatrix(s->m0, (float (*)[4])cam.matrix);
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
