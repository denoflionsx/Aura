// UI mods' portraits (character.portrait): the party's heads, drawn from their models as they are in
// the world (their own colours: an online player's too), each in a slot of its own, for the Vulkan
// renderer to draw into a picture of its own instead of the screen (port/vk/vk_renderer.cpp, the
// heads pass) while a mod draws portraits (PC_VkHeadsWanted). The game's own face panels keep the
// game's portraits.
//
// Each slot is a 3D layer with its own view (a camera of its own: the renderer tells the slots by their
// views, PC_VkSetHeadView) and frame, side by side along the top of the screen, square on the
// display, so the renderer's square slots show the head as it looks in the game. The layers are
// tagged (syslayer.cpp AddAll: PC_LayerHeadTagged) so their draws go to the picture. A head: the top of
// the body's bones (Z is up), or its mesh where they don't fit it (framing), seen from in front (the
// model faces its local -Y), lit softly, its fog and shadow off while it's drawn.
#include "portability.h"
#include "system/syslayer.h"
#include "source/common.h"
#include "source/party.h"
#include "source/spc.h"
#include "source/filelib.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/libcc3d.h"
#include "system/sysview.h"
#include "pc_vk_render.h"
#include "math.h"
#include "string.h"
#include "stdio.h"
#include "stdlib.h"

extern "C" void ps2_log(const char* fmt, ...);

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

// The head's own mesh, whatever the bones in it: the box, in the head bone's space, around the
// vertices held mostly by the head bone or one under it. Read from the models' packets as the
// renderer reads them (render/mesh_decode.cpp; libccs2.cpp Decode_Mmat02 writes them).
struct HeadBox {
    float lo[3], hi[3];
    int n; // the vertices in it (0: none found)
};

void add_point(HeadBox* box, sceVu0FMATRIX to_head, const float* p)
{
    sceVu0FVECTOR v = { p[0], p[1], p[2], 1.0f }, h;
    sceVu0ApplyMatrix(h, to_head, v);
    for (int k = 0; k < 3; k++) {
        if (!box->n || h[k] < box->lo[k]) {
            box->lo[k] = h[k];
        }
        if (!box->n || h[k] > box->hi[k]) {
            box->hi[k] = h[k];
        }
    }
    box->n++;
}

void add_model(HeadBox* box, ccModel* m, ccCoord* head_bone, sceVu0FMATRIX from_world)
{
    if (!m->objTbl || !m->mmat) {
        return;
    }
    static sceVu0FMATRIX to_head[64]; // each bone's space to the head bone's, for the head's bones
    static bool in_head[64];
    int bones = m->objNum < 64 ? (int)m->objNum : 64;
    for (int k = 0; k < bones; k++) {
        in_head[k] = m->objTbl[k] && under(m->objTbl[k], head_bone);
        if (in_head[k]) {
            sceVu0FMATRIX w;
            world_matrix(m->objTbl[k], w);
            sceVu0MulMatrix(to_head[k], from_world, w);
        }
    }
    for (int i = 0; i < m->mmatNum; i++) {
        const ccMmat& mm = m->mmat[i];
        const unsigned int* base = (const unsigned int*)mm.csBoneData;
        if (!base || !mm.csBoneSize || !mm.vertexNum) {
            continue;
        }
        const unsigned int* end = base + mm.csBoneSize * 4;
        if (mm.offsetNum) { // a transfer: the rows' weight, bone and run; their places; normals; texture coordinates
            unsigned int seen = 0;
            for (const unsigned int* p = base; seen < mm.vertexNum && p + 6 < end;) {
                unsigned int rows = p[4] >> 16 & 0xFF;
                if ((p[4] & 0xFF00FFFFu) != 0x6900C001u || !rows) {
                    break;
                }
                const unsigned short* row = (const unsigned short*)(p + 5);
                const float* pos = (const float*)(p + 5 + (rows * 3 + 1) / 2 + 1);
                const unsigned int* st = p + 5 + (rows * 3 + 1) / 2 + 1 + rows * 3 + 1 + rows;
                if (st + 5 > end) {
                    break;
                }
                unsigned int vertices = st[4] >> 16 & 0xFF;
                for (unsigned int r = 0; r < rows; r++) {
                    int b = (row[r * 3 + 1] - 20) / 4;
                    if (row[r * 3] >= 2048 && b >= 0 && b < bones && in_head[b]) { // (4096: the whole weight)
                        add_point(box, to_head[b], pos + r * 3);
                    }
                }
                seen += vertices;
                p += vertices + 13 + (rows + 1 + ((rows * 3 + 1) / 2 + 6 + rows * 3));
            }
        }
        else { // one bone: runs of up to 82 vertices
            const unsigned int* p = base + 1;
            for (unsigned int left = mm.vertexNum; left && p + 12 < end;) {
                unsigned int k = left < 82 ? left : 82;
                int b = ((int)p[7] - 20) / 4;
                if (p + 12 + k * 3 > end || b < 0 || b >= bones || !in_head[b]) {
                    break;
                }
                for (unsigned int v = 0; v < k; v++) {
                    add_point(box, to_head[b], (const float*)(p + 12) + v * 3);
                }
                left -= k;
                p += k + 6 + (k + 1 + (k * 3 + 12));
            }
        }
    }
}

