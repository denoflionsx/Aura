// Graphics Synthesizer: registers, the GIF packet parser, a software rasterizer and the
// display read-out. Drawing follows the GS pipeline in order: vertex queue per primitive
// type, scissor, texture (UV or STQ, CLUT, TEXA, clamp modes, nearest or bilinear),
// texture function, fog, alpha test, destination alpha test, depth test, blending,
// color clamp, FBA, frame mask, write. Not modelled yet: mipmapping, dithering,
// antialiasing, CLUT storage mode 2 and local->host transfers.
#include "include/pc_frames.h"
#include "ps2/packet_census.h"
#include "ps2/clock.h"
#include "ps2/gs.h"

#include "ps2/gs_internal.h"
#include "ps2/gs_parallel.h"
#include "ps2/gs_gpu.h"
#include "ps2/tex_dump.h"
#include "ps2/tex_replace.h"
#include "ps2/gs_layout.h"
#include "ps2/memory.h"
#include "ps2/perf.h"
#include "ps2/ps2.h"
#include "ps2/ps2_log.h"
#include "ps2/vu.h"
#include "render/scene_capture.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <array>
#include <atomic>
#include <bitset>
#include <unordered_map>
#include <unordered_set>
#include <map>
#include <set>
#include <memory>
#include <condition_variable>
#include <thread>
#include <mutex>
#include <tuple>

#define GS_INLINE inline __attribute__((always_inline))

namespace ps2::vu {
extern uint32_t g_vu1_program; // vu.cpp
}
long g_replay_frame = -1; // displayed frames so far in a --gs-replay run

