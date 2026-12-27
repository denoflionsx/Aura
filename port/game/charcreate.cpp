// Character creation (docs/online.md): right after New Game's name entry (evmng.cpp, event
// command 0x9c), the player picks whose body Kite uses, his class (the body's by default, but
// any class animates on any body) and the colours of his clothes, hair and skin. Built like the name entry (NameEntry.cpp): its own layer with
// the game's menu windows, text and face panel, run by the event a frame at a time until done.
// The choices go into the save (port/game/body.cpp: imoq_char_create); the F7 window keeps
// finer control (hue, saturation and brightness per group).
#include "portability.h"
#include "system/syslayer.h"
#include "system/font.h"
#include "system/sprite.h"
#include "source/menuwin.h"
#include "source/menumsg.h"
#include "source/sndlib.h"
#include "source/ccSaveData.h"
#include "source/filelib.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/libcc3d.h"
#include "system/sysview.h"
#include "system/thread.h"
#include "pc_input.h"
#include "pc_loc.h"
#include "string.h"
#include "stdio.h"
#include "stdlib.h"

extern "C" void ps2_log(const char* fmt, ...);
extern "C" void imoq_char_create(int body_id, int cls, const int* look);
extern "C" void imoq_look_set(const int* look);
int PC_BodyCount();             // body.cpp: the 18, then the mods' bodies
const char* PC_BodyFile(int id);
const char* PC_BodyLabel(int id); // a mod body's name (null for the 18)
int PC_BodyBase(int id);        // the cast member a mod's body stands in for
int PC_BodyClassOf(int id);     // a mod body's class (-1 for the 18)
ccAnmChunk* PC_RetargetAnim(ccAnmChunk* src, ccStream* own, const char* own_file);
ccAnmChunk* PC_FindAnim(ccStream* ccs, const char* name); // (a motion really there: a mod's file can list removed ones)
int PC_AvatarLook(int slot, ccClump* clump, int body, const short* look); // appearance.cpp
void PC_AvatarRecolour(int slot, const short* look);
int PC_AvatarPreviewSlot(); // the last slot, the preview's

void PC_BodyFaceOf(ccSprite* face, int body_id); // body.cpp

