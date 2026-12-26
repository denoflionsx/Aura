// Kite's recolours (docs/online.md: character creation, first step).
//
// Models are paletted: a material draws its texture through a CLUT chunk, uploaded to GS
// memory right before each draw (LoadMaterial, libcc3d.cpp) unless the chunk is resident.
// Kite's constructor (player.cpp) calls PC_PlayerAppearance after the game has chosen his
// palette; this gives each CLUT his model uses a copy with its own colour data (same GS
// address, never resident, so it is always uploaded before use) and points his materials at
// the copies, as the game does for his alternate palette (CLT_ctu1bodyc1). The copies'
// colours are the originals run through the chosen look, recomputed whenever it changes
// (imoq_look_set, from the overlay; applied at the next buffer swap). Clothes, hair and skin
// each have a hue shift, saturation and brightness: listed CLUT entries are hair or skin, the
// rest clothes. The game's other Kite palette can be the source instead.
//
// A mod's palettes keep their own colours, unless its material says which choice they follow:
// one named LOOK_CLOTHES..., LOOK_HAIR... or LOOK_SKIN... in Blender (look_material).
#include "pc_memory.h"
#include "portability.h"
#include "system/libccs.h"
#include "system/libccs2.h"
#include "system/libcc3d.h"
#include "system/libhit.h"
#include "system/sysblt.h"
#include "source/ccSaveData.h"
#include "string.h"
#include "stdio.h"
#include "stdlib.h"
#include "../net/presence.h"

int PC_BodyActive(); // port/game/body.cpp
int PC_BodyId();
int PC_BodyIdFull();                          // (a mod's new body counted: 18 and up)
const char* PC_BodyFile(int id);              // body.cpp
extern "C" int imoq_base_body_name_count(int body); // port/assets/looks.cpp
extern "C" int imoq_mods_weapon(const char* file, int names, int index, const void* data, int bytes); // port/assets/looks.cpp
extern ccStream* ccscRoot;                    // libccs.cpp
int PC_BodyIsMod(); // body.cpp: a mod's body, whose texture none of these tables know
extern "C" int imoq_char_get(int* look, int* body_id);
extern "C" void imoq_char_set_look(const int* look);
extern "C" void ps2_log(const char* fmt, ...);