void head_box(ccAnm* anm, ccCoord* head_bone, HeadBox* box)
{
    box->n = 0;
    if (!anm->anmIndex) {
        return;
    }
    sceVu0FMATRIX w, from_world;
    world_matrix(head_bone, w);
    sceVu0InversMatrix(from_world, w);
    for (int i = 0; i < anm->anmChunk->indexNum; i++) {
        ccObj* o = anm->anmIndex[i].ccstag == 0x100 ? (ccObj*)anm->anmIndex[i].subst : 0;
        if (o && o->model && o->dispSW) {
            add_model(box, o->model, head_bone, from_world);
        }
    }
}

// Where the bones don't tell where the face is: what the portrait shows instead. The highest bone is
// the head's top on most of the cast, but an imported character's head can be taller or shorter than
// the body's bones (issue #20), and Mia's is an ear's tip and Nuke Usagimaru's his hair's.
struct Framing {
    ccChar* c;
    unsigned long long model; // (the meshes it was worked out from: another body can take a freed one's place)
    bool own;                 // framed by this, not by the bones
    sceVu0FVECTOR at;         // the height to look at, as a point in the head bone's space (it follows the pose)
    float span;
};
Framing g_framing[kSlots];

unsigned long long model_of(ccAnm* anm)
{
    unsigned long long h = 14695981039346656037ull;
    for (int i = 0; anm->anmIndex && i < anm->anmChunk->indexNum; i++) {
        ccObj* o = anm->anmIndex[i].ccstag == 0x100 ? (ccObj*)anm->anmIndex[i].subst : 0;
        if (o && o->model && o->model->mmat && o->model->mmatNum) {
            h = (h ^ (unsigned long long)(size_t)o->model->mmat[0].csBoneData) * 1099511628211ull;
            h = (h ^ o->model->mmat[0].vertexNum) * 1099511628211ull;
        }
    }
    return h;
}

// lo: the body's lowest bone; bone, top: the head bone's and the head's highest bone's heights.
const Framing& framing(int i, ccChar* c, ccCoord* head_bone, float lo, float top)
{
    Framing& f = g_framing[i];
    unsigned long long model = model_of(c->anm);
    if (f.c == c && f.model == model) {
        return f;
    }
    f.c = c;
    f.model = model;
    f.own = false;
    sceVu0FMATRIX head, from_world;
    world_matrix(head_bone, head);
    sceVu0InversMatrix(from_world, head);
    float bone = head[3][2], neck = bone - lo, height = top - lo;
    HeadBox box;
    head_box(c->anm, head_bone, &box);
    if (neck <= 1.0f || box.n < 12) {
        return f;
    }
    float mesh = -1e30f; // the mesh's top
    for (int k = 0; k < 8; k++) {
        sceVu0FVECTOR v = { k & 1 ? box.hi[0] : box.lo[0], k & 2 ? box.hi[1] : box.lo[1], k & 4 ? box.hi[2] : box.lo[2], 1.0f }, o;
        sceVu0ApplyMatrix(o, head, v);
        mesh = o[2] > mesh ? o[2] : mesh;
    }
    // The cast's: the mesh from 0.02 of the height below the top bone to 0.08 above it, and the head
    // 0.12 to 0.18 of the height to its bone (Mia 0.34, Nuke Usagimaru 0.29).
    float chin = bone, size, look = 0.33f, shown = 1.66f; // (as Kite: the chin a third of the head below the middle)
    if (mesh < top - height * 0.03f || mesh > top + height * 0.085f) {
        size = mesh - bone;
        float across = box.hi[2] - box.lo[2]; // (the bone's own axis is up the head, its Z across the face)
        if (size < across) {                  // (the bone is inside the head, not at the chin)
            size = across;
            chin = mesh - size;
        }
        size = size > neck * 0.4f ? neck * 0.4f : size; // (a tall hat: the face, not its tip)
        look = 0.4f; // (a little closer: the whole head is in the size)
        shown = 1.5f;
    }
    else if (top - bone > neck * 0.25f) {
        size = neck * 0.175f;
    }
    else {
        return f;
    }
    sceVu0FVECTOR at = { head[3][0], head[3][1], chin + size * look, 1.0f };
    sceVu0ApplyMatrix(f.at, from_world, at);
    f.span = size * shown;
    f.own = true;
    return f;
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
    if (head_bone) {
        const Framing& f = framing(i, c, head_bone, lo, hi);
        if (f.own) {
            sceVu0FMATRIX w;
            sceVu0FVECTOR local = { f.at[0], f.at[1], f.at[2], 1.0f }, o;
            world_matrix(head_bone, w);
            sceVu0ApplyMatrix(o, w, local);
            at[2] = o[2];
            span = f.span;
        }
    }
    float proj = (float)ccSys->screenW / (2.0f * 0.2679f);
    float frame_px = kFrameH * (float)ccSys->screenH / 384.0f;
    float d = span * proj / frame_px;
    float pos[4] = { at[0] + fx * d, at[1] + fy * d, at[2] + height * 0.02f, 1.0f };

    ccLayer* layer = ccLayer::active;
    ccDrawEnv* env = ccDrawEnv::active;
    ccView* view = g_layer[i]->view;
    view->SetFrame(x, 0.0f, w, kFrameH);
    // SetFrame squeezes the widescreen panel but leaves its camera offset unscaled.
    view->scx = (view->bboxClipMin[0] + view->bboxClipMax[0]) * 0.5f;
    g_cam[i]->SetMatrix_PosTarget(pos, at);
    ccLayer::active = g_layer[i];
    view->SetView(*g_cam[i], 0);
    ccDrawEnv::active = g_env;
    Switches sw;
    switches_off(anm, head_bone, &sw);
    anm->Draw();
    switches_back(anm, &sw);
    ccLayer::active = layer;
    ccDrawEnv::active = env;
    return true;
}