namespace gs {

using namespace detail;

namespace {

// General register addresses.
enum Reg {
    R_PRIM = 0x00,
    R_RGBAQ = 0x01,
    R_ST = 0x02,
    R_UV = 0x03,
    R_XYZF2 = 0x04,
    R_XYZ2 = 0x05,
    R_TEX0_1 = 0x06,
    R_TEX0_2 = 0x07,
    R_CLAMP_1 = 0x08,
    R_CLAMP_2 = 0x09,
    R_FOG = 0x0a,
    R_XYZF3 = 0x0c,
    R_XYZ3 = 0x0d,
    R_AD = 0x0e,
    R_NOP = 0x0f,
    R_TEX1_1 = 0x14,
    R_TEX1_2 = 0x15,
    R_TEX2_1 = 0x16,
    R_TEX2_2 = 0x17,
    R_XYOFFSET_1 = 0x18,
    R_XYOFFSET_2 = 0x19,
    R_PRMODECONT = 0x1a,
    R_PRMODE = 0x1b,
    R_TEXCLUT = 0x1c,
    R_SCANMSK = 0x22,
    R_TEXA = 0x3b,
    R_FOGCOL = 0x3d,
    R_TEXFLUSH = 0x3f,
    R_SCISSOR_1 = 0x40,
    R_SCISSOR_2 = 0x41,
    R_ALPHA_1 = 0x42,
    R_ALPHA_2 = 0x43,
    R_DIMX = 0x44,
    R_DTHE = 0x45,
    R_COLCLAMP = 0x46,
    R_TEST_1 = 0x47,
    R_TEST_2 = 0x48,
    R_PABE = 0x49,
    R_FBA_1 = 0x4a,
    R_FBA_2 = 0x4b,
    R_FRAME_1 = 0x4c,
    R_FRAME_2 = 0x4d,
    R_ZBUF_1 = 0x4e,
    R_ZBUF_2 = 0x4f,
    R_BITBLTBUF = 0x50,
    R_TRXPOS = 0x51,
    R_TRXREG = 0x52,
    R_TRXDIR = 0x53,
    R_HWREG = 0x54,
    R_SIGNAL = 0x60,
    R_FINISH = 0x61,
    R_LABEL = 0x62,
};

enum Prim { POINT, LINE, LINESTRIP, TRIANGLE, TRISTRIP, TRIFAN, SPRITE, PRIM_RESERVED };

struct Vertex {
    int x, y; // window coordinates in 1/16 pixel (XYOFFSET applied)
    uint32_t z;
    uint8_t r, g, b, a;
    float s, t, q;
    int u, v; // 1/16 texel
    uint8_t f;
};

extern int g_cur_path;
uint64_t g_priv[0x80];
uint64_t g_regs[0x100];
std::recursive_timed_mutex g_mutex; // timed: the display read-out gives up at its deadline

Vertex g_queue[3];
int g_queue_len;
float g_q = 1.0f; // the RGBAQ register's Q, used by vertices
// PACKED mode: ST's third word is held here and only reaches RGBAQ.Q with the next packed
// RGBAQ write (each GIF tag starts it at 1.0). Effects (mc_DrawEff) store just S and T and
// rely on Q staying at the 1.0 their A+D RGBAQ set; their packet's Q word is stale.
float g_packed_q = 1.0f;

// GS capture (IMOQ_GS_CAPTURE, see capture_vsync()): the input stream as records.
enum CaptureRecord : uint8_t { CAP_GIF = 1, CAP_PRIV = 2, CAP_PATH_END = 3, CAP_KICK = 4, CAP_VSYNC = 5, CAP_END = 9 };
std::FILE* g_capture;
bool g_replaying;
void capture_vsync();
bool capture_pending();
inline bool vk_only_gs()
{
    return render::vk_active() && !g_capture && !capture_pending() && !pgs::active() && !g_replaying;
}
void capture_record(uint8_t type, uint8_t path, const void* data, uint32_t bytes)
{
    if (type <= CAP_KICK && pgs::active()) {
        uint64_t t0 = ps2::perf::cpu_ticks();
        pgs::record(type, path, data, bytes); // the paraLLEl-GS backend takes the same stream
        ps2::perf::add(ps2::perf::counters().pgs_ns, static_cast<uint64_t>((ps2::perf::cpu_ticks() - t0) * ps2::perf::tsc_ns()));
    }
    if (!g_capture || g_replaying) {
        return;
    }
    std::fputc(type, g_capture);
    std::fputc(path, g_capture);
    std::fwrite(&bytes, 4, 1, g_capture);
    if (bytes) {
        std::fwrite(data, bytes, 1, g_capture);
    }
}

// Activity counters for gs::dump_stats().
uint64_t g_prims[8];
uint64_t g_image_words;
uint64_t g_upload_ticks; // in upload_data from image packets (rdtsc)
uint64_t g_packets;
uint64_t g_pixels;
// Per draw target and primitive setup: primitives, pixels, pixels written non-black.
struct TargetStats {
    uint64_t prims, pixels, lit;
};
std::map<std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, int, int>, TargetStats> g_targets;
TargetStats* g_cur_target;

// ---- Drawing state for one primitive ----

struct Ctx {
    // PRIM attributes
    bool iip, tme, fge, abe, fst;
    // FRAME / ZBUF
    uint32_t fbp, fbw, fpsm, fbmsk;
    uint32_t zbp, zpsm;
    bool zmsk;
    // Window
    int ofx, ofy;
    int scx0, scx1, scy0, scy1;
    // TEST
    bool ate, date, datm, zte;
    uint32_t atst, aref, afail, ztst;
    // ALPHA, PABE, FBA, COLCLAMP
    uint32_t a_a, a_b, a_c, a_d, a_fix;
    bool pabe, fba, colclamp;
    uint32_t scanmsk; // 2: skip even lines, 3: skip odd lines
    // Texture
    uint64_t tex0, texa;
    uint32_t tbp, tbw, tpsm, tw, th;
    bool tcc;
    uint32_t tfx;
    uint32_t wms, wmt, minu, maxu, minv, maxv;
    bool bilinear;
    uint32_t fogcol;
    const uint32_t* tex; // decoded A8B8G8R8 texels, (1 << tw) x (1 << th)
    uint64_t tex_batch;  // batch whose operations decode `tex` (0: decoded already)
    int tex_entry;       // texture cache entry `tex` belongs to (-1: none)
};

const uint32_t* texture_lookup(const Ctx& c);
uint64_t g_lookup_batch; // set by texture_lookup: the batch decoding what it returned (0: none)
int g_lookup_entry;      // and the cache entry it came from

Ctx make_ctx()
{
    Ctx c {};
    uint64_t prim = g_regs[R_PRIM];
    uint64_t attr = bits(g_regs[R_PRMODECONT], 0, 1) ? prim : g_regs[R_PRMODE];
    c.iip = bits(attr, 3, 1);
    c.tme = bits(attr, 4, 1);
    c.fge = bits(attr, 5, 1);
    c.abe = bits(attr, 6, 1);
    c.fst = bits(attr, 8, 1);
    int ctx = static_cast<int>(bits(attr, 9, 1));

    uint64_t frame = g_regs[R_FRAME_1 + ctx];
    c.fbp = static_cast<uint32_t>(bits(frame, 0, 9)) * 32;
    c.fbw = static_cast<uint32_t>(bits(frame, 16, 6));
    c.fpsm = static_cast<uint32_t>(bits(frame, 24, 6));
    c.fbmsk = static_cast<uint32_t>(bits(frame, 32, 32));
    uint64_t zbuf = g_regs[R_ZBUF_1 + ctx];
    c.zbp = static_cast<uint32_t>(bits(zbuf, 0, 9)) * 32;
    c.zpsm = static_cast<uint32_t>(bits(zbuf, 24, 4)) | 0x30;
    c.zmsk = bits(zbuf, 32, 1);

    uint64_t off = g_regs[R_XYOFFSET_1 + ctx];
    c.ofx = static_cast<int>(bits(off, 0, 16));
    c.ofy = static_cast<int>(bits(off, 32, 16));
    uint64_t sc = g_regs[R_SCISSOR_1 + ctx];
    c.scx0 = static_cast<int>(bits(sc, 0, 11));
    c.scx1 = static_cast<int>(bits(sc, 16, 11));
    c.scy0 = static_cast<int>(bits(sc, 32, 11));
    c.scy1 = static_cast<int>(bits(sc, 48, 11));

    uint64_t test = g_regs[R_TEST_1 + ctx];
    c.ate = bits(test, 0, 1);
    c.atst = static_cast<uint32_t>(bits(test, 1, 3));
    c.aref = static_cast<uint32_t>(bits(test, 4, 8));
    c.afail = static_cast<uint32_t>(bits(test, 12, 2));
    c.date = bits(test, 14, 1);
    c.datm = bits(test, 15, 1);
    c.zte = bits(test, 16, 1);
    c.ztst = static_cast<uint32_t>(bits(test, 17, 2));

    uint64_t alpha = g_regs[R_ALPHA_1 + ctx];
    c.a_a = static_cast<uint32_t>(bits(alpha, 0, 2));
    c.a_b = static_cast<uint32_t>(bits(alpha, 2, 2));
    c.a_c = static_cast<uint32_t>(bits(alpha, 4, 2));
    c.a_d = static_cast<uint32_t>(bits(alpha, 6, 2));
    c.a_fix = static_cast<uint32_t>(bits(alpha, 32, 8));
    c.pabe = bits(g_regs[R_PABE], 0, 1);
    c.fba = bits(g_regs[R_FBA_1 + ctx], 0, 1);
    c.colclamp = bits(g_regs[R_COLCLAMP], 0, 1);
    c.scanmsk = static_cast<uint32_t>(bits(g_regs[R_SCANMSK], 0, 2));

    c.tex0 = g_regs[R_TEX0_1 + ctx];
    c.texa = g_regs[R_TEXA];
    c.tbp = static_cast<uint32_t>(bits(c.tex0, 0, 14));
    c.tbw = static_cast<uint32_t>(bits(c.tex0, 14, 6));
    c.tpsm = static_cast<uint32_t>(bits(c.tex0, 20, 6));
    c.tw = std::min<uint32_t>(static_cast<uint32_t>(bits(c.tex0, 26, 4)), 10);
    c.th = std::min<uint32_t>(static_cast<uint32_t>(bits(c.tex0, 30, 4)), 10);
    c.tcc = bits(c.tex0, 34, 1);
    c.tfx = static_cast<uint32_t>(bits(c.tex0, 35, 2));
    uint64_t clamp = g_regs[R_CLAMP_1 + ctx];
    c.wms = static_cast<uint32_t>(bits(clamp, 0, 2));
    c.wmt = static_cast<uint32_t>(bits(clamp, 2, 2));
    c.minu = static_cast<uint32_t>(bits(clamp, 4, 10));
    c.maxu = static_cast<uint32_t>(bits(clamp, 14, 10));
    c.minv = static_cast<uint32_t>(bits(clamp, 24, 10));
    c.maxv = static_cast<uint32_t>(bits(clamp, 34, 10));
    c.bilinear = bits(g_regs[R_TEX1_1 + ctx], 5, 1);
    c.fogcol = static_cast<uint32_t>(bits(g_regs[R_FOGCOL], 0, 24));
    c.tex = c.tme ? texture_lookup(c) : nullptr;
    c.tex_batch = c.tex ? g_lookup_batch : 0;
    c.tex_entry = c.tex ? g_lookup_entry : -1;
    return c;
}

// ---- Parallel rasterization ----
// A flush runs the queued primitives on several threads; each owns interleaved 8-row
// bands of the screen, so every pixel still sees its primitives in order.
thread_local int t_band = 0;
thread_local int t_nbands = 1;

GS_INLINE bool my_row(int y)
{
    return t_nbands == 1 || ((y >> 3) % t_nbands) == t_band;
}

// Whether any row in [y0, y1] belongs to this thread's bands (skips setup otherwise).
GS_INLINE bool my_rows(int y0, int y1)
{
    if (t_nbands == 1 || ((y1 >> 3) - (y0 >> 3)) >= t_nbands - 1) {
        return true;
    }
    for (int b = y0 >> 3; b <= (y1 >> 3); b++) {
        if (b % t_nbands == t_band) {
            return true;
        }
    }
    return false;
}

void flush_batch();
void sync_pages(const PageSet& pages, bool writing);
void gpu_sync(const PageSet& pages);
// Debugging (IMOQ_SYNC_WHY): what asked for the pages read back, counted by gpu_sync.
const char* g_sync_why = "other";
std::map<std::string, uint64_t> g_sync_whys;
BlockSet g_gpu_blocks; // 256-byte blocks the GPU drew that memory may lack (the CPU rasterizer off)
// The CPU rasterizer off: each 256-byte block's last write (a GPU draw, a transfer), by serial: an
// upload of the same data to blocks still holding it is a repeat (upload_identity_now).
uint32_t g_block_serial[kVramBytes / 256];
uint32_t g_serial_next = 1;
// Stage 3's census of memory reads (docs/modernization.md, milestone 5): each block's last upload
// (its transfer and the serial it left), so a read from memory can say what it finds there: one
// upload (in its own layout or not), several, the GPU's drawing, or nothing ever written.
struct Held {
    uint64_t bitblt = 0, pos = 0, reg = 0;
    uint32_t serial = 0;
    std::shared_ptr<std::vector<uint32_t>> words; // its data, when known (uploads by identity, and those sent as packets)
};
Held g_held[kVramBytes / 256];
std::map<std::string, uint64_t> g_fallbacks; // what the GPU path read from memory, by kind
void note_held(const std::vector<uint32_t>& blocks, uint64_t bitblt, uint64_t pos, uint64_t reg, const std::shared_ptr<std::vector<uint32_t>>& words = nullptr)
{
    for (uint32_t b : blocks) {
        Held& h = g_held[b % (kVramBytes / 256)];
        h.bitblt = bitblt;
        h.pos = pos;
        h.reg = reg;
        h.serial = g_block_serial[b % (kVramBytes / 256)];
        h.words = words;
    }
}
void note_fallback(const char* what, uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1);
void gpu_sync_rect(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1);
// Uploads by identity (upload_identity) not yet in memory: written before something reads them.
void vmaterialize_blocks(const std::vector<uint32_t>& blocks);
void vmaterialize_pages(const PageSet& pages);
void vmaterialize_rect(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1);
void vmaterialize_all();

// Inline local-memory access for the formats render targets and direct textures use:
// the element index of (x, y) (words for 32/24-bit, halfwords for 16-bit), then loads and
// stores by index. Other formats take the generic path (read_pixel/write_pixel_raw).
GS_INLINE bool fast_psm(uint32_t psm)
{
    switch (psm) {
    case PSMCT32: case PSMCT24: case PSMZ32: case PSMZ24:
    case PSMCT16: case PSMCT16S: case PSMZ16: case PSMZ16S:
        return true;
    default:
        return false;
    }
}

GS_INLINE bool psm16(uint32_t psm)
{
    return psm == PSMCT16 || psm == PSMCT16S || psm == PSMZ16 || psm == PSMZ16S;
}

GS_INLINE uint32_t pixel_index(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
{
    switch (psm) {
    case PSMCT32: case PSMCT24: return word32(kBlock32, bp, bw, x, y);
    case PSMZ32: case PSMZ24: return word32(kBlock32Z, bp, bw, x, y);
    case PSMCT16: return half16(kBlock16, bp, bw, x, y);
    case PSMCT16S: return half16(kBlock16S, bp, bw, x, y);
    case PSMZ16: return half16(kBlock16Z, bp, bw, x, y);
    default: return half16(kBlock16SZ, bp, bw, x, y); // PSMZ16S
    }
}

GS_INLINE uint32_t load_index(uint32_t psm, uint32_t i)
{
    switch (psm) {
    case PSMCT32: case PSMZ32: return g_vram[i];
    case PSMCT24: case PSMZ24: return g_vram[i] & 0xffffff;
    default: return reinterpret_cast<const uint16_t*>(g_vram)[i];
    }
}

GS_INLINE void store_index(uint32_t psm, uint32_t i, uint32_t v)
{
    switch (psm) {
    case PSMCT32: case PSMZ32: g_vram[i] = v; break;
    case PSMCT24: case PSMZ24: g_vram[i] = (g_vram[i] & 0xff000000u) | (v & 0xffffff); break;
    default: reinterpret_cast<uint16_t*>(g_vram)[i] = static_cast<uint16_t>(v); break;
    }
}

// Prefetches the frame and Z lines of the 8-pixel group starting at x (swizzled blocks
// defeat the hardware prefetcher along a span).
GS_INLINE void prefetch_group(uint32_t fpsm, uint32_t fbp, uint32_t zpsm, uint32_t zbp, bool z, uint32_t bw, uint32_t x, uint32_t y)
{
    if (x < 2048) {
        if (fast_psm(fpsm)) {
            uint32_t i = pixel_index(fpsm, fbp, bw, x, y);
            __builtin_prefetch(psm16(fpsm) ? static_cast<const void*>(reinterpret_cast<const uint16_t*>(g_vram) + i) : &g_vram[i], 1);
        }
        if (z && fast_psm(zpsm)) {
            uint32_t i = pixel_index(zpsm, zbp, bw, x, y);
            __builtin_prefetch(psm16(zpsm) ? static_cast<const void*>(reinterpret_cast<const uint16_t*>(g_vram) + i) : &g_vram[i], 1);
        }
    }
}

GS_INLINE uint32_t read_raw(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
{
    return fast_psm(psm) ? load_index(psm, pixel_index(psm, bp, bw, x, y)) : read_pixel(psm, bp, bw, x, y);
}

// ---- Texturing ----

GS_INLINE int wrap_coord(int c, uint32_t mode, int size, uint32_t mn, uint32_t mx)
{
    switch (mode) {
    case 0: // REPEAT
        return c & (size - 1);
    case 1: // CLAMP
        return std::clamp(c, 0, size - 1);
    case 2: // REGION_CLAMP
        return std::clamp(c, static_cast<int>(mn), static_cast<int>(mx));
    default: // REGION_REPEAT: MINU is a mask, MAXU a fixed value
        return (c & static_cast<int>(mn)) | static_cast<int>(mx);
    }
}

// Decoded-texture cache. An entry is valid while the local-memory pages it was decoded
// from keep their write generations and, for CLUT formats, the CLUT keeps its contents.
// Texel storage: resize() leaves new elements uninitialized (a decode writes every one).
template <class T> struct NoInitAlloc : std::allocator<T> {
    template <class U> struct rebind {
        using other = NoInitAlloc<U>;
    };
    NoInitAlloc() = default;
    template <class U> NoInitAlloc(const NoInitAlloc<U>&) {}
    template <class U> void construct(U* p) { ::new (static_cast<void*>(p)) U; }
    template <class U, class... A> void construct(U* p, A&&... a) { ::new (static_cast<void*>(p)) U(std::forward<A>(a)...); }
};
using Texels = std::vector<uint32_t, NoInitAlloc<uint32_t>>;

struct TexEntry {
    bool valid = false;
    uint64_t key = 0, clut = 0, texa = 0;
    uint32_t first_page = 0;
    std::vector<uint32_t> gens;
    Texels rgba;
    uint64_t last_use = 0;
    uint64_t used_batch = 0;   // last batch whose primitives point into rgba
    uint64_t decode_batch = 0; // queued decode filling rgba (0: decoded already)
    uint64_t content = 0;      // hash of its pages when decoded from current memory (0: unknown)
    // Decoded from this queued upload's data: still valid while that upload is the newest
    // writer of the texture (the game re-sends identical textures, see submit_upload).
    std::shared_ptr<std::vector<uint32_t>> upload_src;
    uint64_t decode_id = 0; // which decode rgba holds (unique per decode: the GPU renderer's texture key)
    // A texture pack's replacement (tex_replace.h), for the GPU renderer: its colours under this
    // entry's palette, their scale and id; rep_wait: its key's PNG was still being decoded.
    std::shared_ptr<const std::vector<uint32_t>> hires;
    int hires_scale = 1;
    uint64_t hires_id = 0, rep_key = 0;
    bool rep_wait = false;
};
TexEntry g_tex_cache[48];
uint64_t g_decode_ids;
// Batches: the one being filled here, and submitted ones the rasterizer threads run in
// order (see "Primitive batch" below).
struct Batch;
uint64_t current_batch_id();
void submit_batch();
bool batch_done(uint64_t id);
void retire_texels(Texels&& texels);
uint64_t submit_op(const PageSet& writes, const PageSet& reads, std::function<void()> fn);
// What memory in a rectangle will hold once queued work lands, when that is knowable now:
// NONE_PENDING when no queued work writes its blocks (memory is current), UPLOAD when the
// newest queued writer of its blocks is a deferred upload holding the whole rectangle in
// the same format (`*out` points at it), UNKNOWN otherwise (queued drawing, partial cover).
enum class Pending { NONE_PENDING, UPLOAD, UNKNOWN };

struct QueuedUpload {
    uint64_t id;
    uint64_t bitblt, pos, reg;
    std::shared_ptr<std::vector<uint32_t>> words;
};
Pending pending_contents(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1, const QueuedUpload** out);
const QueuedUpload* held_cover(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1, QueuedUpload& out);
uint64_t g_tex_from_held; // dump_stats

// Value of pixel (x, y) of a rectangle held by a queued upload (pending_contents()).
uint32_t upload_pixel(const QueuedUpload& u, uint32_t psm, uint32_t x, uint32_t y);

bool pending_writes(const PageSet& pages);
bool pending_access(const PageSet& pages);
uint64_t g_tex_clock;
uint64_t g_tex_decodes; // for dump_stats
uint64_t g_tex_rechecks; // stale entries kept because their pages' contents matched
// Why decodes happened (dump_stats / replay): contents changed, a texture or CLUT not in the
// cache, and texels decoded.
uint64_t g_miss_stale, g_miss_new, g_miss_new_clut, g_decoded_texels, g_dec_upload, g_dec_deferred, g_dec_now;

bool is_clut_format(uint32_t psm)
{
    return psm == PSMT8 || psm == PSMT4 || psm == PSMT8H || psm == PSMT4HL || psm == PSMT4HH;
}


const std::vector<uint32_t>* queued_upload_words(const QueuedUpload& u);
std::shared_ptr<std::vector<uint32_t>> queued_upload_shared(const QueuedUpload& u);
void decode_from_upload(const QueuedUpload& u, uint32_t psm, uint32_t w, uint32_t h, uint32_t mask, const uint32_t* palette, uint32_t* out);
// The upload by identity a texture lies in, whole (its data decodes it), or null.
const QueuedUpload* vcover(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t w, uint32_t h);
// Debugging (IMOQ_VUP_CHECK=1): a texture from an upload by identity against the same texture
// decoded from memory, the upload written in.
void vup_check(const Ctx& c, uint32_t w, uint32_t h, const uint32_t* got, const char* how)
{
    vmaterialize_rect(c.tpsm, c.tbp, c.tbw, 0, 0, static_cast<int>(w) - 1, static_cast<int>(h) - 1);
    {
        PageSet pages; // (queued uploads there land first: a texture found in one already sent as packets)
        rect_pages(c.tpsm, c.tbp, c.tbw, 0, 0, static_cast<int>(w) - 1, static_cast<int>(h) - 1, pages);
        sync_pages(pages, false);
    }
    std::vector<uint32_t> ref(static_cast<size_t>(w) * h);
    decode_texture(c.tex0, c.texa, w, h, ref.data());
    size_t bad = 0;
    for (size_t i = 0; i < ref.size(); i++) {
        bad += ref[i] != got[i];
    }
    static int logged;
    static uint64_t checks, fails;
    checks++;
    fails += bad != 0;
    if (bad && logged < 30) {
        logged++;
        ps2_log("[gs] identity texture %s: tbp %05x tbw %u psm %02x %ux%u cbp %05x: %zu of %zu texels differ (%llu of %llu checks)", how, c.tbp, c.tbw, c.tpsm, w, h,
            static_cast<unsigned>(bits(c.tex0, 37, 14)), bad, ref.size(), static_cast<unsigned long long>(fails), static_cast<unsigned long long>(checks));
    }
}
uint64_t g_vup_decodes, g_vup_hits; // textures decoded from uploads by identity, found decoded already

// Hash of the 256-byte blocks a texture occupies (not the rest of their pages, which other
// images may share and change).
uint64_t hash_texture_blocks(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t w, uint32_t h)
{
    thread_local std::vector<uint32_t> blocks;
    rect_block_list(psm, bp, bw, 0, 0, static_cast<int>(w) - 1, static_cast<int>(h) - 1, blocks);
    uint64_t a = 0x9e3779b97f4a7c15ull, b = 0;
    for (uint32_t blk : blocks) {
        const uint64_t* p = reinterpret_cast<const uint64_t*>(&g_vram[blk * 64]);
        for (int k = 0; k < 32; k += 2) {
            a = (a ^ p[k]) * 0x100000001b3ull;
            b = (b ^ p[k + 1]) * 0xff51afd7ed558ccdull;
        }
        a += blk;
    }
    return (a ^ (b >> 29) ^ (b << 7)) | 1;
}

const uint32_t* texture_lookup(const Ctx& c)
{
    g_lookup_batch = 0;
    g_lookup_entry = -1;
    if (!is_clut_format(c.tpsm)) {
        return nullptr; // direct colors: the rasterizer samples local memory (texel())
    }
    uint32_t w = 1u << c.tw;
    uint32_t h = 1u << c.th;
    uint64_t key = c.tbp | (static_cast<uint64_t>(c.tbw) << 14) | (static_cast<uint64_t>(c.tpsm) << 20) | (static_cast<uint64_t>(c.tw) << 26) | (static_cast<uint64_t>(c.th) << 30);
    bool clut = is_clut_format(c.tpsm);
    uint64_t clut_key = 0;
    if (clut) {
        clut_key = g_clut_hash ^ (bits(c.tex0, 51, 4) << 1) ^ (bits(c.tex0, 56, 5) << 8);
        key |= bits(c.tex0, 51, 4) << 34 | bits(c.tex0, 56, 5) << 38;
    }
    bool uses_texa = !(c.tpsm == PSMCT32 || c.tpsm == PSMZ32) && !(clut && (bits(c.tex0, 51, 4) == PSMCT32 || bits(c.tex0, 51, 4) == PSMCT24));
    uint64_t texa = uses_texa ? (c.texa & 0xff000080ffull) : 0;

    // Pages the texture can touch: page geometry by pixel size, rows of the buffer width.
    int bpp = transfer_bpp(c.tpsm);
    bool high = c.tpsm == PSMT8H || c.tpsm == PSMT4HL || c.tpsm == PSMT4HH;
    uint32_t pw = (bpp >= 16 || high) ? 64 : 128;
    uint32_t ph = (bpp == 32 || bpp == 24 || high) ? 32 : bpp == 4 ? 128 : 64;
    uint32_t stride = std::max<uint32_t>(1, c.tbw * 64 / pw);
    uint32_t rows = (h + ph - 1) / ph;
    uint32_t cols = std::min((w + pw - 1) / pw, stride);
    uint32_t npages = std::min<uint32_t>(kPages, (rows - 1) * stride + cols + 1);
    uint32_t first = (c.tbp / 32) % kPages;
    // An upload by identity holding the whole texture: decoded from its data (once per content:
    // an entry decoded from the same data is current whatever its pages' generations say).
    const QueuedUpload* vc = vcover(c.tpsm, c.tbp, c.tbw, w, h);
    thread_local QueuedUpload held_tex;
    if (!vc && gpu::active() && gpu::raster_off()) {
        // (stage 3: an upload written in already, or sent as packets, whose blocks still hold it)
        vc = held_cover(c.tpsm, c.tbp, c.tbw, 0, 0, w - 1, h - 1, held_tex);
        g_tex_from_held += vc != nullptr;
    }
    if (!vc && gpu::active() && gpu::raster_off()) { // what the GPU drew where it lies, read back first
        static char why[64];
        std::snprintf(why, sizeof why, "CLUT texture psm %02x tbp %05x %ux%u", c.tpsm, c.tbp, w, h);
        note_fallback("CLUT texture", c.tpsm, c.tbp, c.tbw, 0, 0, static_cast<int>(w) - 1, static_cast<int>(h) - 1);
        g_sync_why = why;
        gpu_sync_rect(c.tpsm, c.tbp, c.tbw, 0, 0, static_cast<int>(w) - 1, static_cast<int>(h) - 1);
        g_sync_why = "other";
    }

    g_tex_clock++;
    TexEntry* victim = &g_tex_cache[0];
    for (TexEntry& e : g_tex_cache) {
        if (e.valid && e.key == key && e.clut == clut_key && e.texa == texa) {
            bool fresh = true;
            for (uint32_t i = 0; i < npages; i++) {
                if (e.gens[i] != g_page_gen[(first + i) % kPages]) {
                    fresh = false;
                    break;
                }
            }
            if (!fresh && vc && e.upload_src.get() == queued_upload_words(*vc)) {
                for (uint32_t i = 0; i < npages; i++) {
                    e.gens[i] = g_page_gen[(first + i) % kPages];
                }
                fresh = true;
                g_vup_hits++;
            }
            // The game re-uploads most textures with every draw, usually unchanged: when no
            // queued work still writes the texture's blocks, compare their contents instead.
            static const bool sync_decodes_ = std::getenv("IMOQ_GS_SYNC_DECODES") != nullptr;
            static const bool no_recheck = std::getenv("IMOQ_TEX_NO_RECHECK") != nullptr;
            if (!fresh && !vc && e.upload_src && !sync_decodes_ && !no_recheck) {
                const QueuedUpload* src = nullptr;
                if (pending_contents(c.tpsm, c.tbp, c.tbw, 0, 0, w - 1, h - 1, &src) == Pending::UPLOAD && src && queued_upload_words(*src) == e.upload_src.get()) {
                    for (uint32_t i = 0; i < npages; i++) {
                        e.gens[i] = g_page_gen[(first + i) % kPages];
                    }
                    fresh = true;
                    g_tex_rechecks++;
                }
            }
            if (!fresh && !vc && e.content && !sync_decodes_ && !no_recheck) {
                PageSet tex_pages;
                for (uint32_t i = 0; i < npages; i++) {
                    tex_pages.set((first + i) % kPages);
                }
                const QueuedUpload* unused = nullptr;
                bool current = !pending_writes(tex_pages) ||
                    pending_contents(c.tpsm, c.tbp, c.tbw, 0, 0, w - 1, h - 1, &unused) == Pending::NONE_PENDING;
                if (current && hash_texture_blocks(c.tpsm, c.tbp, c.tbw, w, h) == e.content) {
                    for (uint32_t i = 0; i < npages; i++) {
                        e.gens[i] = g_page_gen[(first + i) % kPages];
                    }
                    fresh = true;
                    g_tex_rechecks++;
                }
            }
            if (fresh && e.rep_wait && texrep::ready(e.rep_key)) {
                fresh = false; // (its replacement is decoded now: decoded again to take it)
            }
            if (fresh && vc && std::getenv("IMOQ_VUP_CHECK")) {
                vup_check(c, w, h, e.rgba.data(), "found");
            }
            if (fresh) {
                e.last_use = g_tex_clock;
                e.used_batch = current_batch_id();
                g_lookup_batch = (e.decode_batch && !batch_done(e.decode_batch)) ? e.decode_batch : 0;
                g_lookup_entry = static_cast<int>(&e - g_tex_cache);
                return e.rgba.data();
            }
            victim = &e;
            g_miss_stale++;
            break;
        }
        if (!e.valid || e.last_use < victim->last_use) {
            victim = &e;
        }
    }
    // Render to texture: queued primitives must land before the texels are read, so the
    // decode is queued behind them (with the palette as it is now).
    PageSet pages;
    for (uint32_t i = 0; i < npages; i++) {
        pages.set((first + i) % kPages);
    }
    // When the texels are still to be written by a queued upload (textures re-uploaded each
    // frame into memory that is drawn over), decode from the upload's data instead.
    const QueuedUpload* from_upload = nullptr;
    bool deferred = false;
    static const bool sync_decodes = std::getenv("IMOQ_GS_SYNC_DECODES") != nullptr; // reference runs: decode after a drain
    if (vc) {
        from_upload = vc; // (nothing queued writes it: upload_identity_now checked)
    }
    else if (sync_decodes) {
        sync_pages(pages, false);
    }
    else if (pending_writes(pages)) {
        Pending pc = pending_contents(c.tpsm, c.tbp, c.tbw, 0, 0, w - 1, h - 1, &from_upload);
        deferred = pc == Pending::UNKNOWN;
        if (pc != Pending::UPLOAD) {
            from_upload = nullptr;
        }
    }
    if (!(victim->valid && victim->key == key && victim->clut == clut_key && victim->texa == texa)) {
        bool same_texture = false;
        for (const TexEntry& o : g_tex_cache) {
            same_texture |= o.valid && o.key == key;
        }
        (same_texture ? g_miss_new_clut : g_miss_new)++;
    }
    g_decoded_texels += static_cast<uint64_t>(w) * h;
    TexEntry& e = *victim;
    if (e.used_batch && !batch_done(e.used_batch)) {
        retire_texels(std::move(e.rgba)); // queued primitives still point into it
        e.rgba.clear();
    }
    e.used_batch = current_batch_id();
    e.valid = true;
    e.key = key;
    e.clut = clut_key;
    e.texa = texa;
    e.first_page = first;
    e.last_use = g_tex_clock;
    e.gens.resize(npages);
    for (uint32_t i = 0; i < npages; i++) {
        e.gens[i] = g_page_gen[(first + i) % kPages];
    }
    e.rgba.resize(static_cast<size_t>(w) * h);
    e.decode_id = ++g_decode_ids;
    if (from_upload) {
        uint32_t palette[256];
        texture_palette(c.tex0, c.texa, palette);
        uint32_t* out = e.rgba.data();
        uint32_t mask = (c.tpsm == PSMT8 || c.tpsm == PSMT8H) ? 0xff : 0xf;
        decode_from_upload(*from_upload, c.tpsm, w, h, mask, palette, out);
        e.decode_batch = 0;
        e.content = 0;
        e.upload_src = queued_upload_shared(*from_upload);
        (vc ? g_vup_decodes : g_dec_upload)++;
        if (vc && std::getenv("IMOQ_VUP_CHECK")) {
            vup_check(c, w, h, out, "decoded");
        }
    }
    else if (deferred) {
        g_dec_deferred++;
        std::array<uint32_t, 256> palette;
        texture_palette(c.tex0, c.texa, palette.data());
        uint32_t* out = e.rgba.data();
        uint64_t tex0 = c.tex0, texa = c.texa;
        e.decode_batch = submit_op(PageSet {}, pages, [tex0, texa, w, h, palette, out] { decode_texture_with(tex0, texa, w, h, palette.data(), out); });
        g_lookup_batch = e.decode_batch;
        e.used_batch = current_batch_id(); // later than the decode
        e.content = 0;
        e.upload_src.reset();
    }
    else {
        decode_texture(c.tex0, c.texa, w, h, e.rgba.data());
        g_dec_now++;
        e.decode_batch = 0;
        // Decoded now only when no queued work writes the texture's blocks: they are current.
        e.content = sync_decodes ? 0 : hash_texture_blocks(c.tpsm, c.tbp, c.tbw, w, h);
        e.upload_src.reset();
    }
    g_tex_decodes++;
    ps2::perf::add(ps2::perf::counters().tex_decodes, 1);
    // --dump-textures (tex_dump.cpp) and texture packs (tex_replace.cpp): the texture's indices (an
    // identity palette's decode), its key and the palette it's drawn with; not what the GPU drew
    // (an offscreen effect read as a texture), nor what queued drawing is still writing.
    e.hires.reset();
    e.hires_scale = 1;
    e.hires_id = 0;
    e.rep_key = 0;
    e.rep_wait = false;
    static const bool replacing = gpu::active() && texrep::active();
    if ((texdump::enabled() || replacing) && !deferred) {
        BlockSet blocks;
        rect_blocks(c.tpsm, c.tbp, c.tbw, 0, 0, static_cast<int>(w) - 1, static_cast<int>(h) - 1, blocks);
        if (!(blocks & g_gpu_blocks).any()) {
            static const auto identity = [] {
                std::array<uint32_t, 256> a {};
                for (uint32_t i = 0; i < 256; i++) {
                    a[i] = i;
                }
                return a;
            }();
            thread_local std::vector<uint32_t> raw;
            raw.resize(static_cast<size_t>(w) * h);
            if (from_upload) {
                decode_from_upload(*from_upload, c.tpsm, w, h, (c.tpsm == PSMT8 || c.tpsm == PSMT8H) ? 0xff : 0xf, identity.data(), raw.data());
            }
            else {
                decode_texture_with(c.tex0, c.texa, w, h, identity.data(), raw.data());
            }
            uint32_t palette[256];
            texture_palette(c.tex0, c.texa, palette);
            if (texdump::enabled()) {
                texdump::note(c.tpsm, c.tbp, static_cast<uint32_t>(bits(c.tex0, 37, 14)), w, h, raw.data(), palette);
            }
            if (replacing) {
                uint32_t depth = c.tpsm == PSMT8 || c.tpsm == PSMT8H ? 8 : 4;
                thread_local std::vector<uint8_t> idx;
                idx.resize(raw.size());
                for (size_t i = 0; i < raw.size(); i++) {
                    idx[i] = static_cast<uint8_t>(raw[i] & (depth == 8 ? 0xFF : 0x0F));
                }
                e.rep_key = texdump::key(depth, w, h, idx.data());
                int scale = 1;
                uint64_t id = 0;
                e.hires = texrep::lookup(e.rep_key, w, h, depth, idx.data(), palette, &scale, &id, &e.rep_wait);
                if (e.hires) {
                    e.hires_scale = scale;
                    e.hires_id = id;
                }
            }
        }
    }
    // IMOQ_DUMP_TEX=N writes the first N decoded 8-bit textures as tex_<tbp>_<cbp>.ppm.
    static long dump_left = std::getenv("IMOQ_DUMP_TEX") ? std::atol(std::getenv("IMOQ_DUMP_TEX")) : 0;
    if (dump_left > 0 && c.tpsm == PSMT8 && w >= 128) {
        dump_left--;
        if (deferred) {
            flush_batch();
        }
        char name[64];
        std::snprintf(name, sizeof(name), "tex_%04x_%04x.ppm", c.tbp, static_cast<unsigned>(bits(c.tex0, 37, 14)));
        if (std::FILE* f = std::fopen(name, "wb")) {
            std::fprintf(f, "P6\n%u %u\n255\n", w, h);
            for (uint32_t t : e.rgba) {
                unsigned char px[3] = { static_cast<unsigned char>(t), static_cast<unsigned char>(t >> 8), static_cast<unsigned char>(t >> 16) };
                std::fwrite(px, 1, 3, f);
            }
            std::fclose(f);
        }
    }
    g_lookup_entry = static_cast<int>(&e - g_tex_cache);
    return e.rgba.data();
}

// Texel coordinates after the wrap mode, kept inside the texture (region modes can
// address past its size).
GS_INLINE int wrap_u(const Ctx& c, int u)
{
    int w = 1 << c.tw;
    return std::clamp(wrap_coord(u, c.wms, w, c.minu, c.maxu), 0, w - 1);
}

GS_INLINE int wrap_v(const Ctx& c, int v)
{
    int h = 1 << c.th;
    return std::clamp(wrap_coord(v, c.wmt, h, c.minv, c.maxv), 0, h - 1);
}

// Pixel pipeline modes known at compile time. The triangle rasterizer is instantiated for
// the common combinations (see draw_triangle_fixed), so their span loops carry no checks
// for modes they don't use; Dyn reads every mode from the context (all other primitives).
struct Dyn {
    static bool tme(const Ctx& c) { return c.tme; }
    static bool dec(const Ctx& c) { return c.tex != nullptr; }
    static bool bil(const Ctx& c) { return c.bilinear; }
    static bool abe(const Ctx& c) { return c.abe; }
    static bool fge(const Ctx& c) { return c.fge; }
    static bool iip(const Ctx& c) { return c.iip; }
};
// Tex: 0 untextured, 1 decoded (CLUT formats, c.tex), 2 direct colors from local memory.
template <int Tex, bool Bil, bool Abe, bool Fge, bool Iip> struct Fixed {
    static constexpr bool tme(const Ctx&) { return Tex != 0; }
    static constexpr bool dec(const Ctx&) { return Tex == 1; }
    static constexpr bool bil(const Ctx&) { return Bil; }
    static constexpr bool abe(const Ctx&) { return Abe; }
    static constexpr bool fge(const Ctx&) { return Fge; }
    static constexpr bool iip(const Ctx&) { return Iip; }
};

// Texel at wrapped coordinates.
template <class F = Dyn> GS_INLINE uint32_t texel_at(const Ctx& c, int u, int v)
{
    int w = 1 << c.tw;
    if (F::dec(c)) {
        return c.tex[static_cast<size_t>(v) * w + u];
    }
    uint32_t raw = read_raw(c.tpsm, c.tbp, c.tbw, static_cast<uint32_t>(u), static_cast<uint32_t>(v));
    switch (c.tpsm) {
    case PSMCT24:
    case PSMZ24: {
        uint32_t a = (bits(c.texa, 15, 1) && raw == 0) ? 0 : static_cast<uint32_t>(bits(c.texa, 0, 8));
        return raw | (a << 24);
    }
    case PSMCT16:
    case PSMCT16S:
    case PSMZ16:
    case PSMZ16S:
        return expand16(raw, c.texa);
    default:
        return raw;
    }
}

template <class F = Dyn> GS_INLINE uint32_t texel(const Ctx& c, int u, int v)
{
    return texel_at<F>(c, wrap_u(c, u), wrap_v(c, v));
}

GS_INLINE int ifloor(float f)
{
    int i = static_cast<int>(f);
    return i - (static_cast<float>(i) > f);
}

// Per-channel a + (b - a) * f / 256, two channels at a time.
GS_INLINE uint32_t lerp_rgba(uint32_t a, uint32_t b, uint32_t f) // f in 0..256
{
    uint32_t g = 256 - f;
    uint32_t rb = (((a & 0x00ff00ffu) * g + (b & 0x00ff00ffu) * f) >> 8) & 0x00ff00ffu;
    uint32_t ag = (((a >> 8) & 0x00ff00ffu) * g + ((b >> 8) & 0x00ff00ffu) * f) & 0xff00ff00u;
    return rb | ag;
}

// Texel coordinates (in texels, pixel centers at +0.5) to a filtered color.
template <class F = Dyn> GS_INLINE uint32_t sample(const Ctx& c, float u, float v)
{
    if (!F::bil(c)) {
        return texel<F>(c, ifloor(u), ifloor(v));
    }
    u -= 0.5f;
    v -= 0.5f;
    int iu = ifloor(u);
    int iv = ifloor(v);
    uint32_t au = static_cast<uint32_t>((u - static_cast<float>(iu)) * 256.0f);
    uint32_t av = static_cast<uint32_t>((v - static_cast<float>(iv)) * 256.0f);
    int u0 = wrap_u(c, iu), u1 = wrap_u(c, iu + 1);
    int v0 = wrap_v(c, iv), v1 = wrap_v(c, iv + 1);
    uint32_t t00 = texel_at<F>(c, u0, v0);
    uint32_t t10 = texel_at<F>(c, u1, v0);
    uint32_t t01 = texel_at<F>(c, u0, v1);
    uint32_t t11 = texel_at<F>(c, u1, v1);
    return lerp_rgba(lerp_rgba(t00, t10, au), lerp_rgba(t01, t11, au), av);
}

GS_INLINE int clamp255(int v)
{
    return v < 0 ? 0 : v > 255 ? 255 : v;
}

// Texture function: combines the fragment color with the texel.
GS_INLINE uint32_t tex_function(const Ctx& c, int r, int g, int b, int a, uint32_t t)
{
    int tr = t & 0xff;
    int tg = (t >> 8) & 0xff;
    int tb = (t >> 16) & 0xff;
    int ta = t >> 24;
    int or_, og, ob, oa;
    switch (c.tfx) {
    case 0: // MODULATE
        or_ = clamp255((r * tr) >> 7);
        og = clamp255((g * tg) >> 7);
        ob = clamp255((b * tb) >> 7);
        oa = c.tcc ? clamp255((a * ta) >> 7) : a;
        break;
    case 1: // DECAL
        or_ = tr;
        og = tg;
        ob = tb;
        oa = c.tcc ? ta : a;
        break;
    case 2: // HIGHLIGHT
        or_ = clamp255(((r * tr) >> 7) + a);
        og = clamp255(((g * tg) >> 7) + a);
        ob = clamp255(((b * tb) >> 7) + a);
        oa = c.tcc ? clamp255(ta + a) : a;
        break;
    default: // HIGHLIGHT2
        or_ = clamp255(((r * tr) >> 7) + a);
        og = clamp255(((g * tg) >> 7) + a);
        ob = clamp255(((b * tb) >> 7) + a);
        oa = c.tcc ? ta : a;
        break;
    }
    return static_cast<uint32_t>(or_ | (og << 8) | (ob << 16) | (oa << 24));
}

// ---- Pixel pipeline ----


// Frame buffer pixel at element index `i` (from pixel_index) as A8B8G8R8.
GS_INLINE uint32_t read_frame_at(const Ctx& c, uint32_t i, int x, int y)
{
    uint32_t v = fast_psm(c.fpsm) ? load_index(c.fpsm, i) : read_pixel(c.fpsm, c.fbp, c.fbw, static_cast<uint32_t>(x), static_cast<uint32_t>(y));
    if (psm16(c.fpsm)) {
        uint32_t r = (v & 0x1f) << 3, g = ((v >> 5) & 0x1f) << 3, b = ((v >> 10) & 0x1f) << 3;
        return r | (g << 8) | (b << 16) | ((v & 0x8000) ? 0x80000000u : 0);
    }
    if (c.fpsm == PSMCT24) {
        return v | 0x80000000u; // no stored alpha; reads as 1.0
    }
    return v;
}

GS_INLINE void write_frame_at(const Ctx& c, uint32_t i, int x, int y, uint32_t rgba)
{
    uint32_t v = psm16(c.fpsm) ? pack16(rgba) : rgba;
    if (fast_psm(c.fpsm)) {
        store_index(c.fpsm, i, v);
    }
    else {
        write_pixel_raw(c.fpsm, c.fbp, c.fbw, static_cast<uint32_t>(x), static_cast<uint32_t>(y), v);
    }
}

GS_INLINE uint32_t frame_index(const Ctx& c, int x, int y)
{
    return fast_psm(c.fpsm) ? pixel_index(c.fpsm, c.fbp, c.fbw, static_cast<uint32_t>(x), static_cast<uint32_t>(y)) : 0;
}

GS_INLINE bool alpha_pass(const Ctx& c, int a)
{
    uint32_t ua = static_cast<uint32_t>(a);
    switch (c.atst) {
    case 0:
        return false;
    case 1:
        return true;
    case 2:
        return ua < c.aref;
    case 3:
        return ua <= c.aref;
    case 4:
        return ua == c.aref;
    case 5:
        return ua >= c.aref;
    case 6:
        return ua > c.aref;
    default:
        return ua != c.aref;
    }
}

// `zi_known`: the Z element index when the caller has already computed it (else ~0u).
template <class F = Dyn> GS_INLINE void draw_pixel(const Ctx& c, int x, int y, uint32_t z, uint32_t rgba, uint32_t zi_known = ~0u)
{
    if (c.scanmsk >= 2 && (static_cast<uint32_t>(y) & 1) == (c.scanmsk & 1)) {
        return;
    }
    bool write_fb = true;
    bool write_z = !c.zmsk;
    bool rgb_only = false;
    int a = static_cast<int>(rgba >> 24);
    if (c.ate && !alpha_pass(c, a)) {
        switch (c.afail) {
        case 0: // KEEP
            return;
        case 1: // FB_ONLY
            write_z = false;
            break;
        case 2: // ZB_ONLY
            write_fb = false;
            break;
        default: // RGB_ONLY
            write_z = false;
            rgb_only = true;
            break;
        }
    }

    const uint32_t fi = frame_index(c, x, y);
    uint32_t dst = 0;
    bool have_dst = false;
    if (c.date && (c.fpsm == PSMCT32 || psm16(c.fpsm))) {
        dst = read_frame_at(c, fi, x, y);
        have_dst = true;
        if (((dst >> 31) != 0) != c.datm) {
            return;
        }
    }

    uint32_t zi = 0;
    if (c.zte) {
        uint32_t zmax = c.zpsm == PSMZ32 ? 0xffffffffu : c.zpsm == PSMZ24 ? 0xffffffu : 0xffffu;
        uint32_t zz = std::min(z, zmax);
        const bool zfast = fast_psm(c.zpsm); // all valid Z formats
        zi = !zfast ? 0 : zi_known != ~0u ? zi_known : pixel_index(c.zpsm, c.zbp, c.fbw, static_cast<uint32_t>(x), static_cast<uint32_t>(y));
        if (c.ztst != 1) {
            if (c.ztst == 0) {
                return;
            }
            uint32_t old = zfast ? load_index(c.zpsm, zi) : read_pixel(c.zpsm, c.zbp, c.fbw, static_cast<uint32_t>(x), static_cast<uint32_t>(y));
            if (c.ztst == 2 ? zz < old : zz <= old) {
                return;
            }
        }
        z = zz;
    }
    else {
        write_z = false;
    }

    if (write_fb) {
        int sr = rgba & 0xff, sg = (rgba >> 8) & 0xff, sb = (rgba >> 16) & 0xff;
        int r = sr, g = sg, b = sb;
        if (F::abe(c) && (!c.pabe || (a & 0x80))) {
            if (!have_dst) {
                dst = read_frame_at(c, fi, x, y);
                have_dst = true;
            }
            int dr = dst & 0xff, dg = (dst >> 8) & 0xff, db = (dst >> 16) & 0xff;
            int da = static_cast<int>(dst >> 24);
            int ca[3] = { sr, dr, 0 };
            int cg[3] = { sg, dg, 0 };
            int cb[3] = { sb, db, 0 };
            int alphas[3] = { a, da, static_cast<int>(c.a_fix) };
            int f = alphas[std::min<uint32_t>(c.a_c, 2)];
            int ia = std::min<uint32_t>(c.a_a, 2), ib = std::min<uint32_t>(c.a_b, 2), id = std::min<uint32_t>(c.a_d, 2);
            r = (((ca[ia] - ca[ib]) * f) >> 7) + ca[id];
            g = (((cg[ia] - cg[ib]) * f) >> 7) + cg[id];
            b = (((cb[ia] - cb[ib]) * f) >> 7) + cb[id];
        }
        if (c.colclamp) {
            r = clamp255(r);
            g = clamp255(g);
            b = clamp255(b);
        }
        else {
            r &= 0xff;
            g &= 0xff;
            b &= 0xff;
        }
        int oa = a | (c.fba ? 0x80 : 0);
        uint32_t out = static_cast<uint32_t>(r | (g << 8) | (b << 16)) | (static_cast<uint32_t>(oa & 0xff) << 24);
        uint32_t mask = c.fbmsk;
        if (rgb_only) {
            mask |= 0xff000000u;
        }
        if (mask) {
            if (!have_dst) {
                dst = read_frame_at(c, fi, x, y);
            }
            out = (out & ~mask) | (dst & mask);
        }
        write_frame_at(c, fi, x, y, out);
    }
    if (write_z) {
        if (fast_psm(c.zpsm)) {
            store_index(c.zpsm, zi, z);
        }
        else {
            write_pixel_raw(c.zpsm, c.zbp, c.fbw, static_cast<uint32_t>(x), static_cast<uint32_t>(y), z);
        }
    }
}

// Interpolated attributes at a pixel.
struct Frag {
    double z;
    float r, g, b, a;
    float s, t, q;
    float u, v; // 1/16 texel
    float f;
};

// Shaded-pixel counts by primitive category (replay statistics; see draw_prim).
thread_local uint64_t* t_pixel_counter;
std::atomic<uint64_t> g_cat_pixels[32];
std::atomic<uint64_t> g_cat_prims[32];

template <class F = Dyn> GS_INLINE void shade(const Ctx& c, int x, int y, const Frag& fr, const Vertex& flat)
{
    ++*t_pixel_counter;
    // Early depth test: a fragment failing it writes nothing in any mode, so skip texturing.
    // draw_pixel repeats the test (on a cached line) and does the writes.
    uint32_t zi = ~0u;
    if (c.zte && c.ztst >= 2 && fast_psm(c.zpsm)) {
        double zd = fr.z < 0.0 ? 0.0 : fr.z > 4294967295.0 ? 4294967295.0 : fr.z;
        uint32_t zmax = c.zpsm == PSMZ32 ? 0xffffffffu : c.zpsm == PSMZ24 ? 0xffffffu : 0xffffu;
        uint32_t zz = std::min(static_cast<uint32_t>(zd), zmax);
        zi = pixel_index(c.zpsm, c.zbp, c.fbw, static_cast<uint32_t>(x), static_cast<uint32_t>(y));
        uint32_t old = load_index(c.zpsm, zi);
        if (c.ztst == 2 ? zz < old : zz <= old) {
            return;
        }
    }
    int r, g, b, a;
    if (F::iip(c)) {
        r = clamp255(static_cast<int>(fr.r));
        g = clamp255(static_cast<int>(fr.g));
        b = clamp255(static_cast<int>(fr.b));
        a = clamp255(static_cast<int>(fr.a));
    }
    else {
        r = flat.r;
        g = flat.g;
        b = flat.b;
        a = flat.a;
    }
    uint32_t rgba;
    if (F::tme(c)) {
        float tu;
        float tv;
        if (c.fst) {
            tu = fr.u * (1.0f / 16.0f);
            tv = fr.v * (1.0f / 16.0f);
        }
        else {
            float q = fr.q != 0.0f ? fr.q : 1e-20f;
            tu = fr.s / q * static_cast<float>(1 << c.tw);
            tv = fr.t / q * static_cast<float>(1 << c.th);
        }
        rgba = tex_function(c, r, g, b, a, sample<F>(c, tu, tv));
    }
    else {
        rgba = static_cast<uint32_t>(r | (g << 8) | (b << 16) | (a << 24));
    }
    if (F::fge(c)) {
        int f = clamp255(static_cast<int>(fr.f));
        uint32_t out = rgba & 0xff000000u;
        for (int sh = 0; sh < 24; sh += 8) {
            int cv = (rgba >> sh) & 0xff;
            int fc = (c.fogcol >> sh) & 0xff;
            out |= static_cast<uint32_t>((f * cv + (255 - f) * fc) >> 8) << sh;
        }
        rgba = out;
    }
    double z = fr.z < 0.0 ? 0.0 : fr.z > 4294967295.0 ? 4294967295.0 : fr.z;
    draw_pixel<F>(c, x, y, static_cast<uint32_t>(z), rgba, zi);
}

Frag frag_of(const Vertex& v)
{
    return Frag { static_cast<double>(v.z), static_cast<float>(v.r), static_cast<float>(v.g), static_cast<float>(v.b), static_cast<float>(v.a), v.s, v.t, v.q,
        static_cast<float>(v.u), static_cast<float>(v.v), static_cast<float>(v.f) };
}

Frag lerp_frag(const Frag& a, const Frag& b, float t)
{
    Frag o;
    o.z = a.z + (b.z - a.z) * t;
    o.r = a.r + (b.r - a.r) * t;
    o.g = a.g + (b.g - a.g) * t;
    o.b = a.b + (b.b - a.b) * t;
    o.a = a.a + (b.a - a.a) * t;
    o.s = a.s + (b.s - a.s) * t;
    o.t = a.t + (b.t - a.t) * t;
    o.q = a.q + (b.q - a.q) * t;
    o.u = a.u + (b.u - a.u) * t;
    o.v = a.v + (b.v - a.v) * t;
    o.f = a.f + (b.f - a.f) * t;
    return o;
}

bool in_scissor(const Ctx& c, int x, int y)
{
    return x >= c.scx0 && x <= c.scx1 && y >= c.scy0 && y <= c.scy1 && x < 2048 && y < 2048;
}

void draw_point(const Ctx& c, const Vertex& v)
{
    int x = (v.x + 8) >> 4;
    int y = (v.y + 8) >> 4;
    if (in_scissor(c, x, y) && my_row(y)) {
        shade(c, x, y, frag_of(v), v);
    }
}

void draw_line(const Ctx& c, const Vertex& v0, const Vertex& v1)
{
    float x0 = v0.x / 16.0f, y0 = v0.y / 16.0f, x1 = v1.x / 16.0f, y1 = v1.y / 16.0f;
    int steps = static_cast<int>(std::max(std::fabs(x1 - x0), std::fabs(y1 - y0)));
    Frag f0 = frag_of(v0), f1 = frag_of(v1);
    for (int i = 0; i <= steps && i < 4096; i++) {
        float t = steps ? static_cast<float>(i) / steps : 0.0f;
        int x = static_cast<int>(std::floor(x0 + (x1 - x0) * t + 0.5f));
        int y = static_cast<int>(std::floor(y0 + (y1 - y0) * t + 0.5f));
        if (i == steps && steps) {
            break; // the end point belongs to the next segment
        }
        if (in_scissor(c, x, y) && my_row(y)) {
            shade(c, x, y, lerp_frag(f0, f1, t), v1);
        }
    }
}

inline int64_t floor_div(int64_t a, int64_t b) // b > 0
{
    return a >= 0 ? a / b : -((-a + b - 1) / b);
}

template <class Mode> void draw_triangle(const Ctx& c, const Vertex& a, const Vertex& b0, const Vertex& c0)
{
    const Vertex* v0 = &a;
    const Vertex* v1 = &b0;
    const Vertex* v2 = &c0;
    int64_t area = static_cast<int64_t>(v1->x - v0->x) * (v2->y - v0->y) - static_cast<int64_t>(v2->x - v0->x) * (v1->y - v0->y);
    if (area == 0) {
        return;
    }
    const Vertex& flat = c0; // flat shading takes the last vertex's color
    if (area < 0) {
        std::swap(v1, v2);
        area = -area;
    }
    int miny = std::min({ v0->y, v1->y, v2->y });
    int maxy = std::max({ v0->y, v1->y, v2->y });
    int minx = std::min({ v0->x, v1->x, v2->x });
    int maxx = std::max({ v0->x, v1->x, v2->x });
    int px0 = std::max((minx + 15) >> 4, c.scx0);
    int px1 = std::min(maxx >> 4, std::min(c.scx1, 2047));
    int py0 = std::max((miny + 15) >> 4, c.scy0);
    int py1 = std::min(maxy >> 4, std::min(c.scy1, 2047));
    if (px0 > px1 || py0 > py1 || !my_rows(py0, py1)) {
        return;
    }

    // Edge functions in 1/16 pixel: E = dx * (y - oy) - dy * (x - ox) + bias >= 0 inside.
    // Pixels exactly on a right or bottom edge belong to the neighbouring triangle.
    struct Edge {
        int64_t dx, dy, ox, oy, bias;
    };
    auto make_edge = [](const Vertex& p, const Vertex& q) {
        Edge e { q.x - p.x, q.y - p.y, p.x, p.y, 0 };
        bool top_left = e.dy > 0 || (e.dy == 0 && e.dx < 0);
        e.bias = top_left ? 0 : -1;
        return e;
    };
    const Edge edges[3] = { make_edge(*v0, *v1), make_edge(*v1, *v2), make_edge(*v2, *v0) };

    // Attribute planes: value at (px, py) = base + dx * px + dy * py (pixel units).
    enum { R, G, B, A, S, T, Q, U, V, F, N };
    float at0[N] = { float(v0->r), float(v0->g), float(v0->b), float(v0->a), v0->s, v0->t, v0->q, float(v0->u), float(v0->v), float(v0->f) };
    float at1[N] = { float(v1->r), float(v1->g), float(v1->b), float(v1->a), v1->s, v1->t, v1->q, float(v1->u), float(v1->v), float(v1->f) };
    float at2[N] = { float(v2->r), float(v2->g), float(v2->b), float(v2->a), v2->s, v2->t, v2->q, float(v2->u), float(v2->v), float(v2->f) };
    double ex1 = v1->x - v0->x, ey1 = v1->y - v0->y, ex2 = v2->x - v0->x, ey2 = v2->y - v0->y;
    double inv = 16.0 / static_cast<double>(area); // gradients per pixel (16 subpixels)
    float gdx[N], gdy[N], base[N];
    for (int i = 0; i < N; i++) {
        double d1 = at1[i] - at0[i], d2 = at2[i] - at0[i];
        double dx = (d1 * ey2 - d2 * ey1) * inv;
        double dy = (d2 * ex1 - d1 * ex2) * inv;
        gdx[i] = static_cast<float>(dx);
        gdy[i] = static_cast<float>(dy);
        base[i] = static_cast<float>(at0[i] - dx * v0->x / 16.0 - dy * v0->y / 16.0);
    }
    double zd1 = static_cast<double>(v1->z) - v0->z, zd2 = static_cast<double>(v2->z) - v0->z;
    double zdx = (zd1 * ey2 - zd2 * ey1) * inv;
    double zdy = (zd2 * ex1 - zd1 * ex2) * inv;
    double zbase = v0->z - zdx * v0->x / 16.0 - zdy * v0->y / 16.0;

    for (int py = py0; py <= py1; py++) {
        if (!my_row(py)) {
            continue;
        }
        int64_t y16 = static_cast<int64_t>(py) * 16;
        int64_t lo = px0;
        int64_t hi = px1;
        for (const Edge& e : edges) {
            // E(px) = k - 16 * dy * px
            int64_t k = e.dx * (y16 - e.oy) + e.dy * e.ox + e.bias;
            if (e.dy == 0) {
                if (k < 0) {
                    lo = 1;
                    hi = 0;
                }
            }
            else if (e.dy > 0) {
                hi = std::min(hi, floor_div(k, 16 * e.dy));
            }
            else {
                lo = std::max(lo, -floor_div(k, -16 * e.dy)); // ceil(-k / (-16 dy))
            }
        }
        if (lo > hi) {
            continue;
        }
        Frag fr;
        float fx = static_cast<float>(lo);
        float fy = static_cast<float>(py);
        float cur[N];
        for (int i = 0; i < N; i++) {
            cur[i] = base[i] + gdx[i] * fx + gdy[i] * fy;
        }
        double z = zbase + zdx * lo + zdy * py;
        const bool pf = hi - lo >= 8;
        for (int64_t px = lo; px <= hi; px++) {
            if (pf && (px & 7) == 0) {
                prefetch_group(c.fpsm, c.fbp, c.zpsm, c.zbp, c.zte, c.fbw, static_cast<uint32_t>(px + 8), static_cast<uint32_t>(py));
            }
            fr.z = z;
            fr.r = cur[R];
            fr.g = cur[G];
            fr.b = cur[B];
            fr.a = cur[A];
            fr.s = cur[S];
            fr.t = cur[T];
            fr.q = cur[Q];
            fr.u = cur[U];
            fr.v = cur[V];
            fr.f = cur[F];
            shade<Mode>(c, static_cast<int>(px), py, fr, flat);
            for (int i = 0; i < N; i++) {
                cur[i] += gdx[i];
            }
            z += zdx;
        }
    }
}

// The triangle rasterizer for this context's modes: a fixed instantiation when one exists.
void draw_triangle_any(const Ctx& c, const Vertex& a, const Vertex& b, const Vertex& v2)
{
    using Fn = void (*)(const Ctx&, const Vertex&, const Vertex&, const Vertex&);
#define GS_TRI(T, B, A, G, I) &draw_triangle<Fixed<T, B, A, G, I>>
#define GS_TRI_I(T, B, A, G) GS_TRI(T, B, A, G, false), GS_TRI(T, B, A, G, true)
#define GS_TRI_G(T, B, A) GS_TRI_I(T, B, A, false), GS_TRI_I(T, B, A, true)
#define GS_TRI_A(T, B) GS_TRI_G(T, B, false), GS_TRI_G(T, B, true)
#define GS_TRI_B(T) GS_TRI_A(T, false), GS_TRI_A(T, true)
    static const Fn table[3 * 16] = { GS_TRI_A(0, false), GS_TRI_A(0, false), GS_TRI_B(1), GS_TRI_B(2) };
#undef GS_TRI
#undef GS_TRI_I
#undef GS_TRI_G
#undef GS_TRI_A
#undef GS_TRI_B
    int tex = !c.tme ? 0 : c.tex ? 1 : 2;
    int index = tex * 16 + (tex && c.bilinear ? 8 : 0) + (c.abe ? 4 : 0) + (c.fge ? 2 : 0) + (c.iip ? 1 : 0);
    table[index](c, a, b, v2);
}

void draw_sprite(const Ctx& c, const Vertex& a, const Vertex& b)
{
    // Covers [x0, x1) x [y0, y1); color, Z and fog come from the second vertex,
    // texture coordinates are interpolated across the rectangle.
    const Vertex& l = a.x <= b.x ? a : b;
    const Vertex& r = a.x <= b.x ? b : a;
    const Vertex& t = a.y <= b.y ? a : b;
    const Vertex& bt = a.y <= b.y ? b : a;
    int px0 = std::max((l.x + 15) >> 4, c.scx0);
    int px1 = std::min(((r.x + 15) >> 4) - 1, std::min(c.scx1, 2047));
    int py0 = std::max((t.y + 15) >> 4, c.scy0);
    int py1 = std::min(((bt.y + 15) >> 4) - 1, std::min(c.scy1, 2047));
    if (px0 > px1 || py0 > py1 || !my_rows(py0, py1)) {
        return;
    }
    float spanx = static_cast<float>(r.x - l.x);
    float spany = static_cast<float>(bt.y - t.y);
    float du = spanx > 0 ? (r.u - l.u) * 16.0f / spanx : 0.0f;
    float ds = spanx > 0 ? (r.s - l.s) * 16.0f / spanx : 0.0f;
    float u0 = spanx > 0 ? l.u + (r.u - l.u) * (px0 * 16.0f - l.x) / spanx : l.u;
    float s0 = spanx > 0 ? l.s + (r.s - l.s) * (px0 * 16.0f - l.x) / spanx : l.s;
    Frag fr = frag_of(b);
    for (int py = py0; py <= py1; py++) {
        if (!my_row(py)) {
            continue;
        }
        float ty = spany > 0 ? (py * 16.0f - t.y) / spany : 0.0f;
        fr.v = t.v + (bt.v - t.v) * ty;
        fr.t = t.t + (bt.t - t.t) * ty;
        fr.u = u0;
        fr.s = s0;
        for (int px = px0; px <= px1; px++) {
            shade(c, px, py, fr, b);
            fr.u += du;
            fr.s += ds;
        }
    }
}

// ---- Primitive batch ----

struct QueuedPrim {
    Ctx c;
    int type;
    Vertex v[3];
};
uint64_t g_flushes; // batches submitted, for dump_stats
uint64_t g_barriers; // of which barrier batches
struct ProgStats {
    uint64_t prims, outside, area;
};
std::map<uint32_t, ProgStats> g_prog_stats; // per VU1 program that was running (dump_stats)

// Category for statistics: sprite or triangle-ish, texture (none, decoded, direct),
// bilinear, blending.
int prim_category(const QueuedPrim& p)
{
    int k = p.type == SPRITE ? 16 : 0;
    k |= !p.c.tme ? 0 : p.c.tex ? 4 : 8;
    k |= p.c.bilinear && p.c.tme ? 2 : 0;
    k |= p.c.abe ? 1 : 0;
    return k;
}

void draw_prim(const QueuedPrim& p)
{
    thread_local uint64_t sink;
    static const bool stats = std::getenv("IMOQ_GS_PIXEL_STATS") != nullptr;
    const bool count = stats || ps2::perf::g_count_pixels.load(std::memory_order_relaxed);
    uint64_t local = 0;
    t_pixel_counter = count ? &local : &sink;
    switch (p.type) {
    case POINT:
        draw_point(p.c, p.v[0]);
        break;
    case LINE:
    case LINESTRIP:
        draw_line(p.c, p.v[0], p.v[1]);
        break;
    case SPRITE:
        draw_sprite(p.c, p.v[0], p.v[1]);
        break;
    default:
        draw_triangle_any(p.c, p.v[0], p.v[1], p.v[2]);
        break;
    }
    if (count && local) {
        ps2::perf::add(ps2::perf::counters().pixels, local);
    }
    if (stats && local) {
        int k = prim_category(p);
        g_cat_pixels[k] += local;
        g_cat_prims[k]++;
    }
}

void run_bands(const QueuedPrim* prims, size_t count, int band, int nbands)
{
    static const bool no_raster = std::getenv("IMOQ_GS_NO_RASTER") != nullptr; // benchmarks: everything but drawing
    if (no_raster) {
        return;
    }
    t_band = band;
    t_nbands = nbands;
    for (size_t i = 0; i < count; i++) {
        draw_prim(prims[i]);
    }
    t_band = 0;
    t_nbands = 1;
}

// The layouts a batch draws with (buffer base, width, format) and the pages each covers.
// Bands split work by rows of the target, so two batches writing the same memory through
// different layouts (a downsample into a buffer at half the width, Z copied as color)
// can't run on independent bands: the later one becomes a barrier.
struct WriteLayout {
    uint32_t key;
    PageSet pages;
};
using WriteLayouts = std::vector<WriteLayout>;

bool layouts_conflict(const WriteLayouts& a, const WriteLayouts& b)
{
    for (const WriteLayout& x : a) {
        for (const WriteLayout& y : b) {
            if (x.key != y.key && (x.pages & y.pages).any()) {
                return true;
            }
        }
    }
    return false;
}

// A submitted batch: primitives plus the pages they draw into and sample, and decoded
// textures replaced while it was queued (freed with the batch).
struct Batch {
    uint64_t id = 0;
    std::vector<QueuedPrim> prims;
    PageSet writes;
    PageSet reads;
    WriteLayouts layouts;
    std::vector<Texels> retired;
    // Set when this batch samples pages an earlier queued batch draws into (or draws into
    // pages one samples): every band must then finish the earlier batches first.
    // The newest earlier batch this one depends on (0: none): it samples pages that one
    // draws into, draws into pages it samples or through another layout, or uses a
    // texture that one decodes. No band starts this batch before that one has finished.
    uint64_t dep = 0;
    int bands_left = 0;
    bool finished = false;
    // Operations on local memory run before the primitives (queued uploads and texture
    // decodes): the first band to start the batch runs them, the others wait for that.
    std::vector<std::function<void()>> ops;
    std::atomic<int> ops_state { 0 }; // 0 not started, 1 running, 2 done
    PageSet prim_writes;              // pages the primitives (not the operations) draw into
    PageSet prim_reads;               // pages the primitives sample directly (direct-color textures)
};

// Rasterizer threads: each owns interleaved 8-row bands and runs the submitted batches in
// order, like the GS FIFO. Bands are disjoint, so a band may run ahead into later batches
// without waiting for the others, except at a barrier batch (render-to-texture). The EE
// thread only waits when it touches memory a queued batch uses or the queue is full.
// IMOQ_GS_THREADS overrides the thread count.
struct Pool {
    int bands = 1;
    std::mutex m;
    std::condition_variable work_cv, done_cv, ops_cv;
    std::deque<Batch*> queue; // submitted, not yet finished by every band
    std::atomic<uint64_t> done_id { 0 }; // every batch up to this one is finished
    std::atomic<int64_t> busy_ns[16] = {}; // time each band spent drawing (benchmarks)

    void init()
    {
        int n = static_cast<int>(std::thread::hardware_concurrency());
        n = std::clamp(n - 2, 1, 12); // leave room for the EE, DMA and host threads
        if (const char* e = std::getenv("IMOQ_GS_THREADS")) {
            n = std::clamp(std::atoi(e), 1, 16);
        }
        bands = n;
        ps2::perf::counters().raster_threads = n;
        for (int b = 0; b < n; b++) {
            std::thread([this, b] { worker(b); }).detach();
        }
    }

    // With m held: the batch after `last`, if this band may start it.
    Batch* next_for(uint64_t last)
    {
        for (Batch* b : queue) {
            if (b->id > last) {
                if (b->dep && done_id.load() < b->dep) {
                    return nullptr;
                }
                return b;
            }
        }
        return nullptr;
    }

    void worker(int band)
    {
        uint64_t last = 0;
        for (;;) {
            Batch* batch;
            {
                std::unique_lock<std::mutex> lk(m);
                work_cv.wait(lk, [&] { return (batch = next_for(last)) != nullptr; });
            }
            auto tb = std::chrono::steady_clock::now();
            if (!batch->ops.empty()) {
                int expected = 0;
                if (batch->ops_state.compare_exchange_strong(expected, 1)) {
                    for (auto& op : batch->ops) {
                        op();
                    }
                    {
                        std::lock_guard<std::mutex> lk(m);
                        batch->ops_state.store(2);
                    }
                    ops_cv.notify_all();
                }
                else if (batch->ops_state.load() != 2) {
                    // Block (not spin): spinning bands took CPU from the DMA and EE threads.
                    std::unique_lock<std::mutex> lk(m);
                    ops_cv.wait(lk, [&] { return batch->ops_state.load() == 2; });
                }
            }
            run_bands(batch->prims.data(), batch->prims.size(), band, bands);
            int64_t ns = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - tb).count();
            busy_ns[band] += ns;
            ps2::perf::add(ps2::perf::counters().raster_busy_ns, static_cast<uint64_t>(ns));
            last = batch->id;
            std::lock_guard<std::mutex> lk(m);
            if (--batch->bands_left == 0) {
                batch->finished = true;
                bool progressed = false;
                while (!queue.empty() && queue.front()->finished) {
                    Batch* f = queue.front();
                    queue.pop_front();
                    done_id = f->id;
                    delete f;
                    progressed = true;
                }
                if (progressed) {
                    done_cv.notify_all();
                    work_cv.notify_all(); // a batch waiting on a dependency may be startable now
                }
            }
        }
    }

    void submit(Batch* batch)
    {
        std::lock_guard<std::mutex> lk(m);
        batch->bands_left = bands;
        queue.push_back(batch);
        work_cv.notify_all();
    }

    void wait_for(uint64_t id)
    {
        if (done_id >= id) {
            return;
        }
        std::unique_lock<std::mutex> lk(m);
        done_cv.wait(lk, [&] { return done_id >= id; });
    }

    bool wait_until(uint64_t id, std::chrono::steady_clock::time_point deadline)
    {
        if (done_id >= id) {
            return true;
        }
        std::unique_lock<std::mutex> lk(m);
        return done_cv.wait_until(lk, deadline, [&] { return done_id >= id; });
    }
};
Pool* g_pool;
Batch* g_filling;
uint64_t g_next_batch_id = 1;
// Submitted, possibly unfinished batches: id and pages, for conflict checks on this thread.
struct PendingPages {
    uint64_t id;
    PageSet writes;
    PageSet reads;
    WriteLayouts layouts;
    PageSet prim_writes; // drawing only (writes also has the operations')
};
std::deque<PendingPages> g_pending;
constexpr size_t kMaxQueued = 256;
std::atomic<int> g_vsyncs_since_submit { 0 };
std::atomic<int> g_vsyncs_since_swap { 0 }; // (the GPU drawing alone: a game that stopped swapping)
int g_frame_vsyncs; // the fields the frame just swapped took (milestone 4: interpolated frames)
uint64_t g_display_job; // batch that draws the frame on display (0: none pending)
double g_wait_ms;       // time callers spent waiting for the rasterizer, for dump_stats

Pool& pool()
{
    if (!g_pool) {
        g_pool = new Pool;
        g_pool->init();
    }
    return *g_pool;
}

Batch& filling()
{
    if (!g_filling) {
        g_filling = new Batch;
        g_filling->id = g_next_batch_id++;
    }
    return *g_filling;
}

uint64_t current_batch_id()
{
    return filling().id;
}

bool batch_done(uint64_t id)
{
    return !g_pool || g_pool->done_id >= id || (g_filling && id > g_filling->id);
}

void retire_texels(Texels&& texels)
{
    filling().retired.push_back(std::move(texels)); // freed after every earlier batch is done
}

// Why the last wait happened, for the replay report: 0 queue full, 1 flush, 2 memory sync.
int g_wait_why;
double g_wait_by[5];
int g_sync_tag; // 0 other, 1 CLUT load, 2 transfer

void wait_batch(uint64_t id)
{
    if (!g_pool || g_pool->done_id >= id) {
        return;
    }
    if (id >= current_batch_id()) {
        submit_batch(); // the batch still filling: it runs once submitted
    }
    auto t0 = std::chrono::steady_clock::now();
    g_pool->wait_for(id);
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    g_wait_ms += ms;
    g_wait_by[g_wait_why] += ms;
    ps2::perf::add(ps2::perf::counters().dma_raster_wait_ns, static_cast<uint64_t>(ms * 1e6));
}

void prune_pending()
{
    uint64_t done = g_pool ? g_pool->done_id.load() : 0;
    while (!g_pending.empty() && g_pending.front().id <= done) {
        g_pending.pop_front();
    }
}

bool batch_empty()
{
    // A batch of only queued operations (uploads, decodes) still has to run, and one holding retired
    // texels (freed once it's done): with the CPU rasterizer off a quiet scene has neither primitives
    // nor operations, and a batch that was never submitted kept every texture decoded since (the
    // online client's memory grew by about 170 MB a minute idle in a field).
    return !g_filling || (g_filling->prims.empty() && g_filling->ops.empty() && g_filling->retired.empty());
}

// Hands the filling batch to the rasterizer threads without waiting for it.
void submit_batch()
{
    g_vsyncs_since_submit = 0;
    if (batch_empty()) {
        return;
    }
    prune_pending();
    if (g_pending.size() >= kMaxQueued) {
        g_wait_why = 0;
        wait_batch(g_pending.front().id);
        prune_pending();
    }
    Batch* b = g_filling;
    g_filling = nullptr;
    for (const PendingPages& p : g_pending) {
        if ((b->reads & p.writes).any() || (b->writes & p.reads).any() || layouts_conflict(b->layouts, p.layouts)) {
            b->dep = std::max(b->dep, p.id);
        }
    }
    if (b->dep) {
        g_barriers++;
        ps2::perf::add(ps2::perf::counters().dep_batches, 1);
    }
    ps2::perf::add(ps2::perf::counters().batches, 1);
    g_pending.push_back({ b->id, b->writes, b->reads, b->layouts, b->prim_writes });
    g_flushes++;
    pool().submit(b);
}

// Queues an operation on local memory (see Batch::ops) after everything queued so far:
// it runs before the primitives of the batch being filled, so a batch that already has
// primitives is submitted first. Returns the id of the batch it belongs to.
uint64_t submit_op(const PageSet& writes, const PageSet& reads, std::function<void()> fn)
{
    // A batch's operations run before its primitives. An operation that none of the
    // filling batch's primitives depends on (they neither sample nor draw what it writes,
    // nor draw what it reads; decoded textures are sampled from copies) gives the same
    // result run ahead of them, so it joins the batch: the game uploads textures between
    // draws, and splitting each time made thousands of tiny ordered batches.
    static const bool split_ops = std::getenv("IMOQ_GS_SPLIT_OPS") != nullptr; // reference runs
    if (g_filling && !g_filling->prims.empty() &&
        (split_ops || (writes & (g_filling->prim_reads | g_filling->prim_writes)).any() || (reads & g_filling->prim_writes).any())) {
        submit_batch();
    }
    Batch& b = filling();
    // Everything earlier that draws into or samples what it writes, or draws into what it
    // reads, must have landed.
    prune_pending();
    for (const PendingPages& p : g_pending) {
        if ((writes & (p.writes | p.reads)).any() || (reads & p.writes).any()) {
            b.dep = std::max(b.dep, p.id);
        }
    }
    b.ops.push_back(std::move(fn));
    b.writes |= writes;
    b.reads |= reads;
    return b.id;
}

// Whether queued (or filling) drawing writes any of `pages`.
bool pending_writes(const PageSet& pages)
{
    if (g_filling && (pages & g_filling->writes).any()) {
        return true;
    }
    prune_pending();
    for (const PendingPages& p : g_pending) {
        if ((pages & p.writes).any()) {
            return true;
        }
    }
    return false;
}

bool pending_access(const PageSet& pages)
{
    if (g_filling && (pages & (g_filling->writes | g_filling->reads)).any()) {
        return true;
    }
    prune_pending();
    for (const PendingPages& p : g_pending) {
        if ((pages & (p.writes | p.reads)).any()) {
            return true;
        }
    }
    return false;
}

uint64_t last_submitted()
{
    prune_pending();
    return g_pending.empty() ? 0 : g_pending.back().id;
}

// Everything queued so far is in local memory when this returns.
void flush_batch()
{
    submit_batch();
    g_wait_why = 1;
    wait_batch(last_submitted());
}

// Local memory in `pages` is about to be read (or, with `writing`, written) outside the
// rasterizer: wait for queued drawing into it, and before writing, for queued sampling of it.
void sync_pages(const PageSet& pages, bool writing)
{
    if (g_filling && (pages & (writing ? (g_filling->writes | g_filling->reads) : g_filling->writes)).any()) {
        flush_batch();
        return;
    }
    prune_pending();
    uint64_t need = 0;
    for (const PendingPages& p : g_pending) {
        if ((pages & (writing ? (p.writes | p.reads) : p.writes)).any()) {
            need = p.id;
        }
    }
    if (need) {
        g_wait_why = 2 + g_sync_tag;
        wait_batch(need);
    }
}

bool nothing_queued()
{
    prune_pending();
    return batch_empty() && g_pending.empty();
}

// Writes buffers given as "bp,bw,psm,w,h,path;..." (hex bp/psm) through read_pixel (debugging).
void dump_buffers(const char* specs)
{
    // IMOQ_DUMP_BUF=bp,bw,psm,w,h,path (hex bp/psm) writes one buffer through read_pixel.
    for (const char* spec = specs; spec && *spec; spec = std::strchr(spec, ';') ? std::strchr(spec, ';') + 1 : nullptr) {
        unsigned bp, bw, psm, w, h;
        char path[256];
        if (std::sscanf(spec, "%x,%u,%x,%u,%u,%255[^;]", &bp, &bw, &psm, &w, &h, path) == 6) {
            if (std::FILE* f = std::fopen(path, "wb")) {
                std::fprintf(f, "P6\n%u %u\n255\n", w, h);
                for (uint32_t y = 0; y < h; y++) {
                    for (uint32_t x = 0; x < w; x++) {
                        uint32_t v = read_pixel(psm, bp, bw, x, y);
                        if (transfer_bpp(psm) <= 8) {
                            v = v * (transfer_bpp(psm) == 4 ? 0x111111u : 0x010101u);
                        }
                        unsigned char px[3] = { static_cast<unsigned char>(v), static_cast<unsigned char>(v >> 8), static_cast<unsigned char>(v >> 16) };
                        std::fwrite(px, 1, 3, f);
                    }
                }
                std::fclose(f);
            }
        }
    }
}

uint32_t layout_key(uint32_t bp, uint32_t bw, uint32_t psm)
{
    return bp | (bw << 14) | (psm << 20);
}

// Records a primitive's write rectangle in the filling batch. Writing memory the batch
// already writes through another layout starts a new batch (which becomes a barrier).
void add_write(uint32_t key, uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1)
{
    PageSet pages;
    rect_pages(psm, bp, bw, x0, y0, x1, y1, pages);
    for (const WriteLayout& l : filling().layouts) {
        if (l.key != key && (l.pages & pages).any()) {
            submit_batch();
            break;
        }
    }
    Batch& b = filling();
    b.writes |= pages;
    b.prim_writes |= pages;
    for (WriteLayout& l : b.layouts) {
        if (l.key == key) {
            l.pages |= pages;
            return;
        }
    }
    b.layouts.push_back({ key, pages });
}

void gpu_prim(const Ctx& c, int prim, const Vertex* v);
void enqueue(const Ctx& c, int prim, const Vertex* v)
{
    if (gpu::active()) {
        gpu_prim(c, prim, v); // (shadowing: the CPU rasterizer draws it too)
    }
    // IMOQ_TRACE_FRAME_PRIMS=N logs every primitive drawn during the game's Nth buffer swap
    // (one whole frame), skipping the scene's own geometry into the frame buffer.
    // IMOQ_DUMP_AT_TEX=tbp,psm,frame (hex tbp/psm): once that host frame is reached, the first prim draws with that texture,
    // flush and write the texture (as its own format) and the frame to tex_at.ppm / fb_at.ppm.
    if (c.tme) {
        static unsigned at_tbp = 0, at_psm = 0;
        static long at_swap = -1;
        static bool parsed = false, done = false;
        if (!parsed) {
            parsed = true;
            if (const char* e = std::getenv("IMOQ_DUMP_AT_TEX")) {
                std::sscanf(e, "%x,%x,%ld", &at_tbp, &at_psm, &at_swap);
            }
        }
        if (!done && at_swap >= 0 && gHostFrame.load() >= at_swap && c.tbp == at_tbp && c.tpsm == at_psm) {
            done = true;
            flush_batch();
            auto dump = [](const char* name, uint32_t psm, uint32_t bp, uint32_t bw, uint32_t w, uint32_t h) {
                if (std::FILE* f = std::fopen(name, "wb")) {
                    std::fprintf(f, "P6\n%u %u\n255\n", w, h);
                    for (uint32_t y = 0; y < h; y++) {
                        for (uint32_t x = 0; x < w; x++) {
                            uint32_t v = read_pixel(psm, bp, bw, x, y);
                            unsigned char px[3] = { static_cast<unsigned char>(v), static_cast<unsigned char>(v >> 8), static_cast<unsigned char>(v >> 16) };
                            std::fwrite(px, 1, 3, f);
                        }
                    }
                    std::fclose(f);
                }
            };
            dump("tex_at.ppm", c.tpsm == PSMCT24 ? PSMCT32 : c.tpsm, c.tbp, c.tbw, 1u << c.tw, 1u << c.th);
            dump("fb_at.ppm", PSMCT32, c.fbp, c.fbw, 512, 448);
            dump_buffers(std::getenv("IMOQ_DUMP_AT_BUF")); // more buffers at the same moment
            ps2_log("[gs] dumped texture %04x at swap %d (prim %d, fb %05x)", c.tbp, gSwapCount.load(), prim, c.fbp);
        }
    }
    static const long trace_swap = std::getenv("IMOQ_TRACE_FRAME_PRIMS") ? std::atol(std::getenv("IMOQ_TRACE_FRAME_PRIMS")) : -1;
    // Negative values -N trace host frame N instead, logging each change of draw state.
    static uint64_t last_key = ~0ull;
    bool trace_this = false;
    if (trace_swap >= 0) {
        trace_this = gSwapCount.load() == trace_swap && (prim == SPRITE || c.fbp >= 0x2000 || (c.tme && c.tbp < 0x2000 && !is_clut_format(c.tpsm)));
    }
    else if (gHostFrame.load() == -trace_swap) {
        uint64_t key = static_cast<uint64_t>(c.fbp) | static_cast<uint64_t>(c.fbw) << 14 | static_cast<uint64_t>(c.tme ? c.tbp : 0x3fff) << 20 |
            static_cast<uint64_t>(c.tpsm) << 34 | static_cast<uint64_t>(prim) << 40 | static_cast<uint64_t>(c.abe) << 43 |
            static_cast<uint64_t>(c.zte | c.ztst << 1 | c.zbp << 3) << 44 | static_cast<uint64_t>(c.zmsk) << 60;
        trace_this = key != last_key || prim == SPRITE;
        last_key = key;
    }
    // IMOQ_TRACE_PIXEL=frame,x,y (replay only): every primitive whose box covers that pixel
    // while the replay draws displayed frame `frame`.
    static int pix[3] = { -1, 0, 0 };
    static bool pix_parsed = false;
    if (!pix_parsed) {
        pix_parsed = true;
        if (const char* e = std::getenv("IMOQ_TRACE_PIXEL")) {
            std::sscanf(e, "%d,%d,%d", &pix[0], &pix[1], &pix[2]);
        }
    }
    if (pix[0] >= 0 && g_replay_frame + 1 == pix[0]) {
        int n = prim == SPRITE || prim == LINE || prim == LINESTRIP ? 2 : prim >= TRIANGLE && prim <= TRIFAN ? 3 : 1;
        int bx0 = 1 << 30, by0 = 1 << 30, bx1 = -(1 << 30), by1 = -(1 << 30);
        for (int i = 0; i < n; i++) {
            bx0 = std::min(bx0, v[i].x >> 4);
            by0 = std::min(by0, v[i].y >> 4);
            bx1 = std::max(bx1, (v[i].x + 15) >> 4);
            by1 = std::max(by1, (v[i].y + 15) >> 4);
        }
        if (pix[1] >= bx0 && pix[1] <= bx1 && pix[2] >= by0 && pix[2] <= by1 && c.fbp < 0x2000) {
            trace_this = true;
        }
    }
    if (trace_this) {
        int n = prim == SPRITE || prim == LINE || prim == LINESTRIP ? 2 : prim >= TRIANGLE && prim <= TRIFAN ? 3 : 1;
        ps2_log("[prim] p%d fb %05x/%u/%02x msk %08x tex %s %04x/%u/%02x %ux%u bil %d abe %d alpha %llx test %llx | %d,%d uv %d,%d st %.3g,%.3g q %.3g | %d,%d uv %d,%d st %.3g,%.3g q %.3g%s z %04x/%02x m%d sc %d,%d-%d,%d",
            prim, c.fbp, c.fbw, c.fpsm, c.fbmsk, c.tme ? "on" : "off", c.tbp, c.tbw, c.tpsm, 1u << c.tw, 1u << c.th, c.bilinear, c.abe,
            static_cast<unsigned long long>(c.a_a | c.a_b << 2 | c.a_c << 4 | c.a_d << 6 | static_cast<uint64_t>(c.a_fix) << 32),
            static_cast<unsigned long long>(c.ate | c.atst << 1 | c.aref << 4 | c.afail << 12 | c.zte << 16 | c.ztst << 17), v[0].x - 0 * c.ofx, v[0].y, v[0].u, v[0].v,
            v[0].s, v[0].t, v[0].q, v[1].x, v[1].y, v[1].u, v[1].v, v[1].s, v[1].t, v[1].q, n == 3 ? " (tri)" : "", c.zbp, c.zpsm, c.zmsk, c.scx0, c.scy0, c.scx1, c.scy1);
    }
    // Mark the pages this primitive can write (frame and Z) for the texture cache.
    int n = prim == SPRITE || prim == LINE || prim == LINESTRIP ? 2 : prim >= TRIANGLE && prim <= TRIFAN ? 3 : 1;
    int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
    for (int i = 0; i < n; i++) {
        x0 = std::min(x0, v[i].x >> 4);
        y0 = std::min(y0, v[i].y >> 4);
        x1 = std::max(x1, (v[i].x + 15) >> 4);
        y1 = std::max(y1, (v[i].y + 15) >> 4);
    }
    x0 = std::max(x0, c.scx0);
    y0 = std::max(y0, c.scy0);
    x1 = std::min({ x1, c.scx1, 2047 });
    y1 = std::min({ y1, c.scy1, 2047 });
    static const bool prog_stats = std::getenv("IMOQ_GS_STATS") != nullptr; // per-program stats in dump_stats
    if (prog_stats) {
        auto& st = g_prog_stats[ps2::vu::g_vu1_program & 0x3fff];
        st.prims++;
        if (x0 > x1 || y0 > y1) {
            st.outside++;
        }
        else {
            st.area += static_cast<uint64_t>(x1 - x0 + 1) * static_cast<uint64_t>(y1 - y0 + 1);
        }
    }
    if (x0 > x1 || y0 > y1) {
        return; // nothing inside the scissor
    }
    {
        // IMOQ_TRACE_BIG=N logs N primitives whose bounding box exceeds half the screen.
        static long big_left = [] {
            const char* e = std::getenv("IMOQ_TRACE_BIG");
            return e ? std::atol(e) : 0L;
        }();
        uint64_t area = static_cast<uint64_t>(x1 - x0 + 1) * static_cast<uint64_t>(y1 - y0 + 1);
        if (big_left > 0 && area > 115000 && prim >= TRIANGLE && prim <= TRIFAN && c.tme && c.tpsm == PSMT8) {
            big_left--;
            ps2_log("[gs] big prim (VU1 program %04x) %d tex0 %016llx v0 %d,%d z %u q %g st %g,%g  v1 %d,%d z %u q %g  v2 %d,%d z %u q %g", ps2::vu::g_vu1_program, prim, static_cast<unsigned long long>(c.tex0),
                v[0].x >> 4, v[0].y >> 4, v[0].z, v[0].q, v[0].s, v[0].t, v[1].x >> 4, v[1].y >> 4, v[1].z, v[1].q, v[2].x >> 4, v[2].y >> 4, v[2].z, v[2].q);
        }
    }
    if (gpu::active() && gpu::raster_off()) {
        // The GPU draws it alone: only the pages it writes are noted (the texture cache).
        touch_rect(c.fpsm, c.fbp, c.fbw, x0, y0, x1, y1);
        uint32_t serial = g_serial_next++;
        rect_blocks_mark(c.fpsm, c.fbp, c.fbw, x0, y0, x1, y1, g_gpu_blocks, g_block_serial, serial);
        if (c.zte && !c.zmsk) {
            touch_rect(c.zpsm, c.zbp, c.fbw, x0, y0, x1, y1);
            rect_blocks_mark(c.zpsm, c.zbp, c.fbw, x0, y0, x1, y1, g_gpu_blocks, g_block_serial, serial);
        }
        ps2::perf::add(ps2::perf::counters().prims, 1);
        return;
    }
    if (g_cur_target) {
        uint64_t area = static_cast<uint64_t>(x1 - x0 + 1) * static_cast<uint64_t>(y1 - y0 + 1);
        g_cur_target->pixels += area; // bounding box, an upper bound
        g_cur_target->lit = std::max<uint64_t>(g_cur_target->lit, area);
    }
    PageSet tex_pages; // direct-color texture: sampled from local memory at raster time
    const bool direct_tex = c.tme && !c.tex;
    if (direct_tex) {
        // It must already be drawn when this batch runs (earlier batches finish first), and
        // later writes must wait for it.
        rect_pages(c.tpsm, c.tbp, c.tbw, 0, 0, (1 << c.tw) - 1, (1 << c.th) - 1, tex_pages);
        if ((tex_pages & filling().prim_writes).any()) { // the batch's operations run before its primitives
            submit_batch();
        }
        filling().reads |= tex_pages;
        filling().prim_reads |= tex_pages;
    }
    {
        // Drawing into pages an earlier primitive samples: start a new batch, since bands
        // run concurrently and a band could overwrite texels another band still reads.
        PageSet writes;
        rect_pages(c.fpsm, c.fbp, c.fbw, x0, y0, x1, y1, writes);
        if ((writes & filling().reads).any()) {
            submit_batch();
        }
    }
    touch_rect(c.fpsm, c.fbp, c.fbw, x0, y0, x1, y1);
    add_write(layout_key(c.fbp, c.fbw, c.fpsm), c.fpsm, c.fbp, c.fbw, x0, y0, x1, y1);
    if (c.zte) {
        // Z is read for the test even when masked.
        if (!c.zmsk) {
            touch_rect(c.zpsm, c.zbp, c.fbw, x0, y0, x1, y1);
        }
        add_write(layout_key(c.zbp, c.fbw, c.zpsm), c.zpsm, c.zbp, c.fbw, x0, y0, x1, y1);
    }
    ps2::perf::add(ps2::perf::counters().prims, 1);
    if (c.tex_entry >= 0) {
        // The batch may have been submitted since the lookup: the texels must outlive the
        // batch this primitive actually goes into.
        TexEntry& te = g_tex_cache[c.tex_entry];
        if (te.rgba.data() == c.tex) {
            te.used_batch = std::max(te.used_batch, filling().id);
        }
    }
    if (c.tex_batch && c.tex_batch < filling().id) {
        filling().dep = std::max(filling().dep, c.tex_batch); // its texture's decode; a decode in this batch runs first anyway
    }
    QueuedPrim p;
    p.c = c;
    p.type = prim;
    for (int i = 0; i < n; i++) {
        p.v[i] = v[i];
    }
    if (direct_tex) {
        // The checks above may have started a new batch since the reads were noted: the
        // batch the primitive lands in must know what it samples (its dependencies, and
        // operations merged ahead of its primitives).
        filling().reads |= tex_pages;
        filling().prim_reads |= tex_pages;
    }
    filling().prims.push_back(p);
    if (filling().prims.size() >= 4096) {
        submit_batch();
    }
}

// TEX0 is about to load a CLUT: queued primitives drawing into it must land first.
void flush_if_clut_drawn(uint64_t tex0)
{
    if (nothing_queued()) {
        return;
    }
    uint32_t cbp = static_cast<uint32_t>(bits(tex0, 37, 14));
    PageSet pages;
    if (bits(tex0, 55, 1)) {
        uint64_t texclut = g_regs[R_TEXCLUT];
        int cou = static_cast<int>(bits(texclut, 6, 6)) * 16;
        int cov = static_cast<int>(bits(texclut, 12, 10));
        rect_pages(PSMCT16, cbp, static_cast<uint32_t>(bits(texclut, 0, 6)), cou, cov, cou + 255, cov, pages);
    }
    else {
        rect_pages(PSMCT32, cbp, 1, 0, 0, 15, 15, pages);
    }
    sync_pages(pages, false);
}

// A transfer is about to write (or copy from) local memory.
void flush_if_transfer_drawn(uint32_t dir)
{
    if (nothing_queued()) {
        return;
    }
    uint64_t bitblt = g_regs[R_BITBLTBUF];
    uint64_t pos = g_regs[R_TRXPOS];
    uint64_t reg = g_regs[R_TRXREG];
    int w = static_cast<int>(bits(reg, 0, 12));
    int h = static_cast<int>(bits(reg, 32, 12));
    PageSet pages;
    int dx = static_cast<int>(bits(pos, 32, 11)), dy = static_cast<int>(bits(pos, 48, 11));
    rect_pages(static_cast<uint32_t>(bits(bitblt, 56, 6)), static_cast<uint32_t>(bits(bitblt, 32, 14)), static_cast<uint32_t>(bits(bitblt, 48, 6)), dx, dy,
        dx + w - 1, dy + h - 1, pages);
    g_sync_tag = 2;
    sync_pages(pages, true);
    g_sync_tag = 0;
    if (dir != 0) {
        PageSet src;
        int sx = static_cast<int>(bits(pos, 0, 11)), sy = static_cast<int>(bits(pos, 16, 11));
        rect_pages(static_cast<uint32_t>(bits(bitblt, 24, 6)), static_cast<uint32_t>(bits(bitblt, 0, 14)), static_cast<uint32_t>(bits(bitblt, 16, 6)), sx, sy,
            sx + w - 1, sy + h - 1, src);
        sync_pages(src, false);
    }
}

void vertex_kick(int x, int y, uint32_t z, uint8_t fog, bool draw)
{
    if (pgs::active()) {
        return; // paraLLEl-GS draws
    }
    int prim = static_cast<int>(bits(g_regs[R_PRIM], 0, 3));
    g_prims[prim & 7]++;
    uint64_t attr = bits(g_regs[R_PRMODECONT], 0, 1) ? g_regs[R_PRIM] : g_regs[R_PRMODE];
    int ctx = static_cast<int>(bits(attr, 9, 1));
    uint64_t off = g_regs[R_XYOFFSET_1 + ctx];
    uint64_t rgbaq = g_regs[R_RGBAQ];
    uint64_t st = g_regs[R_ST];
    uint64_t uv = g_regs[R_UV];
    Vertex v;
    v.x = x - static_cast<int>(bits(off, 0, 16));
    v.y = y - static_cast<int>(bits(off, 32, 16));
    v.z = z;
    v.r = static_cast<uint8_t>(bits(rgbaq, 0, 8));
    v.g = static_cast<uint8_t>(bits(rgbaq, 8, 8));
    v.b = static_cast<uint8_t>(bits(rgbaq, 16, 8));
    v.a = static_cast<uint8_t>(bits(rgbaq, 24, 8));
    uint32_t sbits = static_cast<uint32_t>(st);
    uint32_t tbits = static_cast<uint32_t>(st >> 32);
    std::memcpy(&v.s, &sbits, 4);
    std::memcpy(&v.t, &tbits, 4);
    v.q = g_q;
    v.u = static_cast<int>(bits(uv, 0, 14));
    v.v = static_cast<int>(bits(uv, 16, 14));
    v.f = fog;
    g_queue[g_queue_len++] = v;

    int needed = prim == SPRITE || prim == LINE || prim == LINESTRIP ? 2 : (prim >= TRIANGLE && prim <= TRIFAN) ? 3 : 1;
    if (prim == PRIM_RESERVED) {
        g_queue_len = 0;
        return;
    }
    if (g_queue_len < needed) {
        return;
    }
    if (draw) {
        Ctx c = make_ctx();
        g_cur_target = &g_targets[std::make_tuple(c.fbp, c.fbw, c.fpsm, c.fbmsk, prim, c.tme ? static_cast<int>(c.tpsm) : -1)];
        g_cur_target->prims++;
        // IMOQ_TRACE_GS=N logs the setup of the first N primitives with a new TEX0/ALPHA/TEST combination.
        static long trace_left = [] {
            const char* e = std::getenv("IMOQ_TRACE_GS");
            return e ? std::atol(e) : 0L;
        }();
        // IMOQ_TRACE_GS_AFTER=N starts the trace after the game's Nth buffer swap.
        static const long trace_after = std::getenv("IMOQ_TRACE_GS_AFTER") ? std::atol(std::getenv("IMOQ_TRACE_GS_AFTER")) : 0;
        static const long trace_psm = std::getenv("IMOQ_TRACE_GS_PSM") ? std::strtol(std::getenv("IMOQ_TRACE_GS_PSM"), nullptr, 16) : -1;
        if (trace_left > 0 && gSwapCount.load() >= trace_after && (trace_psm < 0 || (c.tme && static_cast<long>(c.tpsm) == trace_psm))) {
            static std::map<std::tuple<uint64_t, uint64_t, uint64_t, uint64_t>, bool> seen;
            int ctx_i = static_cast<int>(bits(bits(g_regs[R_PRMODECONT], 0, 1) ? g_regs[R_PRIM] : g_regs[R_PRMODE], 9, 1));
            auto key = std::make_tuple(c.tex0, g_regs[R_ALPHA_1 + ctx_i], g_regs[R_TEST_1 + ctx_i], g_regs[R_PRIM]);
            if (!seen[key]) {
                seen[key] = true;
                trace_left--;
                const Vertex& v = g_queue[g_queue_len - 1];
                ps2_log("[gs] fog %u fogcol %06llx prim %llx tex0 %016llx alpha %llx test %llx texa %llx clamp %llx tex1 %llx frame %llx rgba %02x%02x%02x%02x uv %d,%d st %g,%g,%g clut0 %08x %08x",
                    static_cast<unsigned>(v.f), static_cast<unsigned long long>(g_regs[R_FOGCOL]), static_cast<unsigned long long>(g_regs[R_PRIM]), static_cast<unsigned long long>(c.tex0), static_cast<unsigned long long>(g_regs[R_ALPHA_1 + ctx_i]),
                    static_cast<unsigned long long>(g_regs[R_TEST_1 + ctx_i]), static_cast<unsigned long long>(c.texa),
                    static_cast<unsigned long long>(g_regs[R_CLAMP_1 + ctx_i]), static_cast<unsigned long long>(g_regs[R_TEX1_1 + ctx_i]),
                    static_cast<unsigned long long>(g_regs[R_FRAME_1 + ctx_i]), v.a, v.b, v.g, v.r, v.u, v.v, v.s, v.t, v.q,
                    clut_lookup(c.tex0, 0, c.texa), clut_lookup(c.tex0, 1, c.texa));
                ps2_log("[gs]     v0 %d,%d uv %d,%d  v1 %d,%d uv %d,%d  scissor %d-%d,%d-%d", g_queue[0].x, g_queue[0].y, g_queue[0].u, g_queue[0].v, g_queue[1].x,
                    g_queue[1].y, g_queue[1].u, g_queue[1].v, c.scx0, c.scx1, c.scy0, c.scy1);
                ps2_log("[gs]     VU1 program %04x, texture %ux%u psm %02x, first texels %08x %08x %08x %08x", ps2::vu::g_vu1_program, 1u << c.tw, 1u << c.th,
                    c.tpsm, c.tex ? c.tex[0] : 0, c.tex ? c.tex[37] : 0, c.tex ? c.tex[1000 % ((1u << c.tw) * (1u << c.th))] : 0,
                    c.tex ? c.tex[((1u << c.tw) * (1u << c.th)) / 2 + 17] : 0);
            }
        }
        enqueue(c, prim, g_queue);
    }
    switch (prim) {
    case TRISTRIP:
        g_queue[0] = g_queue[1];
        g_queue[1] = g_queue[2];
        g_queue_len = 2;
        break;
    case TRIFAN:
        g_queue[1] = g_queue[2];
        g_queue_len = 2;
        break;
    case LINESTRIP:
        g_queue[0] = g_queue[1];
        g_queue_len = 1;
        break;
    default:
        g_queue_len = 0;
        break;
    }
}

void log_bad_ad(const uint64_t* q);
uint32_t g_kick_addr; // last XGKICK address (debugging)

void write_packed(int reg, const uint64_t* q)
{
    uint64_t lo = q[0];
    uint64_t hi = q[1];
    switch (reg) {
    case R_RGBAQ:
        // Q comes from the preceding packed ST.
        g_regs[R_RGBAQ] = bits(lo, 0, 8) | (bits(lo, 32, 8) << 8) | (bits(hi, 0, 8) << 16) | (bits(hi, 32, 8) << 24);
        g_q = g_packed_q;
        break;
    case R_ST: {
        g_regs[R_ST] = lo;
        uint32_t qbits = static_cast<uint32_t>(hi);
        std::memcpy(&g_packed_q, &qbits, 4);
        break;
    }
    case R_UV:
        g_regs[R_UV] = bits(lo, 0, 14) | (bits(lo, 32, 14) << 16);
        break;
    case R_XYZF2:
    case R_XYZF3: {
        bool adc = bits(hi, 47, 1);
        vertex_kick(static_cast<int>(bits(lo, 0, 16)), static_cast<int>(bits(lo, 32, 16)), static_cast<uint32_t>(bits(hi, 4, 24)),
            static_cast<uint8_t>(bits(hi, 36, 8)), !adc && reg == R_XYZF2);
        break;
    }
    case R_XYZ2:
    case R_XYZ3: {
        bool adc = bits(hi, 47, 1);
        vertex_kick(static_cast<int>(bits(lo, 0, 16)), static_cast<int>(bits(lo, 32, 16)), static_cast<uint32_t>(hi),
            static_cast<uint8_t>(bits(g_regs[R_FOG], 56, 8)), !adc && reg == R_XYZ2);
        break;
    }
    case R_FOG:
        g_regs[R_FOG] = bits(hi, 36, 8) << 56;
        break;
    case R_AD:
        if (bits(hi, 0, 8) == R_SCANMSK && lo > 3) {
            log_bad_ad(q);
        }
        write_reg(static_cast<int>(bits(hi, 0, 8)), lo);
        break;
    case R_NOP:
        break;
    default:
        // TEX0, CLAMP, ... carry their register value in the low 64 bits.
        write_reg(reg, lo);
        break;
    }
}

// TEX2 replaces TEX0's format and CLUT fields only.
uint64_t merge_tex2(uint64_t tex0, uint64_t tex2)
{
    const uint64_t mask = (0x3full << 20) | (~0ull << 37);
    return (tex0 & ~mask) | (tex2 & mask);
}

} // namespace

uint32_t* vram32()
{
    return g_vram;
}

uint32_t addr_psmct32(uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
{
    return word_ct32(bp, bw, x, y);
}

namespace {

// The GPU renderer's view of GS memory (gs_gpu.h: a render target's start), once the queued
// work has landed.
uint64_t g_gpu_decode_waits, g_gpu_direct_reads, g_gpu_fills, g_gpu_syncs; // for dump_stats

// What the GPU drew, written into GS memory (gpu::set_store): a page read back.
// What uploads wrote into pages the GPU drew (gpu::page_patch), by page, in nibbles (any format:
// a 4-bit texel is half a byte): kept when the page is read back (newer than the GPU's drawing).
std::unordered_map<uint32_t, std::bitset<16384>> g_upload_nibbles;
PageSet g_patched; // the current transfer's patched pages (memory doesn't have them whole)

// The nibbles of word w (in its page) an upload wrote, as a mask of its bits.
uint32_t uploaded_mask(const std::bitset<16384>& n, uint32_t w)
{
    uint32_t m = 0;
    for (int k = 0; k < 8; k++) {
        if (n[(w & 2047) * 8 + k]) {
            m |= 0xfu << (k * 4);
        }
    }
    return m;
}

void gpu_store(uint32_t psm, uint32_t bp, uint32_t bw, int w, int h, const uint32_t* px, bool keep_uploaded)
{
    const std::bitset<16384>* keep = nullptr;
    auto it = g_upload_nibbles.find(bp / 32 % kPages);
    if (keep_uploaded && it != g_upload_nibbles.end()) {
        keep = &it->second;
    }
    bool b32 = psm == PSMCT32 || psm == PSMCT24 || psm == PSMZ32 || psm == PSMZ24;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t v = px[static_cast<size_t>(y) * w + x];
            if (keep && b32) {
                uint32_t i = pixel_index(psm, bp, bw, static_cast<uint32_t>(x), static_cast<uint32_t>(y));
                uint32_t m = uploaded_mask(*keep, i);
                if (m == ~0u) {
                    continue;
                }
                v = (g_vram[i] & m) | (v & ~m); // (the upload's nibbles kept)
            }
            write_pixel(psm, bp, bw, static_cast<uint32_t>(x), static_cast<uint32_t>(y), v);
        }
    }
    if (it != g_upload_nibbles.end()) {
        g_upload_nibbles.erase(it);
    }
}

// The CPU rasterizer off (gpu::raster_off): before something reads GS memory, the pages the GPU
// drew there are read back (queued operations writing them land first).
void gpu_sync(const PageSet& pages)
{
    vmaterialize_pages(pages); // (first: the GPU's drawing read back goes over them)
    if (!gpu::active() || !gpu::raster_off()) {
        return;
    }
    std::vector<uint32_t> stale;
    for (uint32_t pg = 0; pg < pages.size(); pg++) {
        if (pages[pg] && gpu::memory_stale(pg)) {
            stale.push_back(pg);
        }
    }
    if (stale.empty()) {
        return;
    }
    PageSet ps;
    for (uint32_t pg : stale) {
        ps.set(pg);
    }
    sync_pages(ps, true);
    gpu::sync_memory(stale);
    g_sync_whys[g_sync_why] += stale.size(); // (dump_stats)
    static const bool why = std::getenv("IMOQ_SYNC_WHY") != nullptr;
    if (why) {
        // (every 5 s in the log: a played session never reaches dump_stats)
        static auto last = std::chrono::steady_clock::now();
        auto now = std::chrono::steady_clock::now();
        if (now - last >= std::chrono::seconds(5)) {
            last = now;
            for (const auto& [k, n] : g_sync_whys) {
                ps2_log("[gpu] pages read back in the last 5 s or so for %s: %llu (swap %d)", k.c_str(), static_cast<unsigned long long>(n), gSwapCount.load());
            }
            g_sync_whys.clear();
        }
    }
    for (uint32_t pg : stale) {
        for (uint32_t b = pg * 32; b < pg * 32 + 32; b++) {
            g_gpu_blocks.reset(b);
        }
    }
    g_gpu_syncs += stale.size();
}

void gpu_sync_rect(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1)
{
    vmaterialize_rect(psm, bp, bw, x0, y0, x1, y1);
    if (!gpu::active() || !gpu::raster_off()) {
        return;
    }
    PageSet pages;
    {
        // Only pages where the read meets blocks the GPU drew (a CLUT beside an offscreen
        // buffer in the same page needn't wait for it).
        thread_local std::vector<uint32_t> blocks;
        rect_block_list(psm, bp, bw, x0, y0, x1, y1, blocks);
        for (uint32_t b : blocks) {
            if (g_gpu_blocks[b]) {
                pages.set((b / 32) % kPages);
            }
        }
    }
    // A read wholly of what uploads wrote into a mixed page (a CLUT or texture just uploaded
    // there) needn't merge the page.
    if (!g_upload_nibbles.empty() && static_cast<long>(x1 - x0 + 1) * (y1 - y0 + 1) <= 65536) {
        PageSet uploaded_only;
        for (uint32_t pg = 0; pg < pages.size(); pg++) {
            if (pages[pg] && g_upload_nibbles.count(pg)) {
                uploaded_only.set(pg);
            }
        }
        for (int y = y0; y <= y1 && uploaded_only.any(); y++) {
            for (int x = x0; x <= x1; x++) {
                int cnt = 0;
                uint32_t n = pixel_nibbles(psm, bp, bw, static_cast<uint32_t>(x & 2047), static_cast<uint32_t>(y & 2047), cnt);
                uint32_t pg = (n >> 14) % kPages;
                if (!uploaded_only[pg]) {
                    continue;
                }
                const std::bitset<16384>& bs = g_upload_nibbles[pg];
                for (int k = 0; k < cnt; k++) {
                    if (!bs[(n + static_cast<uint32_t>(k)) & 16383]) {
                        uploaded_only.reset(pg);
                        break;
                    }
                }
            }
        }
        pages &= ~uploaded_only;
    }
    gpu_sync(pages);
}

// What a read from memory finds there (the census, note_held).
void note_fallback(const char* what, uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1)
{
    if (!gpu::active() || !gpu::raster_off()) {
        return;
    }
    thread_local std::vector<uint32_t> blocks;
    rect_block_list(psm, bp, bw, x0, y0, x1, y1, blocks);
    int uploads = 0, drawn = 0, zero = 0;
    const Held* first = nullptr;
    bool several = false;
    for (uint32_t b : blocks) {
        uint32_t s = g_block_serial[b % kBlocks];
        const Held& h = g_held[b % kBlocks];
        if (!s) {
            zero++;
        }
        else if (h.serial == s) {
            uploads++;
            if (!first) {
                first = &h;
            }
            else if (h.serial != first->serial) {
                several = true;
            }
        }
        else {
            drawn++;
        }
    }
    const char* kind;
    if (drawn) {
        kind = uploads || zero ? "drawn by the GPU in part" : "drawn by the GPU";
    }
    else if (zero) {
        kind = uploads ? "uploaded in part, the rest never written" : "never written";
    }
    else if (several) {
        kind = "several uploads";
    }
    else if (!first) {
        kind = "nothing";
    }
    else {
        uint32_t upsm = static_cast<uint32_t>(bits(first->bitblt, 56, 6)), ubp = static_cast<uint32_t>(bits(first->bitblt, 32, 14));
        uint32_t ubw = static_cast<uint32_t>(bits(first->bitblt, 48, 6));
        if (upsm == psm && ubp == bp && ubw == bw && first->pos == 0) {
            kind = "one upload, its own layout";
        }
        else if (upsm == psm && ubw == bw) {
            kind = "inside one upload, its layout";
        }
        else {
            kind = "inside one upload, another format or width";
        }
    }
    uint64_t& count = g_fallbacks[std::string(what) + ": " + kind];
    count++;
    static const bool detail = std::getenv("IMOQ_FALLBACK_LOG") != nullptr; // IMOQ_FALLBACK_LOG=1: the first few of each kind of memory read, with the uploads they find
    if (detail && count <= 6) {
        std::string ups;
        uint32_t last = 0;
        for (uint32_t b : blocks) {
            const Held& h = g_held[b % kBlocks];
            if (h.serial && h.serial == g_block_serial[b % kBlocks] && h.serial != last && ups.size() < 400) {
                last = h.serial;
                char u[96];
                std::snprintf(u, sizeof u, " [psm %02x bp %05x bw %u %ux%u at %u,%u]", static_cast<unsigned>(bits(h.bitblt, 56, 6)), static_cast<unsigned>(bits(h.bitblt, 32, 14)),
                    static_cast<unsigned>(bits(h.bitblt, 48, 6)), static_cast<unsigned>(bits(h.reg, 0, 12)), static_cast<unsigned>(bits(h.reg, 32, 12)),
                    static_cast<unsigned>(bits(h.pos, 32, 11)), static_cast<unsigned>(bits(h.pos, 48, 11)));
                ups += u;
            }
        }
        ps2_log("[gs] read from memory (%s: %s): psm %02x bp %05x bw %u %d,%d-%d,%d; uploads:%s", what, kind, psm, bp, bw, x0, y0, x1, y1, ups.c_str());
    }
}

void gpu_fill(uint32_t psm, uint32_t bp, uint32_t bw, int w, int h, uint32_t* out)
{
    {
        char what[40];
        std::snprintf(what, sizeof what, "%s load psm %02x", (psm & 0x30) == 0x30 ? "depth" : "target", psm);
        note_fallback(what, psm == PSMCT24 ? PSMCT32 : psm, bp, bw, 0, 0, w - 1, h - 1);
    }
    vmaterialize_rect(psm == PSMCT24 ? PSMCT32 : psm, bp, bw, 0, 0, w - 1, h - 1);
    g_gpu_fills++;
    flush_batch();
    wait_batch(last_submitted());
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t v = read_pixel(psm == PSMCT24 ? PSMCT32 : psm, bp, bw, static_cast<uint32_t>(x), static_cast<uint32_t>(y));
            if (psm16(psm)) {
                v = ((v & 0x1f) << 3) | (((v >> 5) & 0x1f) << 11) | (((v >> 10) & 0x1f) << 19) | ((v & 0x8000) ? 0x80000000u : 0);
            }
            out[static_cast<size_t>(y) * w + x] = v;
        }
    }
}

