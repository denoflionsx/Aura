// HUD layout, widescreen edge-anchoring (even at 100% scale), and live drag-and-drop
// repositioning/resizing for Minimap & Party Panels.
#include "pc_hud.h"
#include "source/menu.h"
#include "../ps2/ui_state.h"
#include "portability.h"
#include "system/system.h"
#include "system/sysview.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/world_man.h"
#include "system/syslayer.h"
#include "pc_vk_render.h"

extern int PC_BookUp; // book.cpp
extern "C" float PC_Widescreen2DScale(void);
extern "C" void imoq_hud_widget_layout(int part, float* out_dx, float* out_dy, float* out_scale, int* out_anchor_edges);
extern "C" void imoq_hud_publish_map(int active, float x, float y, float w, float h);
extern "C" void imoq_hud_publish_party(int count);

namespace {

ccView* map_view()
{
    return worldman && worldman->mapLayer ? worldman->mapLayer->view : 0;
}

int active_party_count()
{
    int n = 1;
    for (int i = 0; i < 3; i++) {
        if (ccPartyManager.memberChar[i]) {
            n = i + 1;
        }
    }
    return n;
}

void sync_map_view()
{
    ccView* m = map_view();
    if (m) {
        imoq_hud_publish_map(1, m->x, m->y, m->w, m->h);
    }
    else {
        imoq_hud_publish_map(0, 340.0f, 36.0f, 160.0f, 160.0f);
    }
    // Each frame, not only when a setting changes: a town sizes its map layer before it becomes
    // worldman->mapLayer, so that SetFrame can't know it is the map and leaves the layout out.
    if (m) {
        m->SetFrame(m->x, m->y, m->w, m->h, m->cx, m->cy, m->ax, m->ay);
    }
}

const int kViews = 64;
ccView* g_view[kViews];
float g_saved[kViews][4];
int g_n;

} // namespace

// sysview.cpp (SetFrame, SetLayerScreen): returns 1 if `v` is the minimap HUD view.
int PC_HudViewLayout(ccView* v, float* out_dx, float* out_dy, float* out_scale, int* out_anchor)
{
    if (!v || v != map_view()) {
        return 0;
    }
    imoq_hud_publish_map(1, v->x, v->y, v->w, v->h);
    imoq_hud_widget_layout(1, out_dx, out_dy, out_scale, out_anchor);
    return 1;
}

// Around HUD drawing in the full-screen layers: part 1 = icons over the minimap, part 2 = party panels.
int pc_hud_dropping; // sprite.cpp: sprites made now aren't drawn (a part a UI mod hides)

// syslayer.cpp: a layer not to draw this frame (the map's, while a UI mod hides it).
// ... and the menu layer, while a UI mod draws the open menu itself (menu.replace).
int PC_HudDrops(ccLayer* l)
{
    return !(worldman && l == worldman->mapLayer && PC_VkMapWanted()); // (drawn off the screen: PC_LayerHidden)
}

int PC_LayerMapTagged(ccLayer* layer)
{
    return worldman && layer == worldman->mapLayer && PC_VkMapWanted();
}

// It also tells the Vulkan renderer where the map layer draws, for UI mods' map picture: while a
// mod draws the picture the layer is drawn even when hidden (the renderer then keeps it off the
// screen and draws it into the picture alone).
int PC_LayerHidden(ccLayer* layer)
{
    if (layer == ccLayer::root) {
        PC_VkSetMapLayer(0, 0); // (each frame's layers, in order: the map's sets it again)
    }
    if (ccMenu && layer == ccMenu->GetMenuLayer()) {
        // The host reports the destination while the previous page is still fading out.
        static int replaced = -1;
        if ((imoq_menu_hidden(ccMenu->menu) && PC_BookUp != 2) || ccMenu->closingRequested) { // (a book's pages are on this layer)
            replaced = ccMenu->menu;
            return 1;
        }
        if (replaced >= 0 && ccMenu->menu == replaced && (ccMenu->menuStatus == 3 || ccMenu->CheckMenuType() == kMenuIdle)) {
            return 1;
        }
        replaced = -1;
    }
    if (!worldman || layer != worldman->mapLayer) {
        return 0;
    }
    int hidden = imoq_hud_hidden(PC_HUD_MINIMAP);
    if (PC_VkMapWanted() && layer->view) {
        PC_VkSetMapLayer(*(unsigned long long*)&layer->view->scissor, hidden);
        return 0;
    }
    return hidden;
}

void PC_HudBegin(int part)
{
    pc_hud_dropping = part == 1 && imoq_hud_hidden(PC_HUD_MINIMAP); // (the icons over the map)
    g_n = 0;
    sync_map_view();
    if (!ccView::root) {
        return;
    }
    int pcount = 1;
    if (part == 2) {
        pcount = active_party_count();
        imoq_hud_publish_party(pcount);
    }
    float dx = 0.0f, dy = 0.0f, s = 1.0f;
    int anchor = 1;
    imoq_hud_widget_layout(part, &dx, &dy, &s, &anchor);
    float wide = PC_Widescreen2DScale();

    // Only skip if 100% scale, no drag offset, and not anchoring to widescreen edges.
    if (s == 1.0f && dx == 0.0f && dy == 0.0f && (!anchor || wide == 1.0f)) {
        return;
    }

    float sw = (float)(unsigned int)ccSys->screenW;
    float sh = (float)(unsigned int)ccSys->screenH;
    float mid = sw / 2.0f;
    float fx, tx, fy, ay;
    ccView* map = map_view();

    if (part == 1) {
        if (!map) {
            return;
        }
        float orig_right = (map->x + map->w) * sw / 512.0f;
        float orig_y = map->y * sh / 384.0f;
        fx = (wide != 1.0f) ? (mid + (orig_right - mid) * wide) : orig_right;
        tx = (float)(map->scissor.SCAX1 + 1);
        fy = orig_y;
        ay = (float)map->scissor.SCAY0;
    }
    else {
        float panel_w_norm = (float)pcount * 170.0f / 512.0f;
        if (panel_w_norm > 1.0f) {
            panel_w_norm = 1.0f;
        }
        float cur_w = panel_w_norm * wide * s;
        float cur_h = (96.0f / 448.0f) * s;
        float base_x0 = (anchor && wide != 1.0f) ? 0.0f : (0.5f - 0.5f * wide);
        float base_y0 = 1.0f - cur_h;
        float x0 = base_x0 + dx;
        float y0 = base_y0 + dy;
        float max_x0 = (1.0f > cur_w) ? (1.0f - cur_w) : 0.0f;
        float max_y0 = (1.0f > cur_h) ? (1.0f - cur_h) : 0.0f;
        if (x0 < 0.0f) x0 = 0.0f;
        if (x0 > max_x0) x0 = max_x0;
        if (y0 < 0.0f) y0 = 0.0f;
        if (y0 > max_y0) y0 = max_y0;

        fx = (wide != 1.0f) ? (mid - mid * wide) : 0.0f;
        tx = x0 * sw;
        fy = sh;
        ay = (y0 + cur_h) * sh;
    }

    float half_x = 2048.0f - sw / 2.0f;
    float half_y = 2048.0f - sh / 2.0f;
    float from16 = (half_x + fx) * 16.0f;
    float to16 = (half_x + tx) * 16.0f;
    float from_y16 = (half_y + fy) * 16.0f;
    float to_y16 = (half_y + ay) * 16.0f;

    for (ccView* v = ccView::root; v && g_n < kViews; v = v->next) {
        if (v == map) {
            continue;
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
        v->layer_screen[3][1] = to_y16 + (v->layer_screen[3][1] - from_y16) * s;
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