namespace {

// The look: for clothes, hair and skin in turn, a hue shift in degrees and saturation and
// brightness in percent; then whether to start from the game's other Kite palette.
enum { GROUP_CLOTHES, GROUP_HAIR, GROUP_SKIN, GROUPS };
enum { LOOK_HUE, LOOK_SAT, LOOK_VAL, LOOK_PER_GROUP };
constexpr int LOOK_ALT = static_cast<int>(GROUPS) * LOOK_PER_GROUP;
constexpr int LOOK_COUNT = LOOK_ALT + 1;
volatile int g_look[LOOK_COUNT] = { 0, 100, 100, 0, 100, 100, 0, 100, 100, 0 };
volatile int g_dirty;

const int kMaxSlots = 8;
const int kMaxClutBytes = 1024; // 256 entries of 32 bits

struct Slot {
    ccClutChunk* orig;         // the game's chunk (0: slot unused this time)
    ccClutChunk* alt;          // the game's other Kite palette, if orig is one of the two
    ccClutChunk* source;       // where the colours come from (orig or alt)
    const unsigned char* hair; // CLUT indices that are hair, ending with 0xFF (0: none)
    const unsigned char* skin; // ... and skin; every other entry is clothes
    ccClutChunk* dup;          // our copy, which Kite's materials use
    ccBltData* blt;
    unsigned char* data;       // the copy's colours (guest memory: the GS DMA reads it)
    int bytes;
    const unsigned char* src;  // the colours to start from, if not the source chunk's (g_src)
};
Slot g_slots[kMaxSlots];
unsigned char g_src[kMaxSlots][kMaxClutBytes]; // a body palette with copied entries (apply_copies)
int g_used;

int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

void rgb_to_hsv(float r, float g, float b, float* h, float* s, float* v)
{
    float mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    float mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    float d = mx - mn;
    *v = mx;
    *s = mx > 0.0f ? d / mx : 0.0f;
    if (d <= 0.0f) {
        *h = 0.0f;
        return;
    }
    float hh;
    if (mx == r) {
        hh = (g - b) / d;
    }
    else if (mx == g) {
        hh = 2.0f + (b - r) / d;
    }
    else {
        hh = 4.0f + (r - g) / d;
    }
    hh *= 60.0f;
    if (hh < 0.0f) {
        hh += 360.0f;
    }
    *h = hh;
}

void hsv_to_rgb(float h, float s, float v, float* r, float* g, float* b)
{
    while (h < 0.0f) {
        h += 360.0f;
    }
    while (h >= 360.0f) {
        h -= 360.0f;
    }
    float c = v * s;
    float hp = h / 60.0f;
    int sector = (int)hp;
    float f = hp - (float)(sector & ~1);
    float x = c * (1.0f - (f > 1.0f ? f - 1.0f : 1.0f - f));
    float m = v - c;
    float rr = 0, gg = 0, bb = 0;
    switch (sector) {
    case 0:
        rr = c;
        gg = x;
        break;
    case 1:
        rr = x;
        gg = c;
        break;
    case 2:
        gg = c;
        bb = x;
        break;
    case 3:
        gg = x;
        bb = c;
        break;
    case 4:
        rr = x;
        bb = c;
        break;
    default:
        rr = c;
        bb = x;
        break;
    }
    *r = rr + m;
    *g = gg + m;
    *b = bb + m;
}

// Kite's body palettes (CLT_ctu1body and CLT_ctu1bodyc1, which share his 256x256 body
// texture), found with IMOQ_LOOK_DUMP and tools/look_dump.py: the entries mostly used by the
// face and the skin swatch, and the coloured entries mostly used by the hair block and the
// hair at the face's edge. Indices as the texture stores them.
const unsigned char kKiteSkin[] = { 2, 22, 96, 106, 117, 118, 139, 142, 0xFF };
const unsigned char kKiteHair[] = { 17, 18, 21, 27, 28, 31, 32, 33, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 61, 64, 0xFF };

// The other cast members' bodies, by body id (kBodyLooks[0] is Kite's).
#include "body_looks.inc"

// Where in his body texture the face (skin) and the hair are drawn from; a few texels elsewhere
// use the same entries and are remapped to clothes (remap_texture).
struct Rect {
    int x0, y0, x1, y1;
};
const Rect kKiteSkinRects[] = { { 0, 193, 80, 256 }, { 240, 224, 256, 238 } };
const Rect kKiteHairRects[] = { { 128, 193, 225, 256 }, { 0, 193, 80, 256 } };
const Rect kSceneSkinRects[] = { { 0, 384, 64, 512 }, { 192, 384, 256, 512 }, { 480, 448, 512, 480 } };
const Rect kSceneHairRects[] = { { 256, 384, 448, 512 }, { 0, 384, 64, 512 }, { 192, 384, 256, 512 }, { 480, 448, 512, 480 } };

bool identity(const int* g)
{
    return g[LOOK_HUE] == 0 && g[LOOK_SAT] == 100 && g[LOOK_VAL] == 100;
}

// One colour (0..1 channels) through one group's settings. A group whose colours are near grey
// (white or silver hair, ...) has no hue to shift and no saturation to scale: with a hue set, it
// is tinted that hue instead (the slider's degrees as a colour; saturation from kTint, scaled).
const float kTint = 0.4f;

void transform(float* r, float* g, float* b, const int* look, bool grey)
{
    float h, s, v;
    rgb_to_hsv(*r, *g, *b, &h, &s, &v);
    float sat = (float)look[LOOK_SAT] / 100.0f;
    if (grey && look[LOOK_HUE] != 0) {
        h = (float)look[LOOK_HUE];
        float tint = kTint * sat;
        s = s * sat > tint ? s * sat : tint;
    }
    else {
        h += (float)look[LOOK_HUE];
        s = s * sat;
    }
    v = v * (float)look[LOOK_VAL] / 100.0f;
    s = s > 1.0f ? 1.0f : s;
    v = v > 1.0f ? 1.0f : v;
    hsv_to_rgb(h, s, v, r, g, b);
}

// Stands for a list of every entry: the whole palette of a mod's material is one group.
const unsigned char kEveryEntry[] = { 0xFF };

bool listed(const unsigned char* list, int index)
{
    if (list == kEveryEntry) {
        return true;
    }
    for (const unsigned char* k = list; k && *k != 0xFF; k++) {
        if (*k == index) {
            return true;
        }
    }
    return false;
}

// The group of the colour stored at entry position p. A 256-entry CLUT is stored with bits 3 and
// 4 of the index swapped (CSM1).
int group_at(const unsigned char* skin, const unsigned char* hair, int p, int entries)
{
    int index = entries == 256 ? ((p & 0xE7) | ((p & 8) << 1) | ((p & 16) >> 1)) : p;
    return listed(skin, index) ? GROUP_SKIN : listed(hair, index) ? GROUP_HAIR : GROUP_CLOTHES;
}

// Entry n of a CLUT (bytes of format cpsm) as 0..1 channels.
void clut_rgb(const unsigned char* src, int cpsm, int n, float* r, float* g, float* b)
{
    if (cpsm == 0 || cpsm == 1) {
        *r = src[n * 4] / 255.0f;
        *g = src[n * 4 + 1] / 255.0f;
        *b = src[n * 4 + 2] / 255.0f;
    }
    else {
        unsigned int p = src[n * 2] | (src[n * 2 + 1] << 8);
        *r = (p & 31) / 31.0f;
        *g = ((p >> 5) & 31) / 31.0f;
        *b = ((p >> 10) & 31) / 31.0f;
    }
}

// A CLUT's colours (bytes of them, in format cpsm) from src into dst through the look.
void recolour_clut(const unsigned char* src, unsigned char* dst, int bytes, int cpsm, const unsigned char* skin, const unsigned char* hair, const int* look)
{
    int size = cpsm == 0 || cpsm == 1 ? 4 : 2;
    int entries = bytes / size;
    // Which groups are near grey: their average saturation.
    float sum[GROUPS] = { 0 };
    int count[GROUPS] = { 0 };
    for (int n = 0; n < entries; n++) {
        float r, g, b, h, s, v;
        clut_rgb(src, cpsm, n, &r, &g, &b);
        rgb_to_hsv(r, g, b, &h, &s, &v);
        int gr = group_at(skin, hair, n, entries);
        sum[gr] += s;
        count[gr]++;
    }
    bool grey[GROUPS];
    for (int k = 0; k < GROUPS; k++) {
        grey[k] = count[k] && sum[k] / (float)count[k] < 0.12f;
    }
    for (int n = 0; n < entries; n++) {
        int gr = group_at(skin, hair, n, entries);
        const int* gl = look + gr * LOOK_PER_GROUP;
        unsigned char* d = dst + n * size;
        const unsigned char* sp = src + n * size;
        if (identity(gl)) { // exactly the original
            memcpy(d, sp, size);
            continue;
        }
        float r, g, b;
        clut_rgb(src, cpsm, n, &r, &g, &b);
        transform(&r, &g, &b, gl, grey[gr]);
        if (size == 4) { // PSMCT32 / PSMCT24: R, G, B, A bytes
            d[0] = (unsigned char)clampi((int)(r * 255.0f + 0.5f), 0, 255);
            d[1] = (unsigned char)clampi((int)(g * 255.0f + 0.5f), 0, 255);
            d[2] = (unsigned char)clampi((int)(b * 255.0f + 0.5f), 0, 255);
            d[3] = sp[3];
        }
        else { // PSMCT16 / PSMCT16S: A1 B5 G5 R5
            unsigned int p = sp[0] | (sp[1] << 8);
            unsigned int q = (p & 0x8000) | clampi((int)(r * 31.0f + 0.5f), 0, 31) | (clampi((int)(g * 31.0f + 0.5f), 0, 31) << 5)
                | (clampi((int)(b * 31.0f + 0.5f), 0, 31) << 10);
            d[0] = (unsigned char)(q & 0xff);
            d[1] = (unsigned char)(q >> 8);
        }
    }
}

void recolour(Slot& sl, const int* look)
{
    const unsigned char* src = sl.src ? sl.src : (const unsigned char*)sl.source->bltData->dataAdrs;
    recolour_clut(src, sl.data, sl.bytes, sl.orig->cpsm, sl.skin, sl.hair, look);
}

// Edits that tools/look_tables.py made to a texture so that each area uses its own group's entries
// (body_looks.inc, body_faces.inc): merges (a, b pairs: texels a become b; 0xFF ends), then runs
// of changed texels (offset low, offset high, count, indices...; a zero count ends). Returns how
// many texels the runs set.
int apply_texture_edits(unsigned char* px, int n, const unsigned char* merge, const unsigned char* runs)
{
    unsigned char lut[256];
    for (int v = 0; v < 256; v++) {
        int x = v;
        for (const unsigned char* m = merge; m && m[0] != 0xFF; m += 2) {
            x = x == m[0] ? m[1] : x;
        }
        lut[v] = (unsigned char)x;
    }
    for (int t = 0; t < n; t++) {
        px[t] = lut[px[t]];
    }
    int set = 0;
    for (const unsigned char* r = runs; r && r[2]; r += 3 + r[2]) {
        int ofs = r[0] | (r[1] << 8);
        for (int k = 0; k < r[2] && ofs + k < n; k++) {
            px[ofs + k] = r[3 + k];
        }
        set += r[2];
    }
    return set;
}

// ... and the palette side: entry f takes entry i's colour (f, i pairs; 0xFF ends), in a 256-entry
// 32-bit CLUT in stored (CSM1) order.
void apply_copies(unsigned char* clut, const unsigned char* copy)
{
    for (const unsigned char* c = copy; c && c[0] != 0xFF; c += 2) {
        int f = (c[0] & 0xE7) | ((c[0] & 8) << 1) | ((c[0] & 16) >> 1);
        int i = (c[1] & 0xE7) | ((c[1] & 8) << 1) | ((c[1] & 16) >> 1);
        memcpy(clut + f * 4, clut + i * 4, 4);
    }
}

// Kite's cutscene model (ckitbodh in str8000e, the common scene file: Data Drain, Gate Hacking)
// has its own palette, CLT_ckitbodh, used by nothing else: recoloured in place, from a copy of
// its colours taken when the file is decoded, so that he matches his gameplay look.
struct SceneKite {
    ccStream* ccs;
    ccClutChunk* clut;
    unsigned char orig[kMaxClutBytes];
    int bytes;
};
SceneKite g_scene;
// Its skin and hair entries in its 512x512 texture (TEX_ckitbodh), found as for his gameplay
// body (IMOQ_LOOK_DUMP slot 9, tools/look_dump.py), and where the face (two views and a swatch)
// and the hair are in that texture; the few texels elsewhere using them are remapped to clothes.
const unsigned char kSceneSkin[] = { 12, 40, 48, 68, 139, 147, 150, 162, 184, 186, 233, 0xFF };
const unsigned char kSceneHair[] = { 4,   8,   13,  22,  29,  38,  42,  65,  81,  82,  83,  103, 134, 149, 151, 152, 154, 158, 169, 177, 179,
    182, 183, 187, 188, 191, 194, 197, 199, 200, 201, 202, 204, 206, 207, 209, 210, 211, 212, 213, 216, 217, 219, 220, 222, 223,
    225, 228, 230, 234, 237, 239, 241, 242, 243, 244, 245, 246, 248, 251, 252, 253, 254, 0xFF };
const unsigned char* g_scene_skin = kSceneSkin;
const unsigned char* g_scene_hair = kSceneHair;

// Whether the cutscene palette seen at decode is still the loaded one.
bool scene_valid()
{
    return g_scene.ccs && ccStream::GetCCSAdrsNE("str8000e") == g_scene.ccs && g_scene.clut && g_scene.clut->bltData && g_scene.clut->bltData->dataAdrs;
}

void recolour_scene(const int* look)
{
    if (!scene_valid()) {
        return;
    }
    // With another body the look is that body's; the cutscene still shows Kite, as he is.
    static const int kAsIs[LOOK_COUNT] = { 0, 100, 100, 0, 100, 100, 0, 100, 100, 0 };
    recolour_clut(
        g_scene.orig, (unsigned char*)g_scene.clut->bltData->dataAdrs, g_scene.bytes, g_scene.clut->cpsm, g_scene_skin, g_scene_hair,
        PC_BodyActive() ? kAsIs : look
    );
}

// The menu portraits (xwin_f00: TEX_xwin_f<row>, each with its own CLUT): Kite's (his body's row,
// or with his own body both of his rows) follows his look, recoloured in place from copies of
// the colours taken when the file is decoded; the rest keep theirs.
#include "body_faces.inc"
const int kFaceRows = 19;
// Off until the portraits' groups are painted (tools/look_paint.html): every face keeps the
// game's own colours and pixels, Kite's and other players' party members' alike (the texture and
// palette edits are off too: they left stray dark texels).
const bool kFaceColours = false;
struct Faces {
    ccStream* ccs;
    ccClutChunk* clut[kFaceRows];
    unsigned char orig[kFaceRows][kMaxClutBytes];
    int bytes[kFaceRows];
};
Faces g_faces;

bool kite_face(int row)
{
    int b = PC_BodyId();
    return b ? row == b : row == 0 || row == 18;
}

void recolour_faces(const int* look)
{
    if (!g_faces.ccs || ccStream::GetCCSAdrsNE("xwin_f00") != g_faces.ccs) {
        return;
    }
    for (int r = 0; r < kFaceRows; r++) {
        ccClutChunk* c = g_faces.clut[r];
        if (!c || !c->bltData || !c->bltData->dataAdrs) {
            continue;
        }
        unsigned char* dst = (unsigned char*)c->bltData->dataAdrs;
        if (kFaceColours && kite_face(r)) {
            recolour_clut(g_faces.orig[r], dst, g_faces.bytes[r], c->cpsm, kFaceLooks[r].skin, kFaceLooks[r].hair, look);
        }
        else {
            memcpy(dst, g_faces.orig[r], g_faces.bytes[r]);
        }
    }
}

void snapshot(int* look)
{
    for (int i = 0; i < LOOK_COUNT; i++) {
        look[i] = g_look[i];
    }
}

void recolour_all()
{
    int look[LOOK_COUNT];
    snapshot(look);
    recolour_scene(look);
    recolour_faces(look);
    for (int i = 0; i < g_used; i++) {
        Slot& sl = g_slots[i];
        if (sl.orig) {
            sl.source = look[LOOK_ALT] && sl.alt ? sl.alt : sl.orig;
            recolour(sl, look);
        }
    }
}

// The slot for chunk c (new this time), or 0.
Slot* slot_for(ccClutChunk* c)
{
    for (int i = 0; i < g_used; i++) {
        if (g_slots[i].orig == c) {
            return &g_slots[i];
        }
    }
    if (g_used >= kMaxSlots || !c->bltData || !c->bltData->dataAdrs) {
        return 0;
    }
    int bytes = (int)(c->bltData->dataSize << 4);
    if (bytes <= 0 || bytes > kMaxClutBytes) {
        return 0;
    }
    Slot& sl = g_slots[g_used++];
    if (!sl.dup) { // first use: memory that lives as long as the game
        sl.dup = (ccClutChunk*)imoq_guest_alloc(sizeof(ccClutChunk));
        sl.blt = (ccBltData*)imoq_guest_alloc(sizeof(ccBltData));
        sl.data = (unsigned char*)imoq_guest_alloc(kMaxClutBytes);
    }
    sl.orig = c;
    sl.alt = 0;
    sl.hair = 0;
    sl.skin = 0;
    sl.source = c;
    sl.src = 0;
    sl.bytes = bytes;
    memcpy((void*)sl.dup, c, sizeof(ccClutChunk)); // the chunk as raw bytes, as the game made it
    memcpy((void*)sl.blt, c->bltData, sizeof(ccBltData));
    sl.blt->dataAdrs = (u_long128*)sl.data;
    sl.blt->flag &= ~2; // always uploaded before use: the original may own the GS copy
    sl.blt->dupFlag = 0;
    sl.blt->next = 0;
    sl.dup->bltData = sl.blt;
    sl.dup->dupBltData = 0;
    sl.dup->dupGrpChunk = 0;
    sl.dup->bltGrpChunk = 0;
    sl.dup->next = 0;
    memcpy(sl.data, c->bltData->dataAdrs, bytes);
    return &sl;
}

// IMOQ_LOOK_DUMP=1: writes each texture Kite's model draws with and its CLUT, raw, as
// look_<slot>_<texture address>_psm<texture psm>_dpsm<upload psm>_<w>x<h>.bin and
// look_<slot>_clut_cpsm<n>.bin, for working out which CLUT entries are skin and hair.
void dump(ccMaterial* mat, int slot)
{
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("IMOQ_LOOK_DUMP");
        on = e && *e && *e != '0';
    }
    if (!on || !mat->tex.texChunk || !mat->tex.texChunk->bltData || !mat->tex.texChunk->bltData->dataAdrs) {
        return;
    }
    ccTexChunk* t = mat->tex.texChunk;
    ccBltData* b = t->bltData;
    char name[96];
    sprintf(name, "look_%d_%08x_psm%d_dpsm%d_%dx%d.bin", slot, (unsigned int)(t->tex0.TBP0), t->psm, (int)b->bitbltbuf.DPSM, (int)b->trxreg.RRW,
        (int)b->trxreg.RRH);
    imoq_write_file(name, b->dataAdrs, b->dataSize << 4);
    ccClutChunk* c = mat->tex.clutChunk;
    sprintf(name, "look_%d_clut_cpsm%d.bin", slot, c->cpsm);
    imoq_write_file(name, c->bltData->dataAdrs, c->bltData->dataSize << 4);
}

