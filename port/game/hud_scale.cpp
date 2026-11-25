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
//
// The scale can change while the game runs (the overlay's ` menu: imoq_set_hud_scale): the new
// one is taken up at the next HUD drawing, and the map's view is framed again with it.
#include "pc_hud.h"
#include "portability.h"
#include "system/system.h"
#include "system/sysview.h"
#include "source/mother.h"
#include "source/world_man.h"
#include "system/syslayer.h"
#include "string.h"
#include "stdlib.h"

extern "C" float PC_Widescreen2DScale(void); // port/ps2/display_opts.cpp
extern "C" float imoq_hud_scale(void);        // ... the option, as the overlay may have changed it

namespace {

float g_scale = -1.0f; // the scale drawn with (views framed with it)

float scale()
{
    if (g_scale < 0.0f) {
        g_scale = imoq_hud_scale();
    }
    return g_scale;
}

ccView* map_view()
{
    return worldman && worldman->mapLayer ? worldman->mapLayer->view : 0;
}

// A new scale from the overlay: drawn with from now on; the map's view framed again with it
// (sysview.cpp: SetFrame scales its clip rectangle, from the frame it keeps unscaled).
void take_new_scale()
{
    float want = imoq_hud_scale();
    if (g_scale >= 0.0f && want == g_scale) {
        return;
    }
    g_scale = want;
    if (ccView* m = map_view()) {
        m->SetFrame(m->x, m->y, m->w, m->h, m->cx, m->cy, m->ax, m->ay);
    }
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
int pc_hud_dropping; // sprite.cpp: sprites made now aren't drawn (a part a UI mod hides)

// syslayer.cpp: a layer not to draw this frame (the map's, while a UI mod hides it).
int PC_LayerHidden(ccLayer* layer)
{
    return imoq_hud_hidden(PC_HUD_MINIMAP) && worldman && layer == worldman->mapLayer;
}

void PC_HudBegin(int part)
{
    pc_hud_dropping = part == 1 && imoq_hud_hidden(PC_HUD_MINIMAP); // (the icons over the map)
    g_n = 0;
    take_new_scale();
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
    pc_hud_dropping = 0;
    for (int i = 0; i < g_n; i++) {
        ccView* v = g_view[i];
        v->layer_screen[0][0] = g_saved[i][0];
        v->layer_screen[1][1] = g_saved[i][1];
        v->layer_screen[3][0] = g_saved[i][2];
        v->layer_screen[3][1] = g_saved[i][3];
    }
    g_n = 0;
}