namespace {

const char* const kCast[18] = { "Kite", "Mia", "Orca", "Marlo", "Sanjuro", "Nuke Usagimaru", "Balmung", "Moonstone", "Piros",
    "Wiseman", "Elk", "Natsume", "Rachel", "Gardenia", "Terajima Ryoko", "BlackRose", "Mistral", "Helba" };

// Hue shift, saturation and brightness (percent) per preset: the F7 window's presets.
struct Preset {
    PC_LocText name;
    int hue, sat, val;
};
const Preset kClothes[] = { { TRGN("create.default", "Default"), 0, 100, 100 }, { TRGN("create.azure", "Azure"), -160, 100, 100 }, { TRGN("create.emerald", "Emerald"), 110, 100, 100 }, { TRGN("create.violet", "Violet"), -100, 100, 100 },
    { TRGN("create.rose", "Rose"), -30, 100, 100 }, { TRGN("create.gold", "Gold"), 40, 110, 105 }, { TRGN("create.shadow", "Shadow"), 0, 35, 60 }, { TRGN("create.snow", "Snow"), 0, 15, 130 } };
const Preset kHair[] = { { TRGN("create.default", "Default"), 0, 100, 100 }, { TRGN("create.black", "Black"), 0, 25, 30 }, { TRGN("create.brown", "Brown"), -150, 70, 60 }, { TRGN("create.blond", "Blond"), -130, 65, 125 },
    { TRGN("create.red", "Red"), 180, 90, 90 }, { TRGN("create.silver", "Silver"), 0, 8, 130 }, { TRGN("create.blue", "Blue"), 45, 100, 100 }, { TRGN("create.pink", "Pink"), 145, 70, 120 } };
const Preset kSkin[] = { { TRGN("create.default", "Default"), 0, 100, 100 }, { TRGN("create.pale", "Pale"), 0, 55, 112 }, { TRGN("create.fair", "Fair"), 0, 75, 106 }, { TRGN("create.tan", "Tan"), -4, 125, 85 },
    { TRGN("create.brown", "Brown"), -6, 120, 62 }, { TRGN("create.dark", "Dark"), -8, 110, 42 } };
const int kClothesCount = sizeof(kClothes) / sizeof(kClothes[0]);
const int kHairCount = sizeof(kHair) / sizeof(kHair[0]);
const int kSkinCount = sizeof(kSkin) / sizeof(kSkin[0]);

enum { ROW_BODY, ROW_CLASS, ROW_CLOTHES, ROW_HAIR, ROW_SKIN, ROW_DONE, ROWS };

// A body's name in the list: its cast member's, or a mod's own.
const char* BodyLabel(int id)
{
    const char* l = PC_BodyLabel(id);
    return l ? l : kCast[id >= 0 && id < 18 ? id : 0];
}

#define kPreviewSlot PC_AvatarPreviewSlot() // appearance.cpp's avatar slot for the preview's palettes

// The 3D preview: the chosen body standing idle, in the chosen colours, turning slowly, in its own
// 3D layer over the creator's window. A body's file is loaded by a thread of its own (as the
// desktop's wallpapers are), so the screen keeps drawing meanwhile; the one shown stays until the
// next is ready. Its model is a clump of the body's file with its idle move, its palettes the
// avatars' copies (appearance.cpp: PC_AvatarLook), so the colours change without reloading. The
// camera is fitted to each body: its height, from its bones (Z is up), fills most of the frame.
class Preview {
public:
    void Init();
    void Delete();
    void Want(int body, const short* look);
    void Draw(int alpha, float x, float y, float w, float h, int ticks = 1); // ticks: the game ticks to step (turn, animate) this frame
    int Ready() const { return m_shown >= 0; }
    void Turn(float a) // the mouse turning the body (a drag): the slow turn waits a while after
    {
        m_angle += a;
        m_still = 90;
    }

private:
    static void LoadThread(ccTscb* t);
    void Step();
    void Show(int body);
    void Free();