// A copy of a body texture that a model's materials use instead of the game's, so that it can be
// edited (dup_texture): Kite's, and one per other player's avatar. Game-long memory, reused.
struct TexCopy {
    ccTexChunk* chunk;
    ccBltData* blt;
    unsigned char* data;
    int capacity; // bytes in data
    int levels;   // ccBltData entries in blt
};
TexCopy g_kite_tex;

bool in_rects(const Rect* r, int n, int x, int y, int scale_shift)
{
    for (int i = 0; i < n; i++) {
        if (x >= (r[i].x0 >> scale_shift) && x < (r[i].x1 >> scale_shift) && y >= (r[i].y0 >> scale_shift) && y < (r[i].y1 >> scale_shift)) {
            return true;
        }
    }
    return false;
}

// For a 256-entry CLUT (pal: its stored bytes, CSM1 order): which indices are clothes (neither
// skin nor hair) and, for each index, the clothes index of the nearest colour.
void nearest_clothes(const unsigned char* pal, const unsigned char* skin, const unsigned char* hair, bool* clothes, unsigned char* nearest)
{
    int col[256][3];
    for (int i = 0; i < 256; i++) {
        int p = (i & 0xE7) | ((i & 8) << 1) | ((i & 16) >> 1);
        col[i][0] = pal[p * 4];
        col[i][1] = pal[p * 4 + 1];
        col[i][2] = pal[p * 4 + 2];
        clothes[i] = !listed(skin, i) && !listed(hair, i);
    }
    for (int i = 0; i < 256; i++) {
        int best = i, bestd = 0x7fffffff;
        for (int j = 0; j < 256; j++) {
            if (!clothes[j]) {
                continue;
            }
            int dr = col[i][0] - col[j][0], dg = col[i][1] - col[j][1], db = col[i][2] - col[j][2];
            int d = dr * dr + dg * dg + db * db;
            if (d < bestd) {
                bestd = d;
                best = j;
            }
        }
        nearest[i] = (unsigned char)best;
    }
}

