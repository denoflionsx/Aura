// Built-in EE program used when the game isn't compiled in (IMOQ_BUILD_GAME=OFF).
// It exercises the replacement layer the way the game does: kernel threads and
// semaphores, VU0 math, libgraph double buffering, and GIF DMA, then animates a
// sprite so the window shows the whole path works. With a disc image it also
// reads SYSTEM.CNF through libcdvd.
#include "ps2/game_hooks.h"
#include "ps2/iop.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/timestep.h"
#include "ps2/ui_state.h"
#include "ps2/vu.h"
#include "pc_timestep.h"
#include "pc_vk_render.h"

#include "eekernel.h"
#include "libcdvd.h"
#include "libdma.h"
#include "libvu0.h"
#include "sif.h"
#include "sifdev.h"
#include "system/sysdl.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

// libgraph / libgifpk entry points, declared without the decomp's headers
// (see port/ps2/libgraph.cpp for why).
extern "C" {
void sceGsResetGraph(short mode, short inter, short omode, short ffmode);
void sceGsSetDefDBuff(void* db, short psm, short w, short h, short ztest, short zpsm, short clear);
int sceGsSwapDBuff(void* db, int id);
int sceGsSyncV(int mode);

}

// net_valid.cpp's, from the game: here there are no mods' weapons.
bool PC_AddedWeaponKnown(int, int)
{
    return false;
}

