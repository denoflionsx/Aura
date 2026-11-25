// libgraph, ported from IMOQ_Decomp/src/sdk/sceGs*.c.
//
// The decomp's libgraph headers use `unsigned long` as a 64-bit register type,
// which is 32-bit on Windows. This file therefore does not include them: the
// SDK structs are handled as arrays of 64-bit register words at the offsets the
// headers document, and the functions keep C linkage so the game links to them
// whatever header it was compiled against.
#include "ps2/packet_census.h"
#include "ps2/gs.h"
#include "ps2/game_hooks.h"
#include "ps2/ui_state_host.h"
#include "ps2/kernel.h"
#include "ps2/memory.h"
#include "ps2/ps2.h"
#include "ps2/perf.h"
#include "ps2/ps2_log.h"
#include "render/scene_capture.h"

#include "eekernel.h"

#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <chrono>
#include <mutex>

namespace {

typedef unsigned __int128 u128;

// SCE GS register addresses used by the default environments.
enum {
    A_PRIM = 0x00,
    A_RGBAQ = 0x01,
    A_XYZ2 = 0x05,
    A_XYOFFSET_1 = 0x18,
    A_PRMODECONT = 0x1a,
    A_SCISSOR_1 = 0x40,
    A_DTHE = 0x45,
    A_COLCLAMP = 0x46,
    A_TEST_1 = 0x47,
    A_FRAME_1 = 0x4c,
    A_ZBUF_1 = 0x4e,
    A_BITBLTBUF = 0x50,
    A_TRXPOS = 0x51,
    A_TRXREG = 0x52,
    A_TRXDIR = 0x53,
};

// Field offsets in 64-bit words.
namespace DispEnv {
enum { PMODE = 0, SMODE2 = 1, DISPFB = 2, DISPLAY = 3, BGCOLOR = 4, SIZE = 5 };
}
namespace DrawEnv1 { // each register is followed by its A+D address word
enum { FRAME = 0, ZBUF = 2, XYOFFSET = 4, SCISSOR = 6, PRMODECONT = 8, COLCLAMP = 10, DTHE = 12, TEST = 14, SIZE = 16 };
}
namespace Clear {
enum { TESTA = 0, PRIM = 2, RGBAQ = 4, XYZ2A = 6, XYZ2B = 8, TESTB = 10, SIZE = 12 };
}
namespace DBuff {
enum { DISP0 = 0, DISP1 = 5, GIFTAG0 = 10, DRAW0 = 12, CLEAR0 = 28, GIFTAG1 = 40, DRAW1 = 42, CLEAR1 = 58 };
}
namespace LoadImage {
enum { GIFTAG0 = 0, BITBLTBUF = 2, TRXPOS = 4, TRXREG = 6, TRXDIR = 8, GIFTAG1 = 10 };
}

struct GParam {
    short inter_mode;
    short out_mode;
    short ff_mode;
    short version;
    int (*vsc_func)(int);
    int vsc_id;
};

GParam g_gparam = { 1, 2, 1, 3, nullptr, 0 };

inline u64 giftag_lo(u64 nloop, u64 eop, u64 flg, u64 nreg)
{
    return nloop | (eop << 15) | (flg << 58) | (nreg << 60);
}

void set_ad(u64* p, int index, int addr, u64 value)
{
    p[index] = value;
    p[index + 1] = static_cast<u64>(addr);
}

u64 gs_xyz(u64 x, u64 y, u64 z)
{
    return x | (y << 16) | (z << 32);
}

// VBLANK bookkeeping shared by the host loop and sceGsSyncV (written in the vblank's post).
std::atomic<uint64_t> g_vblank_count;
std::atomic<int> g_field;

} // namespace

// ---- host interface ----

namespace ps2 {

void vblank(bool wake_timers)
{
    // The interrupt handlers first, then a thread waiting for the vblank (sceGsSyncV) sees it: as
    // on the PS2, where the handlers preempt it. (Seeing it first raced the handlers' work, the
    // game's frame counter frameRateCnt, against the code that reads it.) The waiting thread is
    // on the game's host thread, which delivers the posted handlers before it looks again.
    static bool hooked = [] {
        kernel_set_vblank_hook([] {
            g_field = gs::field_flip();
            g_vblank_count++; // seen by sceGsSyncV once the handlers have run
        });
        return true;
    }();
    (void)hooked;
    gs::vsync();
    kernel_post_vblank(wake_timers);
}

} // namespace ps2