// One PSMT8 level (w x h texels of a full-size w0 texture) from in to out: texels using a skin or
// hair index outside the skin or hair rects take the nearest clothes index. Returns how many.
int remap_level(const unsigned char* in, unsigned char* out, int w, int h, int w0, const bool* clothes, const unsigned char* nearest,
    const unsigned char* skin, const Rect* skin_rects, int nskin, const Rect* hair_rects, int nhair)
{
    int shift = 0;
    while ((w0 >> shift) > w && shift < 8) {
        shift++;
    }
    int moved = 0;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int i = in[y * w + x];
            bool keep = clothes[i] || (listed(skin, i) ? in_rects(skin_rects, nskin, x, y, shift) : in_rects(hair_rects, nhair, x, y, shift));
            out[y * w + x] = keep ? (unsigned char)i : nearest[i];
            moved += !keep;
        }
    }
    return moved;
}

// A copy of texture t (a 256x256 PSMT8 body texture) in c, which a model's materials can use
// instead. 0 if t is not such a texture.
ccTexChunk* dup_texture(ccTexChunk* t, TexCopy& c)
{
    if (!t || t->psm != 0x13 || !t->bltData || !t->bltData->dataAdrs || t->bltData->trxreg.RRW != 256 || t->bltData->trxreg.RRH != 256) {
        return 0;
    }
    int levels = t->mipmap + 1;
    int total = 0;
    for (int k = 0; k < levels; k++) {
        total += (int)(t->bltData[k].dataSize << 4);
    }
    if (total > c.capacity || levels > c.levels) { // first use (or larger): game-long memory
        c.data = (unsigned char*)imoq_guest_alloc(total);
        c.capacity = total;
        c.blt = (ccBltData*)imoq_guest_alloc(levels * sizeof(ccBltData));
        c.levels = levels;
        if (!c.chunk) {
            c.chunk = (ccTexChunk*)imoq_guest_alloc(sizeof(ccTexChunk));
        }
    }
    memcpy((void*)c.chunk, t, sizeof(ccTexChunk)); // the chunk as raw bytes
    c.chunk->bltData = c.blt;
    c.chunk->dupBltData = 0;
    c.chunk->dupGrpChunk = 0;
    c.chunk->bltGrpChunk = 0;
    c.chunk->next = 0;
    unsigned char* out = c.data;
    for (int k = 0; k < levels; k++) {
        ccBltData& src = t->bltData[k];
        ccBltData& dst = c.blt[k];
        memcpy((void*)&dst, &src, sizeof(ccBltData));
        int bytes = (int)(src.dataSize << 4);
        dst.dataAdrs = (u_long128*)out;
        dst.flag &= ~2; // always uploaded before use: the original may own the GS copy
        dst.dupFlag = 0;
        dst.next = 0;
        memcpy(out, src.dataAdrs, bytes);
        out += bytes;
        // The copy's address stays the same from one body to the next; without this the
        // Vulkan renderer keeps the texels it saw first (the character setup preview).
        PC_VkInvalidateTex(&dst);
    }
    return c.chunk;
}