namespace {

int g_failures;

void check(bool ok, const char* what)
{
    if (!ok) {
        g_failures++;
        ps2_log("[selftest] FAIL: %s", what);
    }
}

bool near(float a, float b)
{
    return std::fabs(a - b) < 1e-4f;
}

void test_vu0()
{
    sceVu0FMATRIX m;
    sceVu0FVECTOR v = { 1, 0, 0, 1 };
    sceVu0FVECTOR out;
    sceVu0UnitMatrix(m);
    sceVu0RotMatrixZ(m, m, 3.14159265f / 2);
    sceVu0ApplyMatrix(out, m, v);
    check(near(out[0], 0) && near(out[1], 1) && near(out[3], 1), "RotMatrixZ(90deg) maps +X to +Y");

    sceVu0FVECTOR t = { 10, 20, 30, 0 };
    sceVu0FMATRIX inv;
    sceVu0TransMatrix(m, m, t);
    sceVu0InversMatrix(inv, m);
    sceVu0ApplyMatrix(out, m, v);
    sceVu0ApplyMatrix(out, inv, out);
    check(near(out[0], 1) && near(out[1], 0) && near(out[2], 0), "InversMatrix undoes a rigid transform");

    sceVu0FVECTOR a = { 3, 0, 4, 7 };
    sceVu0Normalize(out, a);
    check(near(out[0], 0.6f) && near(out[2], 0.8f) && out[3] == 0.0f, "Normalize clears w");
}

void Test_Sound_Transfer()
{
    const uint32_t samples[] = { 0x12345678, 0x9abcdef0 };
    const int address = sceSifAllocIopHeap(sizeof(samples));
    check(address >= 0, "allocate an IOP buffer");
    if (address < 0) {
        return;
    }
    sceSifDmaData transfer { samples, static_cast<unsigned int>(address), sizeof(samples), 0 };
    check(sceSifSetDma(&transfer, 1) != 0, "start sound DMA");
    check(std::memcmp(ps2::iop_ram() + address, samples, sizeof(samples)) == 0, "sound DMA preserves a host stack pointer");
    check(sceSifFreeIopHeap(address) == 0, "free the IOP buffer");
    check(sceSifFreeIopHeap(address) < 0, "reject a double free");
    check(sceSifAllocIopHeap(UINT32_MAX) < 0, "reject overflowing IOP allocations");
}

void Test_Packet_Links()
{
    auto* tags = static_cast<sceDmaTag*>(ps2::guest_alloc(6 * sizeof(sceDmaTag), 16));
    std::memset(tags, 0, 6 * sizeof(sceDmaTag));
    tags[0].id = 0x50;
    tags[0].qwc = 1;
    tags[0].next = &tags[1];
    tags[2].id = 0x20;
    tags[2].next = &tags[5];
    tags[3].id = 0x10;
    tags[4].id = 0x20;
    tags[5].id = 0x70;
    Insert_Packets_After(tags, &tags[3], &tags[4]);
    check(tags[0].next == &tags[1], "preserve the DMA call target");
    check(tags[2].next == &tags[3] && tags[4].next == &tags[5], "splice packets after the payload");
}

void Test_VU_Multiply()
{
    ps2::vu::Vu unit;
    ps2::vu::reset(unit);
    // MUL.xyz VF3, VF1, VF2 followed by the end delay slot.
    constexpr uint32_t multiply = 0xC0000000u | (14 << 21) | (2 << 16) | (1 << 11) | (3 << 6) | 0x2a;
    constexpr uint32_t program[] = { 0, multiply, 0, 0x800002ff };
    std::memcpy(unit.micro, program, sizeof(program));
    unit.vf[1].u[0] = 0x00800000;
    unit.vf[1].u[1] = 0x80000001;
    unit.vf[1].u[2] = 0x7f800000;
    unit.vf[2] = { { 0.5f, 1.0f, 2.0f, 0.0f } };
    unit.vf[3].f[3] = 42.0f;
    ps2::vu::run(unit, 0);
    const auto& result = unit.vf[3];
    check(result.u[0] == 0 && result.u[1] == 0x80000000u, "VU flushes subnormals to signed zero");
    check(result.u[2] == 0x7f7fffffu && result.f[3] == 42.0f, "VU clamps overflow and preserves masked lanes");
    check(unit.mac == 0x284c, "VU MAC flags retain lane order");
}

// ---- threads ----

int g_sema;
int g_order[8];
int g_order_len;

void worker(void*)
{
    for (int i = 0; i < 3; i++) {
        WaitSema(g_sema);
        g_order[g_order_len++] = 100 + i;
    }
}

void test_threads()
{
    SemaParam sp = {};
    sp.initCount = 0;
    sp.maxCount = 8;
    g_sema = CreateSema(&sp);

    ThreadParam tp = {};
    tp.entry = worker;
    tp.initPriority = 0; // higher than main's 1: runs as soon as it's ready
    tp.stackSize = 0x1000;
    tp.stack = ps2::guest_alloc(0x1000);
    int tid = CreateThread(&tp);
    StartThread(tid, nullptr);
    for (int i = 0; i < 3; i++) {
        g_order[g_order_len++] = i;
        SignalSema(g_sema); // preempts: the worker logs before we continue
    }
    const int expected[] = { 0, 100, 1, 101, 2, 102 };
    check(g_order_len == 6 && std::memcmp(g_order, expected, sizeof(expected)) == 0, "semaphore hand-off follows EE priorities");
}

void test_cdvd()
{
    sceCdlFILE file;
    if (!sceCdSearchFile(&file, "\\SYSTEM.CNF;1")) {
        ps2_log("[selftest] no disc image (or no SYSTEM.CNF); skipping CDVD test");
        return;
    }
    char* buf = static_cast<char*>(ps2::guest_alloc(2048));
    check(sceCdRead(file.lsn, 1, buf, nullptr) == 1, "sceCdRead SYSTEM.CNF");
    buf[file.size < 2047 ? file.size : 2047] = '\0';
    ps2_log("[selftest] SYSTEM.CNF:\n%s", buf);
}

void test_timestep()
{
    // First-frame priming (!has_prev) starts cleanly at 1 nominal tick.
    {
        ps2::TimestepState st;
        ps2::timestep_step(st, 0.0, 2, true);
        check(st.active && near(st.dt_scale, 1.0f) && st.fixed_ticks == 1 && st.vblank_ticks == 2, "first dynamic frame primes to 1 nominal tick");
    }

    const double rates[] = { 20.0, 30.0, 60.0, 120.0, 144.0, 240.0 };
    for (int fr = 1; fr <= 2; fr++) {
        for (double hz : rates) {
            ps2::TimestepState st;
            st.has_prev = true;
            const int frames = static_cast<int>(hz * 10.0 + 0.5);
            const double dt = 1.0 / hz;
            int total_fixed = 0;
            int total_vblank = 0;
            double total_dt_scale = 0.0;
            bool phase_ok = true;
            double time_prev = 0.0;
            for (int f = 0; f < frames; f++) {
                ps2::timestep_step(st, dt, fr, true);
                total_fixed += st.fixed_ticks;
                total_vblank += st.vblank_ticks;
                total_dt_scale += st.dt_scale;
                // Tick count + phase is game time in ticks: it never goes back.
                const double time_now = static_cast<double>(st.fixed_tick_count) + st.tick_phase;
                if (st.tick_phase < 0.0f || st.tick_phase >= 1.0f || time_now < time_prev - 1e-4) {
                    phase_ok = false;
                }
                time_prev = time_now;
            }
            check(phase_ok, "timestep tick_phase stays in [0,1) and tick count + phase never goes back");
            const double expected_fixed = 10.0 * ps2::kNtscFieldHz / static_cast<double>(fr);
            const double expected_vblank = 10.0 * ps2::kNtscFieldHz;
            check(std::fabs(total_fixed - expected_fixed) <= 1.5, "timestep fixed_ticks total matches 10s wall clock");
            check(std::fabs(total_vblank - expected_vblank) <= 1.5, "timestep vblank_ticks total matches 10s wall clock");
            check(std::fabs(total_dt_scale - expected_fixed) <= 0.5, "timestep dt_scale sum matches nominal frames");
        }
    }

    // Extreme dt spikes clamp cleanly.
    {
        ps2::TimestepState st;
        st.has_prev = true;
        ps2::timestep_step(st, 0.00001, 2, true);
        check(st.dt_scale > 0.0f && st.dt_scale < 0.05f && st.fixed_ticks <= 1, "tiny dt stays bounded");
        ps2::timestep_step(st, 5.0, 2, true);
        check(st.fixed_ticks >= 1 && st.fixed_ticks <= 4 && st.dt_scale <= 4.0f, "huge dt spike clamps fixed_ticks <= 4");
    }

    // Frame-rate 2 <-> 1 transition at 120 Hz preserves tick totals without drift.
    {
        ps2::TimestepState st;
        st.has_prev = true;
        const double dt = 1.0 / 120.0;
        int total_fixed = 0;
        int total_vblank = 0;
        for (int f = 0; f < 600; f++) {
            ps2::timestep_step(st, dt, 2, true);
            total_fixed += st.fixed_ticks;
            total_vblank += st.vblank_ticks;
        }
        for (int f = 0; f < 600; f++) {
            ps2::timestep_step(st, dt, 1, true);
            total_fixed += st.fixed_ticks;
            total_vblank += st.vblank_ticks;
        }
        const double expected_fixed = 5.0 * (ps2::kNtscFieldHz / 2.0) + 5.0 * ps2::kNtscFieldHz;
        const double expected_vblank = 10.0 * ps2::kNtscFieldHz;
        check(std::fabs(total_fixed - expected_fixed) <= 2.0, "frameRate 2->1 transition preserves fixed ticks");
        check(std::fabs(total_vblank - expected_vblank) <= 1.5, "frameRate 2->1 transition preserves vblank ticks");
    }

    // Disabled / deterministic mode is strictly 1:1 with PS2 frames.
    {
        ps2::TimestepState st;
        ps2::timestep_step(st, 0.004, 2, false);
        check(!st.active && st.dt_scale == 1.0f && st.fixed_ticks == 1 && st.vblank_ticks == 2 && st.tick_phase == 0.0f, "disabled mode returns exact 1:1 PS2 tick");
        ps2::timestep_step(st, 0.25, 1, false);
        check(!st.active && st.dt_scale == 1.0f && st.fixed_ticks == 1 && st.vblank_ticks == 1, "disabled mode frameRate=1 returns exact 1:1 PS2 tick");
    }

    // Exponential damping convergence identity: (1 - PC_DampFactor(k, 1/N))^N == 1 - k.
    const float ks[] = { 0.08f, 0.25f, 0.5f };
    const int ns[] = { 2, 4, 8 };
    for (float k : ks) {
        for (int n : ns) {
            float step = PC_DampFactor(k, 1.0f / static_cast<float>(n));
            float rem = std::pow(1.0f - step, static_cast<float>(n));
            check(near(rem, 1.0f - k), "PC_DampFactor preserves exponential decay across refresh rates");
        }
    }
}

// ---- graphics ----

uint64_t* put_ad(uint64_t* p, uint64_t addr, uint64_t value)
{
    p[0] = value;
    p[1] = addr;
    return p + 2;
}

// Builds a DMA "end" tag followed by a GIF A+D packet that draws two sprites.
void* build_frame_packet(uint64_t* pkt, int frame)
{
    const int x = 2048 - 320, y = 2048 - 112; // screen origin in GS primitive space
    int bx = static_cast<int>(320 + 200 * std::sin(frame * 0.05)) - 32;
    int by = 112 - 16;
    uint64_t* p = pkt + 2;
    uint64_t* giftag = p;
    p += 2;
    p = put_ad(p, 0x00, 6); // PRIM = sprite
    p = put_ad(p, 0x01, 0x80402010); // dark blue background
    p = put_ad(p, 0x05, static_cast<uint64_t>(x << 4) | (static_cast<uint64_t>(y << 4) << 16));
    p = put_ad(p, 0x05, static_cast<uint64_t>((x + 640) << 4) | (static_cast<uint64_t>((y + 224) << 4) << 16));
    p = put_ad(p, 0x01, 0x8000c0ff); // orange box
    p = put_ad(p, 0x05, static_cast<uint64_t>((x + bx) << 4) | (static_cast<uint64_t>((y + by) << 4) << 16));
    p = put_ad(p, 0x05, static_cast<uint64_t>((x + bx + 64) << 4) | (static_cast<uint64_t>((y + by + 32) << 4) << 16));
    uint64_t nloop = static_cast<uint64_t>((p - giftag - 2) / 2);
    giftag[0] = nloop | (1ull << 15) | (1ull << 60); // EOP, PACKED, NREG=1
    giftag[1] = 0xe;                                  // A+D
    uint64_t qwc = static_cast<uint64_t>((p - pkt - 2) / 2);
    pkt[0] = qwc | (7ull << 28); // DMA tag id "end"
    pkt[1] = 0;
    return pkt;
}

} // namespace