// ---- libgraph ----

extern "C" {

void* sceGsGetGParam(void)
{
    return &g_gparam;
}

void sceGsResetGraph(short mode, short inter, short omode, short ffmode)
{
    ps2::dma_wait_idle("ResetGraph");
    if (mode == 0 || mode == 5) {
        if (mode == 0) {
            gs::reset();
            // GS revision 0x1b: newer than version 1, so circuit 2 is used.
            gs::write_priv(gs::CSR, 0x1bull << 16);
            if (g_gparam.vsc_func) {
                DisableIntc(INTC_VBLANK_S);
                RemoveIntcHandler(INTC_VBLANK_S, g_gparam.vsc_id);
                g_gparam.vsc_func = nullptr;
                g_gparam.vsc_id = 0;
            }
        }
        g_gparam.inter_mode = inter;
        g_gparam.out_mode = omode;
        g_gparam.ff_mode = ffmode != 0;
        g_gparam.version = static_cast<short>((gs::read_priv(gs::CSR) >> 16) & 0xff);
    }
}

void sceGsResetPath(void)
{
    ps2::dma_wait_idle("ResetPath");
}

int sceGsSyncPath(int, unsigned short)
{
    ps2::dma_wait_idle("SyncPath");
    ps2::kernel_poll(); // a finished chain's handler, which may start the next (the game's wait loops on it)
    return 0; // the started display lists have finished
}

// The SDK's VSync() polls the interrupt status: the calling thread keeps the EE (no other
// thread runs) until the vblank, delivering interrupts meanwhile.
int g_syncv_calls;    // for the --frames report
double g_syncv_ms;     // time spent waiting for vblank
std::atomic<int> g_in_syncv; // the game waits in sceGsSyncV now (clock.h: a deterministic run's pacing)
int sceGsSyncV(int)
{
    auto t0 = std::chrono::steady_clock::now();
    __atomic_add_fetch(&g_syncv_calls, 1, __ATOMIC_RELEASE);
    uint64_t start = g_vblank_count;
    g_in_syncv = 1;
    ps2::notify_frame_end();
    ps2::kernel_wait_until([](void* p) { return g_vblank_count != *static_cast<uint64_t*>(p) || ps2::kernel_exited(); }, &start);
    g_in_syncv = 0;
    auto waited = std::chrono::steady_clock::now() - t0;
    g_syncv_ms += std::chrono::duration<double, std::milli>(waited).count();
    ps2::perf::add(ps2::perf::counters().ee_vsync_wait_ns, static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(waited).count()));
    return g_gparam.inter_mode == 1 ? g_field.load() : 1;
}

int (*sceGsSyncVCallback(int (*func)(int)))(int)
{
    int (*previous)(int) = g_gparam.vsc_func;
    if (previous) {
        DisableIntc(INTC_VBLANK_S);
        RemoveIntcHandler(INTC_VBLANK_S, g_gparam.vsc_id);
        g_gparam.vsc_id = 0;
        g_gparam.vsc_func = nullptr;
    }
    if (func) {
        g_gparam.vsc_func = func;
        g_gparam.vsc_id = AddIntcHandler(INTC_VBLANK_S, func, -1);
        EnableIntc(INTC_VBLANK_S);
    }
    return previous;
}

void sceGsPutDispEnv(void* env)
{
    if (!render::vk_active()) {
        ps2::dma_wait_idle("PutDispEnv");
    }
    const u64* e = static_cast<const u64*>(env);
    gs::write_priv(gs::PMODE, e[DispEnv::PMODE]);
    gs::write_priv(gs::SMODE2, e[DispEnv::SMODE2]);
    gs::write_priv(gs::DISPFB2, e[DispEnv::DISPFB]);
    gs::write_priv(gs::DISPLAY2, e[DispEnv::DISPLAY]);
    gs::write_priv(gs::BGCOLOR, e[DispEnv::BGCOLOR]);
}

int sceGsPutDrawEnv(void* giftag)
{
    ps2::dma_wait_idle("PutDrawEnv");
    const u64* tag = static_cast<const u64*>(giftag);
    gs::gif_transfer(tag, (tag[0] & 0x7fff) + 1);
    gs::gif_path_end(3);
    return 0;
}