// Kite's body texture, with the texels outside the face and hair that use skin or hair entries
// moved to the nearest clothes entry.
int kite_remap(ccTexChunk* dup, const unsigned char* pal);

ccTexChunk* remap_texture(ccTexChunk* t, const Slot& sl)
{
    if (sl.bytes != 1024) {
        return 0;
    }
    ccTexChunk* dup = dup_texture(t, g_kite_tex);
    if (!dup) {
        return 0;
    }
    int moved = kite_remap(dup, (const unsigned char*)sl.orig->bltData->dataAdrs);
    ps2_log("[look] Kite's body texture: %d texel(s) outside the face and hair moved to clothes colours", moved);
    return dup;
}

// The remap on a copy of Kite's body texture (pal: his palette's stored bytes); how many moved.
int kite_remap(ccTexChunk* dup, const unsigned char* pal)
{
    bool clothes[256];
    unsigned char nearest[256];
    nearest_clothes(pal, kKiteSkin, kKiteHair, clothes, nearest);
    int moved = 0;
    for (int k = 0; k <= dup->mipmap; k++) {
        ccBltData& b = dup->bltData[k];
        unsigned char* px = (unsigned char*)b.dataAdrs;
        int w = (int)b.trxreg.RRW, h = (int)b.trxreg.RRH, n = (int)(b.dataSize << 4);
        if (w * h > n) {
            h = n / w;
        }
        moved += remap_level(px, px, w, h, 256, clothes, nearest, kKiteSkin, kKiteSkinRects, 2, kKiteHairRects, 2);
    }
    return moved;
}

ccTexChunk* find_texture(ccModel* m, ccClutChunk* c);

// The body texture drawn through sl's CLUT in Kite's model (use_texture: points his materials at
// a copy of it).
ccTexChunk* player_texture(ccAnm* anm, const Slot& sl)
{
    ccTexChunk* tex = 0;
    for (ccAnmClumpList* clp = anm->clumpListRoot; clp && !tex; clp = clp->next) {
        for (int k = 0; k < clp->clump->objNum && !tex; k++) {
            if (clp->clump->objTbl[k]->ccstag == 0x100) {
                tex = find_texture(((ccObj*)clp->clump->objTbl[k])->model, sl.orig);
            }
        }
    }
    return tex;
}

void use_texture(ccAnm* anm, const Slot& sl, ccTexChunk* tex, ccTexChunk* dup);

// Points materials drawing texture t through CLUT c at texture dup (keeping their CLUT).
void swap_texture(ccModel* m, ccTexChunk* t, ccClutChunk* c, ccTexChunk* dup)
{
    if (!m) {
        return;
    }
    for (int i = 0; i < m->mmatNum; i++) {
        ccMaterial* mat = m->mmat[i].material;
        if (mat && mat->tex.texChunk == t && mat->tex.clutChunk == c) {
            mat->tex.texChunk = dup;
        }
    }
}

void use_texture(ccAnm* anm, const Slot& sl, ccTexChunk* tex, ccTexChunk* dup)
{
    for (ccAnmClumpList* clp = anm->clumpListRoot; clp && dup; clp = clp->next) {
        for (int k = 0; k < clp->clump->objNum; k++) {
            if (clp->clump->objTbl[k]->ccstag == 0x100) {
                swap_texture(((ccObj*)clp->clump->objTbl[k])->model, tex, sl.orig, dup);
            }
        }
    }
}

// The body texture: the 256x256 texture drawn through CLUT c.
ccTexChunk* find_texture(ccModel* m, ccClutChunk* c)
{
    if (!m) {
        return 0;
    }
    for (int i = 0; i < m->mmatNum; i++) {
        ccMaterial* mat = m->mmat[i].material;
        if (mat && mat->tex.clutChunk == c && mat->tex.texChunk && mat->tex.texChunk->bltData && mat->tex.texChunk->bltData->trxreg.RRW == 256) {
            return mat->tex.texChunk;
        }
    }
    return 0;
}

// Palette c's place among the names of a stream of body `body`'s file (-1: not from one).
int place_in_body(ccClutChunk* c, int body)
{
    if (!c || !c->index) {
        return -1;
    }
    const char* file = PC_BodyFile(body);
    size_t fl = strlen(file);
    for (ccStream* s = ccscRoot; s; s = s->next) {
        if (c->index < s->chunkIndex || c->index >= s->chunkIndex + s->chunkIndexNum) {
            continue;
        }
        size_t nl = strlen(s->ccsName);
        bool body_stream = nl >= fl && strcmp(s->ccsName + nl - fl, file) == 0; // ("ctu1body", a look's "n1ctu1body")
        return body_stream ? (int)(c->index - s->chunkIndex) : -1;
    }
    return -1;
}

// Whether palette c is a weapon's that a mod gave its own colours. The game's weapons take the
// clothes' colour; a mod's keep theirs.
bool mods_weapon(ccClutChunk* c)
{
    if (!c || !c->index || !c->bltData || !c->bltData->dataAdrs) {
        return false;
    }
    for (ccStream* s = ccscRoot; s; s = s->next) {
        if (c->index >= s->chunkIndex && c->index < s->chunkIndex + s->chunkIndexNum) {
            return imoq_mods_weapon(s->ccsName, (int)s->chunkIndexNum, (int)(c->index - s->chunkIndex), c->bltData->dataAdrs, (int)(c->bltData->dataSize << 4)) != 0;
        }
    }
    return false;
}

// The group a mod's material named its palette c for (LOOK_CLOTHES..., LOOK_HAIR..., LOOK_SKIN...
// in Blender; the importer makes CLT_<name> of it), or -1: none.
int look_material(ccClutChunk* c)
{
    if (!c || !c->index) {
        return -1;
    }
    const char* n = c->index->name;
    return strncmp(n, "CLT_LOOK_CLOTHES", 16) == 0 ? GROUP_CLOTHES : strncmp(n, "CLT_LOOK_HAIR", 13) == 0 ? GROUP_HAIR : strncmp(n, "CLT_LOOK_SKIN", 13) == 0 ? GROUP_SKIN : -1;
}

// The lists of skin and hair entries for a palette whose material named its group.
void look_lists(int group, const unsigned char** skin, const unsigned char** hair)
{
    *skin = group == GROUP_SKIN ? kEveryEntry : 0;
    *hair = group == GROUP_HAIR ? kEveryEntry : 0;
}

// Whether palette c is one a mod added to body `body`'s file (a material of its own from Blender,
// or a whole-model look's): its name comes after the base file's names in a stream of that body.
// Recolouring is made for the game's palettes; a mod's keep the colours it gave them, but for the
// materials named to follow a choice. So does a mod's weapon.
bool mods_palette(ccClutChunk* c, int body)
{
    if (look_material(c) >= 0) {
        return false;
    }
    if (mods_weapon(c)) {
        return true;
    }
    int base = imoq_base_body_name_count(body);
    return base > 0 && place_in_body(c, body) >= base;
}