// The GPU renderer (gs_gpu.h) gets each primitive queued: the state resolved, the texture as
// its texels (the decode cache's, waited for; direct-color formats read from memory, once the
// queued work has landed).
uint64_t g_gpu_prim_ns; // gpu_prim's time (dump_stats)
// Time in the GPU renderer's hand-over (dump_stats, the overlay).
struct GpuTimed {
    std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
    ~GpuTimed()
    {
        uint64_t ns = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
        g_gpu_prim_ns += ns;
        ps2::perf::add(ps2::perf::counters().gpu_ns, ns);
    }
};

// The GPU renderer's state for primitives drawn with this context: the registers resolved, the
// texture named (decoded, from a target, or read from memory).
void gpu_state(const Ctx& c, gpu::State& s)
{
    s = gpu::State {};
    s.iip = c.iip;
    s.tme = c.tme;
    s.fge = c.fge;
    s.abe = c.abe;
    s.fst = c.fst;
    s.fbp = c.fbp;
    s.fbw = c.fbw;
    s.fpsm = c.fpsm;
    s.fbmsk = c.fbmsk;
    s.zbp = c.zbp;
    s.zpsm = c.zpsm;
    s.zmsk = c.zmsk;
    s.scx0 = c.scx0;
    s.scx1 = c.scx1;
    s.scy0 = c.scy0;
    s.scy1 = c.scy1;
    s.ate = c.ate;
    s.date = c.date;
    s.datm = c.datm;
    s.zte = c.zte;
    s.atst = c.atst;
    s.aref = c.aref;
    s.afail = c.afail;
    s.ztst = c.ztst;
    s.a_a = c.a_a;
    s.a_b = c.a_b;
    s.a_c = c.a_c;
    s.a_d = c.a_d;
    s.a_fix = c.a_fix;
    s.pabe = c.pabe;
    s.fba = c.fba;
    s.colclamp = c.colclamp;
    s.scanmsk = c.scanmsk;
    s.tw = c.tw;
    s.th = c.th;
    s.tcc = c.tcc;
    s.tfx = c.tfx;
    s.wms = c.wms;
    s.wmt = c.wmt;
    s.minu = c.minu;
    s.maxu = c.maxu;
    s.minv = c.minv;
    s.maxv = c.maxv;
    s.tbp = c.tbp;
    s.texa = c.texa;
    s.tbw = c.tbw;
    s.tpsm = c.tpsm;
    s.bilinear = c.bilinear;
    s.fogcol = c.fogcol;
    thread_local std::vector<uint32_t> direct;
    if (c.tme) {
        if (c.tex && c.tex_entry >= 0 && gpu::has_texture(g_tex_cache[c.tex_entry].decode_id)) {
            s.tex_key = g_tex_cache[c.tex_entry].decode_id; // uploaded already: no wait for the decode
        }
        else if (c.tex) {
            s.tex_key = c.tex_entry >= 0 ? g_tex_cache[c.tex_entry].decode_id : 0;
            g_gpu_decode_waits += c.tex_batch != 0;
            if (c.tex_batch) {
                // The decode may sit in the batch still filling (its operations run when it's
                // submitted): submit it, then wait.
                if (c.tex_batch >= current_batch_id()) {
                    submit_batch();
                }
                wait_batch(c.tex_batch);
            }
            s.texels = c.tex;
            if (c.tex_entry >= 0 && g_tex_cache[c.tex_entry].hires) { // (a texture pack's, drawn at its scale)
                const TexEntry& te = g_tex_cache[c.tex_entry];
                s.hires = te.hires;
                s.hires_scale = te.hires_scale;
                s.hires_id = te.hires_id;
            }
        }
        else if (gpu::samples_target(s)) {
            s.from_target = true; // (the GPU reads it from its targets)
        }
        else {
            {
                char what[40];
                std::snprintf(what, sizeof what, "direct texture psm %02x", c.tpsm);
                note_fallback(what, c.tpsm, c.tbp, c.tbw, 0, 0, (1 << c.tw) - 1, (1 << c.th) - 1);
            }
            // Direct colors, read from memory once queued drawing lands: kept by the texture's
            // registers and its pages' generations (bumped as writes are queued), so it is read
            // again only after something wrote those pages.
            struct DirectTex {
                uint64_t key = 0, id = 0, last = 0;
                std::vector<uint32_t> pages, gens;
            };
            static std::vector<DirectTex> cache(64);
            static uint64_t clock = 0;
            clock++;
            uint64_t key = (c.tex0 & ((1ull << 34) - 1)) ^ (static_cast<uint64_t>(c.texa & 0xff000080ffull) * 0x9e3779b97f4a7c15ull);
            int w = 1 << c.tw, h = 1 << c.th;
            DirectTex* hit = nullptr;
            DirectTex* victim = &cache[0];
            for (DirectTex& d : cache) {
                if (d.id && d.key == key) {
                    hit = &d;
                    break;
                }
                if (d.last < victim->last) {
                    victim = &d;
                }
            }
            if (hit) {
                bool same = true;
                for (size_t i = 0; i < hit->pages.size() && same; i++) {
                    same = g_page_gen[hit->pages[i]] == hit->gens[i];
                }
                if (same && gpu::has_texture(hit->id)) {
                    hit->last = clock;
                    s.tex_key = hit->id;
                }
                else {
                    victim = hit;
                    hit = nullptr;
                }
            }
            if (!hit) {
                g_gpu_direct_reads++;
                static char why[64];
                std::snprintf(why, sizeof why, "direct texture psm %02x tbp %05x %dx%d", c.tpsm, c.tbp, w, h);
                g_sync_why = why;
                gpu_sync_rect(c.tpsm, c.tbp, c.tbw, 0, 0, w - 1, h - 1);
                g_sync_why = "other";
                flush_batch();
                wait_batch(last_submitted());
                direct.resize(static_cast<size_t>(w) * h);
                for (int y = 0; y < h; y++) {
                    for (int x = 0; x < w; x++) {
                        direct[static_cast<size_t>(y) * w + x] = texel_at<Dyn>(c, x, y);
                    }
                }
                PageSet pages;
                rect_pages(c.tpsm, c.tbp, c.tbw, 0, 0, w - 1, h - 1, pages);
                victim->key = key;
                victim->id = ++g_decode_ids;
                victim->last = clock;
                victim->pages.clear();
                victim->gens.clear();
                for (uint32_t pg = 0; pg < pages.size(); pg++) {
                    if (pages[pg]) {
                        victim->pages.push_back(pg);
                        victim->gens.push_back(g_page_gen[pg]);
                    }
                }
                s.texels = direct.data();
                s.tex_key = victim->id;
            }
        }
    }
}