short sceGszbufaddr(short psm, short width, short height)
{
    int pages_wide = (width + 63) / 64;
    int pages_high = (psm & 2) ? (height + 63) / 64 : (height + 31) / 32;
    if (g_gparam.inter_mode == 1 && g_gparam.ff_mode == 0) {
        return static_cast<short>(pages_wide * pages_high);
    }
    return static_cast<short>(pages_wide * pages_high * 2);
}

void sceGsSetDefDispEnv(void* disp, short psm, short w, short h, short dx, short dy)
{
    u64* d = static_cast<u64*>(disp);
    d[DispEnv::PMODE] = 0x66;
    d[DispEnv::SMODE2] = g_gparam.inter_mode ? (g_gparam.ff_mode ? 3 : 1) : 2;
    d[DispEnv::DISPFB] = (static_cast<u64>(psm & 0xf) << 15) | (static_cast<u64>(((w + 63) >> 6) & 63) << 9);
    // NTSC (2) and PAL (3) differ only in their display-window origin.
    int ox;
    int oy;
    if (g_gparam.out_mode == 2) {
        ox = 0x27c;
        oy = g_gparam.inter_mode == 1 ? 0x32 : 0x19;
    }
    else if (g_gparam.out_mode == 3) {
        ox = 0x290;
        oy = g_gparam.inter_mode == 1 ? 0x48 : 0x24;
    }
    else {
        ps2_log("[libgraph] sceGsSetDefDispEnv: unsupported display mode %d", g_gparam.out_mode);
        d[DispEnv::BGCOLOR] = 0;
        return;
    }
    int q = (w + 0x9ff) / w;
    int lines = (g_gparam.inter_mode == 1 && g_gparam.ff_mode) ? h * 2 : h;
    d[DispEnv::DISPLAY] = (static_cast<u64>(q - 1) << 23) | (static_cast<u64>(q * w - 1) << 32) | ((static_cast<u64>(dx * q + ox)) & 0xfff)
        | (static_cast<u64>(lines - 1) << 44) | (static_cast<u64>((dy + oy) & 0xfff) << 12);
    d[DispEnv::BGCOLOR] = 0;
}

int sceGsSetDefDrawEnv(void* env, short psm, short w, short h, short ztest, short zpsm)
{
    u64* d = static_cast<u64*>(env);
    set_ad(d, DrawEnv1::FRAME, A_FRAME_1, (static_cast<u64>(((w + 63) >> 6) & 63) << 16) | (static_cast<u64>(psm & 15) << 24));
    set_ad(d, DrawEnv1::ZBUF, A_ZBUF_1, static_cast<u64>(sceGszbufaddr(psm, w, h)) | (static_cast<u64>(zpsm & 15) << 24) | (static_cast<u64>(ztest == 0) << 32));
    set_ad(d, DrawEnv1::XYOFFSET, A_XYOFFSET_1, ((0x800ull - (w >> 1)) << 4) | (((0x800ull - (h >> 1)) << 4) << 32));
    set_ad(d, DrawEnv1::SCISSOR, A_SCISSOR_1, (static_cast<u64>(w - 1) << 16) | (static_cast<u64>(h - 1) << 48));
    set_ad(d, DrawEnv1::PRMODECONT, A_PRMODECONT, 1);
    set_ad(d, DrawEnv1::COLCLAMP, A_COLCLAMP, 1);
    set_ad(d, DrawEnv1::DTHE, A_DTHE, (psm & 2) ? 1 : 0);
    set_ad(d, DrawEnv1::TEST, A_TEST_1, (1ull << 16) | (static_cast<u64>(ztest ? (ztest & 3) : 1) << 17));
    return 8;
}

int sceGsSetDefClear(void* clear, short ztest, short x, short y, short w, short h, unsigned char r, unsigned char g, unsigned char b, unsigned char a, unsigned int z)
{
    u64* c = static_cast<u64*>(clear);
    set_ad(c, Clear::TESTA, A_TEST_1, 0x30000);
    set_ad(c, Clear::PRIM, A_PRIM, 6); // sprite
    set_ad(c, Clear::RGBAQ, A_RGBAQ, r | (g << 8) | (b << 16) | (static_cast<u64>(a) << 24) | (0x3f800000ull << 32));
    set_ad(c, Clear::XYZ2A, A_XYZ2, gs_xyz(static_cast<u64>(x << 4), static_cast<u64>(y << 4), z));
    set_ad(c, Clear::XYZ2B, A_XYZ2, gs_xyz(static_cast<u64>((x + w) << 4), static_cast<u64>((y + h) << 4), z));
    set_ad(c, Clear::TESTB, A_TEST_1, ztest ? ((static_cast<u64>(ztest & 3) << 17) | 0x10000) : 0x30000);
    return 6;
}