// Whether the player's look leaves palette c alone: a mod's, as above, or any of a mod's new body
// (PC_BodyId is only the cast member it stands in for, so its own file is asked for; by that
// member's, its textures were recoloured as their clothes: black, for a character in black).
bool keeps_colours(ccClutChunk* c)
{
    if (look_material(c) >= 0) {
        return false;
    }
    return PC_BodyIsMod() ? place_in_body(c, PC_BodyIdFull()) >= 0 || mods_weapon(c) : mods_palette(c, PC_BodyId());
}

void collect(ccModel* m)
{
    if (!m) {
        return;
    }
    for (int i = 0; i < m->mmatNum; i++) {
        ccMaterial* mat = m->mmat[i].material;
        if (mat && mat->tex.clutChunk && !keeps_colours(mat->tex.clutChunk)) {
            Slot* sl = slot_for(mat->tex.clutChunk);
            if (sl) {
                dump(mat, (int)(sl - g_slots));
            }
        }
    }
}

} // namespace

// port/game/body.cpp (PC_StreamDecoded), when a CCS has finished decoding: the common scene
// file brings Kite's cutscene model.
void PC_SceneKiteDecoded(ccStream* ccs)
{
    if (strcmp(ccs->ccsName, "str8000e") != 0) {
        return;
    }
    ccClutChunk* c = (ccClutChunk*)ccs->GetChunkAdrsF("CLT_ckitbodh", 1);
    int bytes = c && c->bltData && c->bltData->dataAdrs ? (int)(c->bltData->dataSize << 4) : 0;
    if (bytes <= 0 || bytes > kMaxClutBytes) {
        g_scene.ccs = 0;
        return;
    }
    g_scene.ccs = ccs;
    g_scene.clut = c;
    g_scene.bytes = bytes;
    memcpy(g_scene.orig, c->bltData->dataAdrs, bytes);
    c->bltData->flag &= ~2; // uploaded before each use, so changes show
    // Its texture, fresh from the file: texels outside the face and hair using skin or hair
    // entries take the nearest clothes entry (in place: only this model uses it).
    ccTexChunk* tex = (ccTexChunk*)ccs->GetChunkAdrsF("TEX_ckitbodh", 1);
    if (tex && tex->psm == 0x13 && tex->bltData && bytes == 1024 && tex->bltData->trxreg.RRW == 512) {
        bool clothes[256];
        unsigned char nearest[256];
        nearest_clothes(g_scene.orig, kSceneSkin, kSceneHair, clothes, nearest);
        int moved = 0;
        for (int k = 0; k <= tex->mipmap; k++) {
            ccBltData& b = tex->bltData[k];
            unsigned char* px = (unsigned char*)b.dataAdrs;
            int w = (int)b.trxreg.RRW, h = (int)b.trxreg.RRH, n = (int)(b.dataSize << 4);
            if (!px || w <= 0) {
                continue;
            }
            if (w * h > n) {
                h = n / w;
            }
            moved += remap_level(px, px, w, h, 512, clothes, nearest, kSceneSkin, kSceneSkinRects, 3, kSceneHairRects, 4);
            b.flag &= ~2;
        }
        ps2_log("[look] Kite's cutscene texture: %d texel(s) outside the face and hair moved to clothes colours", moved);
    }
    // IMOQ_LOOK_DUMP=1: its texture and palette as slot 9 (tools/look_dump.py).
    const char* e = getenv("IMOQ_LOOK_DUMP");
    ccTexChunk* t = (ccTexChunk*)ccs->GetChunkAdrsF("TEX_ckitbodh", 1);
    if (e && *e && *e != '0' && t && t->bltData && t->bltData->dataAdrs) {
        char name[96];
        ccBltData* b = t->bltData;
        sprintf(name, "look_9_%08x_psm%d_dpsm%d_%dx%d.bin", (unsigned int)(t->tex0.TBP0), t->psm, (int)b->bitbltbuf.DPSM, (int)b->trxreg.RRW,
            (int)b->trxreg.RRH);
        imoq_write_file(name, b->dataAdrs, b->dataSize << 4);
        sprintf(name, "look_9_clut_cpsm%d.bin", c->cpsm);
        imoq_write_file(name, g_scene.orig, bytes);
    }
    int look[LOOK_COUNT];
    snapshot(look);
    recolour_scene(look);
    ps2_log("[look] Kite's cutscene model: palette recoloured");
}

// port/game/body.cpp (PC_StreamDecoded): the menu portraits' file.
void PC_FacesDecoded(ccStream* ccs)
{
    if (strcmp(ccs->ccsName, "xwin_f00") != 0) {
        return;
    }
    g_faces.ccs = ccs;
    int kept = 0, edited = 0;
    for (int r = 0; r < kFaceRows; r++) {
        char name[20];
        sprintf(name, "CLT_xwin_f%02d", r);
        ccClutChunk* c = (ccClutChunk*)ccs->GetChunkAdrsF(name, 1);
        int bytes = c && c->bltData && c->bltData->dataAdrs ? (int)(c->bltData->dataSize << 4) : 0;
        if (bytes <= 0 || bytes > kMaxClutBytes) {
            g_faces.clut[r] = 0;
            continue;
        }
        g_faces.clut[r] = c;
        g_faces.bytes[r] = bytes;
        // Its texture and palette edited so that each area uses its own group's entries
        // (body_faces.inc; in place: the copied colours look the same to anyone else).
        sprintf(name, "TEX_xwin_f%02d", r);
        ccTexChunk* t = (ccTexChunk*)ccs->GetChunkAdrsF(name, 1);
        if (kFaceColours && bytes == 1024 && c->cpsm == 0 && t && t->psm == 0x13 && t->bltData && t->bltData->dataAdrs && t->bltData->trxreg.RRW == 128) {
            apply_copies((unsigned char*)c->bltData->dataAdrs, kFaceLooks[r].copy);
            apply_texture_edits((unsigned char*)t->bltData->dataAdrs, (int)(t->bltData->dataSize << 4), kFaceLooks[r].merge, kFaceLooks[r].runs);
            t->bltData->flag &= ~2;
            edited++;
        }
        memcpy(g_faces.orig[r], c->bltData->dataAdrs, bytes);
        c->bltData->flag &= ~2; // uploaded before each use, so changes show
        kept++;
    }
    int look[LOOK_COUNT];
    snapshot(look);
    recolour_faces(look);
    ps2_log("[look] menu portraits: %d palette(s) kept, %d texture(s) edited, Kite's recoloured", kept, edited);
}