gpu::Vtx gpu_vertex(const Vertex& v)
{
    return gpu::Vtx { static_cast<float>(v.x), static_cast<float>(v.y), static_cast<double>(v.z), v.r, v.g, v.b, v.a, v.s, v.t, v.q, v.u, v.v, v.f };
}

// The direct strip's vertex queue (draw_strip_now), as the GS's own (g_queue) for packets.
DirectVertex g_direct_queue[2];
int g_direct_len;

// A strip's vertices drawn as the GS would draw them from XYZ2/XYZ3 writes, with the context
// resolved once (the registers don't change within the strip).
// Interpolated frames (milestone 4): a strip as drawn (recorded), or replayed with its positions
// between the frame before's and this one's (the vertices to draw instead, or v).
const DirectVertex* interp_strip(const DirectVertex* v, size_t n, int type); // (null: hidden, IMOQ_INTERP_HIDE)
bool interp_hidden(const char* what);
bool interp_replaying();
// A strip's context and GPU state as the frame resolved them (kept while recording), reused when
// it's replayed: resolving them (texture lookups, syncs) was most of a replayed strip's cost.
bool interp_state(Ctx& c, gpu::State& s);
void interp_keep_state(const Ctx& c, const gpu::State& s);
uint64_t g_replay_state_ticks; // (IMOQ_INTERP_PROFILE: replayed strips' state resolution)

void draw_strip_now(int64_t prim, const DirectVertex* v, size_t n)
{
    if (prim >= 0) {
        write_reg(R_PRIM, static_cast<uint64_t>(prim));
    }
    if (!n) {
        return;
    }
    v = interp_strip(v, n, static_cast<int>(bits(g_regs[R_PRIM], 0, 3)));
    if (!v) {
        return;
    }
    GpuTimed timed_;
    int type = static_cast<int>(bits(g_regs[R_PRIM], 0, 3));
    bool tri = type == TRIANGLE || type == TRISTRIP || type == TRIFAN;
    uint64_t st0 = ps2::perf::cpu_ticks();
    Ctx c;
    gpu::State s;
    if (!interp_state(c, s)) { // (a replayed strip: the state it had when the frame drew it)
        c = make_ctx();
        gpu_state(c, s);
        interp_keep_state(c, s);
    }
    if (interp_replaying()) {
        g_replay_state_ticks += ps2::perf::cpu_ticks() - st0;
    }
    uint64_t attr = bits(g_regs[R_PRMODECONT], 0, 1) ? g_regs[R_PRIM] : g_regs[R_PRMODE];
    uint64_t off = g_regs[R_XYOFFSET_1 + static_cast<int>(bits(attr, 9, 1))];
    float ofx = static_cast<float>(bits(off, 0, 16)), ofy = static_cast<float>(bits(off, 32, 16));
    thread_local std::vector<gpu::Vtx> tris; // (drawn together at the end)
    tris.clear();
    const bool replay = interp_replaying();
    int bx0 = 1 << 30, by0 = 1 << 30, bx1 = -(1 << 30), by1 = -(1 << 30);
    auto gv = [&](const DirectVertex& d) {
        return gpu::Vtx { d.x - ofx, d.y - ofy, d.z < 0 ? 4294967296.0 + d.z : static_cast<double>(d.z), d.r, d.g, d.b, d.a, d.s, d.t, d.q, 0, 0, d.f };
    };
    // Registers a packet leaves unset carry over (FOG, RGBAQ, ST as the GS has them).
    DirectVertex held {};
    held.f = static_cast<uint8_t>(g_regs[R_FOG] >> 56);
    held.r = static_cast<uint8_t>(g_regs[R_RGBAQ]);
    held.g = static_cast<uint8_t>(g_regs[R_RGBAQ] >> 8);
    held.b = static_cast<uint8_t>(g_regs[R_RGBAQ] >> 16);
    held.a = static_cast<uint8_t>(g_regs[R_RGBAQ] >> 24);
    {
        uint32_t sb = static_cast<uint32_t>(g_regs[R_ST]), tb = static_cast<uint32_t>(g_regs[R_ST] >> 32);
        std::memcpy(&held.s, &sb, 4);
        std::memcpy(&held.t, &tb, 4);
        held.q = g_q;
    }
    thread_local std::vector<DirectVertex> filled;
    filled.assign(v, v + n);
    for (DirectVertex& d : filled) {
        if (d.given & 1) {
            held.f = d.f;
        }
        else {
            d.f = held.f;
        }
        if (d.given & 2) {
            held.r = d.r, held.g = d.g, held.b = d.b, held.a = d.a, held.q = d.q;
        }
        else {
            d.r = held.r, d.g = held.g, d.b = held.b, d.a = held.a, d.q = held.q;
        }
        if (d.given & 4) {
            held.s = d.s, held.t = d.t;
        }
        else {
            d.s = held.s, d.t = held.t;
        }
    }
    v = filled.data();
    for (size_t i = 0; i < n; i++) {
        const DirectVertex& d = v[i];
        if (!tri) {
            // Sprites, lines, points: through the GS's own vertex kick (the registers as the
            // packet would have set them).
            g_regs[R_RGBAQ] = d.r | (d.g << 8) | (d.b << 16) | (static_cast<uint64_t>(d.a) << 24);
            uint32_t sb, tb;
            std::memcpy(&sb, &d.s, 4);
            std::memcpy(&tb, &d.t, 4);
            g_regs[R_ST] = sb | (static_cast<uint64_t>(tb) << 32);
            g_q = d.q;
            double z = d.z < 0 ? 4294967296.0 + d.z : static_cast<double>(d.z);
            vertex_kick(static_cast<int>(d.x) & 0xffff, static_cast<int>(d.y) & 0xffff, static_cast<uint32_t>(std::min(z, 4294967295.0)), d.f, !d.adc);
            continue;
        }
        if (g_direct_len < 2) {
            g_direct_queue[g_direct_len++] = d;
            continue;
        }
        if (!d.adc) {
            gpu::Vtx t[3] = { gv(g_direct_queue[0]), gv(g_direct_queue[1]), gv(d) };
            // The pages it can write (the texture cache, the read-back blocks), in GS pixels.
            int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
            // (clamped before the cast: an interpolated vertex can be inf or NaN, which an int can't hold)
            auto lo = [](float v) { return v == v ? static_cast<int>(std::floor(std::clamp(v / 16.0f, -1e9f, 1e9f))) : 1 << 30; };
            auto hi = [](float v) { return v == v ? static_cast<int>(std::ceil(std::clamp(v / 16.0f, -1e9f, 1e9f))) : -(1 << 30); };
            for (const gpu::Vtx& w : t) {
                x0 = std::min(x0, lo(w.x));
                y0 = std::min(y0, lo(w.y));
                x1 = std::max(x1, hi(w.x));
                y1 = std::max(y1, hi(w.y));
            }
            x0 = std::max(x0, c.scx0);
            y0 = std::max(y0, c.scy0);
            x1 = std::min({ x1, c.scx1, 2047 });
            y1 = std::min({ y1, c.scy1, 2047 });
            if (x0 <= x1 && y0 <= y1) {
                if (replay) {
                    // (a replayed frame: what it writes marked once for the strip, below)
                    bx0 = std::min(bx0, x0);
                    by0 = std::min(by0, y0);
                    bx1 = std::max(bx1, x1);
                    by1 = std::max(by1, y1);
                }
                else {
                    touch_rect(c.fpsm, c.fbp, c.fbw, x0, y0, x1, y1);
                    uint32_t serial = g_serial_next++;
                    rect_blocks_mark(c.fpsm, c.fbp, c.fbw, x0, y0, x1, y1, g_gpu_blocks, g_block_serial, serial);
                    if (c.zte && !c.zmsk) {
                        touch_rect(c.zpsm, c.zbp, c.fbw, x0, y0, x1, y1);
                        rect_blocks_mark(c.zpsm, c.zbp, c.fbw, x0, y0, x1, y1, g_gpu_blocks, g_block_serial, serial);
                    }
                    ps2::perf::add(ps2::perf::counters().prims, 1);
                    g_prims[type]++;
                }
                tris.insert(tris.end(), t, t + 3);
            }
        }
        if (type == TRIFAN) {
            g_direct_queue[1] = d;
        }
        else if (type == TRISTRIP) {
            g_direct_queue[0] = g_direct_queue[1];
            g_direct_queue[1] = d;
        }
        else {
            g_direct_len = 0;
        }
    }
    if (replay && bx0 <= bx1 && by0 <= by1) {
        touch_rect(c.fpsm, c.fbp, c.fbw, bx0, by0, bx1, by1);
        uint32_t serial = g_serial_next++;
        rect_blocks_mark(c.fpsm, c.fbp, c.fbw, bx0, by0, bx1, by1, g_gpu_blocks, g_block_serial, serial);
        if (c.zte && !c.zmsk) {
            touch_rect(c.zpsm, c.zbp, c.fbw, bx0, by0, bx1, by1);
            rect_blocks_mark(c.zpsm, c.zbp, c.fbw, bx0, by0, bx1, by1, g_gpu_blocks, g_block_serial, serial);
        }
    }
    gpu::triangles(s, tris.data(), tris.size() / 3);
    // The vertex registers as the last vertex left them (a packet after may lean on them).
    const DirectVertex& last = v[n - 1];
    g_regs[R_RGBAQ] = last.r | (last.g << 8) | (last.b << 16) | (static_cast<uint64_t>(last.a) << 24);
    uint32_t sb, tb;
    std::memcpy(&sb, &last.s, 4);
    std::memcpy(&tb, &last.t, 4);
    g_regs[R_ST] = sb | (static_cast<uint64_t>(tb) << 32);
    g_q = last.q;
    g_regs[R_FOG] = static_cast<uint64_t>(last.f) << 56;
}

void gpu_prim(const Ctx& c, int prim, const Vertex* v)
{
    GpuTimed timed_;
    gpu::State s;
    gpu_state(c, s);
    gpu::Vtx gv[3];
    int n = prim == SPRITE || prim == LINE || prim == LINESTRIP ? 2 : prim == POINT ? 1 : 3;
    for (int i = 0; i < n; i++) {
        gv[i] = gpu_vertex(v[i]);
    }
    gpu::prim(s, prim, gv);
}

} // namespace

void parse_drain();

// sceGsResetGraph: the registers reset; local memory keeps what it holds, as on the GS. The game
// resets more than once (the title, mode changes) and keeps textures it uploaded before, such
// as the font's CLUT at boot: clearing memory here lost the data-load screen's text.
void reset()
{
    parse_drain(); // packets sent before the reset land first
    ps2::HostAllocScope host_alloc; // GS state lives on the host heap, never the game's
    std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
    static bool pgs_tried = false;
    if (!pgs_tried) {
        pgs_tried = true;
        pgs::init();
        if (gpu::init()) {
            gpu::set_fill(gpu_fill);
            gpu::set_store(gpu_store);
        }
    }
    flush_batch();
    std::memset(g_priv, 0, sizeof(g_priv));
    std::memset(g_regs, 0, sizeof(g_regs));
    g_queue_len = 0;
}

void parse_drain();

// The displayed frame as it stood when the game swapped to it. Rasterizer bands run ahead
// into the next frame's batches, so reading local memory at the next vblank could catch the
// next frame half drawn (heavy effects draw where the displayed frame lies). An operation
// queued at the swap copies memory after everything before it and before anything after.
struct DisplaySnap {
    std::vector<uint32_t> mem;
    std::vector<uint32_t> check; // IMOQ_GPU_DISPLAY_CHECK: the frame the GPU composed (check_w x check_h)
    int check_w = 0, check_h = 0;
    bool shown = false; // check is the frame to show (the GPU composed it), not a check
    uint64_t priv[0x80] = {};
    uint64_t batch = 0; // the batch whose operations make the copy
};
DisplaySnap g_snaps[2];
int g_snap_latest = -1;
std::mutex g_snap_m;

namespace {
bool gpu_display_async(); // (read_display)
bool queue_gpu_display(bool hold = false, bool interp = false);
} // namespace

namespace {
bool interp_swap(); // (milestone 4: true when the frame's publishing waits for its interpolated frame)
void interp_abandon();
} // namespace

void queue_display_snapshot()
{
    {
        // (the [mem] line's GS side, every 1800 swaps: batches the rasterizer pool has done, and the
        // texels retired into the batch being filled, freed once it's done)
        static uint64_t swaps;
        if (++swaps % 1800 == 0 && g_filling) {
            size_t bytes = 0;
            for (const Texels& t : g_filling->retired) {
                bytes += t.capacity() * 4;
            }
            ps2_log("[mem] gs: batch filling %llu, done %llu; %zu retired texel buffers (%zu MB) in it", static_cast<unsigned long long>(g_filling->id),
                static_cast<unsigned long long>(g_pool ? g_pool->done_id.load() : 0), g_filling->retired.size(), bytes >> 20);
        }
    }
    static const bool off = std::getenv("IMOQ_GS_NO_DISPLAY_SNAPSHOT") != nullptr;
    if (off) {
        return;
    }
    if (gpu_display_async() && queue_gpu_display(true)) {
        // (the GPU composes the displayed frame, held back while an interpolated frame between the
        // one before and it is drawn and composed to go first.) The batch's operations (the
        // frame's deferred uploads into memory) land now: nothing else submits it while the CPU
        // rasterizer is off, so they piled up for the whole run.
        if (!interp_swap()) {
            gpu::publish_display();
        }
        submit_batch();
        return;
    }
    if (gpu_display_async()) {
        interp_abandon(); // (not composed: no swap ends the frame's recording, which would only grow)
    }
    int slot = g_snap_latest == 0 ? 1 : 0;
    auto priv = std::make_shared<std::array<uint64_t, 0x80>>();
    std::memcpy(priv->data(), g_priv, sizeof(g_priv));
    // The GPU renderer's frame (gs_gpu.h): the displayed buffer read back, into the snapshot
    // over what the CPU rasterizer drew there.
    auto gpu_frame = std::make_shared<std::vector<uint32_t>>();
    uint32_t gbp = 0, gbw = 0, gpsm = 0;
    int gw = 0, gh = 0;
    if (gpu::active()) {
        uint64_t dispfb = g_priv[DISPFB2], display = g_priv[DISPLAY2];
        gbp = static_cast<uint32_t>(bits(dispfb, 0, 9)) * 32;
        gbw = static_cast<uint32_t>(bits(dispfb, 9, 6));
        gpsm = static_cast<uint32_t>(bits(dispfb, 15, 5));
        gw = static_cast<int>(gbw * 64);
        gh = static_cast<int>(bits(dispfb, 43, 11) + (bits(display, 44, 11) + 1) / (bits(display, 27, 2) + 1));
        if (gpsm != PSMCT32 && gpsm != PSMCT24) {
            gh = 0; // (16-bit frame buffers: not yet)
        }
        if (gh <= 0 || !gpu::read_frame(gbp, gbw, gw, gh, *gpu_frame)) {
            gpu_frame->clear();
        }
    }
    // Debugging: IMOQ_GPU_DISPLAY_CHECK=1 (a deterministic run) composes the frame on the GPU too,
    // as the asynchronous display does, and read_display compares it with its read-out.
    static const bool check = std::getenv("IMOQ_GPU_DISPLAY_CHECK") != nullptr;
    // A deterministic run shows the frame the GPU composed too, as play does (stage 3): the
    // read-out from memory only for what it can't compose (16-bit buffers), or with
    // IMOQ_GPU_DISPLAY_FROM_MEMORY=1 (the screenshots as before 2026-11-23).
    static const bool from_memory = std::getenv("IMOQ_GPU_DISPLAY_FROM_MEMORY") != nullptr;
    bool compose = (check || !from_memory) && gpu::active() && gpu::raster_off();
    auto composed = std::make_shared<gpu::DisplayFrame>();
    if (compose && !gpu_frame->empty() && queue_gpu_display()) {
        gpu::wait_display(*composed);
    }
    bool shown = !check && !composed->px.empty(); // (the composed frame is what's shown: no copy of memory needed)
    vmaterialize_all(); // (the copy is of all of memory)
    PageSet all;
    all.set(); // after every write so far; later writes wait for it
    g_snaps[slot].batch = submit_op(PageSet {}, all, [slot, priv, gpu_frame, gbp, gbw, gpsm, gw, composed, shown] {
        std::lock_guard<std::mutex> lk(g_snap_m);
        DisplaySnap& d = g_snaps[slot];
        std::memcpy(d.priv, priv->data(), sizeof(d.priv));
        d.check = composed->px;
        d.check_w = composed->w;
        d.check_h = composed->h;
        d.shown = shown;
        if (shown) {
            return;
        }
        if (d.mem.size() != kVramBytes / 4) {
            ps2::HostAllocScope host_alloc;
            d.mem.resize(kVramBytes / 4);
        }
        std::memcpy(d.mem.data(), g_vram, kVramBytes);
        if (!gpu_frame->empty()) {
            int h = static_cast<int>(gpu_frame->size()) / gw;
            for (int y = 0; y < h; y++) {
                for (int x = 0; x < gw; x++) {
                    uint32_t v = (*gpu_frame)[static_cast<size_t>(y) * gw + x];
                    uint32_t& m = d.mem[addr_psmct32(gbp, gbw, static_cast<uint32_t>(x), static_cast<uint32_t>(y))];
                    m = gpsm == PSMCT24 ? (m & 0xff000000u) | (v & 0xffffffu) : v;
                }
            }
        }
    });
    g_snap_latest = slot;
    if (gpu::active() && gpu::raster_off()) {
        submit_batch(); // (no primitives fill batches now: the read-out would wait for it forever)
    }
}

namespace {
void write_priv_now(int reg, uint64_t value)
{
    ps2::HostAllocScope host_alloc; // GS state lives on the host heap, never the game's
    std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
    if (g_capture || pgs::active()) {
        uint64_t rec[2] = { static_cast<uint64_t>(reg), value };
        capture_record(CAP_PRIV, 0, rec, sizeof(rec));
    }
    bool swap = (reg == DISPFB1 || reg == DISPFB2) && value != g_priv[reg];
    if (swap) {
        submit_batch(); // a finished frame: draw it while the game builds the next one
        g_display_job = last_submitted();
    }
    if (reg >= 0 && reg < 0x80) {
        __atomic_store_n(&g_priv[reg], value, __ATOMIC_RELAXED); // CSR is also set by vsync() without the lock
    }
    if (swap) {
        g_frame_vsyncs = g_vsyncs_since_swap;
        g_vsyncs_since_swap = 0;
        queue_display_snapshot();
    }
}
} // namespace

uint64_t read_priv(int reg)
{
    if (vk_only_gs()) {
        return reg >= 0 && reg < 0x80 ? __atomic_load_n(&g_priv[reg], __ATOMIC_RELAXED) : 0;
    }
    parse_drain();
    std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
    return reg >= 0 && reg < 0x80 ? __atomic_load_n(&g_priv[reg], __ATOMIC_RELAXED) : 0;
}