// The SDL test game has no skill or item tables.
extern "C" int imoq_ui_skill_info_get(int, imoq_ui_skill_info*)
{
    return 0;
}

extern "C" int imoq_ui_enemy_info_get(int, imoq_ui_enemy_info*)
{
    return 0;
}

extern "C" int imoq_ui_item_info_get(int, int, imoq_ui_item_info*)
{
    return 0;
}

int ps2_game_main()
{
    ps2_log("[selftest] starting");
    test_vu0();
    Test_VU_Multiply();
    Test_Sound_Transfer();
    Test_Packet_Links();
    test_threads();
    test_cdvd();
    test_timestep();
    ps2_log("[selftest] %s (%d failure%s)", g_failures ? "FAILED" : "passed", g_failures, g_failures == 1 ? "" : "s");

    sceGsResetGraph(0, 1, 2, 1); // interlaced NTSC, field mode
    alignas(16) static uint64_t dbuff[0x230 / 8];
    sceGsSetDefDBuff(dbuff, 0 /* PSMCT32 */, 640, 224, 0, 0, 1);

    uint64_t* pkt = static_cast<uint64_t*>(ps2::guest_alloc(1024, 16));
    sceDmaChan* gif = sceDmaGetChan(2);
    for (int frame = 0;; frame++) {
        int field = sceGsSyncV(0) ^ 1;
        sceGsSwapDBuff(dbuff, field);
        if (PC_VkActive()) {
            PC_VkBeginFrame(640, 224, 0xFF102040u);
        }
        sceDmaSend(gif, build_frame_packet(pkt, frame));
        if (PC_VkActive()) {
            PC_VkEndFrame();
        }
        if (const char* exit_after = std::getenv("IMOQ_SELFTEST_EXIT")) {
            if (frame >= std::atoi(exit_after)) {
                return g_failures ? 1 : 0;
            }
        }
    }
}

// The self test as the runtime's game (port/ps2/game_hooks.h): only its entry point; the game's
// other hooks it does without.
extern "C" void imoq_game_register(imoq_game_hooks* h)
{
    h->name = "self test";
    h->game_main = ps2_game_main;
}

