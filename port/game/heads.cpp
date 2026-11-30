// UI mods' portraits (character.portrait): the party's heads, drawn from their models as they are in
// the world (their own colours: an online player's too), each in a slot of its own, for the Vulkan
// renderer to draw into a picture of its own instead of the screen (port/vk/vk_renderer.cpp, the
// heads pass) while a mod draws portraits (PC_VkHeadsWanted). The game's own face panels keep the
// game's portraits.
//
// Each slot is a 3D layer with its own view (a camera of its own: the renderer tells the slots by their
// views, PC_VkSetHeadView) and frame, side by side along the top of the screen, square on the
// display, so the renderer's square slots show the head as it looks in the game. The layers are
// tagged (syslayer.cpp AddAll: PC_LayerHeadTagged) so their draws go to the picture. A head: the top of the body's bones (Z is up), seen from in front
// (the model faces its local -Y), lit softly, its fog and shadow off while it's drawn.
#include "portability.h"
#include "system/syslayer.h"
#include "source/common.h"
#include "source/party.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/libcc3d.h"
#include "system/sysview.h"
#include "pc_vk_render.h"
#include "math.h"

namespace {

const int kSlots = 3;           // the party: Kite and his two members (the renderer has room for 4)
const float kFrameH = 96.0f;    // a slot's height in a view's 512x384 frame space (112 of the screen's 448)
// ... and its width: square on the display. A view's frame space is the 4:3 picture's (512 x 384 at
// 4:3; widescreen squeezes it into the middle, the 3D with it), so 96 x 96 is square whatever the
// aspect; the renderer fills each slot's square with its frame as the screen has it (its scissor).
const float kFrameW = 96.0f;

ccLayer* g_layer[kSlots];
ccDrawEnv* g_env;
ccCam* g_cam[kSlots];
ccChar* g_drawn[kSlots];        // whose head each slot shows, and since when (PC_HeadSlot)
int g_drawn_at[kSlots];
int g_frame;

void init()
{
    if (g_env) {
        return;
    }
    g_env = new ccDrawEnv;
    float n1[4] = { 0.3f, 0.7f, -0.6f, 0.0f }, n2[4] = { -0.6f, 0.3f, 0.4f, 0.0f }, n3[4] = { 0.0f, -1.0f, 0.0f, 0.0f };
    float c1[4] = { 0.72f, 0.72f, 0.70f, 0.0f }, c2[4] = { 0.28f, 0.29f, 0.33f, 0.0f }, c3[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    float amb[4] = { 0.46f, 0.46f, 0.48f, 0.0f };
    g_env->SetLightNormal(n1, n2, n3);
    g_env->SetLightColor(c1, c2, c3, amb);
    for (int i = 0; i < kSlots; i++) {
        g_layer[i] = new ccLayer(131, 0);
        g_cam[i] = new ccCam;
        g_cam[i]->viewRange = 30.0f;
        g_drawn[i] = 0;
    }
}

// The objects' fog and shadow switches (ccAnm::SetFogSw/SetShadowSw set them all): kept, off, put back.
struct Switches {
    unsigned char fog[64], shadow[64];
    int n;
};

void switches_off(ccAnm* anm, Switches* sw)
{
    sw->n = 0;
    if (!anm->anmChunk || !anm->anmIndex) {
        return;
    }
    for (int i = 0; i < anm->anmChunk->indexNum && sw->n < 64; i++) {
        if (anm->anmIndex[i].ccstag == 0x100) {
            ccObj* o = (ccObj*)anm->anmIndex[i].subst;
            sw->fog[sw->n] = o->fogSW;
            sw->shadow[sw->n] = o->shadowSW;
            o->fogSW = 0;
            o->shadowSW = 0;
            sw->n++;
        }
    }
}

void switches_back(ccAnm* anm, const Switches* sw)
{
    int k = 0;
    if (!anm->anmChunk || !anm->anmIndex) {
        return;
    }
    for (int i = 0; i < anm->anmChunk->indexNum && k < sw->n; i++) {
        if (anm->anmIndex[i].ccstag == 0x100) {
            ccObj* o = (ccObj*)anm->anmIndex[i].subst;
            o->fogSW = sw->fog[k];
            o->shadowSW = sw->shadow[k];
            k++;
        }
    }
}

// Character c's head into slot i (frame at x, w wide in the view's frame space); false when it has
// no model to draw.
bool draw_head(int i, ccChar* c, float x, float w)
{
    ccAnm* anm = c->anm;
    ccClump* clump = c->clump;
    if (!anm || !clump || !clump->objTbl || clump->objNum <= 0 || !anm->anmChunk) {
        return false;
    }
    // The body's height and its top bone (the head), from its bones as they stand now.
    float lo = 1e30f, hi = -1e30f;
    int top = -1;
    for (int k = 0; k < clump->objNum; k++) {
        if (!clump->objTbl[k]) {
            continue;
        }
        float z = clump->objTbl[k]->lwMatrix[3][2];
        if (z < lo) {
            lo = z;
        }
        if (z > hi) {
            hi = z;
            top = k;
        }
    }
    float height = hi - lo;
    if (top < 0 || height <= 1.0f) {
        return false;
    }
    float* head = clump->objTbl[top]->lwMatrix[3];
    // In front of it: the model's -Y in the world, level.
    float fx = -anm->lwMatrix[1][0], fy = -anm->lwMatrix[1][1];
    float fl = sqrtf(fx * fx + fy * fy);
    if (fl < 1e-4f) {
        fx = 0.0f;
        fy = -1.0f;
        fl = 1.0f;
    }
    fx /= fl;
    fy /= fl;
    // What it looks at: the face, below the top bone (a hat's or the hair's tip); the span shown: the
    // head and a little of the shoulders. The camera's 30 degrees span the screen's width (as the
    // character setup's preview: ccView::SetView), so at distance d a span s is s * proj / d pixels.
    float at[4] = { head[0], head[1], head[2] - height * 0.10f, 1.0f };
    float span = height * 0.25f;
    float proj = (float)ccSys->screenW / (2.0f * 0.2679f);
    float frame_px = kFrameH * (float)ccSys->screenH / 384.0f;
    float d = span * proj / frame_px;
    float pos[4] = { at[0] + fx * d, at[1] + fy * d, at[2] + height * 0.02f, 1.0f };

    ccLayer* layer = ccLayer::active;
    ccDrawEnv* env = ccDrawEnv::active;
    g_layer[i]->view->SetFrame(x, 0.0f, w, kFrameH);
    g_cam[i]->SetMatrix_PosTarget(pos, at);
    ccLayer::active = g_layer[i];
    g_layer[i]->view->SetView(*g_cam[i], 0);
    ccDrawEnv::active = g_env;
    Switches sw;
    switches_off(anm, &sw);
    anm->Draw();
    switches_back(anm, &sw);
    ccLayer::active = layer;
    ccDrawEnv::active = env;
    return true;
}

} // namespace

// syslayer.cpp AddAll: the heads' layers are tagged for the renderer.
int PC_LayerHeadTagged(ccLayer* layer)
{
    for (int i = 0; i < kSlots; i++) {
        if (layer && layer == g_layer[i]) {
            return 1;
        }
    }
    return 0;
}

// Each game frame (debug_tools.cpp PC_GameCtrlFrame): the party's heads, while a mod draws portraits.
void PC_HeadsFrame()
{
    g_frame++;
    if (!PC_VkHeadsWanted()) {
        return;
    }
    init();
    for (int i = 0; i < kSlots; i++) {
        PC_VkSetHeadView(i, g_layer[i]->view);
    }
    for (int i = 0; i < kSlots; i++) {
        ccChar* c = ccPartyManager.memberChar[i];
        if (c && draw_head(i, c, kFrameW * i, kFrameW)) {
            g_drawn[i] = c;
            g_drawn_at[i] = g_frame;
        }
    }
}

// port/game/ui_state.cpp: the heads picture's slot party member c's head is in (drawn in the last
// few frames), else -1.
int PC_HeadSlot(ccChar* c)
{
    for (int i = 0; i < kSlots; i++) {
        if (c && g_drawn[i] == c && g_frame - g_drawn_at[i] < 30) {
            return i;
        }
    }
    return -1;
}