namespace {

// A host -> local upload into memory that queued drawing still uses: its data is collected
// here and written by a queued operation, in drawing order, instead of waiting for the
// rasterizer to drain. IMOQ_GS_SYNC_UPLOADS=1 waits instead.
struct DeferredUpload {
    bool active = false;
    uint64_t bitblt = 0, pos = 0, reg = 0;
    size_t total = 0;
    std::vector<uint32_t> words;
} g_upload;

// Deferred uploads still queued, with their data: a CLUT load reads its entries from
// here when the newest queued writer of the CLUT's memory is one of these.
std::deque<QueuedUpload> g_queued_uploads;
uint64_t g_uploads_dropped; // identical re-uploads skipped (submit_upload)

// Uploads by identity (gs::upload_identity, the CPU rasterizer off): a host -> local transfer
// whose data the caller keeps (one shared copy per content). Memory isn't written: the upload
// owns its 256-byte blocks until something reads them there (the sync hooks before every read:
// gpu_sync, gpu_sync_rect, gpu_fill, transfers, the display read-out), when it is written in
// (vmaterialize_*). A texture it covers decodes from its data (texture_lookup), and the same data
// sent again to the same place changes nothing at all, so the pages keep their generations and
// what was decoded from them stays valid.
struct UploadKey {
    uint64_t bitblt, pos, reg;
    bool operator==(const UploadKey& o) const { return bitblt == o.bitblt && pos == o.pos && reg == o.reg; }
};
struct UploadKeyHash {
    size_t operator()(const UploadKey& k) const { return static_cast<size_t>((k.bitblt * 0x9e3779b97f4a7c15ull) ^ (k.pos * 0xc2b2ae3d27d4eb4full) ^ k.reg); }
};
struct VUpload {
    QueuedUpload up;               // (id 0) the transfer and its data
    std::vector<uint32_t> blocks;  // its blocks
    PageSet pages;
    bool pending = false;          // memory lacks it
    std::vector<std::pair<uint32_t, uint32_t>> gens; // its pages' generations as it left them
    uint32_t serial = 0; // sent as packets: the write serial its blocks got (0: none)
};
std::unordered_map<UploadKey, std::unique_ptr<VUpload>, UploadKeyHash> g_vups;
constexpr uint32_t kBlocks = kVramBytes / 256;
VUpload* g_vowner[kBlocks]; // the pending upload by identity a block holds, or null
PageSet g_vpages;           // pages a pending one may hold blocks of
uint32_t g_vpending;        // how many are pending
uint64_t g_vup_sent, g_vup_same, g_vup_written, g_vup_packets; // dump_stats

void vmaterialize(VUpload& v)
{
    if (pending_access(v.pages)) {
        sync_pages(v.pages, true); // (queued work reading them, a display copy, lands first)
    }
    upload_apply(v.up.bitblt, v.up.pos, v.up.reg, v.up.words->data(), v.up.words->size()); // (no generation bump: upload_identity_now did)
    for (uint32_t b : v.blocks) {
        if (g_vowner[b] == &v) {
            g_vowner[b] = nullptr;
        }
    }
    v.pending = false;
    g_vpending--;
    // (v.gens stay as the upload left them: a draw over its pages since, which writing it in
    // doesn't undo, keeps the next same upload from counting as held)
    if (!g_vpending) {
        g_vpages.reset();
    }
    g_vup_written++;
}

void vmaterialize_blocks(const std::vector<uint32_t>& blocks)
{
    if (!g_vpending) {
        return;
    }
    for (uint32_t b : blocks) {
        if (VUpload* o = g_vowner[b % kBlocks]) {
            vmaterialize(*o);
        }
    }
}

void vmaterialize_rect(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1)
{
    if (!g_vpending) {
        return;
    }
    thread_local std::vector<uint32_t> blocks;
    rect_block_list(psm, bp, bw, x0, y0, x1, y1, blocks);
    vmaterialize_blocks(blocks);
}

void vmaterialize_pages(const PageSet& pages)
{
    if (!g_vpending || !(pages & g_vpages).any()) {
        return;
    }
    for (uint32_t pg = 0; pg < kPages; pg++) {
        if (pages.test(pg) && g_vpages.test(pg)) {
            for (uint32_t b = pg * 32; b < pg * 32 + 32; b++) {
                if (VUpload* o = g_vowner[b]) {
                    vmaterialize(*o);
                }
            }
        }
    }
}

void vmaterialize_all()
{
    if (!g_vpending) {
        return;
    }
    for (auto& [k, v] : g_vups) {
        if (v->pending) {
            vmaterialize(*v);
        }
    }
}

const QueuedUpload* vcover(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t w, uint32_t h)
{
    // A pending upload owns all its blocks (one overlapping it in part has it written in whole),
    // so the owner of the texture's first block and the rectangles say it.
    if (!g_vpending) {
        return nullptr;
    }
    VUpload* o = g_vowner[bp % kBlocks];
    if (!o || bits(o->up.bitblt, 56, 6) != psm || bits(o->up.bitblt, 32, 14) != bp || bits(o->up.bitblt, 48, 6) != bw || bits(o->up.reg, 0, 12) < w ||
        bits(o->up.reg, 32, 12) < h || o->up.pos != 0) {
        return nullptr;
    }
    return &o->up;
}

void upload_data(const uint32_t* w, size_t n);
void submit_upload();
void gpu_written(const PageSet& pages);

void upload_identity_now(uint64_t bitblt, uint64_t reg, const std::shared_ptr<const std::vector<uint32_t>>& data)
{
    g_vup_sent++;
    int w = static_cast<int>(bits(reg, 0, 12)), h = static_cast<int>(bits(reg, 32, 12));
    uint32_t psm = static_cast<uint32_t>(bits(bitblt, 56, 6)), bp = static_cast<uint32_t>(bits(bitblt, 32, 14)), bw = static_cast<uint32_t>(bits(bitblt, 48, 6));
    PageSet pages;
    if (w && h) {
        rect_pages(psm, bp, bw, 0, 0, w - 1, h - 1, pages);
    }
    // As the packets: when the GPU drew in pages it covers in part (the direct path reads those
    // back and patches them), or nothing can be kept from it, the transfer's registers and data go through
    // the GS as they would have. (Queued work over its pages needn't stop it: memory isn't
    // written until read, and vmaterialize lets queued work there land first.)
    bool packets = !w || !h || pgs::active() || g_capture;
    if (!packets) {
        // (pages it covers whole replace what the GPU drew there: those needn't be read back)
        int bpp = transfer_bpp(psm);
        bool high = psm == PSMT8H || psm == PSMT4HL || psm == PSMT4HH;
        int pw = (bpp >= 16 || high) ? 64 : 128;
        int ph = (bpp == 32 || bpp == 24 || high) ? 32 : bpp == 4 ? 128 : 64;
        PageSet whole;
        int ix1 = w / pw * pw - 1, iy1 = h / ph * ph - 1;
        if (ix1 >= 0 && iy1 >= 0) {
            rect_pages(psm, bp, bw, 0, 0, ix1, iy1, whole);
        }
        for (uint32_t pg = 0; !packets && pg < kPages; pg++) {
            packets = pages.test(pg) && !whole.test(pg) && gpu::memory_stale(pg);
        }
    }
    UploadKey pkey { bitblt, 0, reg };
    if (packets && w && h && !pgs::active() && !g_capture) {
        // A repeat (a palette sent before every draw into a page the GPU draws in elsewhere): the
        // same data to blocks no write touched since it landed. Nothing to do.
        auto it = g_vups.find(pkey);
        if (it != g_vups.end() && it->second->serial && it->second->up.words.get() == data.get()) {
            thread_local std::vector<uint32_t> blocks;
            rect_block_list(psm, bp, bw, 0, 0, w - 1, h - 1, blocks);
            bool same = !blocks.empty();
            for (uint32_t b : blocks) {
                same = same && g_block_serial[b % kBlocks] == it->second->serial;
            }
            if (same) {
                g_vup_same++;
                return;
            }
        }
    }
    if (packets) {
        g_vup_packets++;
        static const bool why = std::getenv("IMOQ_VUP_WHY") != nullptr;
        if (why) {
            static std::map<std::string, uint64_t> kinds;
            char k[96];
            std::snprintf(k, sizeof k, "bp %05x bw %u psm %02x %dx%d", bp, bw, psm, w, h);
            kinds[k]++;
            static uint64_t n;
            if (++n % 100000 == 0) {
                std::vector<std::pair<uint64_t, std::string>> v;
                for (auto& [kk, c] : kinds) {
                    v.push_back({ c, kk });
                }
                std::sort(v.rbegin(), v.rend());
                for (size_t i = 0; i < v.size() && i < 12; i++) {
                    ps2_log("[gs] uploads as packets: %s x%llu", v[i].second.c_str(), static_cast<unsigned long long>(v[i].first));
                }
                ps2_log("[gs] uploads as packets: %zu kinds", v.size());
            }
        }
        write_reg(R_BITBLTBUF, bitblt);
        write_reg(R_TRXPOS, 0);
        write_reg(R_TRXREG, reg);
        write_reg(R_TRXDIR, 0);
        g_image_words += data->size();
        upload_data(data->data(), data->size());
        if (w && h) {
            thread_local std::vector<uint32_t> held;
            rect_block_list(psm, bp, bw, 0, 0, w - 1, h - 1, held);
            note_held(held, bitblt, 0, reg, std::const_pointer_cast<std::vector<uint32_t>>(data)); // (its TRXDIR gave the blocks their serial)
            // Noted for repeats: its data and the serial its blocks got (at its TRXDIR).
            std::unique_ptr<VUpload>& slot = g_vups[pkey];
            if (!slot) {
                slot = std::make_unique<VUpload>();
            }
            if (!slot->pending) {
                slot->up = QueuedUpload { 0, bitblt, 0, reg, std::const_pointer_cast<std::vector<uint32_t>>(data) };
                slot->gens.clear();
                slot->serial = g_block_serial[bp % kBlocks];
            }
        }
        return;
    }
    submit_upload(); // (a deferred upload unfinished ends, as at a TRXDIR)
    transfer_start(0, 0, 0, 0);
    g_regs[R_BITBLTBUF] = bitblt;
    g_regs[R_TRXPOS] = 0;
    g_regs[R_TRXREG] = reg;
    g_regs[R_TRXDIR] = 0;
    UploadKey key { bitblt, 0, reg };
    std::unique_ptr<VUpload>& slot = g_vups[key];
    if (!slot) {
        slot = std::make_unique<VUpload>();
    }
    VUpload& v = *slot;
    if (v.up.words.get() == data.get() && !v.gens.empty()) {
        // The same data, and nothing wrote its pages since (a GPU draw there, the offscreen
        // buffers over this memory, bumps them: the upload must replace that drawing again).
        bool same = true;
        for (const auto& [pg, gen] : v.gens) {
            same = same && g_page_gen[pg] == gen;
        }
        if (same) {
            g_vup_same++; // (memory holds it, or will)
            return;
        }
    }
    thread_local std::vector<uint32_t> blocks;
    rect_block_list(psm, bp, bw, 0, 0, w - 1, h - 1, blocks);
    for (uint32_t b : blocks) {
        VUpload* o = g_vowner[b % kBlocks];
        if (o && o != &v) {
            vmaterialize(*o); // (another upload's blocks it covers in part)
        }
    }
    if (v.pending) {
        for (uint32_t b : v.blocks) {
            if (g_vowner[b] == &v) {
                g_vowner[b] = nullptr;
            }
        }
    }
    else {
        g_vpending++;
    }
    v.up = QueuedUpload { 0, bitblt, 0, reg, std::const_pointer_cast<std::vector<uint32_t>>(data) };
    v.serial = 0;
    v.blocks = blocks;
    v.pages = pages;
    v.pending = true;
    v.gens.clear();
    uint32_t serial = g_serial_next++; // (its blocks written, as far as repeats are concerned)
    for (uint32_t b : blocks) {
        g_vowner[b % kBlocks] = &v;
        g_block_serial[b % kBlocks] = serial;
    }
    note_held(blocks, bitblt, 0, reg, std::const_pointer_cast<std::vector<uint32_t>>(data));
    g_vpages |= pages;
    upload_touch(bitblt, 0, reg); // (its pages' contents changed)
    gpu_written(pages);
    for (uint32_t pg = 0; pg < kPages; pg++) {
        if (pages.test(pg)) {
            v.gens.push_back({ pg, g_page_gen[pg] }); // (as it left them: written in or not, the same)
        }
    }
    if (g_vups.size() > 16384) {
        // (rectangles no longer used: written in and forgotten)
        for (auto it = g_vups.begin(); it != g_vups.end();) {
            if (!it->second->pending) {
                it = g_vups.erase(it);
            }
            else {
                ++it;
            }
        }
    }
}

const std::vector<uint32_t>* queued_upload_words(const QueuedUpload& u)
{
    return u.words.get();
}

std::shared_ptr<std::vector<uint32_t>> queued_upload_shared(const QueuedUpload& u)
{
    return u.words;
}

void gpu_written(const PageSet& pages);

void submit_upload()
{
    if (!g_upload.active) {
        return;
    }
    g_upload.active = false;
    if (pgs::active()) {
        g_upload.words.clear(); // paraLLEl-GS keeps local memory; nothing reads this copy
        return;
    }
    uint64_t bitblt = g_upload.bitblt, pos = g_upload.pos, reg = g_upload.reg;
    auto words = std::make_shared<std::vector<uint32_t>>(std::move(g_upload.words));
    g_upload.words = {};
    int w = static_cast<int>(bits(reg, 0, 12)), h = static_cast<int>(bits(reg, 32, 12));
    int dx = static_cast<int>(bits(pos, 32, 11)), dy = static_cast<int>(bits(pos, 48, 11));
    // The game re-sends each texture before every draw. When the newest queued writer of
    // this rectangle is an upload of the same image with the same data, this one changes
    // nothing: drop it rather than split the batch around another queued operation.
    {
        const QueuedUpload* prev = nullptr;
        uint32_t psm = static_cast<uint32_t>(bits(bitblt, 56, 6)), bp = static_cast<uint32_t>(bits(bitblt, 32, 14)), bw = static_cast<uint32_t>(bits(bitblt, 48, 6));
        if (pending_contents(psm, bp, bw, static_cast<uint32_t>(dx), static_cast<uint32_t>(dy), static_cast<uint32_t>(dx + w - 1), static_cast<uint32_t>(dy + h - 1), &prev) == Pending::UPLOAD &&
            prev && prev->bitblt == bitblt && prev->pos == pos && prev->reg == reg && *prev->words == *words) {
            g_uploads_dropped++;
            return;
        }
    }
    PageSet pages;
    rect_pages(static_cast<uint32_t>(bits(bitblt, 56, 6)), static_cast<uint32_t>(bits(bitblt, 32, 14)), static_cast<uint32_t>(bits(bitblt, 48, 6)), dx, dy,
        dx + w - 1, dy + h - 1, pages);
    gpu_written(pages);
    uint64_t id = submit_op(pages, PageSet {}, [bitblt, pos, reg, words] { upload_apply(bitblt, pos, reg, words->data(), words->size()); });
    g_queued_uploads.push_back({ id, bitblt, pos, reg, words });
    while (g_queued_uploads.size() > 4096) {
        g_queued_uploads.pop_front(); // shouldn't happen: pruned as batches finish
    }
}

// Loads the CLUT for TEX0 `tex0`, reading its entries from a queued upload when one holds
// them (the CLUT pages are often redrawn and re-uploaded every frame), else waiting for
// queued drawing into them.
// Stage 3 (step 5c): a rectangle all of whose blocks still hold one upload's data, in the
// rectangle's own layout (the same format, base and width, at the upload's corner and within it):
// that upload, to read the rectangle from without memory; else null.
uint64_t g_clut_from_upload, g_clut_check_diffs; // dump_stats
const QueuedUpload* held_cover(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1, QueuedUpload& out)
{
    thread_local std::vector<uint32_t> blocks;
    rect_block_list(psm, bp, bw, static_cast<int>(x0), static_cast<int>(y0), static_cast<int>(x1), static_cast<int>(y1), blocks);
    if (blocks.empty()) {
        return nullptr;
    }
    const Held& f = g_held[blocks[0] % kBlocks];
    if (!f.serial || !f.words || f.pos != 0 || bits(f.bitblt, 56, 6) != psm || bits(f.bitblt, 32, 14) != bp || bits(f.bitblt, 48, 6) != bw
        || bits(f.reg, 0, 12) <= x1 || bits(f.reg, 32, 12) <= y1) {
        return nullptr;
    }
    for (uint32_t b : blocks) {
        const Held& h = g_held[b % kBlocks];
        if (g_block_serial[b % kBlocks] != f.serial || h.serial != f.serial || h.words != f.words) {
            return nullptr;
        }
    }
    out = QueuedUpload { 0, f.bitblt, 0, f.reg, f.words };
    return &out;
}

void load_clut_ordered(uint64_t tex0)
{
    uint64_t texclut = g_regs[R_TEXCLUT];
    if (gpu::active() && gpu::raster_off() && bits(tex0, 61, 3) != 0) {
        // The palette from the upload that holds it, when one does whole in its own layout.
        uint32_t ppsm = static_cast<uint32_t>(bits(tex0, 20, 6));
        if (ppsm == PSMT8 || ppsm == PSMT8H || ppsm == PSMT4 || ppsm == PSMT4HL || ppsm == PSMT4HH) {
            uint32_t ccbp = static_cast<uint32_t>(bits(tex0, 37, 14)), ccpsm = static_cast<uint32_t>(bits(tex0, 51, 4));
            bool ct8 = ppsm == PSMT8 || ppsm == PSMT8H;
            uint32_t fmt, cbw, x0, y0, x1, y1;
            if (bits(tex0, 55, 1)) {
                fmt = ccpsm == PSMCT16S ? PSMCT16S : PSMCT16;
                cbw = static_cast<uint32_t>(bits(texclut, 0, 6));
                x0 = static_cast<uint32_t>(bits(texclut, 6, 6)) * 16;
                y0 = y1 = static_cast<uint32_t>(bits(texclut, 12, 10));
                x1 = x0 + (ct8 ? 255 : 15);
            }
            else {
                fmt = (ccpsm == PSMCT32 || ccpsm == PSMCT24) ? PSMCT32 : ccpsm == PSMCT16S ? PSMCT16S : PSMCT16;
                cbw = 1;
                x0 = y0 = 0;
                x1 = ct8 ? 15 : 7;
                y1 = ct8 ? 15 : 1;
            }
            QueuedUpload held;
            if (const QueuedUpload* up = held_cover(fmt, ccbp, cbw, x0, y0, x1, y1, held)) {
                static const bool check = std::getenv("IMOQ_CLUT_CHECK") != nullptr; // IMOQ_CLUT_CHECK=1: palettes loaded from uploads compared with memory's
                ClutState before, mine;
                if (check) {
                    clut_state_get(before);
                }
                clut_load_with(tex0, texclut, [&](uint32_t, uint32_t, uint32_t, uint32_t x, uint32_t y) { return upload_pixel(*up, fmt, x, y); });
                g_clut_from_upload++;
                if (check) {
                    clut_state_get(mine);
                    clut_state_set(before);
                    gpu_sync_rect(fmt, ccbp, cbw, static_cast<int>(x0), static_cast<int>(y0), static_cast<int>(x1), static_cast<int>(y1));
                    flush_if_clut_drawn(tex0);
                    clut_load(tex0, texclut);
                    ClutState theirs;
                    clut_state_get(theirs);
                    if (std::memcmp(theirs.clut, mine.clut, sizeof mine.clut) != 0) {
                        static int logged;
                        if (logged++ < 20) {
                            ps2_log("[gs] IMOQ_CLUT_CHECK: cbp %05x cpsm %02x csm %u differs from memory's", ccbp, ccpsm, static_cast<unsigned>(bits(tex0, 55, 1)));
                        }
                        g_clut_check_diffs++;
                    }
                    clut_state_set(mine);
                }
                return;
            }
        }
    }
    if (gpu::active() && gpu::raster_off() && bits(tex0, 61, 3) != 0) { // a CLUT load: the GPU's drawing there read back first
        uint32_t ccbp = static_cast<uint32_t>(bits(tex0, 37, 14));
        bool ct8 = bits(tex0, 20, 6) == PSMT8 || bits(tex0, 20, 6) == PSMT8H;
        uint32_t ccpsm = static_cast<uint32_t>(bits(tex0, 51, 4));
        if (bits(tex0, 55, 1)) {
            int cx = static_cast<int>(bits(texclut, 6, 6)) * 16, cy = static_cast<int>(bits(texclut, 12, 10));
            note_fallback("CLUT load (CSM2)", ccpsm == PSMCT16S ? PSMCT16S : PSMCT16, ccbp, static_cast<uint32_t>(bits(texclut, 0, 6)), cx, cy, cx + (ct8 ? 255 : 15), cy);
            g_sync_why = "CLUT load";
            gpu_sync_rect(ccpsm == PSMCT16S ? PSMCT16S : PSMCT16, ccbp, static_cast<uint32_t>(bits(texclut, 0, 6)), cx, cy, cx + (ct8 ? 255 : 15), cy);
            g_sync_why = "other";
        }
        else {
            note_fallback("CLUT load", (ccpsm == PSMCT32 || ccpsm == PSMCT24) ? PSMCT32 : ccpsm == PSMCT16S ? PSMCT16S : PSMCT16, ccbp, 1, 0, 0, ct8 ? 15 : 7, ct8 ? 15 : 1);
            g_sync_why = "CLUT load";
            gpu_sync_rect((ccpsm == PSMCT32 || ccpsm == PSMCT24) ? PSMCT32 : ccpsm == PSMCT16S ? PSMCT16S : PSMCT16, ccbp, 1, 0, 0, ct8 ? 15 : 7, ct8 ? 15 : 1);
            g_sync_why = "other";
        }
    }
    if (nothing_queued()) {
        clut_load(tex0, texclut);
        return;
    }
    uint32_t cbp = static_cast<uint32_t>(bits(tex0, 37, 14));
    uint32_t psm = static_cast<uint32_t>(bits(tex0, 20, 6));
    uint32_t cpsm = static_cast<uint32_t>(bits(tex0, 51, 4));
    bool csm2 = bits(tex0, 55, 1);
    bool t8 = psm == PSMT8 || psm == PSMT8H;
    // The entries' rectangle in their buffer, and the format and width they are read in.
    uint32_t fmt, bw, x0, y0, x1, y1;
    if (csm2) {
        fmt = cpsm == PSMCT16S ? PSMCT16S : PSMCT16;
        bw = static_cast<uint32_t>(bits(texclut, 0, 6));
        x0 = static_cast<uint32_t>(bits(texclut, 6, 6)) * 16;
        y0 = y1 = static_cast<uint32_t>(bits(texclut, 12, 10));
        x1 = x0 + (t8 ? 255 : 15);
    }
    else {
        fmt = (cpsm == PSMCT32 || cpsm == PSMCT24) ? PSMCT32 : cpsm == PSMCT16S ? PSMCT16S : PSMCT16;
        bw = 1;
        x0 = y0 = 0;
        x1 = t8 ? 15 : 7;
        y1 = t8 ? 15 : 1;
    }
    const QueuedUpload* up = nullptr;
    switch (pending_contents(fmt, cbp, bw, x0, y0, x1, y1, &up)) {
    case Pending::NONE_PENDING:
        clut_load(tex0, texclut);
        return;
    case Pending::UPLOAD:
        clut_load_with(tex0, texclut, [&](uint32_t, uint32_t, uint32_t, uint32_t x, uint32_t y) { return upload_pixel(*up, fmt, x, y); });
        return;
    case Pending::UNKNOWN:
        break;
    }
    g_sync_tag = 1;
    flush_if_clut_drawn(tex0);
    g_sync_tag = 0;
    clut_load(tex0, texclut);
}

Pending pending_contents(uint32_t psm, uint32_t bp, uint32_t bw, uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1, const QueuedUpload** out)
{
    PageSet pages;
    rect_pages(psm, bp, bw, static_cast<int>(x0), static_cast<int>(y0), static_cast<int>(x1), static_cast<int>(y1), pages);
    prune_pending();
    while (!g_queued_uploads.empty() && g_pool && g_queued_uploads.front().id <= g_pool->done_id.load()) {
        g_queued_uploads.pop_front();
    }
    // 2 KB block sets, built only when a queued upload shares a page with the rectangle
    // (constructing a std::bitset clears it, which per call cost more than everything else).
    thread_local BlockSet blocks;
    thread_local BlockSet ub;
    bool have_blocks = false;
    // Writers from the newest back: in each batch the primitives draw after its operations.
    // Uploads that miss the blocks don't matter; the first writer touching them decides.
    auto check_batch = [&](uint64_t id, const PageSet& writes, const PageSet& prim_writes) -> int { // 0 go on, 1 upload, 2 unknown
        if (!(pages & writes).any()) {
            return 0;
        }
        if ((pages & prim_writes).any()) {
            return 2; // drawing
        }
        for (auto it = g_queued_uploads.rbegin(); it != g_queued_uploads.rend(); ++it) {
            const QueuedUpload& u = *it;
            if (u.id != id) {
                continue;
            }
            uint32_t dbp = static_cast<uint32_t>(bits(u.bitblt, 32, 14));
            uint32_t dbw = static_cast<uint32_t>(bits(u.bitblt, 48, 6));
            uint32_t dpsm = static_cast<uint32_t>(bits(u.bitblt, 56, 6));
            uint32_t dx = static_cast<uint32_t>(bits(u.pos, 32, 11)), dy = static_cast<uint32_t>(bits(u.pos, 48, 11));
            uint32_t w = static_cast<uint32_t>(bits(u.reg, 0, 12)), h = static_cast<uint32_t>(bits(u.reg, 32, 12));
            PageSet upages;
            rect_pages(dpsm, dbp, dbw, static_cast<int>(dx), static_cast<int>(dy), static_cast<int>(dx + w - 1), static_cast<int>(dy + h - 1), upages);
            if (!(upages & pages).any()) {
                continue; // another image in other pages
            }
            if (!have_blocks) {
                blocks.reset();
                rect_blocks(psm, bp, bw, static_cast<int>(x0), static_cast<int>(y0), static_cast<int>(x1), static_cast<int>(y1), blocks);
                have_blocks = true;
            }
            ub.reset();
            rect_blocks(dpsm, dbp, dbw, static_cast<int>(dx), static_cast<int>(dy), static_cast<int>(dx + w - 1), static_cast<int>(dy + h - 1), ub);
            if (!(ub & blocks).any()) {
                continue; // another image in the same page
            }
            bool covers = dbp == bp && dpsm == psm && dbw == bw && x0 >= dx && x1 < dx + w && y0 >= dy && y1 < dy + h &&
                u.words->size() >= upload_words(u.bitblt, u.reg);
            if (!covers) {
                return 2;
            }
            *out = &u;
            return 1;
        }
        return 0; // its writes there are other operations' (none write memory but uploads)
    };
    if (g_filling) {
        int r = check_batch(g_filling->id, g_filling->writes, g_filling->prim_writes);
        if (r) {
            return r == 1 ? Pending::UPLOAD : Pending::UNKNOWN;
        }
    }
    for (auto it = g_pending.rbegin(); it != g_pending.rend(); ++it) {
        int r = check_batch(it->id, it->writes, it->prim_writes);
        if (r) {
            return r == 1 ? Pending::UPLOAD : Pending::UNKNOWN;
        }
    }
    return Pending::NONE_PENDING;
}

uint32_t upload_pixel(const QueuedUpload& u, uint32_t psm, uint32_t x, uint32_t y)
{
    uint32_t dx = static_cast<uint32_t>(bits(u.pos, 32, 11)), dy = static_cast<uint32_t>(bits(u.pos, 48, 11));
    uint32_t w = static_cast<uint32_t>(bits(u.reg, 0, 12));
    size_t k = static_cast<size_t>(y - dy) * w + (x - dx);
    const std::vector<uint32_t>& words = *u.words;
    switch (transfer_bpp(psm)) {
    case 32: return words[k];
    case 16: return (words[k / 2] >> ((k & 1) * 16)) & 0xffff;
    case 8: return (words[k / 4] >> ((k & 3) * 8)) & 0xff;
    case 4: return (words[k / 8] >> ((k & 7) * 4)) & 0xf;
    default: { // 24-bit: three bytes per pixel
        const uint8_t* b = reinterpret_cast<const uint8_t*>(words.data()) + k * 3;
        return b[0] | (b[1] << 8) | (b[2] << 16);
    }
    }
}

// A CLUT texture's texels from the queued upload that covers it: rows of its data in
// transfer order, 8 or 4 bits per index (as upload_pixel reads them).
void decode_from_upload(const QueuedUpload& u, uint32_t psm, uint32_t w, uint32_t h, uint32_t mask, const uint32_t* palette, uint32_t* out)
{
    // The upload covers the texture (pending_contents checked it): rows of its data in
    // transfer order, 8 or 4 bits per index (as upload_pixel reads them).
    uint32_t udx = static_cast<uint32_t>(bits(u.pos, 32, 11)), udy = static_cast<uint32_t>(bits(u.pos, 48, 11));
    uint32_t uw = static_cast<uint32_t>(bits(u.reg, 0, 12));
    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(u.words->data());
    int bpp = transfer_bpp(psm);
    // (checked again here: a transfer whose data stopped short of its rectangle mustn't be read past)
    size_t bits_needed = (static_cast<size_t>(h ? h - 1 : 0) * uw + (w ? w - 1 : 0) + 1) * static_cast<size_t>(bpp);
    if (udx || udy || w > uw || bits_needed > u.words->size() * 32) {
        static bool logged = false;
        if (!logged) {
            logged = true;
            ps2_log("[gs] a texture's upload doesn't cover it (%ux%u from %u wide at %u,%u, %zu words): decoded as zeros", w, h, uw, udx, udy, u.words->size());
        }
        std::fill(out, out + static_cast<size_t>(w) * h, 0u);
        return;
    }
    for (uint32_t y = 0; y < h; y++) {
        size_t k = static_cast<size_t>(y - udy) * uw + (0 - udx);
        if (bpp == 8) {
            const uint8_t* row = bytes + k;
            for (uint32_t x = 0; x < w; x++) {
                *out++ = palette[row[x] & mask];
            }
        }
        else if (bpp == 4) {
            for (uint32_t x = 0; x < w; x++, k++) {
                *out++ = palette[(bytes[k >> 1] >> ((k & 1) * 4)) & mask];
            }
        }
        else {
            for (uint32_t x = 0; x < w; x++) {
                *out++ = palette[upload_pixel(u, psm, x, y) & mask];
            }
        }
    }
}

// Tells the GPU renderer which pages a transfer writes (its targets over them reload).
void gpu_written(const PageSet& written)
{
    PageSet pages = written & ~g_patched; // (patched pages stay the GPU's, mixed)
    if (!gpu::active() || !pages.any()) {
        return;
    }
    for (uint32_t pg = 0; pg < pages.size(); pg++) {
        if (pages[pg]) {
            for (uint32_t b = pg * 32; b < pg * 32 + 32; b++) {
                g_gpu_blocks.reset(b); // (memory has the page again)
            }
        }
    }
    uint32_t first = 0, last = 0;
    for (uint32_t i = 0; i < pages.size(); i++) {
        if (pages[i]) {
            first = first ? first : i + 1;
            last = i;
        }
    }
    gpu::vram_written(first - 1, last);
}

// Starts a host -> local upload; true when it is deferred (data goes to upload_data()).
bool begin_upload(uint64_t bitblt, uint64_t pos, uint64_t reg)
{
    static const bool sync = std::getenv("IMOQ_GS_SYNC_UPLOADS") != nullptr;
    int w = static_cast<int>(bits(reg, 0, 12)), h = static_cast<int>(bits(reg, 32, 12));
    if (sync || !w || !h) {
        return false;
    }
    int dx = static_cast<int>(bits(pos, 32, 11)), dy = static_cast<int>(bits(pos, 48, 11));
    PageSet pages;
    rect_pages(static_cast<uint32_t>(bits(bitblt, 56, 6)), static_cast<uint32_t>(bits(bitblt, 32, 14)), static_cast<uint32_t>(bits(bitblt, 48, 6)), dx, dy,
        dx + w - 1, dy + h - 1, pages);
    if (!pending_access(pages)) {
        return false; // nothing queued uses it: write it now
    }
    upload_touch(bitblt, pos, reg);
    g_upload.active = true;
    g_upload.bitblt = bitblt;
    g_upload.pos = pos;
    g_upload.reg = reg;
    g_upload.total = upload_words(bitblt, reg);
    g_upload.words.clear();
    g_upload.words.reserve(g_upload.total);
    return true;
}

void upload_data(const uint32_t* w, size_t n)
{
    if (g_upload.active) {
        size_t take = g_upload.words.size() < g_upload.total ? std::min(n, g_upload.total - g_upload.words.size()) : n;
        g_upload.words.insert(g_upload.words.end(), w, w + take);
        if (g_upload.words.size() >= g_upload.total) {
            submit_upload();
        }
        if (take == n) {
            return;
        }
        w += take; // (words past the transfer's end: as HWREG writes after it)
        n -= take;
    }
    transfer_data(w, n);
}

} // namespace

void write_reg(int addr, uint64_t value)
{
    ps2::HostAllocScope host_alloc; // GS state lives on the host heap, never the game's
    std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
    addr &= 0xff;
    if (addr == R_SCANMSK && std::getenv("IMOQ_TRACE_SCANMSK") && value != g_regs[R_SCANMSK]) {
        ps2_log("[gs] SCANMSK %llu at host frame %ld swap %d", static_cast<unsigned long long>(value), gHostFrame.load(), gSwapCount.load());
    }
    switch (addr) {
    case R_PRIM:
        g_regs[R_PRIM] = value;
        g_queue_len = 0;
        g_direct_len = 0;
        return;
    case R_RGBAQ: {
        g_regs[R_RGBAQ] = value & 0xffffffffu;
        uint32_t qbits = static_cast<uint32_t>(value >> 32);
        std::memcpy(&g_q, &qbits, 4);
        return;
    }
    case R_XYZF2:
    case R_XYZF3:
        vertex_kick(static_cast<int>(bits(value, 0, 16)), static_cast<int>(bits(value, 16, 16)), static_cast<uint32_t>(bits(value, 32, 24)),
            static_cast<uint8_t>(bits(value, 56, 8)), addr == R_XYZF2);
        return;
    case R_XYZ2:
    case R_XYZ3:
        vertex_kick(static_cast<int>(bits(value, 0, 16)), static_cast<int>(bits(value, 16, 16)), static_cast<uint32_t>(bits(value, 32, 32)),
            static_cast<uint8_t>(bits(g_regs[R_FOG], 56, 8)), addr == R_XYZ2);
        return;
    case R_TEX0_1:
    case R_TEX0_2:
        g_regs[addr] = value;
        if (bits(value, 61, 3)) {
            load_clut_ordered(value);
        }
        return;
    case R_TEX2_1:
    case R_TEX2_2: {
        int tex0 = addr == R_TEX2_1 ? R_TEX0_1 : R_TEX0_2;
        g_regs[tex0] = merge_tex2(g_regs[tex0], value);
        g_regs[addr] = value;
        load_clut_ordered(g_regs[tex0]);
        return;
    }
    case R_TRXDIR:
        g_regs[R_TRXDIR] = value;
        {
            static const long trace_swap = std::getenv("IMOQ_TRACE_FRAME_PRIMS") ? std::atol(std::getenv("IMOQ_TRACE_FRAME_PRIMS")) : -1;
            if (gSwapCount.load() == trace_swap) {
                ps2_log("[prim] transfer dir %llu bitblt %016llx pos %016llx reg %016llx", static_cast<unsigned long long>(value & 3),
                    static_cast<unsigned long long>(g_regs[R_BITBLTBUF]), static_cast<unsigned long long>(g_regs[R_TRXPOS]),
                    static_cast<unsigned long long>(g_regs[R_TRXREG]));
            }
        }
        submit_upload(); // an unfinished deferred upload ends here
        {
            // What the transfer writes: its blocks' write serial (repeats are told by it).
            uint64_t bb = g_regs[R_BITBLTBUF], tp = g_regs[R_TRXPOS], tr = g_regs[R_TRXREG];
            int w = static_cast<int>(bits(tr, 0, 12)), h = static_cast<int>(bits(tr, 32, 12));
            if (w && h && bits(value, 0, 2) != 1) {
                thread_local std::vector<uint32_t> blocks;
                int dx = static_cast<int>(bits(tp, 32, 11)), dy = static_cast<int>(bits(tp, 48, 11));
                rect_block_list(static_cast<uint32_t>(bits(bb, 56, 6)), static_cast<uint32_t>(bits(bb, 32, 14)), static_cast<uint32_t>(bits(bb, 48, 6)), dx, dy, dx + w - 1, dy + h - 1, blocks);
                uint32_t serial = g_serial_next++;
                for (uint32_t b : blocks) {
                    g_block_serial[b % (kVramBytes / 256)] = serial;
                }
                if (bits(value, 0, 2) == 0) {
                    note_held(blocks, bb, tp, tr);
                }
            }
        }
        {
            // Uploads by identity where the transfer reads or writes: in memory first.
            uint64_t bb = g_regs[R_BITBLTBUF], tp = g_regs[R_TRXPOS], tr = g_regs[R_TRXREG];
            int w = static_cast<int>(bits(tr, 0, 12)), h = static_cast<int>(bits(tr, 32, 12));
            uint32_t dir = static_cast<uint32_t>(bits(value, 0, 2));
            if (w && h && dir != 0) {
                int sx = static_cast<int>(bits(tp, 0, 11)), sy = static_cast<int>(bits(tp, 16, 11));
                vmaterialize_rect(static_cast<uint32_t>(bits(bb, 24, 6)), static_cast<uint32_t>(bits(bb, 0, 14)), static_cast<uint32_t>(bits(bb, 16, 6)), sx, sy, sx + w - 1, sy + h - 1);
            }
            if (w && h && dir != 1) {
                int dx = static_cast<int>(bits(tp, 32, 11)), dy = static_cast<int>(bits(tp, 48, 11));
                vmaterialize_rect(static_cast<uint32_t>(bits(bb, 56, 6)), static_cast<uint32_t>(bits(bb, 32, 14)), static_cast<uint32_t>(bits(bb, 48, 6)), dx, dy, dx + w - 1, dy + h - 1);
            }
        }
        if (bits(value, 0, 2) == 0) {
            ps2::perf::add(ps2::perf::counters().uploads, 1);
        }
        if (bits(value, 0, 2) == 0 && begin_upload(g_regs[R_BITBLTBUF], g_regs[R_TRXPOS], g_regs[R_TRXREG])) {
            ps2::perf::add(ps2::perf::counters().uploads_queued, 1);
            transfer_start(0, 0, 0, 0); // no direct upload in progress
            return;
        }
        flush_if_transfer_drawn(static_cast<uint32_t>(bits(value, 0, 2)));
        g_patched.reset();
        if (gpu::active() && gpu::raster_off()) {
            // What the GPU drew where the transfer reads, or where it writes part of a page, read
            // back first (a page it covers whole needn't be).
            uint64_t bb = g_regs[R_BITBLTBUF], tp = g_regs[R_TRXPOS], tr = g_regs[R_TRXREG];
            int w = static_cast<int>(bits(tr, 0, 12)), h = static_cast<int>(bits(tr, 32, 12));
            uint32_t dir = static_cast<uint32_t>(bits(value, 0, 2));
            if (w && h && dir != 0) {
                int sx = static_cast<int>(bits(tp, 0, 11)), sy = static_cast<int>(bits(tp, 16, 11));
                static char why[80];
                std::snprintf(why, sizeof why, "transfer dir %u from %05x psm %02x %dx%d", dir, static_cast<unsigned>(bits(bb, 0, 14)), static_cast<unsigned>(bits(bb, 24, 6)), w, h);
                g_sync_why = why;
                gpu_sync_rect(static_cast<uint32_t>(bits(bb, 24, 6)), static_cast<uint32_t>(bits(bb, 0, 14)), static_cast<uint32_t>(bits(bb, 16, 6)), sx, sy, sx + w - 1, sy + h - 1);
                g_sync_why = "other";
            }
            if (w && h && dir != 1) {
                uint32_t dpsm = static_cast<uint32_t>(bits(bb, 56, 6)), dbp = static_cast<uint32_t>(bits(bb, 32, 14)), dbw = static_cast<uint32_t>(bits(bb, 48, 6));
                int dx = static_cast<int>(bits(tp, 32, 11)), dy = static_cast<int>(bits(tp, 48, 11));
                int bpp = transfer_bpp(dpsm);
                bool high = dpsm == PSMT8H || dpsm == PSMT4HL || dpsm == PSMT4HH;
                int pw = (bpp >= 16 || high) ? 64 : 128;
                int ph = (bpp == 32 || bpp == 24 || high) ? 32 : bpp == 4 ? 128 : 64;
                PageSet all, whole;
                rect_pages(dpsm, dbp, dbw, dx, dy, dx + w - 1, dy + h - 1, all);
                int ix0 = (dx + pw - 1) / pw * pw, iy0 = (dy + ph - 1) / ph * ph, ix1 = (dx + w) / pw * pw - 1, iy1 = (dy + h) / ph * ph - 1;
                if (ix0 <= ix1 && iy0 <= iy1) {
                    rect_pages(dpsm, dbp, dbw, ix0, iy0, ix1, iy1, whole);
                }
                // An upload into part of a page a 32-bit target drew: the page goes mixed (what it
                // writes noted, by nibble) rather than read back now (the offscreen buffers share
                // their pages with textures uploaded every frame).
                PageSet part = all & ~whole;
                if (dir == 0) {
                    for (uint32_t pg = 0; pg < part.size(); pg++) {
                        if (part[pg] && gpu::memory_stale(pg)) {
                            int r = gpu::page_patch(pg);
                            if (r) {
                                g_patched.set(pg);
                                if (r == 1) {
                                    g_upload_nibbles.erase(pg);
                                }
                            }
                        }
                    }
                    if (g_patched.any()) {
                        for (int y = 0; y < h; y++) {
                            for (int x = 0; x < w; x++) {
                                int cnt = 0;
                                uint32_t n = pixel_nibbles(dpsm, dbp, dbw, static_cast<uint32_t>((dx + x) & 2047), static_cast<uint32_t>((dy + y) & 2047), cnt);
                                uint32_t pg = (n >> 14) % kPages;
                                if (g_patched[pg]) {
                                    std::bitset<16384>& bs = g_upload_nibbles[pg];
                                    for (int k = 0; k < cnt; k++) {
                                        bs.set((n + static_cast<uint32_t>(k)) & 16383);
                                    }
                                }
                            }
                        }
                    }
                    all &= ~g_patched;
                }
                static char why2[96];
                std::snprintf(why2, sizeof why2, "transfer into part of a page: to %05x bw %u psm %02x %dx%d at %d,%d", dbp, dbw, dpsm, w, h, dx, dy);
                g_sync_why = why2;
                gpu_sync(all & ~whole);
                g_sync_why = "other";
            }
        }
        if (gpu::active() && bits(value, 0, 2) != 1) { // an upload, or a local copy: what it writes
            uint64_t bb = g_regs[R_BITBLTBUF], tp = g_regs[R_TRXPOS], tr = g_regs[R_TRXREG];
            int w = static_cast<int>(bits(tr, 0, 12)), h = static_cast<int>(bits(tr, 32, 12));
            int dx = static_cast<int>(bits(tp, 32, 11)), dy = static_cast<int>(bits(tp, 48, 11));
            if (w && h) {
                PageSet pages;
                rect_pages(static_cast<uint32_t>(bits(bb, 56, 6)), static_cast<uint32_t>(bits(bb, 32, 14)), static_cast<uint32_t>(bits(bb, 48, 6)), dx, dy, dx + w - 1,
                    dy + h - 1, pages);
                gpu_written(pages);
            }
        }
        transfer_start(g_regs[R_BITBLTBUF], g_regs[R_TRXPOS], g_regs[R_TRXREG], static_cast<uint32_t>(bits(value, 0, 2)));
        return;
    case R_HWREG: {
        uint32_t w[2] = { static_cast<uint32_t>(value), static_cast<uint32_t>(value >> 32) };
        g_image_words += 2;
        upload_data(w, 2);
        return;
    }
    case R_FOGCOL: {
        static long fog_left = std::getenv("IMOQ_TRACE_FOGCOL") ? std::atol(std::getenv("IMOQ_TRACE_FOGCOL")) : 0;
        if (fog_left > 0 && value != g_regs[R_FOGCOL]) {
            fog_left--;
            ps2_log("[gs] FOGCOL = %06llx via path %d (swap %d)", static_cast<unsigned long long>(value), g_cur_path, gSwapCount.load());
        }
        break;
    }
    case R_FRAME_1:
    case R_FRAME_2: {
        static long trace_left = [] {
            const char* e = std::getenv("IMOQ_TRACE_FRAME");
            return e ? std::atol(e) : 0L;
        }();
        if (trace_left > 0 && value != g_regs[addr]) {
            trace_left--;
            ps2_log("[gs] FRAME_%d = %llx via path %d (packets %llu)", addr - R_FRAME_1 + 1, static_cast<unsigned long long>(value), g_cur_path,
                static_cast<unsigned long long>(g_packets));
        }
        break;
    }
    case R_SIGNAL:
        __atomic_fetch_or(&g_priv[CSR], 1ull, __ATOMIC_RELAXED); // SIGNAL event
        break;
    case R_FINISH:
        __atomic_fetch_or(&g_priv[CSR], 2ull, __ATOMIC_RELAXED); // FINISH event
        break;
    default:
        break;
    }
    g_regs[addr] = value;
}

