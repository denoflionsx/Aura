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
#include "string.h"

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
// Also the parts away from the head (their draw switch, dispSW): only the head is in the picture.
struct Switches {
    unsigned char fog[64], shadow[64], disp[64];
    int n;
};

bool under(ccCoord* c, ccCoord* bone)
{
    for (; c; c = c->parent) {
        if (c == bone) {
            return true;
        }
    }
    return false;
}

// Whether part o shows any of the head: it hangs under the head bone, or its mesh is skinned to a
// bone there (a body's skin reaches the neck and face from the bones it bends with).
bool shows_head(ccObj* o, ccCoord* head_bone)
{
    if (!head_bone || under(o, head_bone)) {
        return true;
    }
    if (o->model && o->model->objTbl) {
        for (unsigned int k = 0; k < o->model->objNum; k++) {
            if (under(o->model->objTbl[k], head_bone)) {
                return true;
            }
        }
    }
    return false;
}

void switches_off(ccAnm* anm, ccCoord* head_bone, Switches* sw)
{
    sw->n = 0;
    if (!anm->anmChunk || !anm->anmIndex) {
        return;
    }
    for (usize index = 0; index < anm->anmChunk->indexNum && sw->n < 64; ++index) {
        if (anm->anmIndex[index].ccstag == 0x100) {
            ccObj* o = (ccObj*)anm->anmIndex[index].subst;
            sw->fog[sw->n] = o->fogSW;
            sw->shadow[sw->n] = o->shadowSW;
            sw->disp[sw->n] = o->dispSW;
            o->fogSW = 0;
            o->shadowSW = 0;
            if (!shows_head(o, head_bone)) {
                o->dispSW = 0;
            }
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
    for (usize index = 0; index < anm->anmChunk->indexNum && k < sw->n; ++index) {
        if (anm->anmIndex[index].ccstag == 0x100) {
            ccObj* o = (ccObj*)anm->anmIndex[index].subst;
            o->fogSW = sw->fog[k];
            o->shadowSW = sw->shadow[k];
            o->dispSW = sw->disp[k];
            k++;
        }
    }
}

// Where part c stands in the world now, worked out along its parents. Its lwMatrix is only brought
// up to date when something asks while a parent is marked moved (ccCoord::_SetLWMatrix), so a part
// no motion names (a body's own extra bones under another body's motion: issue #16) can hold a
// place from poses ago; read as it is, the top part jumped and the head with it. The same for the
// root, whose facing the camera follows.
void world_matrix(ccCoord* c, sceVu0FMATRIX acc)
{
    ccCoord* chain[64];
    int n = 0;
    for (; c && n < 64; c = c->parent) {
        chain[n++] = c;
    }
    sceVu0CopyMatrix(acc, chain[n - 1]->matrix);
    for (int k = n - 2; k >= 0; k--) {
        sceVu0MulMatrix(acc, acc, chain[k]->matrix);
    }
}

void world_pos(ccCoord* c, float out[4])
{
    sceVu0FMATRIX acc;
    world_matrix(c, acc);
    out[0] = acc[3][0];
    out[1] = acc[3][1];
    out[2] = acc[3][2];
    out[3] = 1.0f;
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
    // The body's height and its top bone (the head), from its bones as they stand now. The top is
    // looked for among the head bone's own parts (hair, a hat) when the body has one ("OBJ_t0 head":
    // every body does): another part can rise above the head (one that moves while SP refills),
    // and the picture jumped to it. Aimed at the head bone across, at that top's height up.
    int n = clump->objNum;
    ccCoord* head_bone = 0;
    for (int k = 0; k < n; k++) {
        ccCoord* o = clump->objTbl[k];
        if (o && o->ccstag == 0x100 && ((ccObj*)o)->index && strcmp(((ccObj*)o)->index->name, "OBJ_t0 head") == 0) {
            head_bone = o;
            break;
        }
    }
    float lo = 1e30f, hi = -1e30f;
    float head[4] = {};
    int top = -1;
    for (int k = 0; k < n; k++) {
        ccCoord* o = clump->objTbl[k];
        if (!o) {
            continue;
        }
        float p[4];
        world_pos(o, p);
        if (p[2] < lo) {
            lo = p[2];
        }
        bool in_head = !head_bone;
        for (ccCoord* a = o; a && !in_head; a = a->parent) {
            in_head = a == head_bone;
        }
        if (in_head && p[2] > hi) {
            hi = p[2];
            top = k;
            memcpy(head, p, sizeof(head));
        }
    }
    float height = hi - lo;
    if (top < 0 || height <= 1.0f) {
        return false;
    }
    if (head_bone) {
        float hb[4];
        world_pos(head_bone, hb);
        head[0] = hb[0];
        head[1] = hb[1];
    }
    // In front of it: the model's -Y in the world, level.
    // (worked out as the parts are: the root has no model, so its lwMatrix can lag a turn)
    sceVu0FMATRIX root;
    world_matrix(anm, root);
    float fx = -root[1][0], fy = -root[1][1];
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
    switches_off(anm, head_bone, &sw);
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
    if (!PC_VkHeadsWanted()) {
        return;
    }
    g_frame++; // (frames the heads are drawn in: when no mod wants them, the slots stay as last drawn)
    init();
    for (int i = 0; i < kSlots; i++) {
        PC_VkSetHeadView(i, g_layer[i]->view);
    }
    // One slot a frame, in turn among those with a member (each refreshed 10 times a second or
    // more; the renderer keeps the others' last picture); a member new to its slot goes first.
    static int next;
    int pick = -1;
    for (int i = 0; i < kSlots && pick < 0; i++) {
        ccChar* c = ccPartyManager.memberChar[i];
        pick = c && c != g_drawn[i] ? i : -1;
    }
    for (int k = 0; k < kSlots && pick < 0; k++) {
        int i = (next + k) % kSlots;
        pick = ccPartyManager.memberChar[i] ? i : -1;
    }
    if (pick < 0) {
        return;
    }
    next = pick + 1;
    ccChar* c = ccPartyManager.memberChar[pick];
    if (draw_head(pick, c, kFrameW * pick, kFrameW)) {
        g_drawn[pick] = c;
        g_drawn_at[pick] = g_frame;
    }
    else if (g_drawn[pick] != c) {
        g_drawn[pick] = c; // (no model to draw: not first in line again)
        g_drawn_at[pick] = -1000;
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
