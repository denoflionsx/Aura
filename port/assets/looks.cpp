// See looks.h.
#include "assets/looks.h"
#include "assets/mod_bodies.h"
#include "assets/mod_weapons.h"
#include "assets/ccs.h"
#include "include/pc_loc.h"

#include "ps2/cdvd.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <tuple>
#include <memory>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>

#include <miniz.h>

extern "C" int imoq_mod_body(int i, char* file, int file_size, char* name, int name_size, int* base, int* cls); // mod_bodies.cpp
extern "C" int PC_DataOverride(const char* category_path, const char* name, unsigned int* lsn, unsigned int* size, int* flag); // ps2/cdvd.cpp

namespace assets::looks {

namespace {

using Bytes = std::vector<uint8_t>;

const char* const kBodyNames[kBodies] = {
    "ctu1body", "cbu3body", "cbu4body", "cbu2body", "chb2body", "cla1body", "cbu1body", "ctu3body", "cha1body",
    "cwm3body", "cwm1body", "ctu2body", "cbu5body", "cla2body", "cha2body", "chb1body", "cwm4body", "cwm2body",
};

std::string upper(std::string s)
{
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string body_path(int body)
{
    return "DATA/spc/" + upper(kBodyNames[body]) + ".CCS";
}

std::string voice_path(Kind kind, int bank)
{
    char b[64];
    std::snprintf(b, sizeof b, kind == kVoiceE ? "VOICE2_E/SPC%02d_E.BIN" : "VOICE2/SPC%02d.BIN", bank);
    return b;
}

uint32_t rd32(const Bytes& d, size_t at)
{
    if (at + 4 > d.size() || at + 4 < at) {
        throw std::runtime_error("cut short");
    }
    return d[at] | d[at + 1] << 8 | d[at + 2] << 16 | static_cast<uint32_t>(d[at + 3]) << 24;
}
void wr32(Bytes& o, uint32_t v)
{
    for (int k = 0; k < 4; k++) {
        o.push_back(static_cast<uint8_t>(v >> (8 * k)));
    }
}

// A DATA member as the game reads it (DATA.BIN's are gzipped on the disc).
Bytes plain(Bytes d)
{
    if (d.size() > 18 && d[0] == 0x1F && d[1] == 0x8B) {
        return gunzip_bytes(d);
    }
    return d;
}

bool read_base_body(int body, Bytes* out)
{
    Bytes d;
    if (!ps2::cdvd_read_base(body_path(body), &d)) {
        return false;
    }
    *out = plain(std::move(d));
    return true;
}

// ---- Blobs: a magic, the inflated size, then zlib ----

Bytes pack_blob(const char* magic, const Bytes& raw)
{
    mz_ulong len = mz_compressBound(static_cast<mz_ulong>(raw.size()));
    Bytes z(len);
    if (mz_compress2(z.data(), &len, raw.data(), static_cast<mz_ulong>(raw.size()), 9) != MZ_OK) {
        throw std::runtime_error("doesn't compress");
    }
    z.resize(len);
    Bytes out(magic, magic + 4);
    wr32(out, static_cast<uint32_t>(raw.size()));
    out.insert(out.end(), z.begin(), z.end());
    return out;
}

// Whether a packed blob is within the sizes a receiver takes, compressed and inflated.
bool fits(const Bytes& blob, Kind kind)
{
    return blob.size() <= kMaxBlob[kind] && rd32(blob, 4) <= kMaxRaw[kind];
}

// "a swap to cbu1, 2 textures" and the like (the overlay's words for a look)
std::string with_words(const std::string& what, const std::string& words)
{
    return words.empty() ? what : what.empty() ? words : PC_LocFormat(TR("look_files.what_and_words", "{0}, {1}"), { what, words });
}
std::string swap_words(const char* donor, const std::string& words)
{
    return with_words(PC_LocFormat(TR("look_files.a_swap_to", "a swap to {0}"), { std::string(donor, 4) }), words);
}
std::string model_words(const char* donor, const std::string& words) // (donor: nullptr, its own body's)
{
    return with_words(donor ? PC_LocFormat(TR("look_files.a_new_model_on", "a new model on {0}"), { std::string(donor, 4) }) : std::string(TR("look_files.a_new_model", "a new model")), words);
}
std::string new_body_words(const std::string& label, const std::string& what)
{
    return what.empty() ? PC_LocFormat(TR("look_files.a_new_body", "a new body, {0}"), { label }) : PC_LocFormat(TR("look_files.a_new_body_with", "a new body, {0}: {1}"), { label, what });
}
std::string voice_words(Kind kind, size_t bytes)
{
    return PC_LocFormat(kind == kVoiceE ? TR("look_files.english_voice_kb_changed", "English voice, {0} KB changed") : TR("look_files.japanese_voice_kb_changed", "Japanese voice, {0} KB changed"), { std::to_string((bytes + 1023) / 1024) });
}

std::string size_words(const Bytes& blob, Kind kind)
{
    auto kb = [](size_t n) { return std::to_string((n + 1023) / 1024); };
    return PC_LocFormat(TR("look_files.kb_compressed_of_kb_at_most", "{0} KB compressed of {1} KB at most, {2} KB inflated of {3} KB"), { kb(blob.size()), kb(kMaxBlob[kind]), kb(rd32(blob, 4)), kb(kMaxRaw[kind]) });
}

// The raw bytes, or throws (a wrong magic, a size past the kind's limit, bad compressed data).
Bytes unpack_blob(const char* magic, Kind kind, const Bytes& blob)
{
    if (blob.size() > kMaxBlob[kind]) {
        throw std::runtime_error("too large");
    }
    if (blob.size() < 8 || std::memcmp(blob.data(), magic, 4) != 0) {
        throw std::runtime_error("not a look of this kind");
    }
    uint32_t size = rd32(blob, 4);
    if (size > kMaxRaw[kind]) {
        throw std::runtime_error("too large once inflated");
    }
    Bytes raw(size);
    mz_ulong len = size;
    if (mz_uncompress(raw.data(), &len, blob.data() + 8, static_cast<mz_ulong>(blob.size() - 8)) != MZ_OK || len != size) {
        throw std::runtime_error("doesn't inflate");
    }
    return raw;
}

// ---- Bodies ----

// In a body look's donor byte: a mod's new body (it keeps its own colours: no recolouring). Games
// before it refuse these (no such donor), as they'd show them recoloured.
constexpr uint8_t kOwnColours = 0x80;

struct Repl {
    uint32_t ordinal; // the chunk's position in the file
    Bytes bytes;      // the whole chunk, its 8-byte header included
};

// file with every `from` (four bytes) in its header's and name table's names made `to`: the swap
// tools' rename (mods.cpp: make_swap_mod), done on the packed file. Names are only there.
Bytes rename_prefix(const Bytes& file, const std::string& from, const std::string& to)
{
    Bytes out = file;
    if (from.size() != to.size() || from == to) {
        return out;
    }
    for (const CcsChunk& c : ccs_chunks(file)) {
        if (c.kind != 0x0001 && c.kind != 0x0002) {
            continue;
        }
        for (size_t at = c.offset + 8; at + from.size() <= c.end; at++) {
            if (std::memcmp(&out[at], from.data(), from.size()) == 0) {
                std::memcpy(&out[at], to.data(), to.size());
                at += from.size() - 1;
            }
        }
    }
    return out;
}

// The file a body look starts from: body `donor`'s, named as `target`'s.
bool reference(int donor, int target, Bytes* out)
{
    Bytes d;
    if (!read_base_body(donor, &d)) {
        return false;
    }
    *out = rename_prefix(d, std::string(kBodyNames[donor], 4), std::string(kBodyNames[target], 4));
    return true;
}

// Whether chunk b (a replacement) may stand for chunk a (the reference's) at the same place: the
// same kind, size and chunk header; a texture's header and its mipmaps' headers the same (pixels
// free), a palette's header the same (colours free), a model of the same layout.
bool chunk_alike(const Bytes& a, const Bytes& b, uint16_t kind, std::string* why)
{
    if (a.size() != b.size() || a.size() < 8 || std::memcmp(a.data(), b.data(), 8) != 0) {
        *why = TR("look_files.a_chunk_of_a_different_size", "a chunk of a different size");
        return false;
    }
    auto same = [&](size_t from, size_t to) { return to <= a.size() && std::memcmp(&a[from], &b[from], to - from) == 0; };
    switch (kind) {
    case 0x0300: { // Texture: header (8 + 28), pixels, then each mipmap's 8-byte header and pixels
        if (a.size() < 36 || !same(0, 36)) {
            *why = TR("look_files.a_textures_header_differs", "a texture's header differs");
            return false;
        }
        size_t at = 36 + static_cast<size_t>(rd32(a, 32)) * 4;
        for (int i = 0; i < a[22]; i++) {
            if (!same(at, at + 8)) {
                *why = TR("look_files.a_textures_mipmap_header_differs", "a texture's mipmap header differs");
                return false;
            }
            at += 8 + static_cast<size_t>(rd32(a, at + 4)) * 4;
        }
        if (at != a.size()) {
            *why = TR("look_files.a_texture_doesnt_read", "a texture doesn't read");
            return false;
        }
        return true;
    }
    case 0x0400: // Clut: header (8 + 20), then the colours
        if (a.size() < 28 || !same(0, 28)) {
            *why = TR("look_files.a_palettes_header_differs", "a palette's header differs");
            return false;
        }
        return true;
    case 0x0800: {
        Bytes pa(a.begin() + 8, a.end()), pb(b.begin() + 8, b.end());
        std::string w;
        if (!ccs_model_same_layout(pa, pb, &w)) {
            *why = PC_LocFormat(TR("look_files.a_models_layout_differs", "a model's layout differs ({0})"), { w });
            return false;
        }
        return true;
    }
    default:
        *why = TR("look_files.a_chunk_other_than_a_model", "a chunk other than a model, texture or palette differs");
        return false;
    }
}

Bytes chunk_bytes(const Bytes& file, const CcsChunk& c)
{
    return Bytes(file.data() + c.offset, file.data() + c.end);
}

// mod as replacements of ref's chunks, or false with *why.
bool body_diff(const Bytes& ref, const Bytes& mod, std::vector<Repl>* out, std::string* why)
{
    std::vector<CcsChunk> cr, cm;
    try {
        cr = ccs_chunks(ref);
        cm = ccs_chunks(mod);
    }
    catch (const std::exception& e) {
        *why = PC_LocFormat(TR("look_files.doesnt_read", "doesn't read: {0}"), { e.what() });
        return false;
    }
    if (cr.size() != cm.size()) {
        *why = TR("look_files.a_different_set_of_chunks", "a different set of chunks");
        return false;
    }
    out->clear();
    for (size_t i = 0; i < cr.size(); i++) {
        if (cr[i].kind != cm[i].kind) {
            *why = TR("look_files.a_different_set_of_chunks", "a different set of chunks");
            return false;
        }
        Bytes a = chunk_bytes(ref, cr[i]), b = chunk_bytes(mod, cm[i]);
        if (a == b) {
            continue;
        }
        if (!chunk_alike(a, b, cr[i].kind, why)) {
            return false;
        }
        out->push_back({ static_cast<uint32_t>(i), std::move(b) });
    }
    return true;
}

// ref with the replacements, each checked against the chunk it replaces; false with *why.
bool body_apply(const Bytes& ref, const std::vector<Repl>& repl, Bytes* out, std::string* why)
{
    std::vector<CcsChunk> cr = ccs_chunks(ref);
    std::vector<const Bytes*> with(cr.size(), nullptr);
    for (const Repl& r : repl) {
        if (r.ordinal >= cr.size() || with[r.ordinal]) {
            *why = TR("look_files.a_replacement_for_no_chunk_or", "a replacement for no chunk, or twice for one");
            return false;
        }
        if (!chunk_alike(chunk_bytes(ref, cr[r.ordinal]), r.bytes, cr[r.ordinal].kind, why)) {
            return false;
        }
        with[r.ordinal] = &r.bytes;
    }
    out->clear();
    out->reserve(ref.size());
    for (size_t i = 0; i < cr.size(); i++) {
        if (with[i]) {
            out->insert(out->end(), with[i]->begin(), with[i]->end());
        }
        else {
            out->insert(out->end(), ref.data() + cr[i].offset, ref.data() + cr[i].end);
        }
    }
    ccs_chunks(*out); // (reads as a whole, as the reference does: throws otherwise)
    return true;
}

// ---- Whole models (ILB2) ----
//
// A body whose models don't keep the game's layout (a new mesh: other vertex counts, other parts,
// materials of its own) is sent as the reference file's chunks, each kept or replaced in place,
// plus new materials, textures and palettes inserted among the file's own (Repl::ordinal with
// kInsert: after that chunk). The skeleton, the motions and everything else stay the receiver's.
// What changes is checked against what the game's loader trusts (libccs2.cpp: every index used
// unchecked, texture data copied by its own count, palettes into a 256-entry table, a vertex's
// bone weights into a 128-row scratch table, a model's packet size estimated then halted on).

constexpr uint32_t kInsert = 0x80000000u;
constexpr uint32_t kMaxNewNames = 192;
constexpr uint32_t kMaxSkinVertices = 65536; // (a part's; the decoder takes any number since its transfer tables grow, and kMaxRaw bounds the whole)
constexpr int kMaxRun = 4;                   // bone weights per vertex
constexpr uint32_t kMaxParts = 64;

uint16_t rd16(const Bytes& d, size_t at)
{
    if (at + 2 > d.size() || at + 2 < at) {
        throw std::runtime_error("cut short");
    }
    return static_cast<uint16_t>(d[at] | d[at + 1] << 8);
}

float rdf(const Bytes& d, size_t at)
{
    uint32_t v = rd32(d, at);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}

bool full_kind(uint16_t k) // a chunk kind a whole-model look may replace
{
    return k == 0x0002 || k == 0x0200 || k == 0x0300 || k == 0x0400 || k == 0x0800 || k == 0x0700;
}

// A body's motions (Anime chunks) as the game's loader reads them (libccs.cpp: ConvLCNum2ALCNum,
// anmctrl.cpp: the controllers' SetCtrl): entries parsed by their kind alone, a keyed track's key
// count trusted for an allocation and for reading, every target a chunk number used unchecked
// (AnimationSlots::Get throws past the table), and the walk ending only at a frame marker of
// 0xFFFFFF00 or more. What a replacement motion may hold: frame markers, object controllers (0x0102:
// position, rotation, scale, alpha; fixed or keyed) on the bones the reference's own motions move,
// and notes (0x0108) the reference's motions have; every size exact, every number finite.
struct MotionRules {
    std::set<uint32_t> targets;                         // the bones the reference's motions move
    std::set<std::tuple<uint32_t, uint32_t, uint32_t>> notes; // its notes: target, event, param
};
constexpr uint32_t kMaxMotionFrames = 4096;
constexpr uint32_t kMaxMotionKeys = 4096;

// Calls each(kind, tag, body offset, body words) over a motion payload's entries; false if they
// don't walk to the payload's end exactly.
template <typename F>
bool motion_walk(const Bytes& p, F each)
{
    if (p.size() < 12 || rd32(p, 8) != (p.size() - 12) / 4 || p.size() % 4) {
        return false;
    }
    size_t at = 12;
    while (at < p.size()) {
        if (at + 8 > p.size()) {
            return false;
        }
        uint16_t kind = rd16(p, at), tag = rd16(p, at + 2);
        uint32_t words = rd32(p, at + 4);
        if (words > (p.size() - at - 8) / 4) {
            return false;
        }
        if (!each(kind, tag, at + 8, words)) {
            return false;
        }
        at += 8 + static_cast<size_t>(words) * 4;
    }
    return true;
}

MotionRules motion_rules(const Bytes& ref)
{
    MotionRules r;
    for (const CcsChunk& c : ccs_chunks(ref)) {
        if (c.kind != 0x0700) {
            continue;
        }
        Bytes p(ref.data() + c.offset + 8, ref.data() + c.end);
        motion_walk(p, [&](uint16_t kind, uint16_t, size_t at, uint32_t words) {
            if (kind == 0x0102 && words >= 2) {
                r.targets.insert(rd32(p, at));
            }
            else if (kind == 0x0108 && words == 3) {
                r.notes.insert({ rd32(p, at), rd32(p, at + 4), rd32(p, at + 8) });
            }
            return true;
        });
    }
    return r;
}

// Whether motion chunk b (a whole chunk, header included) may stand for a (the reference's at the
// same place: the same name), or false with *why.
bool motion_ok(const Bytes& a, const Bytes& b, const MotionRules& rules, std::string* why)
{
    auto fail = [&](const char* w) {
        *why = std::string("a motion ") + w;
        return false;
    };
    if (b.size() < 20 || a.size() < 20 || std::memcmp(a.data(), b.data(), 2) != 0 || rd32(a, 8) != rd32(b, 8)) {
        return fail("of another name");
    }
    Bytes p(b.begin() + 8, b.end());
    if (rd32(b, 4) != p.size() / 4) {
        return fail("cut short");
    }
    uint32_t frames = rd32(p, 4);
    if (frames == 0 || frames > kMaxMotionFrames) {
        return fail("of too many frames");
    }
    auto finite_at = [&](size_t at) {
        float f = rdf(p, at);
        return std::isfinite(f) && std::fabs(f) < 1.0e6f;
    };
    bool ended = false;
    const char* bad = nullptr;
    bool walked = motion_walk(p, [&](uint16_t kind, uint16_t tag, size_t at, uint32_t words) {
        if (ended) {
            bad = "with entries after its end";
            return false;
        }
        if (tag != 0xCCCC) {
            bad = "entry of another tag";
            return false;
        }
        if (kind == 0xFF01) { // a frame marker
            if (words != 1) {
                bad = "frame marker of another size";
                return false;
            }
            uint32_t f = rd32(p, at);
            if (f >= 0xFFFFFF00u) {
                ended = true;
                return true;
            }
            return true; // (frames in any order: the game's frame table is held to frameMax)
        }
        if (kind == 0x0108) { // a note: target, event, param
            if (words != 3 || !rules.notes.count({ rd32(p, at), rd32(p, at + 4), rd32(p, at + 8) })) {
                bad = "note the game's motions don't have";
                return false;
            }
            return true;
        }
        if (kind != 0x0102 || words < 2) {
            bad = "entry other than a frame, a bone's controller or a note";
            return false;
        }
        uint32_t target = rd32(p, at), flags = rd32(p, at + 4);
        if (!rules.targets.count(target)) {
            bad = "controller on something other than the body's bones";
            return false;
        }
        if (flags >> 12) {
            bad = "controller of unknown tracks";
            return false;
        }
        size_t end = at + static_cast<size_t>(words) * 4, cur = at + 8;
        static const int kValues[4] = { 3, 3, 3, 1 }; // position, rotation, scale, alpha
        for (int t = 0; t < 4; t++) {
            uint32_t mode = (flags >> (t * 3)) & 7;
            size_t width = static_cast<size_t>(kValues[t]) * 4;
            if (mode == 0) {
                continue;
            }
            if (mode == 1) {
                if (cur + width > end) {
                    bad = "controller cut short";
                    return false;
                }
                for (int v = 0; v < kValues[t]; v++) {
                    if (!finite_at(cur + v * 4u)) {
                        bad = "with a number that isn't finite";
                        return false;
                    }
                }
                cur += width;
                continue;
            }
            if (mode != 2 || cur + 4 > end) {
                bad = "controller of an unknown mode";
                return false;
            }
            uint32_t n = rd32(p, cur);
            cur += 4;
            if (n == 0 || n > kMaxMotionKeys || n > (end - cur) / (4 + width)) {
                bad = "track of no keys, too many, or more than it holds";
                return false;
            }
            for (uint32_t k = 0; k < n; k++) {
                // (keys in any order, as the game's own motions have them: the reader's walk
                // ends at the key it appends at frameMax, or at a wrapped time)
                if (rd32(p, cur) > 0xFFFFFFu) {
                    bad = "track with a key past the frames' range";
                    return false;
                }
                for (int v = 0; v < kValues[t]; v++) {
                    if (!finite_at(cur + 4 + v * 4u)) {
                        bad = "with a number that isn't finite";
                        return false;
                    }
                }
                cur += 4 + width;
            }
        }
        if (cur != end) {
            bad = "controller with bytes after its tracks";
            return false;
        }
        return true;
    });
    if (!walked) {
        return fail(bad ? bad : "whose entries don't read");
    }
    if (!ended) {
        return fail("with no end");
    }
    return true;
}
bool new_kind(uint16_t k) // ... or add
{
    return k == 0x0200 || k == 0x0300 || k == 0x0400;
}

// mod as the reference's chunks kept, replaced or with new ones after them, or false with *why.
bool full_diff(const Bytes& ref, const Bytes& mod, std::vector<Repl>* out, std::string* why)
{
    std::vector<CcsChunk> cr, cm;
    try {
        cr = ccs_chunks(ref);
        cm = ccs_chunks(mod);
    }
    catch (const std::exception& e) {
        *why = PC_LocFormat(TR("look_files.doesnt_read", "doesn't read: {0}"), { e.what() });
        return false;
    }
    out->clear();
    size_t i = 0;
    for (size_t j = 0; j < cm.size(); j++) {
        Bytes b = chunk_bytes(mod, cm[j]);
        if (i < cr.size() && cr[i].kind == cm[j].kind) {
            if (chunk_bytes(ref, cr[i]) != b) {
                if (!full_kind(cr[i].kind)) {
                    char k[64];
                    std::snprintf(k, sizeof k, " (chunk %zu, kind 0x%04x)", i, cr[i].kind);
                    *why = std::string("a chunk other than a model, material, texture, palette, motion or the name table differs") + k;
                    return false;
                }
                out->push_back({ static_cast<uint32_t>(i), std::move(b) });
            }
            i++;
            continue;
        }
        if (i > 0 && new_kind(cm[j].kind)) {
            out->push_back({ static_cast<uint32_t>(i - 1) | kInsert, std::move(b) });
            continue;
        }
        *why = TR("look_files.a_different_set_of_chunks", "a different set of chunks");
        return false;
    }
    if (i != cr.size()) {
        *why = TR("look_files.a_different_set_of_chunks", "a different set of chunks");
        return false;
    }
    return true;
}

struct FileNames {
    uint32_t files = 0, objects = 0;
    size_t base = 0; // where the object slots start in the payload
};

FileNames read_names(const Bytes& payload)
{
    FileNames n;
    n.files = rd32(payload, 0);
    n.objects = rd32(payload, 4);
    if (n.files > 4096 || n.objects > 65536) {
        throw std::runtime_error("a name table too large");
    }
    n.base = 8 + static_cast<size_t>(n.files) * 32;
    return n;
}

// The texture area's pages a texture or palette at x, y takes (as gltf.cpp places them): a
// palette's bytes, a texture's whole pages of its format's shape (gs_texture_pages).
constexpr int kBodyPages = 448; // (x 896, y 0: the first page of a body's textures)

bool area_pages(uint32_t x, uint32_t y, int count, std::pair<int, int>* out)
{
    if (x < 0x300 || x >= 0x400 || y >= 1024) {
        return false;
    }
    int first = static_cast<int>(y / 32 + x / 64 * 32);
    *out = { first, first + count };
    return out->second <= 512;
}

// The pages of a Texture (0x0300) or Clut (0x0400) chunk's payload p.
int chunk_pages(uint16_t kind, const uint8_t* p)
{
    if (kind == 0x0300) {
        return gs_texture_pages(p[13], 1LL << (p[16] & 15), 1LL << (p[17] & 15));
    }
    size_t bytes = static_cast<size_t>(p[16] | p[17] << 8 | p[18] << 16 | static_cast<uint32_t>(p[19]) << 24) * 4;
    return static_cast<int>((bytes + 8191) / 8192);
}

// Whether the file `out` (ref with whole-model replacements and additions; `changed` marks its
// chunks that aren't ref's own) is one the game reads safely, or false with *why.
bool full_check(const Bytes& ref, const Bytes& out, const std::vector<bool>& changed, std::string* why)
{
    std::vector<CcsChunk> cr = ccs_chunks(ref), co = ccs_chunks(out);
    auto payload = [](const Bytes& file, const CcsChunk& c) {
        return Bytes(file.data() + c.offset + 8, file.data() + c.end);
    };
    auto fail = [&](const std::string& w) {
        *why = w;
        return false;
    };
    // The name table: the reference's, perhaps with new names after its own.
    const CcsChunk* ri = nullptr;
    const CcsChunk* oi = nullptr;
    for (const CcsChunk& c : cr) {
        if (c.kind == 0x0002) {
            ri = &c;
        }
    }
    for (const CcsChunk& c : co) {
        if (c.kind == 0x0002) {
            oi = oi ? (fail("two name tables"), nullptr) : &c;
            if (!oi) {
                return false;
            }
        }
    }
    if (!ri || !oi) {
        return fail("no name table");
    }
    Bytes rn = payload(ref, *ri), on = payload(out, *oi);
    FileNames fr = read_names(rn), fo = read_names(on);
    if (fo.files != fr.files || fo.objects < fr.objects || fo.objects > fr.objects + kMaxNewNames ||
        on.size() != fo.base + static_cast<size_t>(fo.objects) * 32 || on.size() < rn.size() ||
        std::memcmp(on.data(), rn.data(), 4) != 0 || // (the counts' second, the objects', grows)
        std::memcmp(on.data() + 8, rn.data() + 8, fr.base - 8 + static_cast<size_t>(fr.objects) * 32) != 0) {
        return fail("a name table other than the game's with new names after it");
    }
    std::set<std::string> names;
    auto name_at = [&](uint32_t i) {
        const uint8_t* s = &on[fo.base + static_cast<size_t>(i) * 32];
        return std::string(reinterpret_cast<const char*>(s), strnlen(reinterpret_cast<const char*>(s), 30));
    };
    for (uint32_t i = 0; i < fr.objects; i++) {
        names.insert(name_at(i));
    }
    for (uint32_t i = fr.objects; i < fo.objects; i++) {
        const uint8_t* s = &on[fo.base + static_cast<size_t>(i) * 32];
        std::string n = name_at(i);
        bool ok = n.size() > 4 && n.size() < 30 && (!n.compare(0, 4, "MAT_") || !n.compare(0, 4, "TEX_") || !n.compare(0, 4, "CLT_"));
        for (char ch : n) {
            ok = ok && (std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '-' || ch == '.' || ch == ' ');
        }
        for (size_t k = n.size(); k < 30; k++) {
            ok = ok && s[k] == 0;
        }
        if (!ok || rd16(on, fo.base + static_cast<size_t>(i) * 32 + 30) >= fo.files || !names.insert(n).second) {
            return fail("a new name that isn't MAT_, TEX_ or CLT_ and new, or names no file");
        }
    }
    // What defines each name, and the one clump (the body's skeleton).
    std::map<uint32_t, uint16_t> defined; // name -> the kind of the chunk defining it
    uint32_t bones = 0;
    int clumps = 0;
    std::vector<uint32_t> blts; // the blit groups the game's textures and palettes use
    for (size_t k = 0; k < co.size(); k++) {
        const CcsChunk& c = co[k];
        if (c.kind == 0x0900) {
            Bytes p = payload(out, c);
            bones = rd32(p, 4);
            clumps++;
        }
        if (c.kind != 0x0200 && c.kind != 0x0300 && c.kind != 0x0400 && c.kind != 0x0800) {
            continue;
        }
        Bytes p = payload(out, c);
        uint32_t idx = rd32(p, 0);
        if (idx == 0 || idx >= fo.objects) {
            if (changed[k]) {
                return fail("a chunk naming no name");
            }
            continue;
        }
        auto [at, fresh] = defined.emplace(idx, c.kind);
        if (!fresh && changed[k]) {
            return fail("a name defined twice");
        }
        if (!changed[k] && (c.kind == 0x0300 || c.kind == 0x0400)) {
            blts.push_back(rd32(p, c.kind == 0x0300 ? 8 : 4));
        }
    }
    if (clumps != 1 || bones == 0 || bones > 64) {
        return fail("not one skeleton of at most 64 bones");
    }
    auto is = [&](uint32_t idx, uint16_t kind) {
        auto it = defined.find(idx);
        return it != defined.end() && it->second == kind;
    };
    auto blt_ok = [&](uint32_t b) { return b == 0 || std::find(blts.begin(), blts.end(), b) != blts.end(); };
    std::vector<std::pair<int, int>> spans; // texture-area pages: every texture's and palette's
    std::vector<size_t> span_owner;
    // The reference's chunks by kind and name, for what a replacement must keep.
    std::map<std::pair<uint16_t, uint32_t>, Bytes> ref_by_name;
    for (const CcsChunk& c : cr) {
        if (c.kind == 0x0200 || c.kind == 0x0300 || c.kind == 0x0400 || c.kind == 0x0800) {
            Bytes p = payload(ref, c);
            ref_by_name[{ c.kind, rd32(p, 0) }] = p;
        }
    }
    for (size_t k = 0; k < co.size(); k++) {
        const CcsChunk& c = co[k];
        if (c.kind != 0x0300 && c.kind != 0x0400) {
            continue;
        }
        Bytes p = payload(out, c);
        uint32_t x, y;
        if (c.kind == 0x0300) {
            if (p.size() < 28) {
                return fail("a texture cut short");
            }
            x = rd16(p, 20);
            y = rd16(p, 22);
        }
        else {
            if (p.size() < 20) {
                return fail("a palette cut short");
            }
            x = rd16(p, 12);
            y = rd16(p, 14);
        }
        std::pair<int, int> span;
        if (!area_pages(x, y, chunk_pages(c.kind, p.data()), &span)) {
            if (changed[k]) {
                return fail("a texture or palette outside the texture area");
            }
            continue;
        }
        // Columns x 768-895 hold the particle effects' and the font's textures, which stay there
        // (uploaded once); a body's textures go from x 896 on (the disc's bodies' all do), which
        // are uploaded again before each body is drawn. One moved or added must keep to them.
        if (changed[k] && span.first < kBodyPages) {
            auto it = ref_by_name.find({ c.kind, rd32(p, 0) });
            bool same_place = it != ref_by_name.end() && it->second.size() >= (c.kind == 0x0300 ? 24u : 16u) &&
                rd16(it->second, c.kind == 0x0300 ? 20 : 12) == x && rd16(it->second, c.kind == 0x0300 ? 22 : 14) == y;
            if (!same_place) {
                return fail("a texture or palette below x 896, over the effects' textures");
            }
        }
        spans.push_back(span);
        span_owner.push_back(k);
    }
    for (size_t a = 0; a < spans.size(); a++) {
        for (size_t b = 0; b < spans.size(); b++) {
            if (a != b && changed[span_owner[a]] && spans[a].first < spans[b].second && spans[b].first < spans[a].second) {
                return fail("a new texture or palette over another's pages");
            }
        }
    }
    for (size_t k = 0; k < co.size(); k++) {
        if (!changed[k] || co[k].kind == 0x0002 || co[k].kind == 0x0700) {
            continue; // (a motion: held to its own by full_apply, motion_alike)
        }
        const CcsChunk& c = co[k];
        Bytes p = payload(out, c);
        uint32_t idx = rd32(p, 0);
        auto ref_it = ref_by_name.find({ c.kind, idx });
        bool replaces = ref_it != ref_by_name.end();
        if (!replaces && (c.kind == 0x0800 || idx < fr.objects)) {
            return fail(c.kind == 0x0800 ? "a model the game's body doesn't have" : "a new chunk under one of the game's names");
        }
        if (replaces && ref_it->second.size() == p.size() && c.kind != 0x0800) {
            Bytes a(8), b(8);
            a.insert(a.end(), ref_it->second.begin(), ref_it->second.end());
            b.insert(b.end(), p.begin(), p.end());
            std::memcpy(a.data(), &out[c.offset], 8);
            std::memcpy(b.data(), &out[c.offset], 8);
            std::string w;
            if (chunk_alike(a, b, c.kind, &w)) { // (pixels or colours only: as an ILB1 look)
                continue;
            }
        }
        if (c.kind == 0x0200) { // Material: name, texture, alpha, crop
            float alpha = p.size() == 16 ? rdf(p, 8) : -1.0f;
            uint32_t tex = rd32(p, 4);
            if (p.size() != 16 || !(alpha >= 0.0f && alpha <= 1.0f) || (tex != 0 && !is(tex, 0x0300))) {
                return fail("a material that doesn't read or names no texture");
            }
        }
        else if (c.kind == 0x0300) { // Texture: name, palette, blit group, flag psm mipmaps aref tw th, pad, x y size data
            uint32_t clut = rd32(p, 4), blt = rd32(p, 8);
            uint8_t psm = p[13], mip = p[14], tw = p[16], th = p[17];
            // 8- or 4-bit with a palette, or 32-bit (psm 0) with none (palette 0: the game draws
            // it without one); 8 to 512 pixels a side (what fits is the pages' check above).
            bool indexed = psm == 0x13 || psm == 0x14;
            bool ok = (indexed ? is(clut, 0x0400) : psm == 0x00 && clut == 0) && mip == 0 && tw >= 3 && tw <= 9 && th >= 3 && th <= 9 && blt_ok(blt);
            uint32_t bits = psm == 0x13 ? 8u : psm == 0x14 ? 4u : 32u;
            uint32_t words = ok ? ((1u << tw) * (1u << th) * bits + 127) / 128 * 4 : 0;
            if (!ok || rd32(p, 24) != words || p.size() != 28 + static_cast<size_t>(words) * 4) {
                return fail("a texture other than an 8- or 4-bit one with a palette or a 32-bit one, 8 to 512 pixels a side");
            }
        }
        else if (c.kind == 0x0400) { // Clut: name, blit group, flag cpsm pad, x y, count, colours
            uint32_t count = rd32(p, 16);
            if ((count != 16 && count != 256) || p[9] != 0 || !blt_ok(rd32(p, 4)) || p.size() != 20 + static_cast<size_t>(count) * 4) {
                return fail("a palette other than 16 or 256 colours");
            }
        }
        else if (c.kind == 0x0800) { // Model: kept kind; each part's material, bones and counts checked
            const Bytes& rp = ref_it->second;
            if (p.size() < 20 || rp.size() < 20) {
                return fail("a model cut short");
            }
            uint16_t kind = rd16(p, 8), parts = rd16(p, 10);
            float scale = rdf(p, 4);
            if (kind != rd16(rp, 8) || rd32(p, 16) != rd32(rp, 16)) {
                return fail("a model of another kind");
            }
            if ((kind & 6) != 4) { // (the decoder reads a part as skinned only so)
                Bytes a = rp, b = p;
                std::string w;
                if (!ccs_model_same_layout(a, b, &w)) {
                    return fail("a model other than a skinned one changes layout (" + w + ")");
                }
                continue;
            }
            if (!(scale > 0.0f && scale < 1.0e6f) || parts == 0 || parts > kMaxParts) {
                return fail("a model's scale or part count out of range");
            }
            size_t at = 20;
            for (uint16_t part = 0; part < parts; part++) {
                uint32_t material = rd32(p, at), vertices = rd32(p, at + 4), offsets = rd32(p, at + 8);
                at += 12;
                if (!is(material, 0x0200)) {
                    return fail("a model part naming no material");
                }
                if (offsets == 0) { // rigid: its bone, positions (padded to 4), normals, texture coordinates
                    uint32_t parent = rd32(p, at);
                    at += 4;
                    if (parent >= bones || vertices == 0 || vertices > 65535) {
                        return fail("a rigid part on no bone, or of no vertices");
                    }
                    at += (static_cast<size_t>(vertices) * 6 + 3) / 4 * 4 + static_cast<size_t>(vertices) * 8;
                    if (at > p.size()) {
                        return fail("a model cut short");
                    }
                    continue;
                }
                // skinned: weight rows (x y z, pow:9 flag:1 bone:6), a normal per row, a texture coordinate per vertex
                if (vertices == 0) {
                    return fail("a skinned part of no vertices");
                }
                if (vertices > kMaxSkinVertices) {
                    return fail("a skinned part of " + std::to_string(vertices) + " vertices (as triangle strips), " + std::to_string(kMaxSkinVertices) +
                        " at most: give some of its faces another material, which makes them a part of their own");
                }
                if (offsets > vertices * static_cast<uint32_t>(kMaxRun)) {
                    return fail("a skinned part with more than " + std::to_string(kMaxRun) + " bone weights on a vertex");
                }
                if (at + static_cast<size_t>(offsets) * 12 + static_cast<size_t>(vertices) * 4 > p.size()) {
                    return fail("a model cut short");
                }
                std::vector<uint8_t> flags(offsets);
                uint32_t runs = 0;
                int run = 0;
                for (uint32_t r = 0; r < offsets; r++) {
                    uint16_t w = rd16(p, at + static_cast<size_t>(r) * 8 + 6);
                    flags[r] = (w >> 9) & 1;
                    if ((w >> 10) >= bones || ++run > kMaxRun) {
                        return fail("a vertex weighted to no bone, or to too many");
                    }
                    if (flags[r]) {
                        runs++;
                        run = 0;
                    }
                }
                if (runs != vertices || !flags.back()) {
                    return fail("a skinned part's weights don't match its vertices");
                }
                // The decoder's transfers (Decode_Mmat02), run as it runs them: its estimate must hold.
                uint32_t left = offsets, carried = 0, tonum = 0, tvnum = 0, r = 0, words = 0;
                for (bool done = false; !done;) {
                    for (;;) {
                        if (!carried) {
                            bool flag;
                            do {
                                flag = flags[r++] != 0; // (in range: the last row ends a run)
                                left--;
                                carried++;
                                tonum++;
                            } while (!flag);
                        }
                        else {
                            tvnum = 0;
                            tonum = carried;
                        }
                        if (tonum * 3 + 1 + tvnum * 3 > 248) {
                            tonum -= carried;
                            break;
                        }
                        tvnum++;
                        carried = 0;
                        if (!left) {
                            done = true;
                            break;
                        }
                    }
                    if (tonum + carried > 128) { // (its scratch table of rows)
                        return fail("a skinned part too large to decode");
                    }
                    words += tvnum + 13 + (tonum + 1 + ((tonum * 3 + 1) / 2 + 6 + tonum * 3));
                }
                uint32_t size = vertices + 13 + (offsets + 1 + ((offsets * 3 + 1) / 2 + 6 + offsets * 3));
                size += ((offsets * 3 + 1 + vertices * 3) / 248 + 1) * 20;
                size = size * 11 / 10;
                size = (size + 3) & ~3u;
                if ((words + 3) / 4 > size / 4) {
                    return fail("a skinned part the decoder would size wrongly");
                }
                at += static_cast<size_t>(offsets) * 12 + static_cast<size_t>(vertices) * 4;
            }
            if (at != p.size()) {
                return fail("a model with bytes after its parts");
            }
        }
    }
    return true;
}

// ref with whole-model replacements and additions, checked; false with *why.
bool full_apply(const Bytes& ref, const std::vector<Repl>& repl, Bytes* out, std::string* why)
{
    std::vector<CcsChunk> cr = ccs_chunks(ref);
    std::vector<const Bytes*> with(cr.size(), nullptr);
    std::vector<std::vector<const Bytes*>> after(cr.size());
    size_t added = 0;
    std::unique_ptr<MotionRules> rules; // (worked out at the first motion replaced)
    for (const Repl& r : repl) {
        uint32_t i = r.ordinal & ~kInsert;
        uint16_t k = r.bytes.size() >= 8 ? static_cast<uint16_t>(r.bytes[0] | r.bytes[1] << 8) : 0;
        if (i >= cr.size()) {
            *why = TR("look_files.a_change_to_no_chunk", "a change to no chunk");
            return false;
        }
        if (r.ordinal & kInsert) {
            uint16_t anchor = after[i].empty() ? cr[i].kind : 0x0200;
            if (!new_kind(k) || !new_kind(anchor) || ++added > 3 * kMaxNewNames) {
                *why = TR("look_files.a_new_chunk_other_than_a", "a new chunk other than a material, texture or palette among the file's own");
                return false;
            }
            after[i].push_back(&r.bytes);
            continue;
        }
        if (with[i] || k != cr[i].kind || !full_kind(k) || !after[i].empty()) {
            *why = TR("look_files.a_replacement_of_another_kind_out", "a replacement of another kind, out of order, or twice for one chunk");
            return false;
        }
        if (k == 0x0700) {
            if (!rules) {
                rules = std::make_unique<MotionRules>(motion_rules(ref));
            }
            if (!motion_ok(chunk_bytes(ref, cr[i]), r.bytes, *rules, why)) {
                return false;
            }
        }
        with[i] = &r.bytes;
    }
    out->clear();
    std::vector<bool> changed;
    for (size_t i = 0; i < cr.size(); i++) {
        if (with[i]) {
            out->insert(out->end(), with[i]->begin(), with[i]->end());
        }
        else {
            out->insert(out->end(), ref.data() + cr[i].offset, ref.data() + cr[i].end);
        }
        changed.push_back(with[i] != nullptr);
        for (const Bytes* b : after[i]) {
            out->insert(out->end(), b->begin(), b->end());
            changed.push_back(true);
        }
    }
    try {
        if (ccs_chunks(*out).size() != changed.size()) {
            *why = TR("look_files.chunks_that_dont_read_as_chunks", "chunks that don't read as chunks");
            return false;
        }
        return full_check(ref, *out, changed, why);
    }
    catch (const std::exception& e) {
        *why = PC_LocFormat(TR("look_files.doesnt_read", "doesn't read: {0}"), { e.what() });
        return false;
    }
}

Bytes body_raw(int target, int donor, const std::vector<Repl>& repl)
{
    Bytes raw = { static_cast<uint8_t>(target), static_cast<uint8_t>(donor) };
    raw.push_back(static_cast<uint8_t>(repl.size()));
    raw.push_back(static_cast<uint8_t>(repl.size() >> 8));
    for (const Repl& r : repl) {
        wr32(raw, r.ordinal);
        wr32(raw, static_cast<uint32_t>(r.bytes.size()));
        raw.insert(raw.end(), r.bytes.begin(), r.bytes.end());
    }
    return raw;
}

void body_parse(const Bytes& raw, int* target, int* donor, std::vector<Repl>* repl)
{
    if (raw.size() < 4) {
        throw std::runtime_error("cut short");
    }
    *target = raw[0];
    *donor = raw[1];
    size_t count = raw[2] | raw[3] << 8, at = 4;
    repl->clear();
    for (size_t i = 0; i < count; i++) {
        uint32_t ordinal = rd32(raw, at), size = rd32(raw, at + 4);
        at += 8;
        if (size > raw.size() - at) {
            throw std::runtime_error("cut short");
        }
        repl->push_back({ ordinal, Bytes(raw.data() + at, raw.data() + at + size) });
        at += size;
    }
    if (at != raw.size()) {
        throw std::runtime_error("bytes after the end");
    }
}

std::string repl_words(const Bytes& ref, const std::vector<Repl>& repl)
{
    int tex = 0, pal = 0, mdl = 0, mat = 0, anm = 0;
    std::vector<CcsChunk> cr;
    try {
        cr = ccs_chunks(ref);
    }
    catch (const std::exception&) {
    }
    for (const Repl& r : repl) {
        uint16_t k = r.bytes.size() >= 2 ? static_cast<uint16_t>(r.bytes[0] | r.bytes[1] << 8) : 0;
        if (k == 0x0002) {
            continue;
        }
        (k == 0x0300 ? tex : k == 0x0400 ? pal : k == 0x0200 ? mat : k == 0x0700 ? anm : mdl)++;
    }
    std::string s;
    auto add = [&](int n, const char* one, const char* many) {
        if (n) {
            s += (s.empty() ? "" : ", ") + PC_LocFormat(n == 1 ? one : many, { std::to_string(n) });
        }
    };
    add(tex, TR("look_files.texture", "{0} texture"), TR("look_files.textures", "{0} textures"));
    add(pal, TR("look_files.palette", "{0} palette"), TR("look_files.palettes", "{0} palettes"));
    add(mdl, TR("look_files.model", "{0} model"), TR("look_files.models", "{0} models"));
    add(mat, TR("look_files.material", "{0} material"), TR("look_files.materials", "{0} materials"));
    add(anm, TR("look_files.motion", "{0} motion"), TR("look_files.motions", "{0} motions"));
    return s;
}

// The header's name (its stream's: the game finds a loaded file by it) made `name`.
void set_stream_name(Bytes& file, const std::string& name)
{
    for (const CcsChunk& c : ccs_chunks(file)) {
        if (c.kind == 0x0001) {
            if (c.end < c.offset + 8 + 36 || std::memcmp(&file[c.offset + 8], "CCSF", 4) != 0) {
                throw std::runtime_error("no header");
            }
            std::memset(&file[c.offset + 12], 0, 32);
            std::memcpy(&file[c.offset + 12], name.data(), std::min<size_t>(name.size(), 31));
            return;
        }
    }
    throw std::runtime_error("no header");
}

// body's look: mod (a body file named as body's) as one of the game's bodies with chunks changed or
// added. own_colours: a mod's new body (bodies.json) standing in for body, whose textures aren't the
// cast's: the game doesn't recolour it (appearance.cpp), nor do the others (kOwnColours).
bool body_offer_file(int body, const Bytes& mod, bool own_colours, const std::string& label, Item* item, std::string* note)
{
    const uint8_t flag = own_colours ? kOwnColours : 0;
    std::string first_why;
    for (int k = 0; k < kBodies; k++) {
        int donor = k == 0 ? body : k == body ? 0 : k; // (its own first)
        Bytes ref;
        if (!reference(donor, body, &ref)) {
            continue;
        }
        std::vector<Repl> repl;
        std::string why;
        if (!body_diff(ref, mod, &repl, &why)) {
            if (donor == body) {
                first_why = why;
            }
            continue;
        }
        item->kind = kBody;
        item->key = static_cast<uint8_t>(body);
        item->blob = pack_blob("ILB1", body_raw(body, donor | flag, repl));
        std::string words = repl_words(ref, repl);
        item->what = donor != body ? swap_words(kBodyNames[donor], words) : words;
        if (own_colours) {
            item->what = new_body_words(label, item->what);
        }
        if (!fits(item->blob, kBody)) {
            *note = PC_LocFormat(TR("look_files.its_look_is_too_large_to", "{0}: its look is too large to share ({1})"), { label, size_words(item->blob, kBody) });
            return false;
        }
        return true;
    }
    // A whole model (ILB2: games before it refuse these, so it's only sent when ILB1 can't hold the look).
    // (why it can't: told for the body whose chunk count is nearest the mod's, the one it was most
    // likely made from; its own body first)
    std::string full_why;
    size_t mod_chunks = 0, nearest = SIZE_MAX;
    try {
        mod_chunks = ccs_chunks(mod).size();
    }
    catch (const std::exception&) {
    }
    for (int k = 0; k < kBodies; k++) {
        int donor = k == 0 ? body : k == body ? 0 : k;
        Bytes ref, out;
        if (!reference(donor, body, &ref)) {
            continue;
        }
        std::vector<Repl> repl;
        std::string why;
        if (!full_diff(ref, mod, &repl, &why) || !full_apply(ref, repl, &out, &why)) {
            size_t n = 0;
            try {
                n = ccs_chunks(ref).size();
            }
            catch (const std::exception&) {
            }
            size_t d = n > mod_chunks ? n - mod_chunks : mod_chunks - n;
            if (d < nearest) {
                nearest = d;
                full_why = donor != body ? PC_LocFormat(TR("look_files.against", "{0} (against {1})"), { why, std::string(kBodyNames[donor], 4) }) : why;
            }
            continue;
        }
        item->kind = kBody;
        item->key = static_cast<uint8_t>(body);
        item->blob = pack_blob("ILB2", body_raw(body, donor | flag, repl));
        std::string words = repl_words(ref, repl);
        item->what = model_words(donor != body ? kBodyNames[donor] : nullptr, words);
        if (own_colours) {
            item->what = new_body_words(label, item->what);
        }
        if (!fits(item->blob, kBody)) {
            *note = PC_LocFormat(TR("look_files.its_look_is_too_large_to", "{0}: its look is too large to share ({1})"), { label, size_words(item->blob, kBody) });
            return false;
        }
        return true;
    }
    *note = PC_LocFormat(TR("look_files.your_mods_body_cant_be_shared", "your mods' {0} body can't be shared: {1} (a body is shared as one of the game's bodies with its models, materials, textures and palettes changed or added and its motions changed: the skeleton and the rest stay the game's)"),
        { label, full_why.empty() ? first_why : full_why });
    return false;
}

// A body file (body's, as a mod has it) as a body look, if it's one that can be shared.
bool body_item(int body, Bytes mod, Item* item, std::string* note)
{
    Bytes base;
    if (!read_base_body(body, &base)) {
        return false;
    }
    try {
        mod = plain(std::move(mod));
    }
    catch (const std::exception& e) {
        *note = PC_LocFormat(TR("look_files.body_doesnt_read", "{0} doesn't read ({1})"), { body_path(body), e.what() });
        return false;
    }
    if (mod == base) {
        return false;
    }
    return body_offer_file(body, mod, false, std::string(kBodyNames[body], 4), item, note);
}

bool body_offer(int body, Item* item, std::string* note)
{
    Bytes mod;
    if (ps2::cdvd_from_artwork(body_path(body)) || !ps2::cdvd_read_file(body_path(body), &mod)) { // (the enhanced artwork is each player's own)
        return false;
    }
    return body_item(body, std::move(mod), item, note);
}

// A mod's new body (id 18 and up, port/assets/mod_bodies.cpp) offered as a look of the body it
// stands in for: its file renamed as that body's (the new body was made from a body's file with
// its first four letters changed, as a swap: port/assets/mods.cpp, Studio's new body), so the
// others, who need not have the mod, see it on its base's skeleton and moves. *base: that body.
bool new_body_offer(int id, int* base, Item* item, std::string* note)
{
    char file[32] = {}, name[32] = {};
    int cls = 0;
    *base = -1;
    if (!imoq_mod_body(id - kBodies, file, sizeof file, name, sizeof name, base, &cls) || *base < 0 || *base >= kBodies) {
        return false;
    }
    std::string f = file, label = std::string(name) + " (" + f + ")";
    Bytes mod;
    if (!ps2::cdvd_read_file("DATA/spc/" + upper(f) + ".CCS", &mod)) {
        *note = PC_LocFormat(TR("look_files.your_mods_body_doesnt_read", "your mods' body {0} doesn't read"), { label });
        return false;
    }
    try {
        mod = plain(std::move(mod));
        if (f.size() >= 4) {
            mod = rename_prefix(mod, f.substr(0, 4), std::string(kBodyNames[*base], 4));
        }
        set_stream_name(mod, kBodyNames[*base]);
    }
    catch (const std::exception& e) {
        *note = PC_LocFormat(TR("look_files.your_mods_body_doesnt_read_why", "your mods' body {0} doesn't read ({1})"), { label, e.what() });
        return false;
    }
    return body_offer_file(*base, mod, true, label, item, note);
}

// ---- Voices: runs of 2048-byte sectors that differ, the bank the same size ----

const size_t kSector = 2048;

bool voice_diff(const Bytes& base, const Bytes& mod, Bytes* raw, int bank, Kind kind, std::string* why)
{
    if (base.size() != mod.size()) {
        *why = TR("look_files.a_different_size_than_the_games", "a different size than the game's (its lines wouldn't be where the game's tables look)");
        return false;
    }
    raw->clear();
    raw->push_back(static_cast<uint8_t>(bank));
    raw->push_back(kind == kVoiceE ? 1 : 0);
    raw->push_back(0);
    raw->push_back(0);
    wr32(*raw, static_cast<uint32_t>(base.size()));
    size_t count_at = raw->size();
    wr32(*raw, 0);
    uint32_t runs = 0;
    size_t sectors = (base.size() + kSector - 1) / kSector;
    for (size_t s = 0; s < sectors;) {
        auto differs = [&](size_t k) {
            size_t from = k * kSector, to = std::min(base.size(), from + kSector);
            return std::memcmp(&base[from], &mod[from], to - from) != 0;
        };
        if (!differs(s)) {
            s++;
            continue;
        }
        size_t e = s;
        while (e < sectors && differs(e)) {
            e++;
        }
        wr32(*raw, static_cast<uint32_t>(s));
        wr32(*raw, static_cast<uint32_t>(e - s));
        size_t from = s * kSector, to = std::min(base.size(), e * kSector);
        raw->insert(raw->end(), mod.data() + from, mod.data() + to);
        runs++;
        s = e;
    }
    for (int k = 0; k < 4; k++) {
        (*raw)[count_at + k] = static_cast<uint8_t>(runs >> (8 * k));
    }
    return runs > 0;
}

bool voice_apply(const Bytes& base, const Bytes& raw, int bank, Kind kind, Bytes* out, std::string* why)
{
    if (raw.size() < 12 || raw[0] != bank || raw[1] != (kind == kVoiceE ? 1 : 0)) {
        *why = TR("look_files.not_this_bank", "not this bank");
        return false;
    }
    if (rd32(raw, 4) != base.size()) {
        *why = TR("look_files.made_for_a_bank_of_another", "made for a bank of another size");
        return false;
    }
    *out = base;
    uint32_t runs = rd32(raw, 8);
    size_t at = 12, sectors = (base.size() + kSector - 1) / kSector;
    for (uint32_t r = 0; r < runs; r++) {
        uint32_t first = rd32(raw, at), count = rd32(raw, at + 4);
        at += 8;
        if (first >= sectors || count > sectors - first) {
            *why = TR("look_files.a_stretch_past_the_banks_end", "a stretch past the bank's end");
            return false;
        }
        size_t from = static_cast<size_t>(first) * kSector, to = std::min(base.size(), (static_cast<size_t>(first) + count) * kSector);
        if (to - from > raw.size() - at) {
            *why = TR("look_files.cut_short", "cut short");
            return false;
        }
        std::memcpy(&(*out)[from], &raw[at], to - from);
        at += to - from;
    }
    if (at != raw.size()) {
        *why = TR("look_files.bytes_after_the_end", "bytes after the end");
        return false;
    }
    return true;
}

bool voice_offer(int bank, Kind kind, Item* item, std::string* note)
{
    std::string path = voice_path(kind, bank);
    Bytes mod, base;
    if (!ps2::cdvd_read_file(path, &mod) || !ps2::cdvd_read_base(path, &base) || mod == base) {
        return false;
    }
    Bytes raw;
    std::string why;
    if (!voice_diff(base, mod, &raw, bank, kind, &why)) {
        *note = PC_LocFormat(TR("look_files.your_mods_cant_be_shared", "your mods' {0} can't be shared: {1}"), { path, why });
        return false;
    }
    if (raw.size() > kMaxRaw[kind]) {
        *note = PC_LocFormat(TR("look_files.your_mods_changes_too_much_to", "your mods' {0} changes too much to share"), { path });
        return false;
    }
    item->kind = kind;
    item->key = static_cast<uint8_t>(bank);
    item->blob = pack_blob("ILV1", raw);
    if (item->blob.size() > kMaxBlob[kind]) {
        *note = PC_LocFormat(TR("look_files.your_mods_changes_too_much_to", "your mods' {0} changes too much to share"), { path });
        return false;
    }
    item->what = voice_words(kind, raw.size());
    return true;
}

// ---- Portraits: [body, 0, 0, 0], then portrait_pixels ----

Bytes portrait_raw(int body, const BodyPortrait& p)
{
    Bytes raw { static_cast<uint8_t>(body), 0, 0, 0 };
    const Bytes pixels = portrait_pixels(p);
    raw.insert(raw.end(), pixels.begin(), pixels.end());
    return raw;
}

// Mod body `id`'s own portrait, to go with its look as `body`'s.
bool portrait_offer(int id, int body, Item* item)
{
    const BodyPortrait* p = id >= kBodies ? mod_body_portrait(id - kBodies) : nullptr;
    if (!p) {
        return false;
    }
    char file[32] = {}, name[32] = {};
    int base = 0, cls = 0;
    imoq_mod_body(id - kBodies, file, sizeof file, name, sizeof name, &base, &cls);
    item->kind = kPortrait;
    item->key = static_cast<uint8_t>(body);
    item->blob = pack_blob("ILP1", portrait_raw(body, *p));
    item->what = name;
    return fits(item->blob, kPortrait);
}

} // namespace

std::vector<Item> offer(int body, std::vector<std::string>* notes)
{
    ps2::HostAllocScope host_alloc;
    std::vector<Item> out;
    if (body < 0) {
        return out;
    }
    try {
        Item item;
        std::string note;
        bool have = false;
        const int id = body;
        if (body >= kBodies) { // a mod's new body: shared as its base's look
            have = new_body_offer(body, &body, &item, &note);
            if (body < 0) {
                return out;
            }
        }
        else {
            have = body_offer(body, &item, &note);
        }
        if (have) {
            out.push_back(std::move(item));
            if (portrait_offer(id, body, &item)) { // (only beside the model it belongs to)
                out.push_back(std::move(item));
            }
        }
        else if (!note.empty()) {
            notes->push_back(note);
        }
        if (body > 0) { // (Kite's own body has no party member, so no voice the others hear)
            for (Kind k : { kVoice, kVoiceE }) {
                note.clear();
                if (voice_offer(body, k, &item, &note)) {
                    out.push_back(std::move(item));
                }
                else if (!note.empty()) {
                    notes->push_back(note);
                }
            }
        }
    }
    catch (const std::exception& e) {
        notes->push_back(PC_LocFormat(TR("look_files.the_looks_couldnt_be_read", "the looks couldn't be read: {0}"), { e.what() }));
    }
    return out;
}

bool body_look(int body, const std::vector<uint8_t>& file, Item* item, std::string* why)
{
    ps2::HostAllocScope host_alloc;
    if (body < 0 || body >= kBodies) {
        *why = "no such body";
        return false;
    }
    try {
        why->clear();
        if (body_item(body, file, item, why)) {
            return true;
        }
        if (why->empty()) {
            *why = "it's the game's own body, unchanged";
        }
    }
    catch (const std::exception& e) {
        *why = e.what();
    }
    return false;
}

std::vector<uint8_t> build(Kind kind, int key, int peer, const std::vector<uint8_t>& blob, std::string* why)
{
    ps2::HostAllocScope host_alloc;
    try {
        if (key < 0 || key >= kBodies) {
            throw std::runtime_error("no such body or voice");
        }
        if (kind == kBody) {
            int target, donor;
            std::vector<Repl> repl;
            bool full = blob.size() >= 4 && std::memcmp(blob.data(), "ILB2", 4) == 0;
            body_parse(unpack_blob(full ? "ILB2" : "ILB1", kind, blob), &target, &donor, &repl);
            donor &= ~kOwnColours;
            if (target != key || donor < 0 || donor >= kBodies) {
                throw std::runtime_error("not this body's look");
            }
            Bytes ref, out;
            if (!reference(donor, target, &ref)) {
                throw std::runtime_error("this game's data has no such body");
            }
            if (!(full ? full_apply(ref, repl, &out, why) : body_apply(ref, repl, &out, why))) {
                return {};
            }
            set_stream_name(out, body_stream_name(peer, target));
            return out;
        }
        if (kind == kVoice || kind == kVoiceE) {
            Bytes raw = unpack_blob("ILV1", kind, blob), base, out;
            if (!ps2::cdvd_read_base(voice_path(kind, key), &base)) {
                throw std::runtime_error("this game's data has no such voice bank");
            }
            if (!voice_apply(base, raw, key, kind, &out, why)) {
                return {};
            }
            return out;
        }
        throw std::runtime_error("an unknown kind of look");
    }
    catch (const std::exception& e) {
        *why = e.what();
        return {};
    }
}

std::shared_ptr<const BodyPortrait> build_portrait(int key, const std::vector<uint8_t>& blob, std::string* why)
{
    ps2::HostAllocScope host_alloc;
    try {
        const Bytes raw = unpack_blob("ILP1", kPortrait, blob);
        if (raw.size() != 4 + kPortraitBytes) {
            throw std::runtime_error("not a portrait's size");
        }
        if (key < 0 || key >= kBodies || raw[0] != key) {
            throw std::runtime_error("not this body's portrait");
        }
        return portrait_from(raw.data() + 4);
    }
    catch (const std::exception& e) {
        *why = e.what();
        return nullptr;
    }
}

std::string describe(Kind kind, const std::vector<uint8_t>& blob)
{
    ps2::HostAllocScope host_alloc;
    try {
        if (kind == kBody) {
            int target, donor;
            std::vector<Repl> repl;
            bool full = blob.size() >= 4 && std::memcmp(blob.data(), "ILB2", 4) == 0;
            body_parse(unpack_blob(full ? "ILB2" : "ILB1", kind, blob), &target, &donor, &repl);
            bool own = (donor & kOwnColours) != 0;
            donor &= ~kOwnColours;
            if (target >= kBodies || donor >= kBodies) {
                return "";
            }
            if (own) {
                Bytes ref;
                std::string words = reference(donor, target, &ref) ? repl_words(ref, repl) : "";
                return with_words(PC_LocFormat(TR("look_files.a_new_body_on", "a new body on {0}"), { std::string(kBodyNames[donor], 4) }), words);
            }
            Bytes ref;
            std::string words = reference(donor, target, &ref) ? repl_words(ref, repl) : "";
            if (full) {
                return model_words(donor != target ? kBodyNames[donor] : nullptr, words);
            }
            return donor != target ? swap_words(kBodyNames[donor], words) : words;
        }
        Bytes raw = unpack_blob("ILV1", kind, blob);
        return voice_words(kind, raw.size());
    }
    catch (const std::exception&) {
        return "";
    }
}

bool keeps_colours(Kind kind, const std::vector<uint8_t>& blob)
{
    ps2::HostAllocScope host_alloc;
    try {
        if (kind != kBody) {
            return false;
        }
        bool full = blob.size() >= 4 && std::memcmp(blob.data(), "ILB2", 4) == 0;
        Bytes raw = unpack_blob(full ? "ILB2" : "ILB1", kind, blob);
        return raw.size() >= 2 && (raw[1] & kOwnColours) != 0;
    }
    catch (const std::exception&) {
        return false;
    }
}

std::string body_stream_name(int peer, int body)
{
    return "n" + std::to_string(peer) + kBodyNames[body >= 0 && body < kBodies ? body : 0];
}

std::string session_path(int peer, Kind kind, int key)
{
    if (kind == kBody) {
        return "DATA/spc/" + upper(body_stream_name(peer, key)) + ".CCS";
    }
    char b[64];
    std::snprintf(b, sizeof b, kind == kVoiceE ? "NET/N%d/SPC%02d_E.BIN" : "NET/N%d/SPC%02d.BIN", peer, key);
    return b;
}

std::string voice_disc_path(int peer, Kind kind, int key)
{
    std::string p = "cdrom0:\\" + session_path(peer, kind, key);
    std::replace(p.begin(), p.end(), '/', '\\');
    return p;
}

// ---- --looks-selftest ----

int selftest()
{
    ps2::HostAllocScope host_alloc;
    int failures = 0, checks = 0;
    auto check = [&](bool ok, const std::string& what) {
        checks++;
        if (!ok) {
            failures++;
            ps2_log("[looks-test] FAIL: %s", what.c_str());
        }
    };
    auto refused = [&](const Bytes& ref, const std::vector<Repl>& repl, const std::string& what) {
        Bytes out;
        std::string why;
        bool ok = false;
        try {
            ok = body_apply(ref, repl, &out, &why);
        }
        catch (const std::exception& e) {
            why = e.what();
        }
        check(!ok, what + " is refused");
        if (!ok) {
            ps2_log("[looks-test] %s: refused (%s)", what.c_str(), why.c_str());
        }
    };
    std::vector<Bytes> bodies(kBodies);
    for (int b = 0; b < kBodies; b++) {
        check(read_base_body(b, &bodies[b]), std::string(kBodyNames[b]) + " reads from the base");
    }
    if (failures) {
        return failures;
    }
    { // Portraits: rebuilt the same, cut to the frame, and refused ones
        Bytes raw { 15, 0, 0, 0 };
        for (int y = 0; y < kPortraitShared; y++) {
            for (int x = 0; x < kPortraitShared; x++) {
                raw.insert(raw.end(), { static_cast<uint8_t>(x), static_cast<uint8_t>(y), static_cast<uint8_t>(x ^ y), 255 });
            }
        }
        std::string why;
        auto first = build_portrait(15, pack_blob("ILP1", raw), &why);
        check(first != nullptr, "a portrait is taken");
        if (first) {
            const Bytes cut = portrait_raw(15, *first);
            check(cut[4 + 3] == 0 && cut[cut.size() - 1] == 0, "a portrait's corners are cut");
            const size_t middle = 4 + (static_cast<size_t>(kPortraitShared) / 2 * kPortraitShared + kPortraitShared / 2) * 4;
            check(cut[middle] == raw[middle] && cut[middle + 3] == 128, "its middle is kept");
            auto again = build_portrait(15, pack_blob("ILP1", cut), &why);
            check(again && again->indices == first->indices && again->palette == first->palette && *again->large == *first->large, "a portrait is rebuilt the same");
            if (again) {
                portrait_drop(*again);
            }
            portrait_drop(*first);
        }
        std::shared_ptr<const BodyPortrait> plain[2];
        for (int k = 0; k < 2; k++) {
            for (size_t i = 4; i < raw.size(); i++) {
                raw[i] = i % 4 == static_cast<size_t>(k) || i % 4 == 3 ? 255 : 0;
            }
            plain[k] = build_portrait(15, pack_blob("ILP1", raw), &why);
        }
        check(plain[0] && plain[1] && plain[0]->indices != plain[1]->indices, "two plain portraits are told apart");
        for (const auto& p : plain) {
            if (p) {
                portrait_drop(*p);
            }
        }
        check(!build_portrait(14, pack_blob("ILP1", raw), &why), "another body's portrait is refused");
        check(!build_portrait(15, pack_blob("ILB1", raw), &why), "a look of another kind is refused as a portrait");
        Bytes longer = raw, shorter(raw.begin(), raw.end() - 1), broken = pack_blob("ILP1", raw);
        longer.push_back(0);
        check(!build_portrait(15, pack_blob("ILP1", longer), &why), "a portrait too long is refused");
        check(!build_portrait(15, pack_blob("ILP1", shorter), &why), "a portrait cut short is refused");
        check(!build_portrait(15, Bytes(broken.begin(), broken.begin() + broken.size() / 2), &why), "half a portrait is refused");
        check(!build_portrait(15, pack_blob("ILP1", Bytes(kMaxRaw[kPortrait] + 1)), &why), "an oversized portrait is refused");
        check(!build_portrait(15, {}, &why), "an empty portrait is refused");
    }
    for (int b = 0; b < kBodies; b++) {
        std::string name = kBodyNames[b];
        std::vector<CcsChunk> cr;
        try {
            cr = ccs_chunks(bodies[b]);
        }
        catch (const std::exception& e) {
            check(false, name + " walks (" + e.what() + ")");
            continue;
        }
        std::vector<Repl> repl;
        std::string why;
        check(body_diff(bodies[b], bodies[b], &repl, &why) && repl.empty(), name + ": no change, no replacements");
        // Swaps: every other body renamed as this one, a recipe with no replacements, and back.
        int donor = (b + 5) % kBodies;
        Bytes ref;
        check(reference(donor, b, &ref), name + ": a swap's reference");
        check(rename_prefix(ref, name.substr(0, 4), std::string(kBodyNames[donor], 4)) == bodies[donor], name + ": a rename goes back");
        Bytes built = build(kBody, b, 3, pack_blob("ILB1", body_raw(b, donor, {})), &why);
        Bytes expect = ref;
        set_stream_name(expect, body_stream_name(3, b));
        check(!built.empty() && built == expect, name + ": a swap builds (" + why + ")");
        // Motions: the game's own pass the motion rules; broken ones don't.
        {
            MotionRules rules = motion_rules(bodies[b]);
            int motions = 0, passed = 0;
            Bytes first;
            for (const CcsChunk& c : cr) {
                if (c.kind != 0x0700) {
                    continue;
                }
                Bytes m = chunk_bytes(bodies[b], c);
                std::string w;
                motions++;
                if (motion_ok(m, m, rules, &w)) {
                    passed++;
                }
                else {
                    ps2_log("[looks-test] %s: a motion of its own refused: %s", name.c_str(), w.c_str());
                }
                if (first.empty()) {
                    first = m;
                }
            }
            check(motions > 0 && passed == motions, name + ": its own motions pass the motion rules");
            if (!first.empty()) {
                std::string w;
                Bytes cut = first;
                cut.resize(cut.size() - 4);
                wr32(cut, 0); // (an entry's words overrun: the size kept, the last word changed)
                cut.resize(first.size());
                Bytes shortened(first.begin(), first.end() - 4);
                check(!motion_ok(first, shortened, rules, &w), name + ": a motion cut short is refused");
                Bytes far = first;
                size_t at = 8 + 12; // the first entry
                while (at + 8 <= far.size() && rd16(far, at) != 0x0102) {
                    at += 8 + static_cast<size_t>(rd32(far, at + 4)) * 4;
                }
                if (at + 16 <= far.size()) {
                    Bytes t = far;
                    t[at + 8] = 0xFF;
                    t[at + 9] = 0xFF;
                    check(!motion_ok(first, t, rules, &w), name + ": a controller on no bone is refused");
                    Bytes f = far;
                    f[at + 12] = 0xFF; // (a mode past 2)
                    check(!motion_ok(first, f, rules, &w), name + ": a controller of an unknown mode is refused");
                }
                Bytes noend = first;
                size_t last = noend.size() - 4; // (the end marker's frame, as a frame of the motion)
                noend[last] = 1;
                noend[last + 1] = noend[last + 2] = noend[last + 3] = 0;
                check(!motion_ok(first, noend, rules, &w), name + ": a motion with no end is refused");
            }
        }
        // A mod's new body made from the donor's file (renamed "cnew", as Studio makes one), offered
        // as this body's look: renamed back, a look that keeps its colours, built as the swap is.
        {
            Bytes made = rename_prefix(bodies[donor], std::string(kBodyNames[donor], 4), "cnew");
            set_stream_name(made, "cnewbody");
            made = rename_prefix(made, "cnew", name.substr(0, 4));
            set_stream_name(made, name);
            Item item;
            std::string note;
            bool offered = body_offer_file(b, made, true, "Test (cnewbody)", &item, &note);
            check(offered, name + ": a new body on " + kBodyNames[donor] + " is offered (" + note + ")");
            if (offered) {
                check(keeps_colours(kBody, item.blob), name + ": a new body keeps its colours");
                check(describe(kBody, item.blob).rfind("a new body", 0) == 0, name + ": a new body says so");
                Bytes nb = build(kBody, b, 3, item.blob, &why);
                check(!nb.empty() && nb == expect, name + ": a new body builds as its donor's swap (" + why + ")");
            }
            check(!keeps_colours(kBody, pack_blob("ILB1", body_raw(b, donor, {}))), name + ": a swap is recoloured");
        }
        // Edits: a texture's pixels, a palette's colours, a model's positions; then refused ones.
        Bytes mod = bodies[b];
        int tex = -1, pal = -1, mdl = -1, idx = -1;
        for (size_t i = 0; i < cr.size(); i++) {
            uint16_t k = cr[i].kind;
            size_t size = cr[i].end - cr[i].offset;
            if (k == 0x0300 && tex < 0 && size > 64) {
                tex = static_cast<int>(i);
            }
            else if (k == 0x0400 && pal < 0 && size > 40) {
                pal = static_cast<int>(i);
            }
            else if (k == 0x0002) {
                idx = static_cast<int>(i);
            }
            else if (k == 0x0800 && mdl < 0 && size > 200) {
                uint16_t kind = static_cast<uint16_t>(mod[cr[i].offset + 16] | mod[cr[i].offset + 17] << 8) & 0xFFFE;
                uint16_t parts = static_cast<uint16_t>(mod[cr[i].offset + 18] | mod[cr[i].offset + 19] << 8);
                if ((kind == 0x0 || kind == 0x4) && parts > 1) { // (its first part rigid: positions after the part's header)
                    mdl = static_cast<int>(i);
                }
            }
        }
        check(tex >= 0 && pal >= 0 && mdl >= 0 && idx >= 0, name + " has a texture, palette, model and name table");
        if (tex < 0 || pal < 0 || mdl < 0 || idx < 0) {
            continue;
        }
        mod[cr[tex].offset + 40] ^= 0x5A;
        mod[cr[pal].offset + 30] ^= 0x33;
        uint16_t mkind = static_cast<uint16_t>(mod[cr[mdl].offset + 16] | mod[cr[mdl].offset + 17] << 8) & 0xFFFE;
        size_t first_pos = cr[mdl].offset + 8 + 20 + (mkind == 0x0 ? 12 : 16);
        mod[first_pos] ^= 0x01; // (x of the first vertex)
        repl.clear();
        check(body_diff(bodies[b], mod, &repl, &why) && repl.size() == 3, name + ": three edits, three replacements (" + why + ")");
        built = build(kBody, b, 1, pack_blob("ILB1", body_raw(b, b, repl)), &why);
        expect = mod;
        set_stream_name(expect, body_stream_name(1, b));
        check(built == expect, name + ": the edits build (" + why + ")");
        // Refused: a model's vertex count, its material, its strip flag; a texture's header; the name
        // table; a chunk that's another kind; one past the end; a cut-short blob.
        auto one = [&](int ordinal, size_t at, uint8_t x) {
            Bytes c = chunk_bytes(bodies[b], cr[ordinal]);
            c[at] ^= x;
            return std::vector<Repl> { { static_cast<uint32_t>(ordinal), c } };
        };
        size_t part = 8 + 20; // the first part's header in the model chunk
        refused(bodies[b], one(mdl, part + (mkind == 0x0 ? 8 : 4), 0x01), name + ": a model's vertex count");
        refused(bodies[b], one(mdl, part + (mkind == 0x0 ? 4 : 0), 0x01), name + ": a model's material");
        {
            Bytes c = chunk_bytes(bodies[b], cr[mdl]);
            uint32_t count = rd32(c, part + (mkind == 0x0 ? 8 : 4));
            size_t normals = part + (mkind == 0x0 ? 12 : 16) + ((static_cast<size_t>(count) * 6 + 3) & ~size_t(3));
            refused(bodies[b], one(mdl, normals + 3, 0x80), name + ": a model's strip flag");
        }
        refused(bodies[b], one(tex, 8 + 4, 0x01), name + ": a texture's palette");
        refused(bodies[b], one(tex, 8 + 24, 0x01), name + ": a texture's size");
        refused(bodies[b], one(idx, 8 + 20, 0x01), name + ": the name table");
        refused(bodies[b], one(pal, 8 + 0, 0x01), name + ": a palette's header");
        {
            std::vector<Repl> r = one(tex, 40, 0x01);
            r[0].ordinal = static_cast<uint32_t>(pal); // (a texture where a palette is)
            refused(bodies[b], r, name + ": a chunk of another kind");
            r[0].ordinal = static_cast<uint32_t>(cr.size());
            refused(bodies[b], r, name + ": a chunk past the end");
            std::vector<Repl> twice = one(tex, 40, 0x01);
            twice.push_back(twice[0]);
            refused(bodies[b], twice, name + ": a chunk replaced twice");
        }
        {
            Bytes blob = pack_blob("ILB1", body_raw(b, b, repl));
            blob.resize(blob.size() - 5);
            check(build(kBody, b, 1, blob, &why).empty(), name + ": a cut-short blob is refused");
            Bytes big = pack_blob("ILB1", body_raw(b, b, repl));
            big[4] = 0xFF, big[5] = 0xFF, big[6] = 0xFF, big[7] = 0x7F;
            check(build(kBody, b, 1, big, &why).empty(), name + ": a blob claiming 2 GB is refused");
            check(build(kBody, (b + 1) % kBodies, 1, pack_blob("ILB1", body_raw(b, b, repl)), &why).empty(), name + ": another body's look is refused");
            Bytes grow = mod;
            grow.insert(grow.end(), bodies[b].data() + cr[pal].offset, bodies[b].data() + cr[pal].end);
            check(!body_diff(bodies[b], grow, &repl, &why), name + ": an added chunk isn't offered");
        }
    }
    // Whole models (ILB2): each body with a new material, texture and palette and its skinned
    // model given one more part using them; then what the loader can't take, refused.
    for (int b = 0; b < kBodies; b++) {
        std::string name = std::string(kBodyNames[b]) + " (whole model)";
        const Bytes& ref = bodies[b];
        std::vector<CcsChunk> cr;
        try {
            cr = ccs_chunks(ref);
        }
        catch (const std::exception&) {
            continue;
        }
        auto u16at = [&](const Bytes& d, size_t at) { return static_cast<uint16_t>(d[at] | d[at + 1] << 8); };
        auto put16 = [](Bytes& d, size_t at, uint32_t v) { d[at] = static_cast<uint8_t>(v), d[at + 1] = static_cast<uint8_t>(v >> 8); };
        auto put32 = [](Bytes& d, size_t at, uint32_t v) {
            for (int k = 0; k < 4; k++) {
                d[at + k] = static_cast<uint8_t>(v >> (8 * k));
            }
        };
        int idx = -1, mdl = -1, tex = -1, pal = -1, mat = -1, anchor = -1, anim = -1;
        std::set<int> used_pages;
        for (size_t i = 0; i < cr.size(); i++) {
            uint16_t k = cr[i].kind;
            size_t at = cr[i].offset + 8;
            if (k == 0x0002) {
                idx = static_cast<int>(i);
            }
            if (k == 0x0700 && anim < 0) {
                anim = static_cast<int>(i);
            }
            if (k == 0x0200 || k == 0x0300 || k == 0x0400) {
                anchor = static_cast<int>(i);
                (k == 0x0200 ? mat : k == 0x0300 ? tex : pal) = static_cast<int>(i);
            }
            if (k == 0x0300 || k == 0x0400) {
                uint32_t x = u16at(ref, at + (k == 0x0300 ? 20 : 12)), y = u16at(ref, at + (k == 0x0300 ? 22 : 14));
                std::pair<int, int> span;
                if (area_pages(x, y, chunk_pages(k, ref.data() + at), &span)) {
                    for (int p = span.first; p < span.second; p++) {
                        used_pages.insert(p);
                    }
                }
            }
            if (k == 0x0800 && mdl < 0 && (u16at(ref, at + 8) & 6) == 4) {
                mdl = static_cast<int>(i);
            }
        }
        if (idx < 0 || mdl < 0 || tex < 0 || pal < 0 || anchor < 0) {
            check(false, name + ": has a skinned model, a texture, a palette and a name table");
            continue;
        }
        Bytes model = chunk_bytes(ref, cr[mdl]);
        // Its first skinned part, copied.
        size_t at = 8 + 20, skin_at = 0, skin_end = 0;
        uint16_t parts = u16at(model, 8 + 10);
        for (uint16_t p = 0; p < parts; p++) {
            uint32_t vertices = rd32(model, at + 4), offsets = rd32(model, at + 8);
            size_t start = at;
            at += 12;
            if (offsets == 0) {
                at += 4 + (static_cast<size_t>(vertices) * 6 + 3) / 4 * 4 + static_cast<size_t>(vertices) * 8;
                continue;
            }
            at += static_cast<size_t>(offsets) * 12 + static_cast<size_t>(vertices) * 4;
            if (!skin_at) {
                skin_at = start, skin_end = at;
            }
        }
        if (!skin_at || at != model.size()) {
            check(false, name + ": its skinned model reads");
            continue;
        }
        Bytes names = chunk_bytes(ref, cr[idx]);
        uint32_t files = rd32(names, 8), objects = rd32(names, 12);
        uint32_t file_of_tex = u16at(names, 16 + files * 32 + rd32(ref, cr[tex].offset + 8) * 32 + 30);
        const char* added[3] = { "MAT_Selftest", "TEX_Selftest", "CLT_Selftest" };
        for (const char* n : added) {
            Bytes slot(32, 0);
            std::memcpy(slot.data(), n, std::strlen(n));
            put16(slot, 30, file_of_tex);
            names.insert(names.end(), slot.begin(), slot.end());
        }
        put32(names, 12, objects + 3);
        put32(names, 4, static_cast<uint32_t>(names.size() - 8) / 4);
        uint32_t m_id = objects, t_id = objects + 1, c_id = objects + 2;
        int free_page = kBodyPages;
        while (used_pages.count(free_page) || used_pages.count(free_page + 1)) {
            free_page++;
        }
        auto page_xy = [](int p) { return std::make_pair(static_cast<uint32_t>(p / 32 * 64), static_cast<uint32_t>(p % 32 * 32)); };
        auto chunk = [&](int like, size_t payload) {
            Bytes c(8 + payload, 0);
            std::memcpy(c.data(), &ref[cr[like].offset], 4);
            put32(c, 4, static_cast<uint32_t>(payload / 4));
            return c;
        };
        Bytes clut = chunk(pal, 20 + 256 * 4);
        put32(clut, 8, c_id);
        clut[16] = 1;
        auto [cx, cy] = page_xy(free_page + 1);
        put16(clut, 20, cx), put16(clut, 22, cy), put32(clut, 24, 256);
        for (int i = 0; i < 256; i++) {
            put32(clut, 28 + i * 4, 0x80000000u | static_cast<uint32_t>(i) * 0x010101u);
        }
        Bytes texture = chunk(tex, 28 + 64 * 64);
        put32(texture, 8, t_id), put32(texture, 12, c_id);
        texture[20] = 1, texture[21] = 0x13, texture[23] = 112, texture[24] = 6, texture[25] = 6;
        auto [tx, ty] = page_xy(free_page);
        put16(texture, 28, tx), put16(texture, 30, ty), put32(texture, 32, 64 * 64 / 4);
        for (int i = 0; i < 64 * 64; i++) {
            texture[36 + i] = static_cast<uint8_t>(((i % 64 / 8) ^ (i / 64 / 8)) & 1 ? 200 : 20);
        }
        Bytes material = chunk(mat >= 0 ? mat : tex, 16);
        material[0] = 0x00, material[1] = 0x02;
        put32(material, 8, m_id), put32(material, 12, t_id);
        float one = 1.0f;
        std::memcpy(&material[16], &one, 4);
        Bytes part(model.data() + skin_at, model.data() + skin_end);
        put32(part, 0, m_id);
        Bytes model2 = model;
        model2.insert(model2.end(), part.begin(), part.end());
        put16(model2, 8 + 10, parts + 1);
        put32(model2, 4, static_cast<uint32_t>(model2.size() - 8) / 4);
        Bytes mod;
        for (size_t i = 0; i < cr.size(); i++) {
            const Bytes c = static_cast<int>(i) == idx ? names : static_cast<int>(i) == mdl ? model2 : chunk_bytes(ref, cr[i]);
            mod.insert(mod.end(), c.begin(), c.end());
            if (static_cast<int>(i) == anchor) {
                for (const Bytes* n : { &material, &texture, &clut }) {
                    mod.insert(mod.end(), n->begin(), n->end());
                }
            }
        }
        std::vector<Repl> repl;
        std::string why;
        check(!body_diff(ref, mod, &repl, &why), name + ": isn't an ILB1 look");
        bool diffed = full_diff(ref, mod, &repl, &why);
        check(diffed && repl.size() == 5, name + ": two replacements and three new chunks (" + why + ")");
        if (!diffed) {
            continue;
        }
        Bytes built = build(kBody, b, 1, pack_blob("ILB2", body_raw(b, b, repl)), &why);
        Bytes expect = mod;
        set_stream_name(expect, body_stream_name(1, b));
        check(!built.empty() && built == expect, name + ": builds (" + why + ")");
        check(describe(kBody, pack_blob("ILB2", body_raw(b, b, repl))).find("a new model") == 0, name + ": described as a new model");
        // Refused: each change below made to the look's chunks.
        auto refused_full = [&](std::vector<Repl> r, const std::string& what) {
            std::string w;
            Bytes out = build(kBody, b, 1, pack_blob("ILB2", body_raw(b, b, r)), &w);
            check(out.empty(), name + ": refused: " + what);
            ps2_log("[looks-test] %s: %s: refused (%s)", name.c_str(), what.c_str(), w.c_str());
        };
        auto with = [&](uint16_t kind, const std::function<void(Bytes&)>& edit) {
            std::vector<Repl> r = repl;
            for (Repl& x : r) {
                if (u16at(x.bytes, 0) == kind) {
                    edit(x.bytes);
                    break;
                }
            }
            return r;
        };
        size_t new_part = model.size(); // (the added part, at the old model's end)
        refused_full(with(0x0800, [&](Bytes& c) { put32(c, new_part, t_id); }), "a part naming a texture as its material");
        refused_full(with(0x0800, [&](Bytes& c) { c[new_part + 12 + 7] |= 0xFC; }), "a weight on bone 63");
        refused_full(with(0x0800, [&](Bytes& c) {
            for (int r = 0; r < 6; r++) {
                c[new_part + 12 + r * 8 + 7] &= ~0x02; // (rows 0-5 one run)
            }
        }), "a vertex with six weights");
        // The added part's vertices over and over, to at least n: a detailed model made in Blender is one part a material.
        auto repeated = [&](Bytes& c, uint32_t n) {
            uint32_t v = rd32(c, new_part + 4), o = rd32(c, new_part + 8), times = (n + v - 1) / v;
            Bytes rows(c.begin() + static_cast<long>(new_part + 12), c.end());
            c.resize(new_part + 12);
            size_t from[4] = { 0, static_cast<size_t>(o) * 8, static_cast<size_t>(o) * 12, rows.size() }; // (weight rows, normals, texture coordinates)
            for (int k = 0; k < 3; k++) {
                for (uint32_t t = 0; t < times; t++) {
                    c.insert(c.end(), rows.begin() + static_cast<long>(from[k]), rows.begin() + static_cast<long>(from[k + 1]));
                }
            }
            put32(c, new_part + 4, v * times), put32(c, new_part + 8, o * times);
            put32(c, 4, static_cast<uint32_t>(c.size() - 8) / 4);
        };
        {
            std::string w;
            Bytes out = build(kBody, b, 1, pack_blob("ILB2", body_raw(b, b, with(0x0800, [&](Bytes& c) { repeated(c, 40000); }))), &w);
            check(!out.empty(), name + ": a part of 40,000 vertices builds (" + w + ")");
        }
        refused_full(with(0x0800, [&](Bytes& c) { repeated(c, kMaxSkinVertices + 1); }), "a part of more vertices than a look may have");
        auto grow4 = [&](Bytes& c) { c.insert(c.end(), 4, 0), put32(c, 4, rd32(c, 4) + 1); }; // (a texture coordinate or pixels more)
        refused_full(with(0x0800, [&](Bytes& c) { put32(c, new_part + 4, rd32(c, new_part + 4) + 1), grow4(c); }), "a part's vertex count one more than its weights");
        refused_full(with(0x0800, [&](Bytes& c) { c.push_back(0), c.push_back(0), c.push_back(0), c.push_back(0), put32(c, 4, rd32(c, 4) + 1); }), "a model with bytes after its parts");
        refused_full(with(0x0300, [&](Bytes& c) { put32(c, 32, rd32(c, 32) + 1), grow4(c); }), "a texture's data count one more");
        refused_full(with(0x0300, [&](Bytes& c) { c[24] = 10; }), "a texture 1024 wide");
        // 256 x 32 at 8 bits: 8 KB, but two pages wide (an 8-bit page is 128 x 64), the second the palette's.
        refused_full(with(0x0300, [&](Bytes& c) {
            c[24] = 8, c[25] = 5, put32(c, 32, 256 * 32 / 4);
            c.insert(c.end(), 256 * 32 - 64 * 64, 20), put32(c, 4, rd32(c, 4) + (256 * 32 - 64 * 64) / 4);
        }), "a wide texture over its palette's page");
        refused_full(with(0x0300, [&](Bytes& c) { put16(c, 28, 0x300), put16(c, 30, 0); }), "a texture below x 896 (over the effects' textures)");
        // A 32-bit texture (32 x 32: the same 4,096 bytes) is taken without a palette, not with one.
        auto direct = [&](Bytes& c) { c[21] = 0x00, c[24] = 5, c[25] = 5, put32(c, 12, 0); };
        {
            std::string w;
            Bytes out = build(kBody, b, 1, pack_blob("ILB2", body_raw(b, b, with(0x0300, direct))), &w);
            check(!out.empty(), name + ": a 32-bit texture builds (" + w + ")");
        }
        refused_full(with(0x0300, [&](Bytes& c) { direct(c), put32(c, 12, c_id); }), "a 32-bit texture with a palette");
        refused_full(with(0x0300, [&](Bytes& c) { put16(c, 28, 0x100); }), "a texture outside the texture area");
        refused_full(with(0x0300, [&](Bytes& c) { put16(c, 28, u16at(ref, cr[tex].offset + 28)), put16(c, 30, u16at(ref, cr[tex].offset + 30)); }), "a texture over the body's own");
        refused_full(with(0x0300, [&](Bytes& c) { put32(c, 12, m_id); }), "a texture naming a material as its palette");
        refused_full(with(0x0400, [&](Bytes& c) { put32(c, 24, 300); }), "a palette of 300 colours");
        refused_full(with(0x0200, [&](Bytes& c) { put32(c, 12, objects + 50); }), "a material naming a name past the table");
        refused_full(with(0x0002, [&](Bytes& c) { std::memcpy(&c[16 + files * 32 + objects * 32], "OBJ_", 4); }), "a new name that isn't a material's, texture's or palette's");
        refused_full(with(0x0002, [&](Bytes& c) { std::memcpy(&c[16 + files * 32 + (objects + 1) * 32], "MAT_Selftest", 12); }), "a name twice");
        refused_full(with(0x0002, [&](Bytes& c) { c[16 + 3] ^= 1; }), "a change to the game's own names");
        {
            std::vector<Repl> r = repl;
            r.push_back({ static_cast<uint32_t>(anchor) | kInsert, model2 });
            refused_full(r, "a new model chunk");
            if (anim >= 0) {
                std::vector<Repl> r2 = repl;
                for (Repl& x : r2) {
                    if (x.ordinal & kInsert) {
                        x.ordinal = static_cast<uint32_t>(anim) | kInsert;
                    }
                }
                refused_full(r2, "new chunks among the motions");
                // A motion with its end marker broken: offered by the diff, refused by the rules
                // (the game's walk would run past it); one with a key's number changed: taken.
                Bytes broken = mod, moved = mod;
                std::vector<CcsChunk> cm = ccs_chunks(mod);
                bool edited = false;
                for (const CcsChunk& c : cm) {
                    if (c.kind != 0x0700) {
                        continue;
                    }
                    broken[c.end - 1] ^= 1;
                    for (size_t at = c.offset + 8 + 12; at + 8 <= c.end;) { // (the first fixed position)
                        uint16_t k = rd16(moved, at);
                        uint32_t words = rd32(moved, at + 4);
                        if (k == 0x0102 && words >= 5 && (rd32(moved, at + 12) & 7) == 1) {
                            float f = rdf(moved, at + 16) + 1.0f;
                            std::memcpy(&moved[at + 16], &f, 4);
                            edited = true;
                            break;
                        }
                        at += 8 + static_cast<size_t>(words) * 4;
                    }
                    break;
                }
                Bytes out2;
                std::string w2;
                check(full_diff(ref, broken, &r2, &why) && !full_apply(ref, r2, &out2, &w2), name + ": a motion with no end is refused (" + w2 + ")");
                if (edited) {
                    w2.clear();
                    check(full_diff(ref, moved, &r2, &why) && full_apply(ref, r2, &out2, &w2), name + ": a motion with a position moved is taken (" + why + w2 + ")");
                }
            }
        }
    }
    // Voices: a bank with stretches changed, rebuilt; one of another size refused.
    for (int bank : { 1, 16 }) {
        for (Kind kind : { kVoice, kVoiceE }) {
            Bytes base;
            if (!ps2::cdvd_read_base(voice_path(kind, bank), &base) || base.size() < 10 * kSector) {
                check(false, voice_path(kind, bank) + " reads from the base");
                continue;
            }
            Bytes mod = base;
            mod[3 * kSector + 7] ^= 0x10;
            mod[3 * kSector + kSector + 1] ^= 0x10;
            mod[mod.size() - 1] ^= 0x10;
            Bytes raw, out;
            std::string why;
            check(voice_diff(base, mod, &raw, bank, kind, &why), voice_path(kind, bank) + ": a diff");
            Bytes built = build(kind, bank, 2, pack_blob("ILV1", raw), &why);
            check(built == mod, voice_path(kind, bank) + ": builds (" + why + ")");
            Bytes shorter(mod.begin(), mod.end() - 2048);
            check(!voice_diff(base, shorter, &raw, bank, kind, &why), voice_path(kind, bank) + ": another size isn't offered");
            voice_diff(base, mod, &raw, bank, kind, &why);
            raw[12] = 0xFF, raw[13] = 0xFF, raw[14] = 0xFF, raw[15] = 0x0F; // (the first stretch's sector)
            check(build(kind, bank, 2, pack_blob("ILV1", raw), &why).empty(), voice_path(kind, bank) + ": a stretch past the end is refused");
            check(build(kind == kVoice ? kVoiceE : kVoice, bank, 2, pack_blob("ILV1", raw), &why).empty(), voice_path(kind, bank) + ": the other language's is refused");
        }
    }
    // Session files where the game asks for them: a body by its section and name (filelib.cpp:
    // PC_DataOverride, as a member's or avatar's file list names it), a voice by the sound
    // driver's path (sound_rpc.cpp: find_file, "cdrom0:" taken off).
    {
        auto body = std::make_shared<Bytes>(bodies[16]);
        set_stream_name(*body, body_stream_name(9001, 16));
        size_t body_size = body->size();
        ps2::cdvd_session_put(session_path(9001, kBody, 16), body);
        std::string list_name = upper(body_stream_name(9001, 16)) + ".CCS";
        unsigned int lsn = 0, size = 0;
        int flag = -1;
        check(PC_DataOverride("cdrom0:\\DATA\\spc.bin", list_name.c_str(), &lsn, &size, &flag) && size == body_size && flag == 0,
            "a body look is found as " + list_name + " in the spc section");
        auto voice = std::make_shared<Bytes>(5000, 7);
        ps2::cdvd_session_put(session_path(9001, kVoiceE, 16), voice);
        std::string path = voice_disc_path(9001, kVoiceE, 16);
        uint32_t vl = 0, vs = 0;
        check(path.size() < 48 && path.rfind("cdrom0:", 0) == 0 && ps2::cdvd_find(path.substr(7).c_str(), &vl, &vs) && vs == 5000,
            "a voice look is found as " + path);
        Bytes back;
        check(ps2::cdvd_read_file(session_path(9001, kVoiceE, 16), &back) && back == *voice, "a voice look reads back");
        ps2::cdvd_session_drop(session_path(9001, kBody, 16));
        ps2::cdvd_session_drop(session_path(9001, kVoiceE, 16));
        check(!ps2::cdvd_has(session_path(9001, kBody, 16)), "a dropped look is gone");
    }
    ps2_log("[looks-test] %d of %d checks passed", checks - failures, checks);
    return failures;
}

} // namespace assets::looks

// port/game/appearance.cpp: how many names body `body`'s file has in the base data (-1: none,
// or it doesn't read). A body file's names past those are a mod's own (new materials, textures
// and palettes are named after the game's: gltf.cpp, a whole-model look), left as they are by
// the avatar recolouring. Game thread; read once per body.
extern "C" int imoq_base_body_name_count(int body)
{
    static int counts[assets::looks::kBodies];
    static bool read[assets::looks::kBodies];
    if (body < 0 || body >= assets::looks::kBodies) {
        return -1;
    }
    if (!read[body]) {
        read[body] = true;
        counts[body] = -1;
        ps2::HostAllocScope host_alloc;
        try {
            std::vector<uint8_t> d;
            if (assets::looks::read_base_body(body, &d)) {
                for (const assets::CcsChunk& c : assets::ccs_chunks(d)) {
                    if (c.kind == 0x0002) {
                        counts[body] = static_cast<int>(assets::looks::rd32(d, c.offset + 12));
                        break;
                    }
                }
            }
        }
        catch (const std::exception&) {
        }
    }
    return counts[body];
}

// port/game/appearance.cpp: whether weapon file `file` ("cw2hsw00", under equip/) as loaded has a
// mod's colours: more names than the game's own (`names`: a new material's, as above), or, at
// name `index`, a palette of other colours (`data`: a picture repainted in place). 1 too for an added
// weapon's own file, 0 for any other that isn't one of the game's weapons. Game thread; each file read once.
extern "C" int imoq_mods_weapon(const char* file, int names, int index, const void* data, int bytes)
{
    struct Base {
        int names = -1;
        bool added = false; // a file of an added weapon (weapons.json): the mod's altogether
        std::map<int, assets::looks::Bytes> palettes; // by the palette's own name's place
    };
    static std::map<std::string, Base> files;
    ps2::HostAllocScope host_alloc;
    auto at = files.find(file);
    if (at == files.end()) {
        Base b;
        try {
            assets::looks::Bytes d;
            if (ps2::cdvd_read_base(std::string("data/equip/") + file + ".ccs", &d)) {
                d = assets::looks::plain(std::move(d));
                for (const assets::CcsChunk& c : assets::ccs_chunks(d)) {
                    if (c.kind == 0x0002 && b.names < 0) {
                        b.names = static_cast<int>(assets::looks::rd32(d, c.offset + 12));
                    }
                    else if (c.kind == 0x0400) {
                        assets::looks::Bytes p = assets::looks::chunk_bytes(d, c); // (its header, its name's place, the colours last)
                        b.palettes[static_cast<int>(assets::looks::rd32(p, 8))] = std::move(p);
                    }
                }
            }
        }
        catch (const std::exception&) {
            b = Base();
        }
        imoq_mod_weapon w;
        for (int i = 0; b.names < 0 && !b.added && imoq_mod_weapon_get(i, &w); i++) {
            b.added = std::strcmp(w.file, file) == 0;
        }
        at = files.emplace(file, std::move(b)).first;
    }
    const Base& b = at->second;
    if (b.names < 0) {
        return b.added;
    }
    if (names > b.names) {
        return 1;
    }
    auto p = b.palettes.find(index);
    if (p == b.palettes.end() || bytes <= 0 || p->second.size() < static_cast<size_t>(bytes)) {
        return 0;
    }
    // A palette of 256 is loaded in the GS's order: entries 8-15 of each 32 change places with 16-23.
    const uint8_t* base = p->second.data() + p->second.size() - bytes;
    const uint8_t* now = static_cast<const uint8_t*>(data);
    for (int i = 0; i + 4 <= bytes; i += 4) {
        int e = i / 4;
        int from = bytes == 1024 ? (e & ~0x18) | (e & 0x08) << 1 | (e & 0x10) >> 1 : e;
        if (std::memcmp(now + i, base + from * 4, 4) != 0) {
            return 1;
        }
    }
    return 0;
}
