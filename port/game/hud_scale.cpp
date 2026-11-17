// The HUD scale option (--hud-scale S, IMOQ_HUD_SCALE): the field's map and the party's panels
// drawn smaller (S from 0.4 to 1), so they take less of the screen.
//
// The map is a panel of its own (worldman->mapLayer: a view with its own clip rectangle, in the
// top right corner): its frame and 2D transform shrink toward that corner (sysview.cpp: SetFrame,
// SetLayerScreen ask PC_HudViewScale). What the game draws over it from the full-screen layers
// (the towns' shop icons, in the font layer) and the party's panels (the menu layer, along the
// bottom) share those layers with everything else, so while they are drawn (PC_HudBegin,
// PC_HudEnd around them) every full-screen view's 2D transform shrinks toward their anchor: the
// map's corner, or the screen's bottom left. In widescreen, where the game's 2D is compressed into
// the middle, both go to the screen's own corners. Sprites take their screen position from it
// as they are made (sprite.cpp: MakePacket), so only what is drawn in between is scaled.
#include "portability.h"
#include "system/system.h"
#include "system/sysview.h"
#include "source/mother.h"
#include "source/world_man.h"
#include "system/syslayer.h"
#include "string.h"
#include "stdlib.h"

extern "C" void ps2_log(const char* fmt, ...);
extern "C" float PC_Widescreen2DScale(void); // port/ps2/display_opts.cpp

namespace {

float scale()
{
    static float s = -1.0f;
    if (s < 0.0f) {
        const char* e = getenv("IMOQ_HUD_SCALE");
        s = e && *e ? (float)atof(e) : 1.0f;
        s = s < 0.4f ? 0.4f : s > 1.0f ? 1.0f : s;
    }
    return s;
}

ccView* map_view()
{
    return worldman && worldman->mapLayer ? worldman->mapLayer->view : 0;
}

const int kViews = 64;
ccView* g_view[kViews];
float g_saved[kViews][4]; // layer_screen [0][0], [1][1], [3][0], [3][1]
int g_n;

} // namespace

// sysview.cpp (SetFrame, SetLayerScreen): the scale of a HUD panel view (the map), else 1.
float PC_HudViewScale(ccView* v)
{
    float s = scale();
    return s != 1.0f && v && v == map_view() ? s : 1.0f;
}

// Around HUD drawing in the full-screen layers: part 1 over the map (toward its top right
// corner), 2 the party's panels (toward the bottom centre).
void PC_HudBegin(int part)
{
    g_n = 0;
    float s = scale();
    if (s == 1.0f || !ccView::root) {
        return;
    }
    float sw = (float)(unsigned int)ccSys->screenW, sh = (float)(unsigned int)ccSys->screenH;
    // The anchor (pixels) as the game places it (compressed by widescreen), and where it goes:
    // the map's top right corner (the map, sysview.cpp, moved it to the screen's), or the
    // party's panels' bottom left (the screen's).
    float mid = sw / 2.0f, wide = PC_Widescreen2DScale();
    float fx, tx, ay;
    ccView* map = map_view();
    if (part == 1) {
        if (!map) {
            return;
        }
        tx = (float)(map->scissor.SCAX1 + 1);
        fx = mid + (tx - mid) * wide;
        ay = (float)map->scissor.SCAY0;
    }
    else {
        fx = mid - mid * wide;
        tx = 0.0f;
        ay = sh;
    }
    float half = 2048.0f - sw / 2.0f;
    float from16 = (half + fx) * 16.0f, to16 = (half + tx) * 16.0f, ay16 = (2048.0f - sh / 2.0f + ay) * 16.0f;
    static int logged[3];
    if (part >= 1 && part <= 2 && !logged[part]++) {
        ps2_log("[hud] scaling part %d by %.2f from %.0f to %.0f, %.0f", part, s, fx, tx, ay);
    }
    for (ccView* v = ccView::root; v && g_n < kViews; v = v->next) {
        if (v == map) {
            continue; // scaled already
        }
        g_view[g_n] = v;
        g_saved[g_n][0] = v->layer_screen[0][0];
        g_saved[g_n][1] = v->layer_screen[1][1];
        g_saved[g_n][2] = v->layer_screen[3][0];
        g_saved[g_n][3] = v->layer_screen[3][1];
        g_n++;
        v->layer_screen[0][0] *= s;
        v->layer_screen[1][1] *= s;
        v->layer_screen[3][0] = to16 + (v->layer_screen[3][0] - from16) * s;
        v->layer_screen[3][1] = ay16 + (v->layer_screen[3][1] - ay16) * s;
    }
}

void PC_HudEnd()
{
    for (int i = 0; i < g_n; i++) {
        ccView* v = g_view[i];
        v->layer_screen[0][0] = g_saved[i][0];
        v->layer_screen[1][1] = g_saved[i][1];
        v->layer_screen[3][0] = g_saved[i][2];
        v->layer_screen[3][1] = g_saved[i][3];
    }
    g_n = 0;
}