namespace {

// One GIF path's parser state; packets may span calls (VIF DIRECT, DMA chains).
struct GifPath {
    uint64_t tag_hi = 0;
    uint32_t nloop = 0; // loops left in the current tag
    uint32_t nreg = 1;
    uint32_t flg = 0;
    uint32_t reg = 0; // register index within the loop
    bool eop = false;
};
GifPath g_paths[4];
int g_cur_path = 0;

// Consumes up to `qwc` quadwords; with `stop_at_eop`, returns once a packet whose last
// tag has EOP set is complete. Returns the quadwords consumed.
size_t gif_run_impl(GifPath& p, const uint64_t* q, size_t qwc, bool stop_at_eop);

size_t gif_run(GifPath& p, const uint64_t* q, size_t qwc, bool stop_at_eop)
{
    uint64_t t0 = ps2::perf::cpu_ticks();
    size_t n = gif_run_impl(p, q, qwc, stop_at_eop);
    ps2::perf::add(ps2::perf::counters().gif_ticks, ps2::perf::cpu_ticks() - t0);
    return n;
}

size_t gif_run_impl(GifPath& p, const uint64_t* q, size_t qwc, bool stop_at_eop)
{
    g_cur_path = static_cast<int>(&p - g_paths);
    if (g_capture || pgs::active()) {
        capture_record(CAP_GIF, static_cast<uint8_t>(g_cur_path), q, static_cast<uint32_t>(qwc * 16));
    }
    size_t i = 0;
    while (i < qwc) {
        const uint64_t* d = q + i * 2;
        if (p.nloop == 0) {
            uint64_t lo = d[0];
            p.tag_hi = d[1];
            i++;
            p.nloop = static_cast<uint32_t>(bits(lo, 0, 15));
            p.eop = bits(lo, 15, 1);
            p.flg = static_cast<uint32_t>(bits(lo, 58, 2));
            p.nreg = static_cast<uint32_t>(bits(lo, 60, 4));
            if (p.nreg == 0) {
                p.nreg = 16;
            }
            p.reg = 0;
            g_packed_q = 1.0f;
            if (bits(lo, 46, 1) && p.flg == 0) {
                write_reg(R_PRIM, bits(lo, 47, 11));
            }
            if (p.nloop == 0 && p.eop && stop_at_eop) {
                return i;
            }
            continue;
        }
        switch (p.flg) {
        case 0: // PACKED
            write_packed(static_cast<int>(bits(p.tag_hi, p.reg * 4, 4)), d);
            if (++p.reg == p.nreg) {
                p.reg = 0;
                p.nloop--;
            }
            break;
        case 1: // REGLIST: two 64-bit values per quadword; an odd count leaves padding
            for (int half = 0; half < 2 && p.nloop; half++) {
                int reg = static_cast<int>(bits(p.tag_hi, p.reg * 4, 4));
                if (reg != R_AD && reg != R_NOP) {
                    write_reg(reg, d[half]);
                }
                if (++p.reg == p.nreg) {
                    p.reg = 0;
                    p.nloop--;
                }
            }
            break;
        default: { // IMAGE (2) and the disabled mode (3) both stream to HWREG: the loops at hand at once
            size_t n = std::min<size_t>(p.nloop, qwc - i);
            g_image_words += 4 * n;
            uint64_t t0 = ps2::perf::cpu_ticks();
            upload_data(reinterpret_cast<const uint32_t*>(d), 4 * n);
            g_upload_ticks += ps2::perf::cpu_ticks() - t0;
            p.nloop -= static_cast<uint32_t>(n);
            i += n;
            if (p.nloop == 0 && p.eop && stop_at_eop) {
                return i;
            }
            continue;
        }
        }
        i++;
        if (p.nloop == 0 && p.eop && stop_at_eop) {
            return i;
        }
    }
    return i;
}

// A+D aimed at SCANMSK with a vertex-like value: a misparsed packet (debugging).
void log_bad_ad(const uint64_t* q)
{
    const GifPath& p = g_paths[g_cur_path];
    static bool dumped = false;
    if (!dumped && std::getenv("IMOQ_DUMP_BAD_AD")) {
        dumped = true;
        if (std::FILE* f = std::fopen(std::getenv("IMOQ_DUMP_BAD_AD"), "wb")) {
            std::fwrite(ps2::vu::vu1().data, 1, sizeof(ps2::vu::vu1().data), f);
            std::fclose(f);
        }
        ps2_log("[gs] kick addr %04x, bad qword at %04x", g_kick_addr, static_cast<unsigned>((q - static_cast<const uint64_t*>(static_cast<const void*>(ps2::vu::vu1().data))) / 2));
    }
    ps2_log("[gs] bad A+D to SCANMSK: %016llx %016llx path %d tag_hi %016llx nloop %u nreg %u reg %u flg %u vu1 prog %04x frame %ld",
        static_cast<unsigned long long>(q[0]), static_cast<unsigned long long>(q[1]), g_cur_path, static_cast<unsigned long long>(p.tag_hi), p.nloop,
        p.nreg, p.reg, p.flg, ps2::vu::g_vu1_program & 0x3fff, gHostFrame.load());
    for (int k = -8; k <= 2; k++) {
        ps2_log("[gs]   q[%d] %016llx %016llx", k, static_cast<unsigned long long>(q[k * 2]), static_cast<unsigned long long>(q[k * 2 + 1]));
    }
}

} // namespace

namespace {
void gif_path_now(int path, const void* data, size_t qwc)
{
    ps2::HostAllocScope host_alloc; // GS state lives on the host heap, never the game's
    std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
    g_packets++;
    gif_run(g_paths[path & 3], static_cast<const uint64_t*>(data), qwc, false);
}

void gif_path_end_now(int path)
{
    ps2::HostAllocScope host_alloc; // GS state lives on the host heap, never the game's
    std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
    capture_record(CAP_PATH_END, static_cast<uint8_t>(path & 3), nullptr, 0);
    GifPath& p = g_paths[path & 3];
    if (p.nloop) {
        static int warned;
        if (warned < 5) {
            warned++;
            ps2_log("[gs] PATH%d transfer ended inside a packet (%u loops left, flg %u, nreg %u); dropping the rest", path, p.nloop, p.flg, p.nreg);
        }
    }
    p = GifPath {};
}
} // namespace

namespace {
struct Kick {
    const uint64_t* mem = nullptr;
    uint32_t mem_qwc = 0;
    uint32_t addr = 0;
    uint32_t sent = 0;
    bool active = false;
} g_kick;
} // namespace

// The GS mutex is held from gif_kick_begin until the packet is complete (steps come every
// couple of VU cycles; locking for each would cost more than the transfer).
void gif_kick_begin_now(const void* vu_mem, uint32_t mem_qwc, uint32_t addr)
{
    if (!g_kick.active) {
        g_mutex.lock();
    }
    g_packets++;
    capture_record(CAP_KICK, 1, nullptr, 0);
    g_paths[1] = GifPath {};
    g_kick_addr = addr;
    g_kick = Kick { static_cast<const uint64_t*>(vu_mem), mem_qwc, addr, 0, true };
}

bool gif_kick_step_now(uint32_t qwc)
{
    if (!g_kick.active) {
        return true;
    }
    ps2::HostAllocScope host_alloc; // GS state lives on the host heap, never the game's
    GifPath& p = g_paths[1];
    // Quadword at a time so the packet can wrap around the end of VU memory. A packet
    // longer than all of memory has no EOP in reach; stop there.
    bool done = false;
    for (uint32_t k = 0; k < qwc && g_kick.sent < g_kick.mem_qwc; k++) {
        const uint64_t* q = g_kick.mem + ((g_kick.addr + g_kick.sent) % g_kick.mem_qwc) * 2;
        g_kick.sent++;
        if (gif_run(p, q, 1, true) && p.nloop == 0 && p.eop) {
            done = true;
            break;
        }
    }
    if (done || g_kick.sent >= g_kick.mem_qwc) {
        g_kick.active = false;
        g_mutex.unlock();
        return true;
    }
    return false;
}

// ---- Asynchronous parsing ----
// GS packets are parsed on a thread of their own, so the DMA thread (VIF, VU1) runs on
// while the previous packets turn into primitives. Producers copy what the GS would have
// read at that moment (game memory may be reused once its DMA is done; VU memory changes
// under a running XGKICK) and queue it in order; calls that look at GS state wait for the
// queue to drain. IMOQ_GS_SYNC_PARSE=1 parses on the caller instead.
namespace {

enum class Cmd : uint8_t { PATH, PATH_END, KICK_BEGIN, KICK_DATA, PRIV, CAPTURE_VSYNC, GPU_SNAPSHOT, DIRECT, VUPLOAD, INTERP_FINISH, ALT, HMESH };
struct ParseCmd {
    Cmd type;
    int arg = 0;      // path, or privileged register
    uint64_t value = 0;
    std::vector<uint64_t> data;
    std::shared_ptr<const std::vector<uint32_t>> blob; // (VUPLOAD: the upload's data)
};

bool sync_parse()
{
    static const bool on = std::getenv("IMOQ_GS_SYNC_PARSE") != nullptr || ps2::deterministic(); // (a deterministic run: what a vblank shows is fixed)
    return on;
}

std::mutex g_parse_m;
std::condition_variable g_parse_cv, g_parse_idle_cv, g_parse_space_cv;
std::deque<ParseCmd> g_parse_queue;
std::vector<std::vector<uint64_t>> g_parse_free; // recycled data buffers
constexpr size_t kParseRecycleWords = 8192; // 64 KB
constexpr size_t kParseRecycleMax = 2048;
size_t g_parse_queued_qw = 0;
bool g_parse_busy = false;
bool g_parse_sleeping = false;   // the worker waits for commands
int g_parse_space_waiters = 0;   // producers waiting for room
int g_parse_idle_waiters = 0;    // parse_drain callers
bool g_parse_started = false;
constexpr size_t kParseMaxQw = 2u << 20; // 32 MiB queued at most

// ---- Interpolated frames (docs/modernization.md, milestone 4) ----
// The game draws a frame every other field (30 fps in the field and battles). With --interp
// (IMOQ_INTERP=1) and the GPU renderer presenting, each such frame's GS commands (everything
// between two buffer swaps) are kept, and at the swap, after the frame is composed for display,
// they run again from the GS state the frame started from with every strip drawn directly placed
// halfway between where it was the frame before and where it is now (strips matched by a key: the
// primitive, its vertex count, its texture and texture coordinates). That image is shown at the
// field in between, the frame itself at the next: motion at 60 fps, a field later.
struct FrameRegs {
    uint64_t regs[0x100];
    GifPath paths[4];
    Vertex queue[3];
    int queue_len;
    float q, packed_q;
    int cur_path;
    DirectVertex dqueue[2];
    int dlen;
    std::vector<uint8_t> unit;
    void save()
    {
        std::memcpy(regs, g_regs, sizeof regs);
        std::memcpy(paths, g_paths, sizeof paths);
        std::memcpy(queue, g_queue, sizeof queue);
        queue_len = g_queue_len;
        q = g_q;
        packed_q = g_packed_q;
        cur_path = g_cur_path;
        std::memcpy(dqueue, g_direct_queue, sizeof dqueue);
        dlen = g_direct_len;
        save_unit_state(unit);
    }
    void load() const
    {
        std::memcpy(g_regs, regs, sizeof regs);
        std::memcpy(g_paths, paths, sizeof paths);
        std::memcpy(g_queue, queue, sizeof queue);
        g_queue_len = queue_len;
        g_q = q;
        g_packed_q = packed_q;
        g_cur_path = cur_path;
        std::memcpy(g_direct_queue, dqueue, sizeof dqueue);
        g_direct_len = dlen;
        load_unit_state(unit);
    }
};

struct Interp {
    bool recording = false; // keeping this frame's commands and strips
    bool replaying = false;
    bool have_start = false;
    FrameRegs start; // the GS state at the frame's start (the swap before)
    std::vector<ParseCmd> cmds;
    struct Strips {
        std::vector<uint64_t> key;
        std::vector<uint64_t> tex0; // (IMOQ_INTERP_WHY: the key's TEX0)
        std::vector<uint32_t> off, n;
        std::vector<DirectVertex> v;
        void clear()
        {
            key.clear();
            tex0.clear();
            off.clear();
            n.clear();
            v.clear();
        }
    } cur, prev;
    std::vector<int32_t> match; // cur's strip i: prev's partner, or -1
    size_t next = 0;            // replaying: cur's strip being drawn
    std::vector<DirectVertex> tmp;
    uint64_t frames = 0, strips = 0, matched = 0;
    int fields = 0; // the fields the pending frame took
    uint64_t still = 0, late = 0, cuts = 0;
    bool cut = false, cut_checked = false; // this frame's camera jumped (camera_cut): no frame between
    double cam_move = 0;                    // how far the camera moves a frame, on average
    uint64_t prof[16] = {}, prof_n[16] = {}; // (IMOQ_INTERP_PROFILE: replay time by command)
    std::unordered_set<uint32_t> alt_tags; // records this frame has strips between for (Cmd::ALT)
    std::vector<Ctx> ctxs;          // cur's strips' contexts and states (interp_keep_state)
    std::vector<gpu::State> states;
    bool alt_drawing = false;
    float t = 0.5f; // the replay's fraction between the frame before and this one
    double replay_ms = 0; // a replay's cost, averaged (how many frames between there's room for)
    int between = 0;      // frames between drawn for the frame pending (0: published at once)
    int64_t base_ns = 0, slot_ns = 0;
} g_ip;

bool interp_replaying()
{
    return g_ip.replaying;
}

bool interp_state(Ctx& c, gpu::State& s)
{
    if (!g_ip.replaying || g_ip.alt_drawing || g_ip.next == 0) {
        return false;
    }
    size_t i = g_ip.next - 1; // (interp_strip counted this strip)
    if (i >= g_ip.states.size()) {
        return false;
    }
    const gpu::State& k = g_ip.states[i];
    if (k.tme && !k.from_target && (!k.tex_key || !gpu::has_texture(k.tex_key))) {
        return false; // (its texture isn't on the GPU any more: resolved again)
    }
    c = g_ip.ctxs[i];
    s = k;
    s.texels = nullptr;
    return true;
}

void interp_keep_state(const Ctx& c, const gpu::State& s)
{
    if (g_ip.recording && !g_ip.replaying && g_ip.ctxs.size() < g_ip.cur.key.size()) {
        g_ip.ctxs.resize(g_ip.cur.key.size() - 1);
        g_ip.states.resize(g_ip.cur.key.size() - 1);
        g_ip.ctxs.push_back(c);
        g_ip.states.push_back(s);
    }
}

bool interp_on()
{
    static const bool on = [] {
        const char* e = std::getenv("IMOQ_INTERP");
        return e && *e && *e != '0';
    }();
    return on;
}

uint64_t strip_key(int type, const DirectVertex* v, size_t n)
{
    auto q = [](float a, float b) { return static_cast<int64_t>(std::lround(b != 0.0f ? a / b * 4096.0f : a * 4096.0f)); };
    uint64_t h = 0xcbf29ce484222325ull;
    auto mix = [&](uint64_t x) { h = (h ^ x) * 0x100000001b3ull; };
    mix(static_cast<uint64_t>(type));
    mix(n);
    uint64_t attr = bits(g_regs[R_PRMODECONT], 0, 1) ? g_regs[R_PRIM] : g_regs[R_PRMODE];
    mix(g_regs[R_TEX0_1 + static_cast<int>(bits(attr, 9, 1))] & 0x3fffffffffull); // (the strip's context's)
    for (size_t i : { size_t(0), n / 2, n - 1 }) {
        mix(static_cast<uint64_t>(q(v[i].s, v[i].q)));
        mix(static_cast<uint64_t>(q(v[i].t, v[i].q)));
    }
    return h;
}

const DirectVertex* interp_strip(const DirectVertex* v, size_t n, int type)
{
    if (g_ip.alt_drawing) {
        return v; // (a record's strips drawn at the matrix between: placed already)
    }
    if (g_ip.replaying) {
        size_t i = g_ip.next++;
        int32_t m = i < g_ip.match.size() ? g_ip.match[i] : -1;
        static const bool tint = std::getenv("IMOQ_SMESH_TINT") != nullptr; // (plain strips: paired yellow, unpaired blue)
        if (interp_hidden(m < 0 ? "unpaired" : "paired")) {
            return nullptr;
        }
        if (m < 0) {
            if (tint) {
                g_ip.tmp.assign(v, v + n);
                for (DirectVertex& d : g_ip.tmp) {
                    d.r = d.g = 0;
                    d.b = 255;
                }
                return g_ip.tmp.data();
            }
            return v;
        }
        const DirectVertex* p = g_ip.prev.v.data() + g_ip.prev.off[static_cast<size_t>(m)];
        g_ip.tmp.assign(v, v + n);
        static const float shift = std::getenv("IMOQ_INTERP_SHIFT") ? 1024.0f : 0.0f; // (debugging: the replayed strips 64 pixels to the right)
        for (size_t j = 0; j < n; j++) {
            DirectVertex& d = g_ip.tmp[j];
            d.x = p[j].x + (d.x - p[j].x) * g_ip.t + shift;
            d.y = p[j].y + (d.y - p[j].y) * g_ip.t;
            d.z = p[j].z + (d.z - p[j].z) * g_ip.t;
            if (tint) {
                d.r = d.g = 255;
                d.b = 0;
            }
        }
        return g_ip.tmp.data();
    }
    if (g_ip.recording) {
        g_ip.cur.key.push_back(strip_key(type, v, n));
        {
            uint64_t attr = bits(g_regs[R_PRMODECONT], 0, 1) ? g_regs[R_PRIM] : g_regs[R_PRMODE];
            g_ip.cur.tex0.push_back(g_regs[R_TEX0_1 + static_cast<int>(bits(attr, 9, 1))]);
        }
        g_ip.cur.off.push_back(static_cast<uint32_t>(g_ip.cur.v.size()));
        g_ip.cur.n.push_back(static_cast<uint32_t>(n));
        g_ip.cur.v.insert(g_ip.cur.v.end(), v, v + n);
    }
    return v;
}

void parse_run(ParseCmd& c);
void parse_run_now(ParseCmd& c);
void hmesh_draw(const ParseCmd& c, float t);
void interp_recycle();

std::atomic<bool> g_ip_pending { false }; // a swap's frame held, its interpolated frame to come (vsync() asks)

// At a buffer swap (the frame composed, held): the interpolation made pending, until the next frame's
// first command or the next field (interp_finish). The game writes both read circuits' DISPFB at a
// swap, each a swap here: the frame composed again at the second, the one it shows.
bool interp_swap()
{
    static const bool headless = std::getenv("IMOQ_INTERP_HEADLESS") != nullptr; // (measuring: the replays without a window)
    if (!interp_on() || !(gpu::presenting() || headless)) {
        g_ip.recording = false;
        return false;
    }
    if (!g_ip_pending) {
        g_ip.fields = g_frame_vsyncs;
    }
    g_ip_pending = true;
    return true;
}

// The frame being recorded dropped (its display wasn't composed, or it's grown past any frame's
// size): no interpolated frame from it; recording starts again at the next swap.
void interp_abandon()
{
    if (!g_ip.recording) {
        return;
    }
    g_ip.recording = false;
    g_ip.have_start = false;
    g_ip.cut = g_ip.cut_checked = false;
    g_ip.cur.clear();
    g_ip.ctxs.clear();
    g_ip.states.clear();
    g_ip.alt_tags.clear();
    interp_recycle();
}

// The pending interpolated frame drawn and composed to go before the held frame, when the frame
// took two fields or more and the one before was kept; then the frame published.
int g_why_cls[5]; // (IMOQ_INTERP_WHY)
// IMOQ_INTERP_HIDE=skin,static,paired,unpaired (debugging): those left out of the frames between,
// to see what each draws (a tint can't show it where the texture is dark).
bool interp_hidden(const char* what)
{
    static const std::string hide = std::getenv("IMOQ_INTERP_HIDE") ? std::getenv("IMOQ_INTERP_HIDE") : "";
    return !hide.empty() && hide.find(what) != std::string::npos;
}
bool g_ip_no_alts; // (IMOQ_INTERP_COMPARE's second drawing: no record meshes)
bool g_ip_twice_pass; // (IMOQ_INTERP_COMPARE=twice: the second drawing, the same)


void interp_finish()
{
    if (!g_ip_pending) {
        return;
    }
    g_ip_pending = false;
    if (g_ip.recording && g_ip.have_start && g_ip.fields >= 2 && !g_ip.cmds.empty() && !g_ip.prev.key.empty()) {
        // Partners: among the frame before's strips with its key and vertex count, the nearest
        // (by the centre of its vertices), and only one that moved as a whole and not too far: a
        // field repeats its meshes (the same texture, the same coordinates) in an order that
        // changes as the camera moves, and a strip paired with another copy flew across the screen.
        auto centre = [](const DirectVertex* v, uint32_t n, float& cx, float& cy) {
            double sx = 0, sy = 0;
            for (uint32_t j = 0; j < n; j++) {
                sx += v[j].x;
                sy += v[j].y;
            }
            cx = static_cast<float>(sx / n);
            cy = static_cast<float>(sy / n);
        };
        struct Cand {
            int32_t i;
            float cx, cy;
            bool used;
        };
        std::unordered_map<uint64_t, std::vector<Cand>> avail;
        for (size_t i = 0; i < g_ip.prev.key.size(); i++) {
            Cand c { static_cast<int32_t>(i), 0, 0, false };
            centre(g_ip.prev.v.data() + g_ip.prev.off[i], g_ip.prev.n[i], c.cx, c.cy);
            avail[g_ip.prev.key[i] ^ (static_cast<uint64_t>(g_ip.prev.n[i]) << 48)].push_back(c);
        }
        static const float max_move = 48.0f * 16.0f; // (1/16 pixel: 48 pixels in a frame at most)
        static const float max_bend = 6.0f * 16.0f;  // (a vertex's move apart from the strip's)
        // A key found once in each frame pairs for certain (a character's parts: limbs bend as they
        // animate): any bend, up to 128 pixels; repeated keys keep the limits.
        std::unordered_map<uint64_t, uint32_t> cur_count;
        for (size_t i = 0; i < g_ip.cur.key.size(); i++) {
            cur_count[g_ip.cur.key[i] ^ (static_cast<uint64_t>(g_ip.cur.n[i]) << 48)]++;
        }
        static const float unique_move = 128.0f * 16.0f;
        g_ip.match.assign(g_ip.cur.key.size(), -1);
        static const bool why = std::getenv("IMOQ_INTERP_WHY") != nullptr; // (debugging: why strips go unpaired)
        int why_new = 0, why_far = 0, why_bend = 0;
        for (size_t i = 0; i < g_ip.cur.key.size(); i++) {
            uint64_t k = g_ip.cur.key[i] ^ (static_cast<uint64_t>(g_ip.cur.n[i]) << 48);
            auto it = avail.find(k);
            if (it == avail.end()) {
                if (why) {
                    // Classified against the frame before's nearest strip of its size.
                    int* cls = g_why_cls;
                    float cx2, cy2;
                    centre(g_ip.cur.v.data() + g_ip.cur.off[i], g_ip.cur.n[i], cx2, cy2);
                    size_t nj = SIZE_MAX;
                    float nd2 = 1e30f;
                    for (size_t j = 0; j < g_ip.prev.key.size(); j++) {
                        if (g_ip.prev.n[j] == g_ip.cur.n[i]) {
                            float px, py;
                            centre(g_ip.prev.v.data() + g_ip.prev.off[j], g_ip.prev.n[j], px, py);
                            float d = (px - cx2) * (px - cx2) + (py - cy2) * (py - cy2);
                            if (d < nd2) {
                                nd2 = d;
                                nj = j;
                            }
                        }
                    }
                    if (nj == SIZE_MAX || nj >= g_ip.prev.tex0.size()) {
                        cls[0]++;
                    }
                    else {
                        const DirectVertex* a2 = g_ip.cur.v.data() + g_ip.cur.off[i];
                        const DirectVertex* b2 = g_ip.prev.v.data() + g_ip.prev.off[nj];
                        bool tdiff = (g_ip.cur.tex0[i] & 0x3fffffffffull) != (g_ip.prev.tex0[nj] & 0x3fffffffffull);
                        bool sdiff = false;
                        for (uint32_t q2 : { 0u, g_ip.cur.n[i] / 2, g_ip.cur.n[i] - 1 }) {
                            auto qq = [](float x, float y) { return std::lround(y != 0.0f ? x / y * 4096.0f : x * 4096.0f); };
                            sdiff |= qq(a2[q2].s, a2[q2].q) != qq(b2[q2].s, b2[q2].q) || qq(a2[q2].t, a2[q2].q) != qq(b2[q2].t, b2[q2].q);
                        }
                        cls[tdiff && sdiff ? 3 : tdiff ? 1 : sdiff ? 2 : 4]++;
                        static int shown_s;
                        if (sdiff && !tdiff && shown_s < 8) {
                            shown_s++;
                            for (uint32_t q2 : { 0u, g_ip.cur.n[i] / 2, g_ip.cur.n[i] - 1 }) {
                                ps2_log("[interp]   st differs: n %u v%u now %.6f,%.6f q %.6f  before %.6f,%.6f q %.6f (%.0f px)", g_ip.cur.n[i], q2, a2[q2].s, a2[q2].t, a2[q2].q,
                                    b2[q2].s, b2[q2].t, b2[q2].q, std::sqrt(nd2) / 16);
                            }
                        }
                    }
                }
                if (why && g_ip.frames % 60 == 0 && why_new < 6) {
                    float cx, cy;
                    centre(g_ip.cur.v.data() + g_ip.cur.off[i], g_ip.cur.n[i], cx, cy);
                    // The frame before's strip of the same size nearest it: what of the key differs.
                    size_t near = SIZE_MAX;
                    float nd = 1e30f;
                    for (size_t j = 0; j < g_ip.prev.key.size(); j++) {
                        if (g_ip.prev.n[j] != g_ip.cur.n[i]) {
                            continue;
                        }
                        float px, py;
                        centre(g_ip.prev.v.data() + g_ip.prev.off[j], g_ip.prev.n[j], px, py);
                        float d = (px - cx) * (px - cx) + (py - cy) * (py - cy);
                        if (d < nd) {
                            nd = d;
                            near = j;
                        }
                    }
                    const DirectVertex* a = g_ip.cur.v.data() + g_ip.cur.off[i];
                    ps2_log("[interp] unpaired, key not in the frame before: n %u at %.0f,%.0f TEX0 %016llx st0 %.4f,%.4f q %.4f", g_ip.cur.n[i], cx / 16, cy / 16,
                        static_cast<unsigned long long>(g_ip.cur.tex0[i]), a[0].s, a[0].t, a[0].q);
                    if (near != SIZE_MAX && near < g_ip.prev.tex0.size()) {
                        const DirectVertex* b = g_ip.prev.v.data() + g_ip.prev.off[near];
                        ps2_log("[interp]   nearest before (%.0f px away): TEX0 %016llx st0 %.4f,%.4f q %.4f", std::sqrt(nd) / 16, static_cast<unsigned long long>(g_ip.prev.tex0[near]), b[0].s, b[0].t, b[0].q);
                    }
                }
                why_new++;
                continue;
            }
            const DirectVertex* a = g_ip.cur.v.data() + g_ip.cur.off[i];
            uint32_t n = g_ip.cur.n[i];
            float cx, cy;
            centre(a, n, cx, cy);
            bool unique = it->second.size() == 1 && cur_count[k] == 1;
            Cand* best = nullptr;
            float best_d = unique ? unique_move * unique_move : max_move * max_move;
            for (Cand& c : it->second) {
                float dx = c.cx - cx, dy = c.cy - cy, d = dx * dx + dy * dy;
                if (!c.used && d <= best_d) {
                    best = &c;
                    best_d = d;
                }
            }
            if (!best) {
                why_far++;
                continue;
            }
            const DirectVertex* b = g_ip.prev.v.data() + g_ip.prev.off[static_cast<size_t>(best->i)];
            float mx = cx - best->cx, my = cy - best->cy;
            bool whole = true;
            for (uint32_t j = 0; j < n && whole && !unique; j++) {
                whole = std::fabs((a[j].x - b[j].x) - mx) <= max_bend && std::fabs((a[j].y - b[j].y) - my) <= max_bend;
            }
            if (whole) {
                best->used = true;
                g_ip.match[i] = best->i;
                g_ip.matched++;
            }
            else {
                why_bend++;
            }
        }
        if (why && g_ip.frames % 60 == 30) {
            ps2_log("[interp] new-key strips so far: %d none of their size, %d TEX0 differs, %d ST differs, %d both, %d other", g_why_cls[0], g_why_cls[1], g_why_cls[2], g_why_cls[3], g_why_cls[4]);
        }
        if (why && g_ip.frames % 60 == 0) {
            ps2_log("[interp] unpaired this frame: %d new keys, %d too far, %d bent (of %zu strips)", why_new, why_far, why_bend, g_ip.cur.key.size());
        }
        g_ip.strips += g_ip.cur.key.size();
        // Nothing matched moved: the image between is this frame's (strips not matched, and the 2D,
        // are drawn as they are either way), so it isn't drawn.
        bool moved = false;
        for (size_t i = 0; i < g_ip.match.size() && !moved; i++) {
            if (g_ip.match[i] < 0) {
                continue;
            }
            const DirectVertex* a = g_ip.cur.v.data() + g_ip.cur.off[i];
            const DirectVertex* b = g_ip.prev.v.data() + g_ip.prev.off[static_cast<size_t>(g_ip.match[i])];
            for (uint32_t j = 0; j < g_ip.cur.n[i] && !moved; j++) {
                moved = a[j].x != b[j].x || a[j].y != b[j].y || a[j].z != b[j].z;
            }
        }
        if (moved && g_ip.cut) {
            moved = false; // (the camera jumped: anything between would pass through what it jumped round)
            g_ip.cuts++;
        }
        else if (!moved) {
            g_ip.still++;
        }
        else if (gpu::display_behind()) {
            moved = false; // (the frame before still waits to be shown: one between would come late)
            g_ip.late++;
        }
        FrameRegs end;
        end.save();
        g_ip.start.load();
        if (moved) {
            // How many frames between: as many as the display shows in the frame's time (60 Hz:
            // one; 180 Hz: five), no more than the replays' cost leaves room for (they take at
            // most about half the GS thread's frame). Each is due a slot apart, the frame last.
            double frame_ns = g_ip.fields * 1e9 * 1001.0 / 60000.0;
            int k = std::clamp(static_cast<int>(std::ceil(gpu::display_rate() * frame_ns / 1e9 - 0.25)) - 1, 1, 7);
            if (g_ip.replay_ms > 0.05) {
                k = std::min(k, std::max(1, static_cast<int>(0.45 * frame_ns / 1e6 / g_ip.replay_ms)));
            }
            int64_t now = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
            g_ip.slot_ns = static_cast<int64_t>(frame_ns / (k + 1));
            g_ip.base_ns = now;
            g_ip.between = k;
            // IMOQ_INTERP_COMPARE (debugging, with IMOQ_INTERP_DUMP): each frame between drawn a
            // second time with the records' meshes left out (their strips blended in screen space
            // instead), dumped right after it, to see what the records draw differently.
            // What the replays draw is put back after (gpu::replay_begin/end: the targets; here GS
            // memory, which a read-back of the GPU's pages during a replay can write).
            gpu::replay_begin();
            static std::vector<uint32_t> vram_saved;
            vram_saved.assign(g_vram, g_vram + kVramBytes / 4);
            static const bool compare = std::getenv("IMOQ_INTERP_COMPARE") != nullptr;
            static const bool twice = compare && std::string(std::getenv("IMOQ_INTERP_COMPARE")) == "twice"; // (the same drawing again: does it depend on what's left in the targets?)
            for (int f = 1; f <= k * (compare ? 2 : 1); f++) {
                g_ip_no_alts = compare && !twice && f > k;
                if (twice && f > k) {
                    f -= k;
                    g_ip_twice_pass = true;
                }
                if (g_ip_no_alts) {
                    f -= k; // (the same fraction again)
                }
                auto t_begin = std::chrono::steady_clock::now();
                g_ip.start.load();
                g_ip.t = static_cast<float>(f) / static_cast<float>(k + 1);
                g_ip.replaying = true;
                g_ip.next = 0;
                static const bool prof = std::getenv("IMOQ_INTERP_PROFILE") != nullptr;
                for (ParseCmd& c : g_ip.cmds) {
                    if (!g_ip_no_alts && c.type == Cmd::DIRECT && c.arg && g_ip.alt_tags.count(static_cast<uint32_t>(c.arg))) {
                        if (c.data.size() >= 4) {
                            g_ip.next++; // (its record's strips at the matrix between come instead: Cmd::ALT)
                        }
                        if (c.value != ~0ull && static_cast<int64_t>(c.value) >= 0) {
                            write_reg(R_PRIM, c.value); // (a strip's PRIM still applies)
                        }
                        continue;
                    }
                    uint64_t t0 = prof ? ps2::perf::cpu_ticks() : 0;
                    parse_run(c);
                    if (prof) {
                        g_ip.prof[static_cast<int>(c.type) & 15] += ps2::perf::cpu_ticks() - t0;
                        g_ip.prof_n[static_cast<int>(c.type) & 15]++;
                    }
                }
                g_ip.replaying = false;
                if (prof && g_ip.frames % 60 == 59) {
                    static const char* names[] = { "path", "path end", "kick begin", "kick data", "priv", "capture", "snapshot", "direct", "upload", "finish", "between", "meshes" };
                    std::string line;
                    for (int k = 0; k < 11; k++) {
                        if (g_ip.prof_n[k]) {
                            char b[96];
                            std::snprintf(b, sizeof b, " %s %.1f ms (%llu)", names[k], g_ip.prof[k] * ps2::perf::tsc_ns() / 1e6 / 60, static_cast<unsigned long long>(g_ip.prof_n[k] / 60));
                            line += b;
                        }
                        g_ip.prof[k] = g_ip.prof_n[k] = 0;
                    }
                    size_t nh = 0, ntag = 0;
                for (const ParseCmd& c : g_ip.cmds) {
                    nh += c.type == Cmd::HMESH;
                    ntag += c.type == Cmd::DIRECT && c.arg != 0;
                }
                ps2_log("[interp] replay per frame:%s; strips' state %.1f ms; a whole replay %.1f ms, %d between; recorded %zu meshes, %zu tagged strips, %zu tags", line.c_str(),
                    g_replay_state_ticks * ps2::perf::tsc_ns() / 1e6 / 60, g_ip.replay_ms, g_ip.between, nh, ntag, g_ip.alt_tags.size());
                    g_replay_state_ticks = 0;
                }

                gpu::set_show_time(now + g_ip.slot_ns * (f - 1));
                queue_gpu_display(false, true); // (goes first; the frame, held, after them)
                double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_begin).count();
                g_ip.replay_ms = g_ip.replay_ms > 0 ? g_ip.replay_ms * 0.9 + ms * 0.1 : ms;
                if (g_ip_no_alts || g_ip_twice_pass) {
                    f += k;
                    g_ip_twice_pass = false;
                }
            }
            g_ip_no_alts = false;
            gpu::replay_end();
            // GS memory back, and its pages that differed marked written (what was decoded from
            // them during the replays isn't current).
            for (uint32_t pg = 0; pg < kPages; pg++) {
                uint32_t* now = g_vram + pg * (8192 / 4);
                const uint32_t* was = vram_saved.data() + pg * (8192 / 4);
                if (std::memcmp(now, was, 8192) != 0) {
                    std::memcpy(now, was, 8192);
                    g_page_gen[pg]++;
                }
            }
        }
        end.load();
        if (++g_ip.frames % 60 == 0) {
            ps2_log("[interp] %llu frames; strips matched %.1f%%; of the last 60, %llu still, %llu late and %llu camera cuts (not drawn)", static_cast<unsigned long long>(g_ip.frames),
                100.0 * static_cast<double>(g_ip.matched) / static_cast<double>(std::max<uint64_t>(1, g_ip.strips)), static_cast<unsigned long long>(g_ip.still),
                static_cast<unsigned long long>(g_ip.late), static_cast<unsigned long long>(g_ip.cuts));
            g_ip.matched = g_ip.strips = g_ip.still = g_ip.late = g_ip.cuts = 0;
        }
    }
    std::swap(g_ip.prev, g_ip.cur);
    g_ip.cur.clear();
    g_ip.ctxs.clear();
    g_ip.states.clear();
    g_ip.alt_tags.clear();
    g_ip.cut = g_ip.cut_checked = false;
    interp_recycle();
    gpu::set_show_time(g_ip.between ? g_ip.base_ns + g_ip.slot_ns * g_ip.between : 0);
    gpu::publish_display();
    gpu::set_show_time(0);
    g_ip.between = 0;
    g_ip.start.save();
    g_ip.have_start = true;
    g_ip.recording = true;
}