#if IMOQ_TEST_SWITCHES
// IMOQ_TEST_WEAPON_VIEW=cw1hsw00,cwdhkn01_3,... (docs/testing.md): each weapon's model (under equip/, a
// mod's in its place) alone, always in the same pose, light and scale, for comparing models: from the
// front (the model's +Z), the back, its +X, and the handle, side by side in weapon_NAME.bmp.
const int kViews = 4;
ccLayer* g_view_layer[kViews];
ccCam* g_view_cam[kViews];
ccDrawEnv* g_view_env; // (a light from the camera's upper left: what faces it has the picture's own colours)

void draw_weapon(ccObj* o, const char* file, int i)
{
    // The turn about the weapon's own length; its class's lowest and highest point (100 to one of an
    // exported model's units), one scale for the class; the last view: the handle, larger.
    static const float turn[kViews] = { 0.0f, 3.14159265f, 1.57079633f, 0.6f };
    static const struct { const char* name; float lo, hi; } classes[] = {
        { "cwdh", -70.0f, 70.0f }, { "cw1hsw", -32.0f, 124.0f }, { "cw1hst", -124.0f, 107.0f },
        { "cw2hax", -250.0f, 79.0f }, { "cw2hpw", -162.0f, 124.0f }, { "", -38.0f, 165.0f },
    };
    int k = 0;
    while (strncmp(file, classes[k].name, strlen(classes[k].name)) != 0) {
        k++;
    }
    float height = i == 3 ? 8.0f : (classes[k].lo + classes[k].hi) * 0.5f;
    float span = i == 3 ? 60.0f : (classes[k].hi - classes[k].lo) * 1.2f;
    const float across = 5.3f, deep = 2.2f; // (the grip's middle: X, Y; an exported model's Z is -Y here, its Y Z)
    float c = cosf(turn[i]), s = sinf(turn[i]);
    sceVu0FMATRIX m = { { c, -s, 0.0f, 0.0f }, { s, c, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 1.0f } };
    m[3][0] = -(across * c + deep * s);
    m[3][1] = across * s - deep * c;
    sceVu0CopyMatrix(o->matrix, m);
    o->parent = 0;
    o->matCalcSW = 1;
    o->fogSW = 0;
    o->shadowSW = 0;
    o->dispSW = 3;
    float proj = (float)ccSys->screenW / (2.0f * 0.2679f);
    float d = span * proj / (kFrameH * (float)ccSys->screenH / 384.0f);
    float at[4] = { 0.0f, 0.0f, height, 1.0f }, pos[4] = { 0.0f, -d, height, 1.0f };
    ccLayer* layer = ccLayer::active;
    ccDrawEnv* env = ccDrawEnv::active;
    ccView* view = g_view_layer[i]->view;
    view->SetFrame(kFrameW * i, 0.0f, kFrameW, kFrameH);
    view->scx = (view->bboxClipMin[0] + view->bboxClipMax[0]) * 0.5f;
    g_view_cam[i]->SetMatrix_PosTarget(pos, at);
    ccLayer::active = g_view_layer[i];
    view->SetView(*g_view_cam[i], 0);
    ccDrawEnv::active = g_view_env;
    o->Draw(1.0f);
    ccLayer::active = layer;
    ccDrawEnv::active = env;
}

