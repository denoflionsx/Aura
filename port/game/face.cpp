// Faces that change (docs/modernization.md: Faces that change).
//
// The game's own faces change only in the streamed cutscenes: Kite's eyes there are materials of
// their own (MAT_kit_r_eye, MAT_kit_l_eye) whose texture coordinates each frame shift to one cell
// of an eye sheet (TEX_ckiteye1: open, half, closed, looking aside), and his cutscene head morphs
// between mouth shapes. The field's bodies have no such parts: their faces are painted on.
//
// A mod's body can have faces that change the first way: a material named FACE_EYES_<n> (in
// Blender; MAT_FACE_EYES_<n> in the file) draws one cell of an image of n cells side by side, the
// faces using it mapped to the first; FACE_MOUTH_<n> likewise. Before a model is drawn
// (ccModel::Draw) each such material's horizontal offset is set to a cell: eyes open (cell 0),
// blinking every few seconds through the middle cells to the last (closed); a mouth closed (cell
// 0) except while its character says something (a chat bubble over them, the game's own lines or
// another player's), when it moves through its cells. The offset is the material's own (ccMaterial
// u, in 1/4096 of the texture: what the game's material animations set), so both renderers draw it.
// Powers of two for n place the cells exactly (the builtin renderer keeps 1/256 steps).
#include "portability.h"
#include "system/libccs.h"
#include "system/libcc3d.h"
#include "source/common.h"
#include <string.h>
#include <stdlib.h>
#include <chrono>
#include <unordered_map>

namespace {

long long now_ms()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

unsigned int mix(unsigned int x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

// Kind of face material from its name: 1 eyes, 2 mouth (0 neither), its cell count in *cells.
int face_kind(const char* name, int* cells)
{
    int kind = 0;
    const char* rest = 0;
    if (strncmp(name, "MAT_FACE_EYES_", 14) == 0) {
        kind = 1, rest = name + 14;
    }
    else if (strncmp(name, "MAT_FACE_MOUTH_", 15) == 0) {
        kind = 2, rest = name + 15;
    }
    if (!kind) {
        return 0;
    }
    int n = atoi(rest);
    if (n < 2 || n > 16) {
        return 0;
    }
    *cells = n;
    return kind;
}

std::unordered_map<const ccModel*, long long> g_talking; // model -> until when (ms) its mouth moves

// The eyes' cell now: open, and every 2-6 seconds (each character its own rhythm) a blink of
// about 160 ms through the middle cells to the last.
int eye_cell(unsigned int seed, int cells, long long t)
{
    // Blinks fall at irregular times: the time in slots of 4 s, a blink at a pseudo-random
    // point of each slot (none in some).
    const long long slot_ms = 4000;
    long long slot = t / slot_ms;
    unsigned int h = mix(seed ^ static_cast<unsigned int>(slot) * 0x9e3779b9u);
    if (h % 5 == 0) {
        return 0; // (no blink this slot)
    }
    long long at = slot * slot_ms + (h >> 8) % (slot_ms - 400);
    long long into = t - at;
    const long long blink_ms = 160;
    if (into < 0 || into >= blink_ms) {
        return 0;
    }
    int closed = cells - 1;
    if (cells == 2) {
        return closed;
    }
    // Down through the middle cells, the last at the middle, back up.
    int steps = 2 * closed; // e.g. 3 cells: 0 1 2 1 (0)
    int k = static_cast<int>(into * steps / blink_ms);
    return k <= closed ? k : steps - k;
}

int mouth_cell(unsigned int seed, int cells, long long t)
{
    // A new shape about every 90 ms, any but the one before.
    long long step = t / 90;
    unsigned int h = mix(seed ^ static_cast<unsigned int>(step) * 0x85ebca6bu);
    return static_cast<int>(h % static_cast<unsigned int>(cells));
}

// IMOQ_TEST_FACE_TALK=1: every face's mouth moves all the time (to look at one without a chat).
bool talk_test()
{
    static const bool on = [] {
        const char* e = getenv("IMOQ_TEST_FACE_TALK");
        return e && *e && *e != '0';
    }();
    return on;
}

} // namespace

// libcc3d.cpp (ccModel::Draw): before a model is drawn, its face materials' offsets.
void PC_FaceUV(ccModel* m)
{
    if (!m || !m->mmat) {
        return;
    }
    long long t = -1;
    for (unsigned int i = 0; i < m->mmatNum; i++) {
        ccMaterial* mat = m->mmat[i].material;
        if (!mat || !mat->chunk || !mat->chunk->index) {
            continue;
        }
        const char* name = reinterpret_cast<const char*>(&mat->chunk->index->name);
        if (name[0] != 'M' || name[4] != 'F') {
            continue;
        }
        int cells = 0;
        int kind = face_kind(name, &cells);
        if (!kind) {
            continue;
        }
        if (t < 0) {
            t = now_ms();
        }
        unsigned int seed = mix(static_cast<unsigned int>(reinterpret_cast<uintptr_t>(m) >> 4));
        int cell = 0;
        if (kind == 1) {
            cell = eye_cell(seed, cells, t);
        }
        else if (talk_test()) {
            cell = mouth_cell(seed, cells, t);
        }
        else {
            auto it = g_talking.find(m);
            if (it != g_talking.end()) {
                if (t < it->second) {
                    cell = mouth_cell(seed, cells, t);
                }
                else {
                    g_talking.erase(it);
                }
            }
        }
        mat->u = static_cast<unsigned short>((cell * 4096 + cells / 2) / cells & 0xFFF);
    }
}

// message.cpp (ccChatMsg::OpenChat): character c says m (a chat bubble): its mouth moves for a
// time after its length (about 70 ms a character, between 0.6 and 4 seconds).
void PC_FaceSay(ccChar* c, const char* m)
{
    if (!c || !c->clump || !m) {
        return;
    }
    long long n = static_cast<long long>(strlen(m));
    long long until = now_ms() + (n * 70 < 600 ? 600 : n * 70 > 4000 ? 4000 : n * 70);
    ccClump* clump = c->clump;
    for (int k = 0; k < static_cast<int>(clump->objNum); k++) {
        ccCoord* o = clump->objTbl[k];
        if (o && o->ccstag == 0x100 && reinterpret_cast<ccObj*>(o)->model) {
            g_talking[reinterpret_cast<ccObj*>(o)->model] = until;
        }
    }
    if (g_talking.size() > 256) { // (models gone with their scenes: dropped once stale)
        long long t = now_ms();
        for (auto it = g_talking.begin(); it != g_talking.end();) {
            it = it->second < t ? g_talking.erase(it) : std::next(it);
        }
    }
}