void PC_PlayerAppearance(ccAnm* anm, ccStream* ccsc)
{
    // A save with a character (port/game/charcreate.cpp) brings its own look.
    int saved[LOOK_COUNT];
    int saved_body;
    if (imoq_char_get(saved, &saved_body)) {
        for (int i = 0; i < LOOK_COUNT; i++) {
            g_look[i] = saved[i];
        }
    }
    for (int i = 0; i < kMaxSlots; i++) {
        g_slots[i].orig = 0;
    }
    g_used = 0;
    if (!anm) {
        return;
    }
    // With the game's own palette in use (or another body, which player.cpp leaves alone) the
    // materials are still the stream's, shared with anything else drawn from it, such as a party
    // member with the same body; give Kite his own first (as player.cpp does for c1).
    if ((saveData && saveData->plcol) || PC_BodyActive()) {
        for (ccAnmClumpList* clp = anm->clumpListRoot; clp; clp = clp->next) {
            clp->clump->Duplicate(0x3800);
        }
    }
    for (ccAnmClumpList* clp = anm->clumpListRoot; clp; clp = clp->next) {
        ccClump* cl = clp->clump;
        for (int i = 0; i < cl->objNum; i++) {
            if (cl->objTbl[i]->ccstag == 0x100) {
                collect(((ccObj*)cl->objTbl[i])->model);
            }
        }
    }
    // The game's two Kite palettes: either one can be the other's source.
    ccClutChunk* pal0 = ccsc ? (ccClutChunk*)ccsc->GetChunkAdrsF("CLT_ctu1body", 1) : 0; // 1: absent on other bodies
    ccClutChunk* pal1 = ccsc ? (ccClutChunk*)ccsc->GetChunkAdrsF("CLT_ctu1bodyc1", 1) : 0;
    for (int i = 0; i < g_used; i++) {
        Slot& sl = g_slots[i];
        ccClutChunk* other = sl.orig == pal0 ? pal1 : sl.orig == pal1 ? pal0 : 0;
        if (other && other->bltData && other->bltData->dataAdrs && (int)(other->bltData->dataSize << 4) == sl.bytes) {
            sl.alt = other;
        }
        // Another body's palette: its own skin and hair entries, and its texture and palette as
        // edited so that each area uses its own group's entries (body_looks.inc).
        const BodyLook& bl = kBodyLooks[PC_BodyId()];
        if (int group = look_material(sl.orig); group >= 0) { // a mod's material, all of one group
            look_lists(group, &sl.skin, &sl.hair);
        }
        if (!other && PC_BodyActive() && !PC_BodyIsMod() && sl.orig->index && strcmp(sl.orig->index->name, bl.clut) == 0) {
            sl.skin = bl.skin;
            sl.hair = bl.hair;
            ccTexChunk* tex = player_texture(anm, sl);
            ccTexChunk* dup = sl.bytes == 1024 && sl.orig->cpsm == 0 ? dup_texture(tex, g_kite_tex) : 0;
            if (dup) {
                int set = apply_texture_edits((unsigned char*)dup->bltData[0].dataAdrs, (int)(dup->bltData[0].dataSize << 4), bl.merge, bl.runs);
                memcpy(g_src[i], sl.orig->bltData->dataAdrs, sl.bytes);
                apply_copies(g_src[i], bl.copy);
                sl.src = g_src[i];
                use_texture(anm, sl, tex, dup);
                ps2_log("[look] %s: texture edited (%d texel(s) set)", bl.clut, set);
            }
        }
        if (other) { // his body palette; the weapon's is all "clothes"
            sl.skin = kKiteSkin;
            sl.hair = kKiteHair;
            ccTexChunk* tex = player_texture(anm, sl);
            use_texture(anm, sl, tex, remap_texture(tex, sl));
        }
        for (ccAnmClumpList* clp = anm->clumpListRoot; clp; clp = clp->next) {
            clp->clump->ChangeClut(sl.dup, sl.orig);
        }
    }
    recolour_all();
    ps2_log("[look] Kite: %d palette(s) recoloured (clothes %+d/%d/%d, hair %+d/%d/%d, skin %+d/%d/%d%s)", g_used, g_look[0], g_look[1], g_look[2],
        g_look[3], g_look[4], g_look[5], g_look[6], g_look[7], g_look[8], g_look[LOOK_ALT] ? ", other palette" : "");
}

// The overlay's look (port/host/debug_overlay.cpp): copies it in; applied at the next swap.
// Other players' avatars (port/game/net_presence.cpp): each avatar slot's own copies of its
// model's palettes and of its body texture, so that it can wear that player's look: the body
// palette by skin, hair and clothes, the others (its weapon) as clothes, as Kite's are. Game-long
// memory, reused.
namespace {
struct AvatarPal {
    ccClutChunk* orig;          // the palette the avatar's materials used (0: unused)
    ccClutChunk* dup;
    ccBltData* blt;
    unsigned char* data;        // the copy's colours (guest memory)
    unsigned char src[kMaxClutBytes]; // the colours to start from (the body's with the generator's copies)
    int bytes;
    const unsigned char* skin;  // 0 for all clothes
    const unsigned char* hair;
};
const int kAvatars = IMOQ_AVATAR_SLOTS + 3; // net_presence.cpp's avatars (players' and script NPCs'), net_members.cpp's 2 party members, then charcreate.cpp's preview
const int kAvatarPals = 8; // (a mod's body: up to one for each of its materials, and its weapons')
struct AvatarLook {
    AvatarPal pal[kAvatarPals];
    int npal;
    TexCopy tex;
};
AvatarLook g_avatars[kAvatars];

void avatar_recolour(AvatarLook& a, const short* look)
{
    int l[LOOK_COUNT];
    for (int i = 0; i < LOOK_COUNT; i++) {
        l[i] = look[i];
    }
    for (int i = 0; i < a.npal; i++) {
        AvatarPal& p = a.pal[i];
        recolour_clut(p.src, p.data, p.bytes, p.orig->cpsm, p.skin, p.hair, l);
    }
}

// A copy of palette c in p, which a model's materials can use instead.
void avatar_pal(AvatarPal& p, ccClutChunk* c, int bytes)
{
    if (!p.dup) {
        p.dup = (ccClutChunk*)imoq_guest_alloc(sizeof(ccClutChunk));
        p.blt = (ccBltData*)imoq_guest_alloc(sizeof(ccBltData));
        p.data = (unsigned char*)imoq_guest_alloc(kMaxClutBytes);
    }
    p.orig = c;
    p.bytes = bytes;
    p.skin = p.hair = 0;
    memcpy((void*)p.dup, c, sizeof(ccClutChunk)); // the chunk as raw bytes
    memcpy((void*)p.blt, c->bltData, sizeof(ccBltData));
    p.blt->dataAdrs = (u_long128*)p.data;
    p.blt->flag &= ~2; // always uploaded before use
    p.blt->dupFlag = 0;
    p.blt->next = 0;
    p.dup->bltData = p.blt;
    p.dup->dupBltData = 0;
    p.dup->dupGrpChunk = 0;
    p.dup->bltGrpChunk = 0;
    p.dup->next = 0;
    memcpy(p.src, c->bltData->dataAdrs, bytes);
}
} // namespace