ccObj* load_weapon(char* file)
{
    ccStream* ccs = ccStream::GetCCSAdrsNE(file);
    if (!ccs) {
        static ccFileList fl;
        fl.category = 7;
        fl.name = file;
        ccLoadFLAddOne(&fl);
        ccs = ccStream::GetCCSAdrsNE(file);
    }
    for (int side : { 0, 2 }) { // (a pair of blades: the left one)
        char name[64];
        ccMakeName("OBJ_", name, file, side);
        if (ccs && ccs->GetChunkAdrsF(name, 1)) {
            return new ccObj(ccs, name);
        }
    }
    return 0;
}

// Whether the switch is on: the weapons in turn, one view a frame, their pictures saved.
bool weapon_view_frame()
{
    static const char* at = getenv("IMOQ_TEST_WEAPON_VIEW");
    static char file[32];
    static ccObj* obj;
    static ccStream* ccs; // its file
    static int frame;
    if (!at) {
        return false;
    }
    if (!g_view_env) {
        g_view_env = new ccDrawEnv;
        float n1[4] = { -0.42f, -0.76f, 0.5f, 0.0f }, n2[4] = { 0.8f, -0.6f, 0.0f, 0.0f }, n3[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
        float c1[4] = { 0.5f, 0.5f, 0.5f, 0.0f }, c2[4] = { 0.15f, 0.15f, 0.15f, 0.0f }, c3[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        float amb[4] = { 0.5f, 0.5f, 0.5f, 0.0f };
        g_view_env->SetLightNormal(n1, n2, n3);
        g_view_env->SetLightColor(c1, c2, c3, amb);
    }
    for (int i = 0; i < kViews; i++) {
        if (!g_view_layer[i]) {
            g_view_layer[i] = new ccLayer(131, 0);
            g_view_cam[i] = new ccCam;
            g_view_cam[i]->viewRange = 30.0f;
        }
        PC_VkSetHeadView(i, g_view_layer[i]->view);
    }
    if (obj && ccStream::GetCCSAdrsNE(file) != ccs) { // (a scene change let its file go, the model with it: once more)
        obj = load_weapon(file);
        ccs = ccStream::GetCCSAdrsNE(file);
        frame = 0;
    }
    if (!obj) {
        while (*at == ',') {
            at++;
        }
        if (!*at) {
            return true;
        }
        int n = 0;
        for (; *at && *at != ','; at++) {
            if (n < 31) {
                file[n++] = *at;
            }
        }
        file[n] = 0;
        obj = load_weapon(file);
        ccs = ccStream::GetCCSAdrsNE(file);
        frame = 0;
        if (!obj) {
            ps2_log("[weapon] %s: no such weapon model", file);
            return true;
        }
    }
    draw_weapon(obj, file, frame % kViews);
    if (++frame == 24) {
        char path[64];
        sprintf(path, "weapon_%s.bmp", file);
        PC_VkSaveHeads(path);
        ps2_log("[weapon] %s", path);
    }
    if (frame == 32) {
        delete obj;
        obj = 0;
        if (!*at) {
            ps2_log("[weapon] all done");
        }
    }
    return true;
}
#endif

} // namespace

// syslayer.cpp AddAll: the heads' layers are tagged for the renderer.
int PC_LayerHeadTagged(ccLayer* layer)
{
    for (int i = 0; i < kSlots; i++) {
        if (layer && layer == g_layer[i]) {
            return 1;
        }
    }
#if IMOQ_TEST_SWITCHES
    for (int i = 0; i < kViews; i++) {
        if (layer && layer == g_view_layer[i]) {
            return 1;
        }
    }
#endif
    return 0;
}

// Each game frame (debug_tools.cpp PC_GameCtrlFrame): the party's heads, while a mod draws portraits.
void PC_HeadsFrame()
{
#if IMOQ_TEST_SWITCHES
    if (weapon_view_frame()) {
        return;
    }
#endif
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
