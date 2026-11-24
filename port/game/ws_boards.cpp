// Widescreen: full-screen boards in scenes (the opening's haze, ...).
//
// Some scenes put a flat textured model in front of the camera, animated to follow it and
// sized to fill a 4:3 view, as a filter over the picture. Widescreen widens the 3D view
// (syshelper.cpp), so such a board covers only the middle. libcc3d.cpp's ccObj::Draw asks here
// before drawing each model: one that is flat, wholly in front of the camera, centred, as tall
// as the screen and as wide as the old 4:3 view is drawn widened by the same factor, in the
// camera's horizontal axis.
#include "portability.h"
#include "system/libcc3d.h"
#include "system/sysview.h"
#include "system/system.h"
#include "libvu0.h"

extern "C" float PC_WidescreenScale(void); // port/ps2/display_opts.cpp: 3/4 for 16:9, else 1
extern "C" void ps2_log(const char* fmt, ...);

namespace {

// Screen x and y (pixels) and view-space depth of a model-space point, or false if behind.
bool project(ccView* v, float (*lw)[4], const float* p, float* sx, float* sy, float* depth)
{
    sceVu0FVECTOR in, w, s, vw;
    in[0] = p[0];
    in[1] = p[1];
    in[2] = p[2];
    in[3] = 1.0f;
    sceVu0ApplyMatrix(w, lw, in);
    sceVu0ApplyMatrix(s, v->world_screen, w);
    sceVu0ApplyMatrix(vw, v->world_view, w);
    if (s[3] <= 0.0f) {
        return false;
    }
    float half_w = (float)ccSys->screenW / 2.0f, half_h = (float)ccSys->screenH / 2.0f;
    // world_screen gives GS pixels around 2048 (sceVu0RotTransPers then converts to 12.4).
    *sx = s[0] / s[3] - (2048.0f - half_w);
    *sy = s[1] / s[3] - (2048.0f - half_h);
    *depth = vw[2];
    return true;
}

float absf(float f)
{
    return f < 0.0f ? -f : f;
}

} // namespace

void PC_WidescreenBoard(ccObj* obj, ccDrawModelParam* param)
{
    float wide = PC_WidescreenScale();
    if (wide == 1.0f || !obj->model || !obj->model->bbox || !param->view) {
        return;
    }
    ccBbox* b = obj->model->bbox;
    float lo[3] = { b->vertex[0][0], b->vertex[0][1], b->vertex[0][2] };
    float hi[3] = { b->vertex[1][0], b->vertex[1][1], b->vertex[1][2] };
    float minx = 1e30f, maxx = -1e30f, miny = 1e30f, maxy = -1e30f, mind = 1e30f, maxd = -1e30f;
    for (int i = 0; i < 8; i++) {
        float p[3] = { (i & 1) ? hi[0] : lo[0], (i & 2) ? hi[1] : lo[1], (i & 4) ? hi[2] : lo[2] };
        float sx, sy, d;
        if (!project(param->view, *param->local_world, p, &sx, &sy, &d)) {
            return;
        }
        minx = sx < minx ? sx : minx;
        maxx = sx > maxx ? sx : maxx;
        miny = sy < miny ? sy : miny;
        maxy = sy > maxy ? sy : maxy;
        mind = d < mind ? d : mind;
        maxd = d > maxd ? d : maxd;
    }
    float sw = (float)ccSys->screenW, sh = (float)ccSys->screenH;
    float width = maxx - minx;
    bool flat = absf(maxd - mind) < 0.1f * absf(0.5f * (maxd + mind));
    bool centred = absf(0.5f * (minx + maxx) - 0.5f * sw) < 0.04f * sw;
    // Dynamic aspect-ratio check: a 4:3 board covers `wide * sw` horizontally at any aspect (16:9, 21:9, 32:9).
    bool board_wide = width > (0.88f * wide) * sw && width < (1.18f * wide) * sw;
    bool tall = miny <= 0.02f * sh && maxy >= 0.98f * sh;
    if (!(flat && centred && board_wide && tall)) {
        // Near misses (centred and covering most of the screen), to tune the rule.
        static int logged;
        if (centred && width > 0.5f * sw && maxy - miny > 0.8f * sh && logged < 12) {
            logged++;
            ps2_log("[ws] not widened: %s x %.0f-%.0f y %.0f-%.0f depth %.0f-%.0f (flat %d wide %d tall %d)",
                obj->index ? obj->index->name : "?", minx, maxx, miny, maxy, mind, maxd, flat, board_wide, tall);
        }
        return;
    }
    // Log each board once (a scene's layers alternate every frame).
    static ccObj* seen[16];
    static int seen_count;
    bool known = false;
    for (int i = 0; i < seen_count; i++) {
        known = known || seen[i] == obj;
    }
    if (!known) {
        seen[seen_count] = obj;
        seen_count = (seen_count + 1) % 16;
        ps2_log("[ws] widening full-screen board %s (x %.0f-%.0f, y %.0f-%.0f)", obj->index ? obj->index->name : "?", minx,
            maxx, miny, maxy);
    }
    // local_world' = view^-1 * S * view * local_world, S scaling the view's x by 1/wide.
    float(*m)[4][4] = (float(*)[4][4])ccSpadAlloc(sizeof(sceVu0FMATRIX) * 3);
    sceVu0FMATRIX& vinv = m[0];
    sceVu0FMATRIX& t = m[1];
    sceVu0FMATRIX& out = m[2];
    sceVu0InversMatrix(vinv, param->view->world_view);
    sceVu0MulMatrix(t, param->view->world_view, *param->local_world);
    for (int c = 0; c < 4; c++) {
        t[c][0] /= wide; // column-major: the x row of every column
    }
    sceVu0MulMatrix(out, vinv, t);
    param->local_world = &out;
}

// mother.cpp (ccLoadOverlay), after the display mode follows the loaded module (widescreen is
// off for the 4:3 title and desktop): a view works out its 2D screen transform and clip
// rectangle when its frame is set (sysview.cpp: SetFrame, SetLayerScreen), so layers made
// before the switch, such as the font layer from boot (where the town maps' icons are drawn),
// would keep the old mode. Every view (sysview's list of them) is set again with its own frame.
void PC_RefreshLayerScreens()
{
    for (ccView* v = ccView::root; v; v = v->next) {
        v->SetFrame(v->x, v->y, v->w, v->h, v->cx, v->cy, v->ax, v->ay);
    }
}