void sceGsSetDefDBuff(void* dbuff, short psm, short w, short h, short ztest, short zpsm, short clear)
{
    u64* db = static_cast<u64*>(dbuff);
    sceGsSetDefDispEnv(db + DBuff::DISP0, psm, w, h, 0, 0);
    sceGsSetDefDispEnv(db + DBuff::DISP1, psm, w, h, 0, 0);
    sceGsSetDefDrawEnv(db + DBuff::DRAW0, psm, w, h, ztest, zpsm);
    sceGsSetDefDrawEnv(db + DBuff::DRAW1, psm, w, h, ztest, zpsm);
    if (clear) {
        sceGsSetDefClear(db + DBuff::CLEAR0, ztest, 0x800 - (w >> 1), 0x800 - (h >> 1), w, h, 0, 0, 0, 0, 0);
        sceGsSetDefClear(db + DBuff::CLEAR1, ztest, 0x800 - (w >> 1), 0x800 - (h >> 1), w, h, 0, 0, 0, 0, 0);
    }
    u64 tag = giftag_lo(clear ? 14 : 8, 1, 0, 1);
    db[DBuff::GIFTAG0] = tag;
    db[DBuff::GIFTAG0 + 1] = 0xe; // REGS0 = A+D
    db[DBuff::GIFTAG1] = tag;
    db[DBuff::GIFTAG1 + 1] = 0xe;
    short zbuf = sceGszbufaddr(psm, w, h);
    if ((g_gparam.inter_mode == 1 && g_gparam.ff_mode == 1) || g_gparam.inter_mode == 0) {
        // Second buffer lives right after the first: DISPFB.FBP and FRAME.FBP are bits 0-8.
        u64 fbp = static_cast<u64>(zbuf >> 1) & 0x1ff;
        db[DBuff::DISP1 + DispEnv::DISPFB] = (db[DBuff::DISP1 + DispEnv::DISPFB] & ~0x1ffull) | fbp;
        db[DBuff::DRAW0 + DrawEnv1::FRAME] = (db[DBuff::DRAW0 + DrawEnv1::FRAME] & ~0x1ffull) | fbp;
    }
}


int g_swap_count; // game frames, for the --frames report
long g_host_frame; // host frames (main loop), for debug triggers

int sceGsSwapDBuff(void* dbuff, int id)
{
    g_swap_count++;
    ps2::perf::add(ps2::perf::counters().game_frames, 1);
    ps2::census::frame();
    ps2::debug_save_poll();
    imoq_party_poll();
    imoq_appearance_poll();
    imoq_drain_poll();
    imoq_debug_items_poll();
    ps2::ui_state_poll(); // (UI mods' snapshot, while they draw: port/ps2/ui_state.cpp)
    // IMOQ_HASH_SWAPS=a,b,...: logs a hash of EE RAM at those game frames (determinism checks).
    static const char* hash_swaps = std::getenv("IMOQ_HASH_SWAPS");
    if (hash_swaps) {
        for (const char* p = hash_swaps; *p;) {
            if (std::atoi(p) == g_swap_count) {
                const uint64_t* m = reinterpret_cast<const uint64_t*>(ps2::ee_ram());
                uint64_t h = 0xcbf29ce484222325ull;
                for (size_t i = 0; i < ps2::ee_ram_size() / 8; i++) {
                    h = (h ^ m[i]) * 0x100000001b3ull;
                }
                ps2_log("[hash] game frame %d: EE RAM %016llx", g_swap_count, static_cast<unsigned long long>(h));
            }
            while (*p && *p != ',') {
                p++;
            }
            if (*p == ',') {
                p++;
            }
        }
    }
    u64* db = static_cast<u64*>(dbuff);
    id &= 1;
    sceGsPutDispEnv(db + (id ? DBuff::DISP1 : DBuff::DISP0));
    return sceGsPutDrawEnv(db + (id ? DBuff::GIFTAG1 : DBuff::GIFTAG0));
}