    ccLayer* m_layer;
    ccDrawEnv* m_env;
    ccCam* m_cam;
    ccFileList m_fl[2]; // [0] shown, [1] loading
    ccTscb* m_tscb;
    int m_want, m_loading, m_shown;
    ccClump* m_clump;
    ccAnm* m_anm;
    ccAnmChunk* m_idle;
    short m_look[10];
    float m_angle;
    int m_still; // frames before the slow turn goes on (after a drag)
    float m_dist, m_height; // the camera: distance from the body, height of what it looks at
    float m_frameH;         // the frame's height (the creator's 512x448 space)
    int m_fitted;           // frames the fit has had
};

void Preview::Init()
{
    m_layer = new ccLayer(132, 0);
    m_env = new ccDrawEnv;
    float n1[4] = { 0.4f, 0.6f, -0.7f, 0.0f }, n2[4] = { -0.6f, 0.2f, 0.5f, 0.0f }, n3[4] = { 0.0f, -1.0f, 0.0f, 0.0f };
    float c1[4] = { 0.75f, 0.75f, 0.72f, 0.0f }, c2[4] = { 0.25f, 0.27f, 0.32f, 0.0f }, c3[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    float amb[4] = { 0.42f, 0.42f, 0.44f, 0.0f };
    m_env->SetLightNormal(n1, n2, n3);
    m_env->SetLightColor(c1, c2, c3, amb);
    m_cam = new ccCam;
    m_cam->viewRange = 30.0f;
    m_tscb = 0;
    m_want = m_loading = m_shown = -1;
    m_clump = 0;
    m_anm = 0;
    m_idle = 0;
    m_angle = 0.0f;
    m_still = 0;
    m_dist = 0.0f;
    m_height = 0.0f;
    m_fitted = 0;
    for (int i = 0; i < 10; i++) {
        m_look[i] = 0;
    }
}

void Preview::LoadThread(ccTscb* t)
{
    t->name = (char*)"PREVIEW LOAD";
    ccLoadFLAddOne(t->GetPointer<ccFileList>(1));
    t->param[0] = 1;
    for (;;) {
        t->Breath(1);
    }
}

void Preview::Free()
{
    delete m_anm;
    delete m_clump;
    m_anm = 0;
    m_clump = 0;
    if (m_shown >= 0) {
        ccFileListDeleteOne(&m_fl[0]);
        m_shown = -1;
    }
}

void Preview::Delete()
{
    while (m_loading >= 0 && !m_tscb->param[0]) { // (a load can't be stopped: let it end)
        ccBreathThread(1);
    }
    if (m_loading >= 0) {
        ccDeleteThread(m_tscb);
        ccFileListDeleteOne(&m_fl[1]);
        m_loading = -1;
    }
    Free();
    delete m_cam;
    delete m_env;
    delete m_layer;
}

void Preview::Want(int body, const short* look)
{
    m_want = body;
    bool changed = false;
    for (int i = 0; i < 10; i++) {
        changed = changed || m_look[i] != look[i];
        m_look[i] = look[i];
    }
    if (changed && m_shown >= 0) {
        PC_AvatarRecolour(kPreviewSlot, m_look);
    }
}

// The body loaded (m_fl[1]) takes the shown one's place.
void Preview::Show(int body)
{
    ccStream* ccs = ccStream::GetCCSAdrs(m_fl[1].name);
    ccClumpChunk* cc = ccs ? (ccClumpChunk*)ccs->GetChunkAdrsF("CMP_trall", 0) : 0;
    char idle[24];
    sprintf(idle, "ANM_%.4snut2", PC_BodyFile(body));
    ccAnmChunk* ac = ccs ? (body < 18 ? (ccAnmChunk*)ccs->GetChunkAdrsF(idle, 0) : PC_FindAnim(ccs, idle)) : 0;
    // A mod's body without its own idle: its base's (or Kite's, which stays loaded), made to fit it.
    for (int k = 0; ccs && !ac && k < 2; k++) {
        const char* file = k == 0 ? PC_BodyFile(PC_BodyBase(body)) : PC_BodyFile(0);
        ccStream* src = ccStream::GetCCSAdrsNE(file);
        char name[24];
        sprintf(name, "ANM_%.4snut2", file);
        ccAnmChunk* a = PC_FindAnim(src, name);
        ac = a ? PC_RetargetAnim(a, ccs, PC_BodyFile(body)) : 0;
    }
    Free();
    m_fl[0] = m_fl[1];
    m_shown = body;
    if (!cc || !ac) {
        ps2_log("[create] preview: %s has no %s", m_fl[0].name, cc ? idle : "CMP_trall");
        return;
    }
    m_clump = new ccClump(cc);
    m_anm = new ccAnm;
    m_anm->ApplyClump(m_clump, ccs);
    m_idle = ac;
    m_anm->SetAnm(ac, 0);
    m_anm->AnimateForward();
    m_anm->SetShadowSw(0);
    m_anm->SetFogSw(0);
    PC_AvatarLook(kPreviewSlot, m_clump, body, m_look);
    m_fitted = 0;
}

void Preview::Step()
{
    if (m_loading >= 0 && m_tscb->param[0]) {
        ccDeleteThread(m_tscb);
        int body = m_loading;
        m_loading = -1;
        Show(body);
    }
    if (m_loading < 0 && m_want >= 0 && m_want != m_shown) {
        m_fl[1].category = 9;
        m_fl[1].name = (char*)PC_BodyFile(m_want);
        m_loading = m_want;
        m_tscb = ccStartThread(LoadThread, 2, 0x800);
        m_tscb->param[0] = 0;
        m_tscb->SetParam(1, &m_fl[1]);
    }
}

void Preview::Draw(int alpha, float x, float y, float w, float h, int ticks)
{
    Step();
    if (!m_anm || alpha <= 0) {
        return;
    }
    ccLayer* layer = ccLayer::active;
    ccDrawEnv* env = ccDrawEnv::active;
    // The frame: x, y, w, h in the creator's 512x448 space; a view's frame is in 512x384.
    m_layer->view->SetFrame(x, y * 384.0f / 448.0f, w, h * 384.0f / 448.0f);
    m_frameH = h;
    float pos[4] = { 0.0f, -m_dist, m_height, 1.0f }, at[4] = { 0.0f, 0.0f, m_height, 1.0f };
    m_cam->SetMatrix_PosTarget(pos, at);
    ccLayer::active = m_layer;
    m_layer->view->SetView(*m_cam, 0);
    ccDrawEnv::active = m_env;
    // (drawn every frame, stepped once a game tick: the same speed at any frame rate)
    for (int t = 0; t < ticks; t++) {
        if (m_still > 0) {
            m_still--;
        }
        else {
            m_angle += 0.012f;
        }
        if (m_angle > 6.2831853f) {
            m_angle -= 6.2831853f;
        }
    }
    float zero[4] = { 0.0f, 0.0f, 0.0f, 1.0f }, rot[4] = { 0.0f, 0.0f, m_angle, 0.0f }; // (Z is up)
    m_anm->SetMatrix_PosRotXYZ(zero, rot);
    for (int t = 0; t < ticks; t++) {
        if (m_anm->AnimateForward()) {
            m_anm->SetAnm(m_idle, 0); // (the idle again)
        }
    }
    m_anm->UpdateLWMatrix();
    m_anm->localtp = alpha / 128.0f;
    m_anm->Draw();
    if (m_fitted < 2) { // the fit, once a body is shown: its height (Z is up), from its bones, fills about 80% of the frame
        float lo = 1e30f, hi = -1e30f;
        for (int k = 0; k < m_clump->objNum; k++) {
            float z = m_clump->objTbl[k]->lwMatrix[3][2];
            lo = z < lo ? z : lo;
            hi = z > hi ? z : hi;
        }
        float hgt = (hi - lo) * 1.12f + 8.0f; // (the head above its bone, the feet below theirs)
        m_height = (lo + hi) * 0.5f + 2.0f;
        // The camera's 30 degrees span the whole screen's width (ccView::SetView), not the frame's:
        // at distance d a height hgt is hgt * proj / d pixels, proj = screenW / (2 tan 15).
        float proj = (float)ccSys->screenW / (2.0f * 0.2679f);
        float frame = m_frameH * (float)ccSys->screenH / 448.0f; // the frame's height in pixels
        m_dist = hgt * proj / (0.8f * frame);
        m_fitted++;
    }
    ccLayer::active = layer;
    ccDrawEnv::active = env;
}

// Layout (the game's 512x448 2D space; text is about 11 pixels a character, so the longest
// row, "Body    Terajima Ryoko", must start by x 228 to end inside the window).
const int kTitleX = 38, kTitleY = 38;
const int kFaceX = 24, kFaceY = 96;
const int kPreviewX = 38, kPreviewY = 96, kPreviewCols = 10, kPreviewRows = 10; // its window: 10 columns of 14, 10 rows of 20
const int kListX = 228, kListY = 96;
const int kListCols = 18;
const int kHelpX = 38, kHelpY = 330;

const unsigned int kPadUp = 0x1000, kPadRight = 0x2000, kPadDown = 0x4000, kPadLeft = 0x8000;

PcHitItems<ROWS> pc_rows; // the choices' rows, where drawn (Mouse)

class CharCreate {
public:
    int m_ticks = 1; // the game ticks this frame (0 on a frame between ticks)
    void Init();
    void Delete();
    int Main(); // 1 when done

private:
    void Change(int dir);
    void Apply();
    void Draw();

    ccLayer* m_layer;
    ccMenuWindow* m_win;
    ccFacePanel* m_face;
    ccKanji* m_title;
    ccKanji* m_rows[ROWS];
    ccKanji* m_help[2];
    Preview m_preview;
    int m_row;
    int m_body, m_class, m_clothes, m_hair, m_skin;
    int m_alpha;
    int m_state; // 0 fading in, 1 choosing, 2 fading out
    int m_pressOnRow; // the left button went down on a row (so not a drag of the body)
    void Mouse();
};

void NewText(ccKanji*& k, ccLayer* layer, int type)
{
    k = new ccKanji;
    k->layer = layer;
    k->SetColor(7);
    SetKanjiType(k, type);
}

int BodyClass(int id);

void CharCreate::Init()
{
    m_layer = new ccLayer(131, 0);
    ccInitMenuWindow(m_layer);
    m_win = new ccMenuWindow;
    m_win->SetPrim(300, 0);
    m_win->layer = m_layer;
    m_win->SetType(1);
    m_win->InitCursol(0);
    m_face = new ccFacePanel(m_layer);
    m_preview.Init();
    NewText(m_title, m_layer, 3);
    for (int i = 0; i < ROWS; i++) {
        NewText(m_rows[i], m_layer, 3);
    }
    for (int i = 0; i < 2; i++) {
        NewText(m_help[i], m_layer, 2);
    }
    m_row = ROW_BODY;
    m_body = m_clothes = m_hair = m_skin = 0;
    m_class = BodyClass(0);
    m_alpha = 0;
    m_state = 0;
    m_pressOnRow = 0;
    Apply();
}

void CharCreate::Delete()
{
    ccDelMenuWindow();
    delete m_title;
    for (int i = 0; i < ROWS; i++) {
        delete m_rows[i];
    }
    for (int i = 0; i < 2; i++) {
        delete m_help[i];
    }
    m_preview.Delete();
    delete m_face;
    delete m_win;
    delete m_layer;
}

// The class a cast member has (Kite: Twin Blade).
int BodyClass(int id)
{
    if (id >= 18) {
        int c = PC_BodyClassOf(id);
        return c >= 0 && c <= 5 ? c : 0;
    }
    int job = id ? saveData->spcParam[id].job : 0;
    return job >= 0 && job <= 5 ? job : 0;
}

int Wrap(int v, int n)
{
    return v < 0 ? n - 1 : v >= n ? 0 : v;
}

void CharCreate::Change(int dir)
{
    switch (m_row) {
    case ROW_BODY:
        m_body = Wrap(m_body + dir, PC_BodyCount());
        m_class = BodyClass(m_body); // a new body brings its class; change it after if wanted
        break;
    case ROW_CLASS:
        m_class = Wrap(m_class + dir, 6);
        break;
    case ROW_CLOTHES:
        m_clothes = Wrap(m_clothes + dir, kClothesCount);
        break;
    case ROW_HAIR:
        m_hair = Wrap(m_hair + dir, kHairCount);
        break;
    case ROW_SKIN:
        m_skin = Wrap(m_skin + dir, kSkinCount);
        break;
    default:
        return;
    }
    ccSeOn(17);
    Apply();
}

// The portrait follows the body (TEX_xwin_f<id>, as the menus' face table).
void CharCreate::Apply()
{
    char tex[20];
    sprintf(tex, "TEX_xwin_f%02d", PC_BodyBase(m_body)); // (a mod's body: its base's face, unless it brings its own)
    m_face->face->SetTex((char*)"xwin_f00", tex, 1);
    PC_BodyFaceOf(m_face->face, m_body);
    m_face->face->SetTexPos(0, 0, 1);
}

// The mouse (pc_input.h): pointing at a row chooses it; a click on one changes it to its next
// choice (on Done: done), the right button to its previous one, the wheel either way; dragging
// (not from a row) turns the body.
void CharCreate::Mouse()
{
    float x, y;
    int n = PC_PointerMoved(&x, &y) ? pc_rows.At(x, y) : -1;
    if (n >= 0 && n != m_row) {
        m_row = n;
        ccSeOn(17);
    }
    if (PC_PointerClicked(&x, &y)) {
        int c = pc_rows.At(x, y);
        m_pressOnRow = c >= 0;
        if (c >= 0) {
            m_row = c;
            if (c == ROW_DONE) {
                ccSeOn(18);
                m_state = 2;
                return;
            }
            Change(1);
        }
    }
    if (PC_PointerBack() && m_row != ROW_DONE) {
        Change(-1);
    }
    if (m_row != ROW_DONE) {
        if (PC_WheelStep(-1)) {
            Change(-1);
        }
        else if (PC_WheelStep(1)) {
            Change(1);
        }
    }
    float dx, dy;
    if (PC_PointerDrag(&dx, &dy) && !m_pressOnRow && dx != 0.0f) {
        m_preview.Turn(dx * 9.42f); // (the picture's width: one and a half turns)
    }
}

int CharCreate::Main()
{
    ccPad* pad = &ccSys->pad[0];
    // Run every rendered frame (PC_CharacterCreation's scope), as the name entry is: drawn each
    // frame so the screen doesn't flicker on a display faster than the game's 60 (issue #8). The
    // fades and the model's turn step by the game's ticks (m_ticks, 0 between them), so its speed
    // doesn't change. The pad on every frame: at this rate a press lasts one frame (push, and
    // repeat on the frame it goes down), and a held direction's repeat comes only on a tick's
    // frame anyway (syspad.cpp), so it keeps its pace.
    m_ticks = PC_FixedTicks();
    unsigned int held = pad->repeat;
    switch (m_state) {
    case 0:
        m_alpha += 16 * m_ticks;
        if (m_alpha >= 128) {
            m_alpha = 128;
            m_state = 1;
        }
        break;
    case 1:
        Mouse();
        if (m_state != 1) {
            break;
        }
        if (held & kPadUp) {
            m_row = Wrap(m_row - 1, ROWS);
            ccSeOn(17);
        }
        else if (held & kPadDown) {
            m_row = Wrap(m_row + 1, ROWS);
            ccSeOn(17);
        }
        else if (held & kPadLeft) {
            Change(-1);
        }
        else if (held & kPadRight) {
            Change(1);
        }
        else if ((pad->push & saveData->assignPADok) || (pad->push & 0x800)) {
            if (m_row == ROW_DONE || (pad->push & 0x800)) {
                ccSeOn(18);
                m_state = 2;
            }
            else {
                Change(1);
            }
        }
        break;
    case 2:
        m_alpha -= 16 * m_ticks;
        if (m_alpha <= 0) {
            m_alpha = 0;
            int look[10] = {
                kClothes[m_clothes].hue, kClothes[m_clothes].sat, kClothes[m_clothes].val,
                kHair[m_hair].hue, kHair[m_hair].sat, kHair[m_hair].val,
                kSkin[m_skin].hue, kSkin[m_skin].sat, kSkin[m_skin].val, 0,
            };
            imoq_char_create(m_body, m_class, look);
            imoq_look_set(look);
            ps2_log("[create] %s, class %d, clothes %s, hair %s, skin %s", BodyLabel(m_body), m_class, kClothes[m_clothes].name, kHair[m_hair].name,
                kSkin[m_skin].name);
            return 1;
        }
        break;
    }
    Draw();
    return 0;
}

void CharCreate::Draw()
{
    char line[96];
    m_win->SetColor(7);
    m_win->SetAlpha(m_alpha);
    m_title->SetAlpha(m_alpha);
    for (int i = 0; i < ROWS; i++) {
        m_rows[i]->SetAlpha(m_alpha);
    }
    for (int i = 0; i < 2; i++) {
        m_help[i]->SetAlpha(m_alpha);
    }

    // Title
    m_win->SetDrawPos(kTitleX - 14, kTitleY - 14);
    m_win->DispSquare(30, 1, 0);
    m_title->SetDrawPos(kTitleX, kTitleY);
    m_title->Disp((char*)TRG("create.create_your_character", "Create your character"));

    // The preview, in a window of its own; the portrait until the first body is loaded.
    {
        short look[10] = {
            (short)kClothes[m_clothes].hue, (short)kClothes[m_clothes].sat, (short)kClothes[m_clothes].val,
            (short)kHair[m_hair].hue, (short)kHair[m_hair].sat, (short)kHair[m_hair].val,
            (short)kSkin[m_skin].hue, (short)kSkin[m_skin].sat, (short)kSkin[m_skin].val, 0,
        };
        m_preview.Want(m_body, look);
    }
    m_win->SetDrawPos(kPreviewX - 14, kPreviewY - 14);
    m_win->DispSquare(kPreviewCols, kPreviewRows, 0);
    if (m_preview.Ready()) {
        m_preview.Draw(m_alpha, (float)kPreviewX - 8, (float)kPreviewY - 8, kPreviewCols * 14.0f + 16, kPreviewRows * 20.0f + 16, m_ticks);
    }
    else {
        m_face->Draw((float)kFaceX, (float)kFaceY, m_alpha);
        m_preview.Draw(0, 0, 0, 0, 0); // (loading)
    }

    // Choices: the selected row has the game's cursor; Left/Right changes it.
    m_win->SetDrawPos(kListX - 14, kListY - 14);
    m_win->DispSquare(kListCols, ROWS, 0);
    const char* labels[ROWS] = { TRG("create.body", "Body"), TRG("create.class", "Class"), TRG("create.clothes", "Clothes"), TRG("create.hair", "Hair"), TRG("create.skin", "Skin"), TRG("create.done", "Done") };
    const char* values[ROWS] = { BodyLabel(m_body), ccKanjiStrSeparate(statusClassStr, m_class), PC_LocGameText(kClothes[m_clothes].name),
        PC_LocGameText(kHair[m_hair].name), PC_LocGameText(kSkin[m_skin].name), "" };
    for (int i = 0; i < ROWS; i++) {
        snprintf(line, sizeof line, "%-8s%s", labels[i], values[i]);
        m_rows[i]->SetDrawPos(kListX, kListY + 20 * i);
        pc_rows.Begin();
        m_rows[i]->Disp(line);
        pc_rows.End(i);
    }
    m_win->DispSelectCursol((float)(kListX - 14), (float)(kListY + 20 * m_row), kListCols, m_row, m_alpha, 3);

    // Help
    m_win->SetDrawPos(kHelpX - 14, kHelpY - 14);
    m_win->DispSquare(30, 2, 0);
    m_help[0]->SetDrawPos(kHelpX, kHelpY);
    m_help[0]->Disp((char*)(m_class == BodyClass(m_body) ? TRG("create.left_right_change_up_down_choose", "Left/Right: change  Up/Down: choose") : TRG("create.no_skill_voice_not_this_bodys", "No skill voice: not this body's class")));
    m_help[1]->SetDrawPos(kHelpX, kHelpY + 20);
    m_help[1]->Disp((char*)TRG("create.start_done_mouse_click_wheel_drag", "Start: done   Mouse: click, wheel, drag"));

    m_win->SendPacket();
    menuWin->Trans();
}

} // namespace

// evmng.cpp, right after New Game's name entry: runs the creation screen to the end.
void PC_CharacterCreation()
{
    if (saveData->newGameFlag) { // as the name entry: not on a cleared game's New Game
        return;
    }
    CharCreate* cc = new CharCreate;
    cc->Init();
    {
        // At the render rate, as evmng.cpp runs the name entry (PcRenderRateFiberScope): the
        // event's fiber not held to the game's ticks while the screen runs.
        ccTscb* tsm = ccCheckThreadMoving(GetThreadId());
        unsigned int fixed = tsm ? (tsm->mask & CC_TH_FIXED) : 0;
        if (tsm) {
            tsm->mask &= ~CC_TH_FIXED;
            PC_SetFiberFixedDt(0);
        }
        while (!cc->Main()) {
            ccBreathThread(1);
        }
        if (fixed) {
            tsm->mask |= fixed;
            PC_SetFiberFixedDt(1);
        }
    }
    ccBreathThread(2);
    cc->Delete();
    delete cc;
}