// A static mesh at fraction t between the frame before and this one (Cmd::HMESH): the matrices
// blended, each vertex transformed, the strip's triangles clipped at the near plane (in clip
// space, so ST, Q and colour stay perspective-correct), divided, and drawn as triangles.
// A frame's first static mesh with its camera (Cmd::HMESH, recorded): whether the camera jumped
// from the frame before (the game's camera snapping round a wall, a cut): turned more than 45
// degrees, or moved more than 100 and four times what it moves a frame on average. Any frame
// between would show a camera passing through what it jumped round (a pillar filling the view),
// so none is drawn for it.
void camera_cut(const ParseCmd& c)
{
    const size_t hq = sizeof(HMeshHead) / 16;
    if (c.data.size() < hq * 2) {
        return;
    }
    HMeshHead h;
    std::memcpy(&h, c.data.data(), sizeof h);
    if (h.skinned || !h.camera) {
        return;
    }
    g_ip.cut_checked = true;
    double c0[3] = {}, c1[3] = {}, cosang = 0;
    for (int k = 0; k < 3; k++) {
        for (int j = 0; j < 3; j++) {
            c0[k] -= h.wv[0][k][j] * h.wv[0][3][j];
            c1[k] -= h.wv[1][k][j] * h.wv[1][3][j];
        }
    }
    // (the angle between the view directions: the third rows, R[2][*] = wv[*][2])
    for (int j = 0; j < 3; j++) {
        cosang += static_cast<double>(h.wv[0][j][2]) * h.wv[1][j][2];
    }
    double move = std::sqrt((c1[0] - c0[0]) * (c1[0] - c0[0]) + (c1[1] - c0[1]) * (c1[1] - c0[1]) + (c1[2] - c0[2]) * (c1[2] - c0[2]));
    bool turned = cosang < 0.7071;
    bool jumped = move > 100.0 && move > 4.0 * std::max(g_ip.cam_move, 1.0);
    g_ip.cut = turned || jumped;
    if (!g_ip.cut) {
        g_ip.cam_move = g_ip.cam_move * 0.9 + move * 0.1;
    }
}

// A static mesh's matrix at fraction t between two frames, from what it's made of (HMeshHead:
// localScreen = viewScreen x worldView x localWorld, matrices of column vectors: m[i] the i-th
// column). Blending each mesh's whole matrix moves its points along straight lines in clip space,
// which for a camera that turns is right only far from it: near meshes swung across the view, or
// (left unblended) opened gaps against their blended neighbours. The camera is moved instead: its
// rotation by quaternion, its place in the world along a line; the projection and the placement
// blended. False when the camera matrices aren't rotations (left to the blend).
bool camera_between(const HMeshHead& h, float t, float (&out)[4][4])
{
    auto mul = [](const float (&a)[4][4], const float (&b)[4][4], float (&o)[4][4]) { // o = a x b
        float r[4][4];
        for (int i = 0; i < 4; i++) {
            for (int k = 0; k < 4; k++) {
                r[i][k] = a[0][k] * b[i][0] + a[1][k] * b[i][1] + a[2][k] * b[i][2] + a[3][k] * b[i][3];
            }
        }
        std::memcpy(o, r, sizeof r);
    };
    struct Q {
        double w, x, y, z;
    };
    // R[row][col] = wv[col][row] (column vectors); a rotation's quaternion, its camera position
    // C = -R^T T (T = wv[3]).
    auto quat_of = [](const float (&m)[4][4], Q& q) {
        double r00 = m[0][0], r11 = m[1][1], r22 = m[2][2];
        double r01 = m[1][0], r10 = m[0][1], r02 = m[2][0], r20 = m[0][2], r12 = m[2][1], r21 = m[1][2];
        double tr = r00 + r11 + r22;
        if (tr > 0) {
            double s = std::sqrt(tr + 1.0) * 2;
            q = { 0.25 * s, (r21 - r12) / s, (r02 - r20) / s, (r10 - r01) / s };
        }
        else if (r00 > r11 && r00 > r22) {
            double s = std::sqrt(1.0 + r00 - r11 - r22) * 2;
            q = { (r21 - r12) / s, 0.25 * s, (r01 + r10) / s, (r02 + r20) / s };
        }
        else if (r11 > r22) {
            double s = std::sqrt(1.0 + r11 - r00 - r22) * 2;
            q = { (r02 - r20) / s, (r01 + r10) / s, 0.25 * s, (r12 + r21) / s };
        }
        else {
            double s = std::sqrt(1.0 + r22 - r00 - r11) * 2;
            q = { (r10 - r01) / s, (r02 + r20) / s, (r12 + r21) / s, 0.25 * s };
        }
        double n = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
        if (!(n > 1e-9)) {
            return false;
        }
        q = { q.w / n, q.x / n, q.y / n, q.z / n };
        return true;
    };
    auto rotation = [](const float (&m)[4][4]) { // orthonormal, no mirror, within a little
        double det = m[0][0] * (m[1][1] * m[2][2] - m[2][1] * m[1][2]) - m[1][0] * (m[0][1] * m[2][2] - m[2][1] * m[0][2]) + m[2][0] * (m[0][1] * m[1][2] - m[1][1] * m[0][2]);
        return std::fabs(det - 1.0) < 0.02 && std::fabs(m[0][3]) < 1e-4 && std::fabs(m[1][3]) < 1e-4 && std::fabs(m[2][3]) < 1e-4;
    };
    if (!rotation(h.wv[0]) || !rotation(h.wv[1])) {
        return false;
    }
    Q q0, q1;
    if (!quat_of(h.wv[0], q0) || !quat_of(h.wv[1], q1)) {
        return false;
    }
    double dot = q0.w * q1.w + q0.x * q1.x + q0.y * q1.y + q0.z * q1.z;
    if (dot < 0) {
        q1 = { -q1.w, -q1.x, -q1.y, -q1.z };
        dot = -dot;
    }
    double a = 1.0 - t, b = t;
    if (dot < 0.9995) {
        double th = std::acos(std::min(dot, 1.0)), sn = std::sin(th);
        a = std::sin((1.0 - t) * th) / sn;
        b = std::sin(t * th) / sn;
    }
    Q q = { a * q0.w + b * q1.w, a * q0.x + b * q1.x, a * q0.y + b * q1.y, a * q0.z + b * q1.z };
    double qn = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    q = { q.w / qn, q.x / qn, q.y / qn, q.z / qn };
    // The rotation (math rows): R = from q; stored back as columns.
    double R[3][3] = {
        { 1 - 2 * (q.y * q.y + q.z * q.z), 2 * (q.x * q.y - q.z * q.w), 2 * (q.x * q.z + q.y * q.w) },
        { 2 * (q.x * q.y + q.z * q.w), 1 - 2 * (q.x * q.x + q.z * q.z), 2 * (q.y * q.z - q.x * q.w) },
        { 2 * (q.x * q.z - q.y * q.w), 2 * (q.y * q.z + q.x * q.w), 1 - 2 * (q.x * q.x + q.y * q.y) },
    };
    double C[3];
    for (int k = 0; k < 3; k++) {
        double c0 = 0, c1 = 0;
        for (int j = 0; j < 3; j++) {
            c0 -= h.wv[0][k][j] * h.wv[0][3][j]; // (R^T)[k][j] = R[j][k] = wv[k][j]
            c1 -= h.wv[1][k][j] * h.wv[1][3][j];
        }
        C[k] = c0 + (c1 - c0) * t;
    }
    float wv[4][4] = {};
    for (int col = 0; col < 3; col++) {
        for (int row = 0; row < 3; row++) {
            wv[col][row] = static_cast<float>(R[row][col]);
        }
    }
    for (int row = 0; row < 3; row++) {
        wv[3][row] = static_cast<float>(-(R[row][0] * C[0] + R[row][1] * C[1] + R[row][2] * C[2]));
    }
    wv[3][3] = 1.0f;
    float vs[4][4], lw[4][4], tmp[4][4];
    for (int i = 0; i < 4; i++) {
        for (int k = 0; k < 4; k++) {
            vs[i][k] = h.vs[0][i][k] + (h.vs[1][i][k] - h.vs[0][i][k]) * t;
            lw[i][k] = h.lw[0][i][k] + (h.lw[1][i][k] - h.lw[0][i][k]) * t;
        }
    }
    mul(vs, wv, tmp);
    mul(tmp, lw, out);
    return true;
}

void hmesh_draw(const ParseCmd& c, float t)
{
    const size_t hq = sizeof(HMeshHead) / 16;
    if (c.data.size() < hq * 2) {
        return;
    }
    HMeshHead h;
    std::memcpy(&h, c.data.data(), sizeof h);
    const HMeshVertex* v = reinterpret_cast<const HMeshVertex*>(c.data.data() + hq * 2);
    const SMeshVertex* sv = reinterpret_cast<const SMeshVertex*>(c.data.data() + hq * 2);
    const size_t vq = h.skinned ? 4 : 2; // (quadwords a vertex)
    if (c.data.size() < (hq + h.n * vq) * 2) {
        return;
    }
    const bool continues = h.prim < 0; // (no PRIM in its packet: the strip goes on from the block before)
    if (h.prim < 0) {
        h.prim = static_cast<int64_t>(g_regs[R_PRIM] & 0x7ff); // (the model's material set it)
    }
    auto strip_break = [&](uint64_t i) { return h.skinned ? sv[i].adc : v[i].adc; };
    float M[4][4];
    static const bool check = std::getenv("IMOQ_CAMERA_CHECK") != nullptr; // IMOQ_CAMERA_CHECK=1: the camera's matrices rebuilt at both ends against the frames' own, logged
    if (check && h.camera) {
        static int logged;
        float e0[4][4], e1[4][4];
        if (logged < 12 && camera_between(h, 0.0f, e0) && camera_between(h, 1.0f, e1)) {
            double worst = 0, scale = 1e-6;
            for (int i = 0; i < 4; i++) {
                for (int k = 0; k < 4; k++) {
                    worst = std::max({ worst, (double)std::fabs(e0[i][k] - h.prev[i][k]), (double)std::fabs(e1[i][k] - h.cur[i][k]) });
                    scale = std::max(scale, (double)std::fabs(h.cur[i][k]));
                }
            }
            logged++;
            ps2_log("[interp] camera check: largest difference %.6g of entries up to %.6g", worst, scale);
        }
    }
    if (h.camera && camera_between(h, t, M)) {
        // (the camera moved between the two frames, the mesh's placement blended)
    }
    else {
        for (int r = 0; r < 4; r++) {
            for (int k = 0; k < 4; k++) {
                M[r][k] = h.prev[r][k] + (h.cur[r][k] - h.prev[r][k]) * t;
            }
        }
    }
    struct CV {
        float X, Y, Z, W, s, t, qb, r, g, b, a;
    };
    thread_local std::vector<CV> cv;
    cv.resize(h.n);
    for (uint64_t i = 0; i < h.n; i++) {
        if (h.skinned) {
            SMeshVertex p = sv[i];
            static const bool still = std::getenv("IMOQ_SMESH_STILL") != nullptr; // (experiment: the frame's own pose, no motion)
            if (still) {
                std::memcpy(p.prev, p.cur, sizeof p.prev);
            }
            float pos[4];
            for (int k = 0; k < 4; k++) {
                pos[k] = p.prev[k] + (p.cur[k] - p.prev[k]) * t;
            }
            cv[i] = { pos[0], pos[1], pos[2], pos[3], p.s, p.t, p.qb, static_cast<float>(p.r), static_cast<float>(p.g), static_cast<float>(p.b), static_cast<float>(p.a) };
            continue;
        }
        const HMeshVertex& p = v[i];
        float pos[4];
        for (int k = 0; k < 4; k++) {
            pos[k] = M[0][k] * p.x + M[1][k] * p.y + M[2][k] * p.z + M[3][k];
        }
        cv[i] = { pos[0], pos[1], pos[2], pos[3], p.s, p.t, p.qb, static_cast<float>(p.r), static_cast<float>(p.g), static_cast<float>(p.b), static_cast<float>(p.a) };
    }
    const float near_w = 1e-3f;
    auto lerp_cv = [](const CV& a, const CV& b, float f) {
        CV o;
        const float* pa = &a.X;
        const float* pb = &b.X;
        float* po = &o.X;
        for (int k = 0; k < 11; k++) {
            po[k] = pa[k] + (pb[k] - pa[k]) * f;
        }
        return o;
    };
    thread_local std::vector<DirectVertex> out;
    out.clear();
    auto emit = [&](const CV& a) {
        DirectVertex d {};
        float q = 1.0f / a.W;
        d.x = a.X * q * 16.0f;
        d.y = a.Y * q * 16.0f;
        d.z = a.Z * q * 16.0f;
        d.s = a.s * q;
        d.t = a.t * q;
        d.q = a.qb * q;
        d.r = static_cast<uint8_t>(std::clamp(a.r, 0.0f, 255.0f));
        d.g = static_cast<uint8_t>(std::clamp(a.g, 0.0f, 255.0f));
        d.b = static_cast<uint8_t>(std::clamp(a.b, 0.0f, 255.0f));
        d.a = static_cast<uint8_t>(std::clamp(a.a, 0.0f, 255.0f));
        if (h.skinned) {
            d.given = 6; // (FOG as it stands)
            static const bool tint = std::getenv("IMOQ_SMESH_TINT") != nullptr; // (debugging: what the skinned records draw, red)
            if (tint) {
                d.r = 255;
                d.g = d.b = 0;
            }
        }
        else {
            float fog = std::clamp(h.fog[2] + a.W * h.fog[3], h.fog[0], h.fog[1]);
            d.f = static_cast<uint8_t>(std::clamp(fog, 0.0f, 255.0f));
            d.given = 7;
            static const bool tint = std::getenv("IMOQ_SMESH_TINT") != nullptr; // (and the static records', green)
            if (tint) {
                d.g = 255;
                d.r = d.b = 0;
            }
        }
        out.push_back(d);
    };
    auto tri = [&](const CV& a, const CV& b, const CV& d) {
        const CV* in[3] = { &a, &b, &d };
        int inside = (a.W > near_w) + (b.W > near_w) + (d.W > near_w);
        if (inside == 3) {
            emit(a);
            emit(b);
            emit(d);
            return;
        }
        if (inside == 0) {
            return;
        }
        // Sutherland-Hodgman against W = near_w: a triangle or a quad (two triangles).
        CV poly[4];
        int np = 0;
        for (int k = 0; k < 3; k++) {
            const CV& p0 = *in[k];
            const CV& p1 = *in[(k + 1) % 3];
            bool i0 = p0.W > near_w, i1 = p1.W > near_w;
            if (i0) {
                poly[np++] = p0;
            }
            if (i0 != i1) {
                poly[np++] = lerp_cv(p0, p1, (near_w - p0.W) / (p1.W - p0.W));
            }
        }
        for (int k = 1; k + 1 < np; k++) {
            emit(poly[0]);
            emit(poly[k]);
            emit(poly[k + 1]);
        }
    };
    // IMOQ_SMESH_AT=x,y (debugging): each skinned block drawn over that pixel (of the frame, at 1x)
    // in a frame between, logged with what's in it, the first time each tag is seen there.
    static const char* at_env = std::getenv("IMOQ_SMESH_AT");
    if (at_env && h.skinned) {
        static int ax = -1, ay = -1;
        if (ax < 0) {
            std::sscanf(at_env, "%d,%d", &ax, &ay);
        }
        uint64_t off = g_regs[R_XYOFFSET_1];
        float ox = static_cast<float>(bits(off, 0, 16)) / 16.0f, oy = static_cast<float>(bits(off, 32, 16)) / 16.0f;
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        int adc = 0;
        for (uint64_t i = 0; i < h.n; i++) {
            if (cv[i].W > 1e-6f) {
                float x = cv[i].X / cv[i].W - ox, y = cv[i].Y / cv[i].W - oy;
                x0 = std::min(x0, x);
                x1 = std::max(x1, x);
                y0 = std::min(y0, y);
                y1 = std::max(y1, y);
            }
            adc += strip_break(i) ? 1 : 0;
        }
        static std::set<uint32_t> told;
        if (ax >= x0 && ax <= x1 && ay >= y0 && ay <= y1 && told.insert(static_cast<uint32_t>(c.arg)).second && told.size() < 40) {
            ps2_log("[interp] skinned block over %d,%d: tag %x, %llu vertices (%d no-draw), box %.0f,%.0f-%.0f,%.0f, prim %llx, t %.2f", ax, ay, static_cast<unsigned>(c.arg),
                static_cast<unsigned long long>(h.n), adc, x0, y0, x1, y1, static_cast<unsigned long long>(h.prim), t);
        }
    }
    // A skinned block is a strip that goes on from the block before (its packet sets no PRIM, and
    // the GS keeps its last two vertices): its first triangles join onto that block's last
    // vertices. Drawn as triangles of its own, those were missing (holes, the body behind showing
    // through), so it's drawn as the strip it is, the GS's queue carrying on, whichever way the
    // block before was drawn. (With a vertex behind the eye a strip can't be clipped: then as
    // triangles, clipped, those joins left out.)
    if (h.skinned && continues) {
        bool in_front = true;
        for (uint64_t i = 0; i < h.n && in_front; i++) {
            in_front = cv[i].W > near_w;
        }
        if (in_front) {
            if (interp_hidden("skin")) {
                return;
            }
            for (uint64_t i = 0; i < h.n; i++) {
                emit(cv[i]);
                out.back().adc = strip_break(i);
            }
            g_ip.alt_drawing = true;
            draw_strip_now(-1, out.data(), out.size()); // (PRIM as it stands: no reset)
            g_ip.alt_drawing = false;
            return;
        }
    }
    int type = h.skinned ? TRISTRIP : static_cast<int>(h.prim & 7); // (a skinned block is a strip, whatever PRIM holds now)
    if (type == TRISTRIP) {
        for (uint64_t i = 2; i < h.n; i++) {
            if (!strip_break(i)) {
                tri(cv[i - 2], cv[i - 1], cv[i]);
            }
        }
    }
    else {
        for (uint64_t i = 2; i < h.n; i += 3) {
            tri(cv[i - 2], cv[i - 1], cv[i]);
        }
    }
    if (out.empty() || interp_hidden(h.skinned ? "skin" : "static")) {
        return;
    }
    g_ip.alt_drawing = true;
    draw_strip_now((h.prim & ~7ll) | TRIANGLE, out.data(), out.size());
    g_regs[R_PRIM] = static_cast<uint64_t>(h.prim); // (as the frame's own strip left it, not triangles)
    g_ip.alt_drawing = false;
}

void parse_run(ParseCmd& c)
{
    if (g_ip_pending && c.type != Cmd::PRIV) {
        std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
        interp_finish(); // (the next frame starts)
    }
    if (g_ip.recording && !g_ip.replaying) {
        switch (c.type) {
        case Cmd::PATH:
        case Cmd::PATH_END:
        case Cmd::KICK_BEGIN:
        case Cmd::KICK_DATA:
        case Cmd::DIRECT:
        case Cmd::VUPLOAD:
        case Cmd::ALT:
        case Cmd::HMESH:
            if (c.type == Cmd::ALT || c.type == Cmd::HMESH) {
                g_ip.alt_tags.insert(static_cast<uint32_t>(c.arg));
            }
            if (c.type == Cmd::HMESH && !g_ip.cut_checked) {
                camera_cut(c);
            }
            parse_run_now(c);
            g_ip.cmds.push_back(std::move(c)); // (kept: the worker recycles nothing of it)
            if (g_ip.cmds.size() > (1u << 20)) {
                interp_abandon(); // (no frame has a million commands: its swap never came)
            }
            return;
        default:
            break;
        }
    }
    parse_run_now(c);
}

// A kept frame's commands done with: their buffers back to the parse queue's pool.
void interp_recycle()
{
    std::lock_guard<std::mutex> lk(g_parse_m);
    for (ParseCmd& c : g_ip.cmds) {
        if (c.data.capacity() && c.data.capacity() <= kParseRecycleWords && g_parse_free.size() < kParseRecycleMax) {
            c.data.clear();
            g_parse_free.push_back(std::move(c.data));
        }
    }
    g_ip.cmds.clear();
}

void parse_run_now(ParseCmd& c)
{
    switch (c.type) {
    case Cmd::PATH:
        gif_path_now(c.arg, c.data.data(), c.data.size() / 2);
        break;
    case Cmd::PATH_END:
        gif_path_end_now(c.arg);
        break;
    case Cmd::KICK_BEGIN: {
        std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
        g_packets++;
        capture_record(CAP_KICK, 1, nullptr, 0);
        g_paths[1] = GifPath {};
        g_kick_addr = static_cast<uint32_t>(c.value);
        break;
    }
    case Cmd::KICK_DATA: {
        ps2::HostAllocScope host_alloc;
        std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
        gif_run(g_paths[1], c.data.data(), c.data.size() / 2, true);
        break;
    }
    case Cmd::PRIV:
        write_priv_now(c.arg, c.value);
        break;
    case Cmd::DIRECT: {
        ps2::HostAllocScope host_alloc;
        std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
        draw_strip_now(static_cast<int64_t>(c.value), reinterpret_cast<const DirectVertex*>(c.data.data()), c.data.size() / 4);
        break;
    }
    case Cmd::VUPLOAD: {
        ps2::HostAllocScope host_alloc;
        std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
        upload_identity_now(c.value, c.data[0], c.blob);
        break;
    }
    case Cmd::GPU_SNAPSHOT: {
        ps2::HostAllocScope host_alloc;
        std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
        queue_display_snapshot();
        break;
    }
    case Cmd::INTERP_FINISH:
        break; // (parse_run finished the pending frame)
    case Cmd::HMESH: {
        if (!g_ip.replaying || g_ip_no_alts) {
            break; // (drawn by the replay only)
        }
        ps2::HostAllocScope host_alloc;
        std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
        hmesh_draw(c, g_ip.t);
        break;
    }
    case Cmd::ALT: {
        if (!g_ip.replaying || g_ip_no_alts) {
            break; // (drawn by the replay only)
        }
        ps2::HostAllocScope host_alloc;
        std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
        g_ip.alt_drawing = true;
        const uint64_t* q = c.data.data();
        const uint64_t* end = q + c.data.size();
        while (q + 2 <= end) {
            int64_t prim = static_cast<int64_t>(q[0]);
            size_t n = static_cast<size_t>(q[1]);
            q += 2;
            if (q + n * 4 > end) {
                break;
            }
            draw_strip_now(prim, reinterpret_cast<const DirectVertex*>(q), n);
            q += n * 4;
        }
        g_ip.alt_drawing = false;
        break;
    }
    case Cmd::CAPTURE_VSYNC: {
        ps2::HostAllocScope host_alloc;
        std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
        if (pgs::active()) {
            // Nothing draws or reads the display here to submit queued operations (CLUT
            // loads, transfers); keep them from piling up.
            submit_batch();
        }
        uint64_t v0 = ps2::perf::cpu_ticks();
        pgs::vsync();
        ps2::perf::add(ps2::perf::counters().pgs_ns, static_cast<uint64_t>((ps2::perf::cpu_ticks() - v0) * ps2::perf::tsc_ns()));
        capture_vsync();
        break;
    }
    }
}

void parse_worker()
{
    ps2::host_tune_pacing_thread();
    ps2::HostAllocScope host_alloc;
    std::unique_lock<std::mutex> lk(g_parse_m);
    for (;;) {
        while (g_parse_queue.empty()) {
            g_parse_sleeping = true;
            g_parse_cv.wait(lk);
            g_parse_sleeping = false;
        }
        ParseCmd c = std::move(g_parse_queue.front());
        g_parse_queue.pop_front();
        g_parse_busy = true;
        lk.unlock();
        uint64_t busy0 = ps2::perf::cpu_ticks();
        size_t qw = c.data.size() / 2; // (before: an interpolated frame's record takes the data)
        parse_run(c);
        ps2::perf::add(ps2::perf::counters().parse_busy_ns, static_cast<uint64_t>((ps2::perf::cpu_ticks() - busy0) * ps2::perf::tsc_ns()));
        lk.lock();
        g_parse_queued_qw -= qw;
        // Small buffers are recycled (most commands are XGKICK packets of a few KB); a big one
        // (an image upload) is freed, as is anything beyond a bounded pool: a recycled vector
        // keeps its largest capacity, so an unbounded pool would grow with every scene.
        if (c.data.capacity() && c.data.capacity() <= kParseRecycleWords && g_parse_free.size() < kParseRecycleMax) {
            c.data.clear();
            g_parse_free.push_back(std::move(c.data));
        }
        else {
            std::vector<uint64_t>().swap(c.data);
        }
        g_parse_busy = false;
        if (g_parse_space_waiters) {
            g_parse_space_cv.notify_all();
        }
        if (g_parse_queue.empty() && g_parse_idle_waiters) {
            g_parse_idle_cv.notify_all();
        }
    }
}

std::vector<uint64_t> parse_buffer(std::unique_lock<std::mutex>&)
{
    if (g_parse_free.empty()) {
        return {};
    }
    std::vector<uint64_t> v = std::move(g_parse_free.back());
    g_parse_free.pop_back();
    return v;
}

// The DMA thread stages its commands and publishes them in batches (at the end of each DMA
// chain, or when a batch grows large): taking the queue lock and waking the parse thread
// for each XGKICK cost the DMA thread a sixth of its time.
struct ParseStage {
    bool on = false;
    std::vector<ParseCmd> cmds;
    std::vector<std::vector<uint64_t>> free; // buffers for staged data
    size_t qw = 0;
};
thread_local ParseStage t_stage;
constexpr size_t kStageMaxQw = 64 * 1024;
constexpr size_t kStageMaxCmds = 1024;

void parse_start_locked()
{
    if (!g_parse_started) {
        g_parse_started = true;
        std::thread(parse_worker).detach();
    }
}

void parse_publish(ParseStage& st)
{
    if (st.cmds.empty()) {
        return;
    }
    ps2::HostAllocScope host_alloc;
    std::unique_lock<std::mutex> lk(g_parse_m);
    parse_start_locked();
    if (!(g_parse_queued_qw == 0 || g_parse_queued_qw + st.qw <= kParseMaxQw)) {
        auto w0 = std::chrono::steady_clock::now();
        g_parse_space_waiters++;
        g_parse_space_cv.wait(lk, [&] { return g_parse_queued_qw == 0 || g_parse_queued_qw + st.qw <= kParseMaxQw; });
        g_parse_space_waiters--;
        ps2::perf::add(ps2::perf::counters().parse_full_ns,
            static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - w0).count()));
    }
    for (ParseCmd& c : st.cmds) {
        g_parse_queue.push_back(std::move(c));
    }
    g_parse_queued_qw += st.qw;
    st.cmds.clear();
    st.qw = 0;
    // Take back recycled buffers for the next batch.
    while (st.free.size() < kStageMaxCmds && !g_parse_free.empty()) {
        st.free.push_back(std::move(g_parse_free.back()));
        g_parse_free.pop_back();
    }
    if (g_parse_sleeping) {
        g_parse_cv.notify_one();
    }
}

thread_local uint32_t t_strip_tag; // (the DMA thread's: the static mesh record drawing, milestone 4)

void parse_push(Cmd type, int arg, uint64_t value, const uint64_t* data, size_t qwc, std::shared_ptr<const std::vector<uint32_t>> blob = {})
{
    ParseStage& st = t_stage;
    if (st.on) {
        ps2::HostAllocScope host_alloc;
        std::vector<uint64_t> buf;
        if (!st.free.empty()) {
            buf = std::move(st.free.back());
            st.free.pop_back();
        }
        ParseCmd c { type, arg, value, std::move(buf), {} };
        if (data && qwc) {
            c.data.assign(data, data + qwc * 2);
        }
        c.blob = std::move(blob);
        st.cmds.push_back(std::move(c));
        st.qw += qwc;
        if (st.qw >= kStageMaxQw || st.cmds.size() >= kStageMaxCmds) {
            parse_publish(st);
        }
        return;
    }
    ps2::HostAllocScope host_alloc;
    std::unique_lock<std::mutex> lk(g_parse_m);
    parse_start_locked();
    if (!(g_parse_queued_qw == 0 || g_parse_queued_qw + qwc <= kParseMaxQw)) {
        g_parse_space_waiters++;
        g_parse_space_cv.wait(lk, [&] { return g_parse_queued_qw == 0 || g_parse_queued_qw + qwc <= kParseMaxQw; });
        g_parse_space_waiters--;
    }
    ParseCmd c { type, arg, value, parse_buffer(lk), {} };
    if (data && qwc) {
        c.data.assign(data, data + qwc * 2);
    }
    c.blob = std::move(blob);
    g_parse_queued_qw += qwc;
    g_parse_queue.push_back(std::move(c));
    if (g_parse_sleeping) {
        g_parse_cv.notify_one();
    }
}

// The XGKICK in flight: the packet's quadwords as the GIF read them, and a tag scanner
// that finds its end (the VU waits on that) without parsing.
struct KickFront {
    bool active = false;
    const uint64_t* mem = nullptr;
    uint32_t mem_qwc = 0, addr = 0, sent = 0;
    uint32_t nloop = 0, nreg = 0, reg = 0, flg = 0;
    bool eop = false;
    std::vector<uint64_t> data;
} g_kfront;

void kick_flush()
{
    if (!g_kfront.data.empty()) {
        parse_push(Cmd::KICK_DATA, 1, 0, g_kfront.data.data(), g_kfront.data.size() / 2);
        g_kfront.data.clear();
    }
}

} // namespace

void parse_batching(bool on)
{
    if (!on) {
        parse_publish(t_stage);
    }
    t_stage.on = on && !sync_parse();
}

void parse_flush()
{
    parse_publish(t_stage);
}

void parse_drain()
{
    if (sync_parse()) {
        return;
    }
    parse_publish(t_stage); // this thread's staged commands come first
    std::unique_lock<std::mutex> lk(g_parse_m);
    g_parse_idle_waiters++;
    g_parse_idle_cv.wait(lk, [] { return g_parse_queue.empty() && !g_parse_busy; });
    g_parse_idle_waiters--;
}

void write_priv(int reg, uint64_t value)
{
    if (vk_only_gs()) {
        if (reg >= 0 && reg < 0x80) {
            __atomic_store_n(&g_priv[reg], value, __ATOMIC_RELAXED);
        }
        return;
    }
    // CSR and IMR are read-modify-written by the game and set by vsync(): apply them now.
    if (sync_parse() || reg == CSR || reg == IMR) {
        parse_drain();
        write_priv_now(reg, value);
        return;
    }
    parse_push(Cmd::PRIV, reg, value, nullptr, 0);
}

void gif_transfer(const void* data, size_t qwc)
{
    gif_path(3, data, qwc);
}

namespace {
thread_local GifSink* t_sink;
}

void set_gif_sink(GifSink* sink)
{
    t_sink = sink;
}

void gif_path(int path, const void* data, size_t qwc)
{
    if (render::vk_active() && !t_sink) {
        render::capture_gif_packet(data, qwc);
        return;
    }
    ps2::census::packet(path, data, qwc);
    if (t_sink && (path == 1 || path == 2)) {
        t_sink->path(path, data, qwc);
        return;
    }
    if (sync_parse()) {
        gif_path_now(path, data, qwc);
        return;
    }
    parse_push(Cmd::PATH, path, 0, static_cast<const uint64_t*>(data), qwc);
}

void gif_path_end(int path)
{
    if (render::vk_active()) {
        render::capture_gif_path_end();
        return;
    }
    ps2::census::path_end(path);
    if (sync_parse()) {
        gif_path_end_now(path);
        return;
    }
    parse_push(Cmd::PATH_END, path, 0, nullptr, 0);
}

void gif_kick_begin(const void* vu_mem, uint32_t mem_qwc, uint32_t addr)
{
    if (t_sink) {
        t_sink->kick_begin(vu_mem, mem_qwc, addr);
        return;
    }
    if (render::vk_active()) {
        g_kfront.active = true;
        g_kfront.mem = static_cast<const uint64_t*>(vu_mem);
        g_kfront.mem_qwc = mem_qwc;
        g_kfront.addr = addr;
        g_kfront.sent = 0;
        g_kfront.nloop = g_kfront.nreg = g_kfront.reg = g_kfront.flg = 0;
        g_kfront.eop = false;
        g_kfront.data.clear();
        return;
    }
    if (sync_parse()) {
        gif_kick_begin_now(vu_mem, mem_qwc, addr);
        return;
    }
    if (g_kfront.active) { // a new kick over an unfinished one restarts PATH1, as before
        kick_flush();
    }
    parse_push(Cmd::KICK_BEGIN, 1, addr, nullptr, 0);
    g_kfront.active = true;
    g_kfront.mem = static_cast<const uint64_t*>(vu_mem);
    g_kfront.mem_qwc = mem_qwc;
    g_kfront.addr = addr;
    g_kfront.sent = 0;
    g_kfront.nloop = g_kfront.nreg = g_kfront.reg = g_kfront.flg = 0;
    g_kfront.eop = false;
    g_kfront.data.clear();
}

bool gif_kick_step(uint32_t qwc)
{
    if (t_sink) {
        return t_sink->kick_step(qwc);
    }
    if (!render::vk_active() && sync_parse()) {
        return gif_kick_step_now(qwc);
    }
    KickFront& k = g_kfront;
    if (!k.active) {
        return true;
    }
    bool done = false;
    for (uint32_t n = 0; n < qwc && k.sent < k.mem_qwc; n++) {
        const uint64_t* q = k.mem + ((k.addr + k.sent) % k.mem_qwc) * 2;
        k.sent++;
        k.data.push_back(q[0]);
        k.data.push_back(q[1]);
        if (k.nloop == 0) { // a tag
            k.nloop = static_cast<uint32_t>(bits(q[0], 0, 15));
            k.eop = bits(q[0], 15, 1);
            k.flg = static_cast<uint32_t>(bits(q[0], 58, 2));
            k.nreg = static_cast<uint32_t>(bits(q[0], 60, 4));
            if (k.nreg == 0) {
                k.nreg = 16;
            }
            k.reg = 0;
        }
        else if (k.flg == 0) { // PACKED
            if (++k.reg == k.nreg) {
                k.reg = 0;
                k.nloop--;
            }
        }
        else if (k.flg == 1) { // REGLIST: two registers per quadword
            for (int half = 0; half < 2 && k.nloop; half++) {
                if (++k.reg == k.nreg) {
                    k.reg = 0;
                    k.nloop--;
                }
            }
        }
        else { // IMAGE
            k.nloop--;
        }
        if (k.nloop == 0 && k.eop) {
            done = true;
            break;
        }
    }
    if (done || k.sent >= k.mem_qwc) {
        k.active = false;
        if (render::vk_active()) {
            if (!k.data.empty()) {
                render::capture_gif_packet(k.data.data(), k.data.size() / 2);
                k.data.clear();
            }
        }
        else {
            kick_flush();
        }
        return true;
    }
    if (k.data.size() >= 2 * 4096) {
        if (render::vk_active()) {
            render::capture_gif_packet(k.data.data(), k.data.size() / 2);
            k.data.clear();
        }
        else {
            kick_flush();
        }
    }
    return false;
}

bool direct_draws()
{
    static const bool off = std::getenv("IMOQ_DIRECT_DRAW") && std::strcmp(std::getenv("IMOQ_DIRECT_DRAW"), "0") == 0;
    return !off && gpu::active() && gpu::raster_off() && !g_capture && !capture_pending();
}

void draw_strip(int64_t prim, const DirectVertex* v, size_t n)
{
    ps2::census::strip(n);
    if (sync_parse()) {
        ps2::HostAllocScope host_alloc;
        std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
        draw_strip_now(prim, v, n);
        return;
    }
    parse_push(Cmd::DIRECT, static_cast<int>(t_strip_tag), static_cast<uint64_t>(prim), reinterpret_cast<const uint64_t*>(v), n * 2);
}

void set_strip_tag(uint32_t tag)
{
    t_strip_tag = tag;
}

void draw_alt(uint32_t tag, const std::vector<AltStrip>& strips, const std::vector<DirectVertex>& verts)
{
    if (sync_parse() || strips.empty()) {
        return; // (interpolated frames: the asynchronous GS only)
    }
    // Per strip a header quadword (PRIM, the vertex count) and its vertices (two each).
    thread_local std::vector<uint64_t> packed;
    packed.clear();
    for (const AltStrip& a : strips) {
        packed.push_back(static_cast<uint64_t>(a.prim));
        packed.push_back(a.n);
        const uint64_t* q = reinterpret_cast<const uint64_t*>(verts.data() + a.first);
        packed.insert(packed.end(), q, q + a.n * 4);
    }
    parse_push(Cmd::ALT, static_cast<int>(tag), 0, packed.data(), packed.size() / 2);
}

void draw_hmesh(uint32_t tag, const HMeshHead& head, const HMeshVertex* v)
{
    if (sync_parse() || !head.n) {
        return;
    }
    int type = static_cast<int>(head.prim & 7);
    static int logged;
    if (std::getenv("IMOQ_HMESH_WHY") && logged < 10) {
        logged++;
        ps2_log("[gs] mesh for frames between: PRIM %llx (type %d), %llu vertices", static_cast<unsigned long long>(head.prim), type, static_cast<unsigned long long>(head.n));
    }
    if (type != TRISTRIP && type != TRIANGLE) {
        return; // (a fan: its strips are drawn as they are)
    }
    thread_local std::vector<uint64_t> packed;
    const size_t hq = sizeof(HMeshHead) / 16;
    packed.resize((hq + head.n * 2) * 2);
    std::memcpy(packed.data(), &head, sizeof head);
    std::memcpy(packed.data() + hq * 2, v, head.n * sizeof(HMeshVertex));
    parse_push(Cmd::HMESH, static_cast<int>(tag), 0, packed.data(), packed.size() / 2);
}

void draw_smesh(uint32_t tag, const HMeshHead& head, const SMeshVertex* v)
{
    if (sync_parse() || !head.n) {
        return;
    }
    if (head.prim >= 0) {
        int type = static_cast<int>(head.prim & 7);
        if (type != TRISTRIP && type != TRIANGLE) {
            return;
        }
    }
    thread_local std::vector<uint64_t> packed;
    const size_t hq = sizeof(HMeshHead) / 16;
    packed.resize((hq + head.n * 4) * 2);
    HMeshHead h = head;
    h.skinned = 1;
    std::memcpy(packed.data(), &h, sizeof h);
    std::memcpy(packed.data() + hq * 2, v, head.n * sizeof(SMeshVertex));
    parse_push(Cmd::HMESH, static_cast<int>(tag), 0, packed.data(), packed.size() / 2);
}