void sceGsSetHalfOffset(void* draw, short centerx, short centery, short halfoff)
{
    u64* d = static_cast<u64*>(draw);
    u64 scissor = d[DrawEnv1::SCISSOR];
    u64 scax1 = (scissor >> 16) & 0x7ff;
    u64 scay1 = (scissor >> 48) & 0x7ff;
    u64 x = (static_cast<u64>(centerx) - (scax1 + 1) / 2) << 4;
    u64 y = static_cast<u64>(centery) - (scay1 + 1) / 2;
    u64 packed_y = halfoff ? (((y << 4) + 8) << 32) : (y << 36);
    d[DrawEnv1::XYOFFSET] = x | packed_y;
}

int sceGsSetDefLoadImage(void* image, short dbp, short dbw, short dpsm, short x, short y, short w, short h)
{
    u64* lp = static_cast<u64*>(image);
    int qwc = 0;
    switch (dpsm) {
    case 0x00:
    case 0x30:
        qwc = (w * h) >> 2;
        break;
    case 0x01:
    case 0x31:
        qwc = (w * h * 3) >> 4;
        break;
    case 0x02:
    case 0x0a:
    case 0x32:
    case 0x3a:
        qwc = (w * h) >> 3;
        break;
    case 0x13:
    case 0x1b:
        qwc = (w * h) >> 4;
        break;
    case 0x14:
    case 0x24:
    case 0x2c:
        qwc = (w * h) >> 5;
        break;
    }
    if (qwc > 0x7fff) {
        ps2_log("[libgraph] sceGsSetDefLoadImage: too big size");
        return 0;
    }
    lp[LoadImage::GIFTAG0] = giftag_lo(4, 0, 0, 1);
    lp[LoadImage::GIFTAG0 + 1] = 0xe;
    set_ad(lp, LoadImage::BITBLTBUF, A_BITBLTBUF, (static_cast<u64>(dbp) << 32) | (static_cast<u64>(dbw) << 48) | (static_cast<u64>(dpsm) << 56));
    set_ad(lp, LoadImage::TRXPOS, A_TRXPOS, (static_cast<u64>(x) << 32) | (static_cast<u64>(y) << 48));
    set_ad(lp, LoadImage::TRXREG, A_TRXREG, static_cast<u64>(w) | (static_cast<u64>(h) << 32));
    set_ad(lp, LoadImage::TRXDIR, A_TRXDIR, 0);
    lp[LoadImage::GIFTAG1] = giftag_lo(static_cast<u64>(qwc), 1, 2, 0);
    lp[LoadImage::GIFTAG1 + 1] = 0;
    return 6;
}

} // extern "C"
void gs_upload_by_identity(const void* key, const void* data, unsigned int qwc, uint64_t bitbltbuf, uint64_t trxreg); // render_native.cpp
extern "C" {

int sceGsExecLoadImage(void* image, u128* src)
{
    ps2::dma_wait_idle("ExecLoadImage");
    const u64* lp = static_cast<const u64*>(image);
    uint32_t qwc = static_cast<uint32_t>(lp[LoadImage::GIFTAG1] & 0x7fff);
    if (render::vk_active() && qwc != 0) {
        render::capture_tex_upload(src, src, qwc, lp[LoadImage::BITBLTBUF], lp[LoadImage::TRXPOS], lp[LoadImage::TRXREG]);
        return 0;
    }
    // With the GPU renderer drawing alone, an upload to the rectangle's corner goes by identity, as
    // the texture records do (the game loads fonts and images this way).
    if (gs::identity_uploads() && lp[LoadImage::TRXPOS] == 0 && qwc != 0) {
        gs_upload_by_identity(src, src, qwc, lp[LoadImage::BITBLTBUF], lp[LoadImage::TRXREG]);
        return 0;
    }
    // The setup packet and the IMAGE tag (6 quadwords), then the pixel data.
    gs::gif_transfer(lp, 6);
    gs::gif_transfer(src, qwc);
    gs::gif_path_end(3);
    return 0;
}

} // extern "C"

namespace ps2 {
int syncv_count()
{
    return __atomic_load_n(&g_syncv_calls, __ATOMIC_ACQUIRE);
}
bool game_waits_for_vblank()
{
    return g_in_syncv.load() != 0;
}
} // namespace ps2