// port/game/net_presence.cpp, when it has made avatar slot's model (clump, of body id, with its
// weapon in hand): gives it its own palettes and body texture, edited as Kite's are for that body,
// recoloured with look (10 values as imoq_look_set). Returns 1 if it found the body palette.
int PC_AvatarLook(int slot, ccClump* clump, int body, const short* look)
{
    if (slot < 0 || slot >= kAvatars) {
        return 0;
    }
    AvatarLook& a = g_avatars[slot];
    a.npal = 0; // (the last body's palettes forgotten even when this one gets none: a mod's body)
    if (!clump || body < 0 || body >= 18) {
        return 0;
    }
    clump->Duplicate(0x3800); // its own materials: the streams' are shared (with Kite, a party member)
    const BodyLook& bl = kBodyLooks[body];
    AvatarPal* bodyPal = 0;
    bool named = false; // (a mod's materials that name their group)
    ccTexChunk* tex = 0;
    for (int k = 0; k < clump->objNum; k++) {
        if (clump->objTbl[k]->ccstag != 0x100) {
            continue;
        }
        ccModel* m = ((ccObj*)clump->objTbl[k])->model;
        for (int i = 0; m && i < m->mmatNum; i++) {
            ccMaterial* mat = m->mmat[i].material;
            ccClutChunk* c = mat ? mat->tex.clutChunk : 0;
            if (!c || !c->bltData || !c->bltData->dataAdrs || mods_palette(c, body)) {
                continue;
            }
            bool seen = false;
            for (int j = 0; j < a.npal; j++) {
                seen = seen || a.pal[j].orig == c;
            }
            int bytes = (int)(c->bltData->dataSize << 4);
            if (seen || bytes <= 0 || bytes > kMaxClutBytes || a.npal >= kAvatarPals) {
                continue;
            }
            AvatarPal& p = a.pal[a.npal++];
            avatar_pal(p, c, bytes);
            if (int group = look_material(c); group >= 0) { // a mod's material, all of one group
                look_lists(group, &p.skin, &p.hair);
                named = true;
                continue;
            }
            if (!bodyPal && c->index && strcmp(c->index->name, bl.clut) == 0 && bytes == 1024 && c->cpsm == 0) {
                bodyPal = &p;
                p.skin = bl.skin;
                p.hair = bl.hair;
                tex = find_texture(m, c);
            }
        }
    }
    if (bodyPal) {
        ccTexChunk* dup = dup_texture(tex, a.tex);
        if (dup) {
            if (body == 0) { // Kite's own body: his remap
                kite_remap(dup, bodyPal->src);
            }
            else {
                apply_texture_edits((unsigned char*)dup->bltData[0].dataAdrs, (int)(dup->bltData[0].dataSize << 4), bl.merge, bl.runs);
                apply_copies(bodyPal->src, bl.copy);
            }
            for (int k = 0; k < clump->objNum; k++) {
                if (clump->objTbl[k]->ccstag == 0x100) {
                    swap_texture(((ccObj*)clump->objTbl[k])->model, tex, bodyPal->orig, dup);
                }
            }
        }
    }
    else if (!named) {
        ps2_log("[look] avatar %d: no %s palette to recolour", slot, bl.clut);
    }
    for (int i = 0; i < a.npal; i++) {
        clump->ChangeClut(a.pal[i].dup, a.pal[i].orig);
    }
    avatar_recolour(a, look);
    return bodyPal || named ? 1 : 0;
}

// The last avatar slot, charcreate.cpp's preview's.
int PC_AvatarPreviewSlot()
{
    return kAvatars - 1;
}

// ... when that player's look changes.
void PC_AvatarRecolour(int slot, const short* look)
{
    if (slot >= 0 && slot < kAvatars && g_avatars[slot].npal) {
        avatar_recolour(g_avatars[slot], look);
    }
}

void game_look_set(const int* look) // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_look_set)
{
    for (int i = 0; i < LOOK_COUNT; i++) {
        g_look[i] = look[i];
    }
    g_dirty = 1;
    imoq_char_set_look(look); // the save's character keeps it
}

// Kite's gone (player.cpp: ~ccPlayer): his palettes go with his place's stream, so his slots are
// forgotten. (They were kept until the next Kite was made: a look or body change in between, as
// at character creation on the desktop, recoloured from freed chunks and crashed.)
void PC_PlayerAppearanceGone()
{
    for (int i = 0; i < kMaxSlots; i++) {
        g_slots[i].orig = 0;
    }
    g_used = 0;
}

// The body changed (port/game/body.cpp): recolour at the next swap (the menu portrait).
extern "C" void imoq_appearance_dirty()
{
    g_dirty = 1;
}

void game_look_get(int* look) // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_look_get)
{
    snapshot(look);
}

// Game thread, each buffer swap (port/ps2/libgraph.cpp).
void game_appearance_poll() // the game's hook (game_hooks.cpp registers it; the runtime calls imoq_appearance_poll)
{
    if (!g_dirty) {
        return;
    }
    g_dirty = 0;
    recolour_all();
}

// port/game/net_members.cpp: party place k's (another player's) face on the party panel, its own
// copy of face row's palette recoloured with their look. A sprite sends its palette just before
// it draws (sprite.cpp: ccSprite::Trans), so the copy, at the same place in the GS, shows on that
// sprite alone, beside Kite's own face of the same row. Returns the copy and, in orig, the
// palette it stands in for; 0 before the portraits' file is in.
ccClutChunk* PC_MemberFace(int k, int row, const short* look, ccClutChunk** orig)
{
    static AvatarPal faces[2];
    if (!kFaceColours) {
        return 0; // the cast member's own face, as the game shows it
    }
    if (k < 0 || k >= 2 || row < 0 || row >= kFaceRows || !g_faces.ccs || ccStream::GetCCSAdrsNE("xwin_f00") != g_faces.ccs) {
        return 0;
    }
    ccClutChunk* c = g_faces.clut[row];
    if (!c || !c->bltData) {
        return 0;
    }
    AvatarPal& p = faces[k];
    avatar_pal(p, c, g_faces.bytes[row]);
    memcpy(p.src, g_faces.orig[row], g_faces.bytes[row]); // the row's own colours (Kite's row is recoloured in place)
    p.skin = kFaceLooks[row].skin;
    p.hair = kFaceLooks[row].hair;
    int l[LOOK_COUNT];
    for (int i = 0; i < LOOK_COUNT; i++) {
        l[i] = look[i];
    }
    recolour_clut(p.src, p.data, p.bytes, c->cpsm, p.skin, p.hair, l);
    *orig = c;
    return p.dup;
}