bool interp_records()
{
    static const bool headless = std::getenv("IMOQ_INTERP_HEADLESS") != nullptr;
    static const bool off = std::getenv("IMOQ_INTERP_RECORDS") && *std::getenv("IMOQ_INTERP_RECORDS") == '0'; // (debugging: screen-space strips only)
    return !off && interp_on() && (gpu::presenting() || headless) && !sync_parse();
}

bool identity_uploads()
{
    static const bool off = [] {
        const char* e = std::getenv("IMOQ_TEX_IDENTITY");
        return e && *e == '0';
    }();
    return !off && gpu::active() && gpu::raster_off() && !pgs::active() && !t_sink && !g_capture && !capture_pending();
}

void upload_identity(uint64_t bitbltbuf, uint64_t trxreg, std::shared_ptr<const std::vector<uint32_t>> data)
{
    ps2::census::upload();
    if (sync_parse()) {
        ps2::HostAllocScope host_alloc;
        std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
        upload_identity_now(bitbltbuf, trxreg, data);
        return;
    }
    uint64_t reg[2] = { trxreg, 0 };
    parse_push(Cmd::VUPLOAD, 0, bitbltbuf, reg, 1, std::move(data));
}

void gif_kick_path1(const void* vu_mem, uint32_t mem_qwc, uint32_t addr)
{
    if (render::vk_active() && !t_sink) {
        const uint64_t* mem = static_cast<const uint64_t*>(vu_mem);
        uint32_t pos = addr % mem_qwc;
        uint32_t sent = 0;
        while (sent < mem_qwc) {
            const uint64_t* tag = mem + ((pos + sent) % mem_qwc) * 2;
            uint64_t lo = tag[0];
            uint32_t nloop = static_cast<uint32_t>(lo & 0x7FFFu);
            bool eop = ((lo >> 15) & 1u) != 0;
            uint32_t flg = static_cast<uint32_t>((lo >> 58) & 3u);
            uint32_t nreg = static_cast<uint32_t>((lo >> 60) & 0xFu);
            if (nreg == 0) nreg = 16;
            uint32_t body = (flg == 0) ? (nloop * nreg) : (flg == 1) ? ((nloop * nreg + 1) / 2) : nloop;
            sent = std::min<uint32_t>(mem_qwc, sent + 1 + body);
            if (eop) break;
        }
        uint32_t first = std::min(sent, mem_qwc - pos);
        render::capture_gif_packet(mem + pos * 2, first);
        render::capture_gif_packet(mem, sent - first); // (the part that wrapped: none, usually)
        return;
    }
    gif_kick_begin(vu_mem, mem_qwc, addr);
    gif_kick_step(UINT32_MAX);
}

namespace {

constexpr uint32_t kCaptureMagic = 0x31505347; // "GSP1"

void write_state(std::FILE* f)
{
    std::fwrite(&kCaptureMagic, 4, 1, f);
    vmaterialize_all();
    save_memory_state(f);
    std::fwrite(g_regs, sizeof(g_regs), 1, f);
    std::fwrite(g_priv, sizeof(g_priv), 1, f);
    std::fwrite(g_paths, sizeof(g_paths), 1, f);
    std::fwrite(g_queue, sizeof(g_queue), 1, f);
    std::fwrite(&g_queue_len, sizeof(g_queue_len), 1, f);
    std::fwrite(&g_q, sizeof(g_q), 1, f);
}

bool read_state(std::FILE* f)
{
    uint32_t magic = 0;
    bool ok = std::fread(&magic, 4, 1, f) == 1 && magic == kCaptureMagic && load_memory_state(f);
    ok = ok && std::fread(g_regs, sizeof(g_regs), 1, f) == 1;
    ok = ok && std::fread(g_priv, sizeof(g_priv), 1, f) == 1;
    ok = ok && std::fread(g_paths, sizeof(g_paths), 1, f) == 1;
    ok = ok && std::fread(g_queue, sizeof(g_queue), 1, f) == 1;
    ok = ok && std::fread(&g_queue_len, sizeof(g_queue_len), 1, f) == 1;
    ok = ok && std::fread(&g_q, sizeof(g_q), 1, f) == 1;
    return ok;
}

// IMOQ_GS_CAPTURE=file: from the first vsync at game frame IMOQ_GS_CAPTURE_FROM, writes the
// GS state and then everything sent to the GS for IMOQ_GS_CAPTURE_VSYNCS vsyncs (default 60);
// `imoq --gs-replay file` renders it again on its own (rasterizer benchmarks and checks).
// gs_request_capture() (the F9 key) starts another one into gs_capture_<frame>.bin.
std::atomic<bool> g_capture_requested { false };

// Whether a capture is waiting to start (vsyncs then go through the parse queue).
bool capture_pending()
{
    return g_capture_requested.load() || std::getenv("IMOQ_GS_CAPTURE") != nullptr;
}

void capture_vsync()
{
    static int state = 0; // 0 waiting, 1 capturing, 2 done
    static long left = 0;
    std::string requested;
    if (state != 1 && g_capture_requested.exchange(false)) {
        requested = "gs_capture_" + std::to_string(gSwapCount.load()) + ".bin";
        state = 0;
    }
    if (state == 2) {
        return;
    }
    if (state == 0) {
        const char* path = requested.empty() ? std::getenv("IMOQ_GS_CAPTURE") : requested.c_str();
        long from = requested.empty() && std::getenv("IMOQ_GS_CAPTURE_FROM") ? std::atol(std::getenv("IMOQ_GS_CAPTURE_FROM")) : 0;
        if (!path) {
            state = 2;
            return;
        }
        if (gSwapCount.load() < from) {
            return;
        }
        flush_batch();
        g_capture = std::fopen(path, "wb");
        if (!g_capture) {
            state = 2;
            return;
        }
        left = std::getenv("IMOQ_GS_CAPTURE_VSYNCS") ? std::atol(std::getenv("IMOQ_GS_CAPTURE_VSYNCS")) : 60;
        write_state(g_capture);
        state = 1;
        ps2_log("[gs] capture to %s started at game frame %d", path, gSwapCount.load());
        return;
    }
    capture_record(CAP_VSYNC, 0, nullptr, 0);
    if (--left <= 0) {
        capture_record(CAP_END, 0, nullptr, 0);
        std::fclose(g_capture);
        g_capture = nullptr;
        state = 2;
        ps2_log("[gs] capture complete");
    }
}

} // namespace

void request_capture()
{
    g_capture_requested = true;
}

bool replay_capture(const char* path)
{
    std::FILE* f = std::fopen(path, "rb");
    if (!f) {
        ps2_log("[gs] cannot open %s", path);
        return false;
    }
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
    g_replaying = true;
    if (!read_state(f)) {
        ps2_log("[gs] %s is not a GS capture", path);
        std::fclose(f);
        return false;
    }
    // Records into memory first, so the timing covers the GS alone.
    std::vector<uint8_t> recs;
    {
        long start = std::ftell(f);
        std::fseek(f, 0, SEEK_END);
        long end = std::ftell(f);
        std::fseek(f, start, SEEK_SET);
        recs.resize(static_cast<size_t>(end - start));
        if (std::fread(recs.data(), 1, recs.size(), f) != recs.size()) {
            recs.clear();
        }
    }
    std::fclose(f);
    std::FILE* frames_out = std::getenv("IMOQ_REPLAY_FRAMES") ? std::fopen(std::getenv("IMOQ_REPLAY_FRAMES"), "w") : nullptr;
    auto t0 = std::chrono::steady_clock::now();
    double wait0 = g_wait_ms;
    uint64_t batches0 = g_flushes, barriers0 = g_barriers;
    size_t pos = 0;
    int vsyncs = 0;
    while (pos + 6 <= recs.size()) {
        uint8_t type = recs[pos];
        uint8_t p = recs[pos + 1];
        uint32_t bytes;
        std::memcpy(&bytes, &recs[pos + 2], 4);
        const uint8_t* data = &recs[pos + 6];
        pos += 6 + bytes;
        if (type == CAP_END) {
            break;
        }
        {
            // IMOQ_REPLAY_STOP_REC=N: writes local memory before record N to replay_vram.bin and
            // exits (bisecting a difference against tools/pgs_replay, which takes the same switch).
            static long rec_index = 0;
            static const long stop_rec = std::getenv("IMOQ_REPLAY_STOP_REC") ? std::atol(std::getenv("IMOQ_REPLAY_STOP_REC")) : -1;
            if (rec_index++ == stop_rec) {
                flush_batch();
                if (std::FILE* vf = std::fopen("replay_vram.bin", "wb")) {
                    std::fwrite(g_vram, kVramBytes, 1, vf);
                    std::fclose(vf);
                }
                std::exit(0);
            }
        }
        switch (type) {
        case CAP_GIF: {
            static std::vector<uint64_t> q; // aligned copy
            q.resize(bytes / 8);
            std::memcpy(q.data(), data, bytes);
            gif_run(g_paths[p & 3], q.data(), bytes / 16, false);
            break;
        }
        case CAP_PRIV: {
            uint64_t rec[2];
            std::memcpy(rec, data, sizeof(rec));
            uint64_t old_fb = g_priv[DISPFB2];
            write_priv_now(static_cast<int>(rec[0]), rec[1]);
            // IMOQ_REPLAY_FRAMES=file: a hash of each frame as displayed (when the game
            // flips to it), to catch differences that don't survive to the end.
            if (frames_out && static_cast<int>(rec[0]) == DISPFB2 && rec[1] != old_fb) {
                wait_batch(g_display_job);
                uint32_t fbp = static_cast<uint32_t>(bits(rec[1], 0, 9)) * 32;
                uint32_t fbw = static_cast<uint32_t>(bits(rec[1], 9, 6));
                uint64_t fh = 0xcbf29ce484222325ull;
                static const bool hash_all = std::getenv("IMOQ_REPLAY_HASH_ALL") != nullptr; // all of local memory
                if (hash_all) {
                    flush_batch();
                    const uint64_t* m = reinterpret_cast<const uint64_t*>(g_vram);
                    for (size_t i = 0; i < kVramBytes / 8; i++) {
                        fh = (fh ^ m[i]) * 0x100000001b3ull;
                    }
                }
                else {
                    for (uint32_t y = 0; y < 448; y++) {
                        for (uint32_t x = 0; x < 512; x++) {
                            fh = (fh ^ read_pixel(PSMCT32, fbp, fbw, x, y)) * 0x100000001b3ull;
                        }
                    }
                }
                std::fprintf(frames_out, "%016llx\n", static_cast<unsigned long long>(fh));
                // IMOQ_REPLAY_DUMP=N dumps the Nth displayed frame; with IMOQ_REPLAY_REF=file (a
                // reference IMOQ_REPLAY_FRAMES list) the first frame that differs from it.
                static long dump_index = std::getenv("IMOQ_REPLAY_DUMP") ? std::atol(std::getenv("IMOQ_REPLAY_DUMP")) : -1;
                static std::FILE* ref = std::getenv("IMOQ_REPLAY_REF") ? std::fopen(std::getenv("IMOQ_REPLAY_REF"), "r") : nullptr;
                static long index = 0;
                g_replay_frame = index;
                bool differs = false;
                if (ref) {
                    unsigned long long rh = 0;
                    differs = std::fscanf(ref, "%llx", &rh) == 1 && rh != fh;
                    if (differs) {
                        std::fclose(ref);
                        ref = nullptr;
                        dump_index = index;
                        std::printf("[gs] displayed frame %ld differs from the reference\n", index);
                    }
                }
                static const bool dump_all = std::getenv("IMOQ_REPLAY_DUMP_ALL") != nullptr; // every displayed frame
                const long this_index = index++;
                if (this_index == dump_index || dump_all) {
                    char name[64];
                    std::snprintf(name, sizeof(name), "replay_frame_%ld.ppm", this_index);
                    if (std::FILE* f = std::fopen(name, "wb")) {
                        std::fprintf(f, "P6\n512 448\n255\n");
                        for (uint32_t y = 0; y < 448; y++) {
                            for (uint32_t x = 0; x < 512; x++) {
                                uint32_t v = read_pixel(PSMCT32, fbp, fbw, x, y);
                                unsigned char px[3] = { static_cast<unsigned char>(v), static_cast<unsigned char>(v >> 8), static_cast<unsigned char>(v >> 16) };
                                std::fwrite(px, 1, 3, f);
                            }
                        }
                        std::fclose(f);
                    }
                }
            }
            break;
        }
        case CAP_PATH_END:
            gif_path_end_now(p);
            break;
        case CAP_KICK:
            g_paths[1] = GifPath {};
            break;
        case CAP_VSYNC:
            if (const char* e = std::getenv("IMOQ_REPLAY_VRAM_AT"); e && std::atoi(e) == vsyncs) {
                flush_batch(); // IMOQ_REPLAY_VRAM_AT=N: local memory at vsync N (also in tools/pgs_replay)
                if (std::FILE* vf = std::fopen("replay_vram.bin", "wb")) {
                    std::fwrite(g_vram, kVramBytes, 1, vf);
                    std::fclose(vf);
                }
            }
            vsyncs++;
            g_priv[CSR] ^= 1ull << 13;
            break;
        default:
            break;
        }
    }
    flush_batch();
    if (frames_out) {
        std::fclose(frames_out);
    }
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    uint64_t h = 0xcbf29ce484222325ull;
    vmaterialize_all();
    for (uint32_t w : g_vram) {
        h = (h ^ w) * 0x100000001b3ull;
    }
    if (std::getenv("IMOQ_GS_PIXEL_STATS")) {
        for (int k = 0; k < 32; k++) {
            if (g_cat_pixels[k]) {
                std::printf("[gs] pixels: %s %s%s%s: %llu pixels in %llu primitives\n", k & 16 ? "sprite" : "tri", (k & 12) == 0 ? "untextured" : (k & 4) ? "decoded" : "direct",
                    k & 2 ? " bilinear" : "", k & 1 ? " blended" : "", static_cast<unsigned long long>(g_cat_pixels[k].load()), static_cast<unsigned long long>(g_cat_prims[k].load()));
            }
        }
    }
    std::printf("[gs] waits: queue full %.0f ms, flushes %.0f ms, memory syncs %.0f ms (CLUT loads %.0f ms, transfers %.0f ms)\n", g_wait_by[0], g_wait_by[1], g_wait_by[2] + g_wait_by[3] + g_wait_by[4], g_wait_by[3], g_wait_by[4]);
    if (g_pool) {
        std::printf("[gs] band busy ms:");
        for (int b = 0; b < g_pool->bands; b++) {
            std::printf(" %.0f", g_pool->busy_ns[b].load() / 1e6);
        }
        std::printf("\n");
    }
    std::printf("[gs] identical re-uploads dropped: %llu\n", (unsigned long long)g_uploads_dropped);
    std::printf("[gs] texture decodes: %llu contents changed, %llu new textures, %llu other CLUT/TEXA; %.1f M texels; from uploads %llu, queued behind drawing %llu, from memory %llu\n",
        (unsigned long long)g_miss_stale, (unsigned long long)g_miss_new, (unsigned long long)g_miss_new_clut, g_decoded_texels / 1e6,
        (unsigned long long)g_dec_upload, (unsigned long long)g_dec_deferred, (unsigned long long)g_dec_now);
    std::printf("[gs] replayed %d vsyncs in %.1f ms (%d raster threads), %.1f ms waiting for the rasterizer, %llu batches (%llu barriers), VRAM hash %016llx\n",
        vsyncs, ms, g_pool ? g_pool->bands : 0, g_wait_ms - wait0, static_cast<unsigned long long>(g_flushes - batches0),
        static_cast<unsigned long long>(g_barriers - barriers0), static_cast<unsigned long long>(h));
    g_replaying = false;
    return true;
}

void vsync()
{
    // Called by the host loop every field: it must not wait for the GS lock, which the
    // parse thread can hold through a long command (a big upload), or vblanks would stall
    // and the game with them. CSR is updated atomically instead.
    g_vsyncs_since_submit++;
    if (vk_only_gs()) {
        g_vsyncs_since_swap++;
        return;
    }
    if (sync_parse() || g_replaying) {
        ps2::HostAllocScope host_alloc;
        std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
        if (pgs::active()) {
            submit_batch();
        }
        pgs::vsync();
        capture_vsync();
    }
    else if (g_capture || capture_pending() || pgs::active()) {
        parse_push(Cmd::CAPTURE_VSYNC, 0, 0, nullptr, 0); // in order with the packets
    }
    // The GPU drawing alone, a game that doesn't swap buffers (a loading screen) gets its
    // drawing shown through a snapshot each field: GS memory lacks it.
    if (g_ip_pending && !sync_parse() && !g_replaying) {
        parse_push(Cmd::INTERP_FINISH, 0, 0, nullptr, 0); // (a frame held for its interpolated one: not past this field)
    }
    int since_swap = ++g_vsyncs_since_swap;
    if (gpu::active() && gpu::raster_off() && since_swap >= 4 && since_swap % 2 == 0) {
        if (sync_parse() || g_replaying) {
            ps2::HostAllocScope host_alloc;
            std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
            queue_display_snapshot();
        }
        else {
            parse_push(Cmd::GPU_SNAPSHOT, 0, 0, nullptr, 0);
        }
    }
}

int field_flip()
{
    __atomic_fetch_xor(&g_priv[CSR], 1ull << 13, __ATOMIC_RELAXED); // FIELD
    uint64_t csr = __atomic_or_fetch(&g_priv[CSR], 8ull, __ATOMIC_RELAXED); // VSINT
    return static_cast<int>((csr >> 13) & 1);
}

void csr_clear(uint64_t bits)
{
    __atomic_fetch_and(&g_priv[CSR], ~bits, __ATOMIC_RELAXED);
}

namespace {

struct Circuit {
    bool on = false;
    uint32_t fbp, fbw, psm, dbx, dby;
    int dx, dy, magh, magv, w, h;
};

Circuit read_circuit(const uint64_t* priv, int n)
{
    Circuit c;
    uint64_t dispfb = priv[n == 1 ? DISPFB1 : DISPFB2];
    uint64_t display = priv[n == 1 ? DISPLAY1 : DISPLAY2];
    c.on = bits(priv[PMODE], n - 1, 1) && display != 0;
    c.fbp = static_cast<uint32_t>(bits(dispfb, 0, 9)) * 32;
    c.fbw = static_cast<uint32_t>(bits(dispfb, 9, 6));
    c.psm = static_cast<uint32_t>(bits(dispfb, 15, 5));
    c.dbx = static_cast<uint32_t>(bits(dispfb, 32, 11));
    c.dby = static_cast<uint32_t>(bits(dispfb, 43, 11));
    c.dx = static_cast<int>(bits(display, 0, 12));
    c.dy = static_cast<int>(bits(display, 12, 11));
    c.magh = static_cast<int>(bits(display, 23, 4)) + 1;
    c.magv = static_cast<int>(bits(display, 27, 2)) + 1;
    c.w = (static_cast<int>(bits(display, 32, 12)) + 1) / c.magh;
    c.h = (static_cast<int>(bits(display, 44, 11)) + 1) / c.magv;
    return c;
}

// The GPU renderer drawing alone, not a deterministic run: the displayed frame comes from the
// GPU's asynchronous downloads (gpu::queue_display), not GS memory.
bool gpu_display_async()
{
    return gpu::active() && gpu::raster_off() && !ps2::deterministic() && !g_replaying;
}

// The rectangles of the displayed buffers the read-out needs: one per enabled circuit, or one
// for both when they show the same buffer (offset by a line or so: the anti-flicker blend).
// at[k]: circuit k's region, or -1; its pixel (0, 0) is that region's (ox[k], oy[k]).
int display_regions(const uint64_t* priv, gpu::DisplayRegion* out, int* at, int* ox, int* oy)
{
    int n = 0;
    at[1] = at[2] = -1;
    for (int k = 1; k <= 2; k++) {
        Circuit c = read_circuit(priv, k);
        if (!c.on) {
            continue;
        }
        if (c.psm != PSMCT32 && c.psm != PSMCT24) {
            return -1; // (16-bit frame buffers: through memory)
        }
        int x0 = static_cast<int>(c.dbx), y0 = static_cast<int>(c.dby);
        int w = std::min(c.w, static_cast<int>(c.fbw) * 64 - x0);
        if (n == 1 && out[0].bp == c.fbp && out[0].bw == c.fbw && out[0].psm == c.psm) {
            gpu::DisplayRegion& r = out[0];
            int nx0 = std::min(r.x, x0), ny0 = std::min(r.y, y0);
            int nx1 = std::max(r.x + r.w, x0 + w), ny1 = std::max(r.y + r.h, y0 + c.h);
            ox[1] += r.x - nx0;
            oy[1] += r.y - ny0;
            r = { r.bp, r.bw, r.psm, nx0, ny0, nx1 - nx0, ny1 - ny0 };
            at[k] = 0;
            ox[k] = x0 - nx0;
            oy[k] = y0 - ny0;
            continue;
        }
        out[n] = { c.fbp, c.fbw, c.psm, x0, y0, w, c.h };
        at[k] = n;
        ox[k] = oy[k] = 0;
        n++;
    }
    return n;
}

// What the read-out shows (read_display's merge of the circuits), for the GPU to compose.
bool queue_gpu_display(bool hold, bool interp)
{
    gpu::DisplayRegion regions[2];
    int at[3], ox[3] = {}, oy[3] = {};
    int n = display_regions(g_priv, regions, at, ox, oy);
    if (n <= 0) {
        return false;
    }
    Circuit c1 = read_circuit(g_priv, 1);
    Circuit c2 = read_circuit(g_priv, 2);
    gpu::DisplayCompose dc {};
    const Circuit* cs[2] = { &c1, &c2 };
    for (int k = 0; k < 2; k++) {
        dc.on[k] = cs[k]->on && at[k + 1] >= 0;
        if (dc.on[k]) {
            dc.region[k] = regions[at[k + 1]];
            dc.ox[k] = ox[k + 1];
            dc.oy[k] = oy[k + 1];
        }
    }
    if (!dc.on[0] && !dc.on[1]) {
        return false;
    }
    // The game's anti-flicker filter: both circuits show the same buffer a line apart, blended, which
    // on a TV evens out interlaced flicker and on a monitor blurs every frame vertically. Shown as
    // circuit 2 alone unless asked for (--anti-flicker, IMOQ_ANTI_FLICKER=1); deterministic runs keep
    // it (the harness's reference frames have it).
    static const bool keep_blend = [] {
        const char* e = std::getenv("IMOQ_ANTI_FLICKER"); // IMOQ_ANTI_FLICKER=1: the game's anti-flicker blend of the two circuits kept (sharper without)
        return e && *e == '1';
    }();
    if (dc.on[0] && dc.on[1] && at[1] == at[2] && !keep_blend && !ps2::deterministic() && c1.dx == c2.dx && std::abs(static_cast<int>(c1.dy) - static_cast<int>(c2.dy)) <= 2 * c1.magv
        && std::abs(dc.oy[0] - dc.oy[1]) <= 1 && dc.ox[0] == dc.ox[1]) {
        dc.on[0] = false;
    }
    const Circuit& main = dc.on[1] ? c2 : c1;
    dc.w = main.w;
    dc.h = main.h;
    dc.half = (g_priv[SMODE2] & 3) == 3;
    dc.c1_dx = dc.on[0] && dc.on[1] ? (c1.dx - c2.dx) / c1.magh : 0;
    dc.c1_dy = dc.on[0] && dc.on[1] ? (c1.dy - c2.dy) / c1.magv : 0;
    dc.c1_w = c1.w;
    dc.c1_h = c1.h;
    uint64_t pmode = g_priv[PMODE];
    dc.mmod = bits(pmode, 5, 1);
    dc.slbg = bits(pmode, 7, 1);
    dc.alp = static_cast<int>(bits(pmode, 8, 8));
    dc.bg = static_cast<uint32_t>(g_priv[BGCOLOR] & 0xffffff);
    return gpu::queue_display(dc, g_priv, hold, interp);
}

uint32_t circuit_pixel(const uint32_t* mem, const Circuit& c, int x, int y)
{
    uint32_t bx = (c.dbx + static_cast<uint32_t>(x)) & 2047;
    uint32_t by = (c.dby + static_cast<uint32_t>(y)) & 2047;
    uint32_t v = read_pixel_in(mem, c.psm, c.fbp, c.fbw, bx, by);
    if (is_16bit(c.psm)) {
        return expand16(v, 0x80ull << 32 | 0x80);
    }
    if (c.psm == PSMCT24) {
        return v | 0x80000000u;
    }
    return v;
}

// The GPU's newest finished download of the frame it composed (queue_gpu_display).
bool read_gpu_display(std::vector<uint32_t>& rgba, int& width, int& height)
{
    static gpu::DisplayFrame f;
    if (!gpu::latest_display(f) || f.w <= 0 || f.h <= 0) {
        return false;
    }
    rgba = f.px;
    width = f.w;
    height = f.h;
    return true;
}

} // namespace

bool read_display(std::vector<uint32_t>& rgba, int& width, int& height, std::chrono::steady_clock::time_point deadline)
{
    ps2::HostAllocScope host_alloc; // GS state lives on the host heap, never the game's
    if (pgs::active()) {
        return pgs::latest(rgba, width, height);
    }
    if (gpu_display_async()) {
        return read_gpu_display(rgba, width, height);
    }
    // Snapshot memory and registers under the lock, convert outside it, so a drawing EE
    // thread waits only for the copy.
    static std::vector<uint32_t> snapshot(kVramBytes / 4);
    static std::vector<uint32_t> check;
    int check_w = 0, check_h = 0;
    check.clear();
    uint64_t priv[0x80];
    uint64_t want = 0;
    Pool* pool = nullptr;
    int snap = -1;
    {
        std::unique_lock<std::recursive_timed_mutex> lock(g_mutex, std::defer_lock);
        if (deadline == std::chrono::steady_clock::time_point::max()) {
            lock.lock();
        }
        else if (!lock.try_lock_until(deadline)) {
            return false; // the parse thread holds it through a long command: show the last image
        }
        // A game that doesn't swap buffers still gets its drawing shown after a few fields.
        bool stalled = g_vsyncs_since_submit >= 2 && !(gpu::active() && gpu::raster_off()); // (raster off: vsync() snapshots instead)
        if (stalled) {
            submit_batch();
            g_display_job = last_submitted();
        }
        want = g_display_job;
        pool = g_pool;
        snap = stalled ? -1 : g_snap_latest;
        if (snap >= 0) {
            want = g_snaps[snap].batch;
        }
    }
    // The displayed frame was submitted at its buffer swap; wait for it to be drawn without
    // holding the GS lock, so the game keeps running. Newer batches only touch the back buffer.
    if (pool && want && !pool->wait_until(want, deadline)) {
        return false;
    }
    if (snap >= 0) {
        std::lock_guard<std::mutex> lk(g_snap_m);
        const DisplaySnap& d = g_snaps[snap];
        if (d.shown && !d.check.empty()) {
            static bool said;
            if (!said) {
                said = true;
                ps2_log("[gpu] the frames shown are the GPU's composition (a deterministic run)");
            }
            rgba = d.check;
            width = d.check_w;
            height = d.check_h;
            return true;
        }
        if (d.mem.size() == kVramBytes / 4) {
            std::memcpy(snapshot.data(), d.mem.data(), kVramBytes);
            std::memcpy(priv, d.priv, sizeof(priv));
            check = d.check;
            check_w = d.check_w;
            check_h = d.check_h;
        }
        else {
            snap = -1; // not copied yet (no pool): read memory below
        }
    }
    if (snap < 0) {
        std::unique_lock<std::recursive_timed_mutex> lock(g_mutex, std::defer_lock);
        if (deadline == std::chrono::steady_clock::time_point::max()) {
            lock.lock();
        }
        else if (!lock.try_lock_until(deadline)) {
            return false;
        }
        vmaterialize_all();
        std::memcpy(snapshot.data(), g_vram, kVramBytes);
        std::memcpy(priv, g_priv, sizeof(priv));
    }
    const uint32_t* mem = snapshot.data();
    struct CheckDone {
        // IMOQ_GPU_DISPLAY_CHECK: the GPU's composed frame against this read-out, once it's built.
        std::vector<uint32_t>& c;
        int cw, ch;
        std::vector<uint32_t>& out;
        int& w;
        int& h;
        bool built = false;
        ~CheckDone()
        {
            if (!built || c.empty()) {
                return;
            }
            static uint64_t frames, bad_size, values, near, far;
            frames++;
            if (cw != w || ch != h) {
                if (bad_size++ < 5) {
                    ps2_log("[gpu] display check: composed %dx%d, read-out %dx%d", cw, ch, w, h);
                }
            }
            else {
                for (size_t i = 0; i < out.size(); i++) {
                    for (int k = 0; k < 24; k += 8) {
                        int d = std::abs(static_cast<int>((out[i] >> k) & 0xff) - static_cast<int>((c[i] >> k) & 0xff));
                        values++;
                        near += d <= 2;
                        far += d > 16;
                    }
                }
            }
            if (frames % 500 == 0) {
                ps2_log("[gpu] display check: %llu frames, %llu of another size; values within 2: %.3f%%, off by more than 16: %.3f%%", static_cast<unsigned long long>(frames),
                    static_cast<unsigned long long>(bad_size), values ? 100.0 * near / values : 0.0, values ? 100.0 * far / values : 0.0);
            }
        }
    } check_done { check, check_w, check_h, rgba, width, height };
    Circuit c1 = read_circuit(priv, 1);
    Circuit c2 = read_circuit(priv, 2);
    if (!c1.on && !c2.on) {
        return false;
    }
    const Circuit& main = c2.on ? c2 : c1;
    width = main.w;
    height = main.h;
    // Field mode on an interlaced display shows a half-height buffer per field.
    if ((priv[SMODE2] & 3) == 3) {
        height /= 2;
    }
    if (width <= 0 || height <= 0 || width > 2048 || height > 2048) {
        return false;
    }
    uint64_t pmode = priv[PMODE];
    bool mmod = bits(pmode, 5, 1);
    bool slbg = bits(pmode, 7, 1);
    int alp = static_cast<int>(bits(pmode, 8, 8));
    uint32_t bg = static_cast<uint32_t>(priv[BGCOLOR] & 0xffffff);
    // Circuit 1's position relative to the output, from the DISPLAY offsets.
    int ox1 = c1.on && c2.on ? (c1.dx - c2.dx) / c1.magh : 0;
    int oy1 = c1.on && c2.on ? (c1.dy - c2.dy) / c1.magv : 0;
    rgba.resize(static_cast<size_t>(width) * height);
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            uint32_t back = (c2.on && !slbg) ? circuit_pixel(mem, c2, x, y) : bg;
            uint32_t out = back;
            if (c1.on) {
                int x1 = x - ox1;
                int y1 = y - oy1;
                if (x1 >= 0 && y1 >= 0 && x1 < c1.w && y1 < c1.h) {
                    uint32_t front = circuit_pixel(mem, c1, x1, y1);
                    int a = mmod ? alp : std::min(255, static_cast<int>(front >> 24) * 2);
                    out = lerp_rgba(back, front, a + (a >> 7));
                }
            }
            rgba[static_cast<size_t>(y) * width + x] = out | 0xff000000u; // A8B8G8R8
        }
    }
    check_done.built = true;
    return true;
}

double raster_wait_ms()
{
    std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
    return g_wait_ms;
}

void dump_stats()
{
    ps2::census::report();
    if (g_clut_from_upload) {
        ps2_log("[gs] palettes loaded from their uploads: %llu (IMOQ_CLUT_CHECK differences: %llu); textures found in an upload already written in: %llu",
            static_cast<unsigned long long>(g_clut_from_upload), static_cast<unsigned long long>(g_clut_check_diffs), static_cast<unsigned long long>(g_tex_from_held));
    }
    if (!g_fallbacks.empty()) {
        // Stage 3's census: what the GPU path still reads from GS memory, and what it finds there.
        std::vector<std::pair<uint64_t, std::string>> v;
        for (const auto& [k, n] : g_fallbacks) {
            v.push_back({ n, k });
        }
        std::sort(v.rbegin(), v.rend());
        for (const auto& [n, k] : v) {
            ps2_log("[gs] read from memory: %9llu  %s", static_cast<unsigned long long>(n), k.c_str());
        }
        std::vector<std::pair<uint64_t, std::string>> w;
        for (const auto& [k, n] : g_sync_whys) {
            w.push_back({ n, k });
        }
        std::sort(w.rbegin(), w.rend());
        for (size_t i = 0; i < w.size() && i < 24; i++) {
            ps2_log("[gs] pages read back for %s: %llu", w[i].second.c_str(), static_cast<unsigned long long>(w[i].first));
        }
    }
    gpu::dump_stats();
    if (gpu::active()) {
        ps2_log("[gpu] gs.cpp's gpu_prim: %.0f ms", g_gpu_prim_ns / 1e6);
        ps2_log("[gpu] waits in gs.cpp: %llu for texture decodes, %llu direct-color texture reads, %llu target fills, %llu pages synced to memory", static_cast<unsigned long long>(g_gpu_decode_waits),
            static_cast<unsigned long long>(g_gpu_direct_reads), static_cast<unsigned long long>(g_gpu_fills), static_cast<unsigned long long>(g_gpu_syncs));
    }
    parse_drain();
    ps2::HostAllocScope host_alloc; // GS state lives on the host heap, never the game's
    std::lock_guard<std::recursive_timed_mutex> lock(g_mutex);
    flush_batch();
    ps2_log("[gs] packets %llu, image words %llu, pixels %llu, vertices: point %llu line %llu strip %llu tri %llu tristrip %llu fan %llu sprite %llu",
        static_cast<unsigned long long>(g_packets), static_cast<unsigned long long>(g_image_words), static_cast<unsigned long long>(g_pixels),
        static_cast<unsigned long long>(g_prims[0]), static_cast<unsigned long long>(g_prims[1]), static_cast<unsigned long long>(g_prims[2]),
        static_cast<unsigned long long>(g_prims[3]), static_cast<unsigned long long>(g_prims[4]), static_cast<unsigned long long>(g_prims[5]),
        static_cast<unsigned long long>(g_prims[6]));
    ps2_log("[gs] image data: %.0f ms (%llu identical re-uploads dropped)", g_upload_ticks * ps2::perf::tsc_ns() / 1e6, static_cast<unsigned long long>(g_uploads_dropped));
    for (const auto& [k, n] : g_sync_whys) {
        ps2_log("[gpu] pages read back for %s: %llu", k.c_str(), static_cast<unsigned long long>(n));
    }
    ps2_log("[gs] uploads by identity: %llu sent, %llu already held, %llu written into memory when read, %llu as packets; textures from them: %llu decoded, %llu found decoded",
        static_cast<unsigned long long>(g_vup_sent), static_cast<unsigned long long>(g_vup_same), static_cast<unsigned long long>(g_vup_written),
        static_cast<unsigned long long>(g_vup_packets), static_cast<unsigned long long>(g_vup_decodes), static_cast<unsigned long long>(g_vup_hits));
    ps2_log("[gs] texture cache decodes %llu (%llu kept after a content check), batch flushes %llu, raster threads %d, %.0f ms waiting for the rasterizer",
        static_cast<unsigned long long>(g_tex_decodes), static_cast<unsigned long long>(g_tex_rechecks), static_cast<unsigned long long>(g_flushes), g_pool ? g_pool->bands : 0, g_wait_ms);
    ps2_log("[gs] PMODE %016llx SMODE2 %llx DISPFB1 %016llx DISPLAY1 %016llx DISPFB2 %016llx DISPLAY2 %016llx", static_cast<unsigned long long>(g_priv[PMODE]),
        static_cast<unsigned long long>(g_priv[SMODE2]), static_cast<unsigned long long>(g_priv[DISPFB1]), static_cast<unsigned long long>(g_priv[DISPLAY1]),
        static_cast<unsigned long long>(g_priv[DISPFB2]), static_cast<unsigned long long>(g_priv[DISPLAY2]));
    for (const auto& [key, st] : g_targets) {
        if (st.pixels < 1000) {
            continue;
        }
        ps2_log("[gs]   target fbp %05x fbw %u psm %02x fbmsk %08x prim %d tex %d: %llu prims, %llu bbox pixels, largest bbox %llu",
            std::get<0>(key), std::get<1>(key), std::get<2>(key), std::get<3>(key), std::get<4>(key), std::get<5>(key),
            static_cast<unsigned long long>(st.prims), static_cast<unsigned long long>(st.pixels), static_cast<unsigned long long>(st.lit));
    }
    for (const auto& [prog, st] : g_prog_stats) {
        ps2_log("[gs]   VU1 program %04x: %llu primitives, %llu outside the scissor, %llu bbox pixels", prog, static_cast<unsigned long long>(st.prims),
            static_cast<unsigned long long>(st.outside), static_cast<unsigned long long>(st.area));
    }
    vmaterialize_all();
    dump_buffers(std::getenv("IMOQ_DUMP_BUF"));
    // IMOQ_DUMP_VRAM=path writes all of local memory as a 1024x1024 PSMCT32 image (PPM).
    if (const char* path = std::getenv("IMOQ_DUMP_VRAM")) {
        if (std::FILE* f = std::fopen(path, "wb")) {
            std::fprintf(f, "P6\n1024 1024\n255\n");
            for (uint32_t y = 0; y < 1024; y++) {
                for (uint32_t x = 0; x < 1024; x++) {
                    uint32_t v = g_vram[word_ct32(0, 16, x, y)];
                    unsigned char px[3] = { static_cast<unsigned char>(v), static_cast<unsigned char>(v >> 8), static_cast<unsigned char>(v >> 16) };
                    std::fwrite(px, 1, 3, f);
                }
            }
            std::fclose(f);
        }
    }
}

} // namespace gs
