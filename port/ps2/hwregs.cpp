// Memory-mapped EE hardware registers the game touches directly (IMOQ_Decomp's
// system.cpp and mpeg.cpp reach them through PC_HW_REG proxies under PC_PORT).
//
//   0x10000000  timer 0            counts H-blanks from host time
//   0x10002000  IPU                idle; libmpeg.cpp reads channel 4 (ipu_dma_pull)
//   0x10008000+ DMA channels       CHCR/MADR/QWC/TADR; starting a chain runs it now
//   0x1000E000  DMAC control       D_CTRL, D_STAT (interrupt status/mask)
//   0x1000F520  D_ENABLER/W        stored
//   0x12000000  GS privileged      forwarded to the GS model
#include "ps2/gs.h"
#include "ps2/kernel.h"
#include "ps2/memory.h"
#include "ps2/clock.h"
#include "ps2/ps2.h"
#include "ps2/perf.h"
#include "ps2/ps2_log.h"
#include "render/scene_capture.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <deque>
#include <map>
#include <string>
#include <mutex>
#include <thread>
#ifndef _WIN32
#include <pthread.h>
#endif

namespace {

typedef unsigned long long u64;

std::recursive_mutex g_mutex;

// ---- timer 0 ----

constexpr double kHblankHz = 15734.26; // NTSC
// When timer 0 read 0, on the runtime's clock (clock.h: virtual in a deterministic run), set on first use.
std::chrono::steady_clock::time_point g_t0_base;
bool g_t0_started;

std::chrono::steady_clock::time_point t0_now()
{
    auto now = ps2::clock_now();
    if (!g_t0_started) {
        g_t0_started = true;
        g_t0_base = now;
    }
    return now;
}
uint32_t g_t0_mode;

uint32_t t0_count()
{
    double s = std::chrono::duration<double>(t0_now() - g_t0_base).count();
    return static_cast<uint32_t>(s * kHblankHz) & 0xFFFF;
}

// ---- DMA ----

struct Channel {
    uint32_t chcr, madr, qwc, tadr;
};

constexpr uint32_t kChannelBase[10] = {
    0x10008000, 0x10009000, 0x1000A000, 0x1000B000, 0x1000B400,
    0x1000C000, 0x1000C400, 0x1000C800, 0x1000D000, 0x1000D400,
};
Channel g_chan[10];
uint32_t g_dctrl;
uint32_t g_dstat; // low 16: channel interrupt status; high 16: mask
uint32_t g_denable;

int channel_of(uint32_t addr, uint32_t* offset)
{
    for (int i = 0; i < 10; i++) {
        if (addr >= kChannelBase[i] && addr < kChannelBase[i] + 0x100) {
            *offset = addr - kChannelBase[i];
            return i;
        }
    }
    return -1;
}

// The DMA thread: runs started chains in order. CHCR's STR bit stays set until the chain
// is done, then the channel interrupt is raised from this thread (as vblank interrupts
// are raised from the host loop). IMOQ_SYNC_DMA=1 runs chains on the caller instead.
struct DmaJob {
    int ch;
    uint32_t tadr, chcr;
};
std::mutex g_dma_m;
std::condition_variable g_dma_cv, g_dma_idle_cv;
std::deque<DmaJob> g_dma_jobs;
int g_dma_pending; // queued or running
std::thread::id g_dma_thread;
#ifndef _WIN32
pthread_t g_dma_pthread;
bool g_dma_pthread_set;
#endif

void finish_chain(int ch, const DmaJob& job, const ps2::DmaChainEnd& end)
{
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    Channel& c = g_chan[ch];
    c.madr = end.madr;
    c.tadr = end.madr;
    c.qwc = 0;
    // CHCR's TAG field holds the upper half of the last tag read.
    c.chcr = (job.chcr & 0xFFFF & ~0x100u) | (end.tag_lo & 0xFFFF0000u);
    g_dstat |= 1u << ch;
}

void dma_thread()
{
    ps2::host_tune_pacing_thread();
#ifndef _WIN32
    g_dma_pthread = pthread_self();
    g_dma_pthread_set = true;
#endif
    gs::parse_batching(true);
    for (;;) {
        DmaJob job;
        {
            std::unique_lock<std::mutex> lk(g_dma_m);
            g_dma_cv.wait(lk, [] { return !g_dma_jobs.empty(); });
            job = g_dma_jobs.front();
            ps2::HostAllocScope host; // (as pushed)
            g_dma_jobs.pop_front();
        }
        auto t0 = std::chrono::steady_clock::now();
        ps2::DmaChainEnd end = ps2::dma_run_chain(job.ch, job.tadr, (job.chcr >> 6) & 1, (job.chcr >> 7) & 1);
        gs::parse_flush(); // the chain's GS packets, before it reports done
        finish_chain(job.ch, job, end);
        ps2::perf::add(ps2::perf::counters().dma_busy_ns,
            static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count()));
        ps2::perf::add(ps2::perf::counters().dma_chains, 1);
        {
            // Done before its interrupt is delivered, as on the DMAC: a handler running now
            // (holding off interrupts) may wait for idle, e.g. the movie player's vblank
            // handler calls sceGsSyncPath.
            std::lock_guard<std::mutex> lk(g_dma_m);
            if (--g_dma_pending == 0) {
                g_dma_idle_cv.notify_all();
            }
        }
        ps2::raise_dmac(job.ch); // the handler may start the next chain
    }
}

bool async_dma()
{
    static const bool on = !std::getenv("IMOQ_SYNC_DMA") && !ps2::deterministic(); // (a deterministic run: no host thread in the game's timing)
    return on;
}

void start_channel(int ch)
{
    Channel& c = g_chan[ch];
    uint32_t mode = (c.chcr >> 2) & 3;
    if (ch == 1 || ch == 2) {
        if (mode == 1) {
            DmaJob job { ch, c.tadr, c.chcr };
            if (async_dma()) {
                // The queue's memory is the host's: a chain starts on an EE thread, whose allocations
                // go to the game heap, but the DMA thread frees the job, and a game-heap free there
                // races the game's own (it corrupted the heap: the title's attract loop starts many).
                ps2::HostAllocScope host;
                std::lock_guard<std::mutex> lk(g_dma_m);
                if (g_dma_thread == std::thread::id()) {
                    std::thread t(dma_thread);
                    g_dma_thread = t.get_id();
                    t.detach();
                }
                g_dma_jobs.push_back(job);
                g_dma_pending++;
                g_dma_cv.notify_one();
                return;
            }
            finish_chain(ch, job, ps2::dma_run_chain(ch, c.tadr, (c.chcr >> 6) & 1, (c.chcr >> 7) & 1));
        }
        else {
            PS2_UNIMPLEMENTED("DMA register start in normal/interleave mode");
            c.chcr &= ~0x100u;
            g_dstat |= 1u << ch;
        }
    }
    else if (ch == 4) {
        return; // to IPU: stays armed; the movie decoder pulls it (ipu_dma_pull)
    }
    else {
        // From IPU (3) and the rest: nothing consumes them.
        c.chcr &= ~0x100u;
        return;
    }
    ps2::raise_dmac(ch);
}

} // namespace

size_t ps2::ipu_dma_pull(uint8_t* dst, size_t max)
{
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    Channel& c = g_chan[4];
    size_t done = 0;
    while (done < max && (c.chcr & 0x100)) {
        if (c.qwc == 0) {
            uint32_t id = (c.chcr >> 28) & 7;
            if (id == 0 || id == 7) { // after REFE or END: the chain is done
                c.chcr &= ~0x100u;
                g_dstat |= 1u << 4;
                break;
            }
            const uint32_t* tag = static_cast<const uint32_t*>(ps2::dma_address_to_host(c.tadr));
            uint32_t lo = tag[0];
            uint32_t addr = tag[1];
            uint32_t qwc = lo & 0xFFFF;
            id = (lo >> 28) & 7;
            c.chcr = (c.chcr & 0xFFFF) | (lo & 0xFFFF0000u); // TAG: the tag's upper half
            switch (id) {
            case 1: // CNT: data follows the tag, the next tag follows the data
                c.madr = c.tadr + 16;
                c.tadr = c.madr + qwc * 16;
                break;
            case 2: // NEXT: data follows the tag, the next tag is at ADDR
                c.madr = c.tadr + 16;
                c.tadr = addr;
                break;
            case 3: // REF
            case 4: // REFS
            case 0: // REFE
                c.madr = addr;
                c.tadr += 16;
                break;
            case 7: // END: data follows the tag
                c.madr = c.tadr + 16;
                break;
            default:
                PS2_UNIMPLEMENTED("IPU DMA tag type");
                c.chcr &= ~0x100u;
                return done;
            }
            c.qwc = qwc;
            continue;
        }
        size_t n = std::min<size_t>(c.qwc, (max - done) / 16);
        if (n == 0) {
            break;
        }
        std::memcpy(dst + done, ps2::dma_address_to_host(c.madr), n * 16);
        done += n * 16;
        c.madr += static_cast<uint32_t>(n * 16);
        c.qwc -= static_cast<uint32_t>(n);
    }
    return done;
}

namespace {

// ---- GS privileged registers ----

bool gs_reg(uint32_t addr, int* reg)
{
    if (addr >= 0x12000000 && addr < 0x12000100) {
        *reg = static_cast<int>((addr - 0x12000000) >> 4);
        return true;
    }
    if (addr == 0x12001000) {
        *reg = gs::CSR;
        return true;
    }
    if (addr == 0x12001010) {
        *reg = gs::IMR;
        return true;
    }
    return false;
}

void unknown(const char* what, uint32_t addr)
{
    static uint32_t reported[64];
    static int count;
    for (int i = 0; i < count; i++) {
        if (reported[i] == addr) {
            return;
        }
    }
    if (count < 64) {
        reported[count++] = addr;
    }
    ps2_log("[hw] unhandled %s of register 0x%08X", what, addr);
}

} // namespace

extern "C" u64 pc_hw_read(unsigned int addr, int size)
{
    (void)size;
    int reg;
    uint32_t off;
    int ch;
    if (gs_reg(addr, &reg) && !render::vk_active()) {
        ps2::dma_wait_idle("GS read"); // GS state as of the end of the started display lists
    }
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    if (gs_reg(addr, &reg)) {
        return gs::read_priv(reg);
    }
    switch (addr) {
    case 0x10000000:
        return t0_count();
    case 0x10000010:
        return g_t0_mode;
    case 0x10002010: // IPU_CTRL: idle, no error
    case 0x10002020: // IPU_BP
    case 0x10002000:
        return 0;
    case 0x1000E000:
        return g_dctrl;
    case 0x1000E010:
        return g_dstat;
    case 0x1000F520:
        return g_denable;
    default:
        break;
    }
    if ((ch = channel_of(addr, &off)) >= 0) {
        switch (off) {
        case 0x00:
            return g_chan[ch].chcr;
        case 0x10:
            return g_chan[ch].madr;
        case 0x20:
            return g_chan[ch].qwc;
        case 0x30:
            return g_chan[ch].tadr;
        default:
            break;
        }
    }
    unknown("read", addr);
    return 0;
}

extern "C" void pc_hw_write(unsigned int addr, u64 value, int size)
{
    (void)size;
    int start = -1;
    {
        int greg;
        if (gs_reg(addr, &greg) && !render::vk_active()) {
            ps2::dma_wait_idle("GS write"); // ordered after the started display lists, as on the GS
        }
    }
    {
        std::lock_guard<std::recursive_mutex> lock(g_mutex);
        int reg;
        uint32_t off;
        int ch;
        uint32_t v = static_cast<uint32_t>(value);
        if (gs_reg(addr, &reg)) {
            if (reg == gs::CSR) {
                // Writing 1 clears an event bit; the revision and FIELD bits are read-only.
                gs::csr_clear(value & 0x1F);
            }
            else {
                gs::write_priv(reg, value);
            }
            return;
        }
        switch (addr) {
        case 0x10000000:
            g_t0_base = t0_now() - std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                std::chrono::duration<double>((v & 0xFFFF) / kHblankHz));
            return;
        case 0x10000010:
            g_t0_mode = v;
            return;
        case 0x10002000: // IPU_CMD
        case 0x10002010: // IPU_CTRL
            return;
        case 0x1000E000:
            g_dctrl = v;
            return;
        case 0x1000E010:
            // Low half: write 1 to clear status. High half: write 1 to toggle the mask.
            g_dstat = (g_dstat & ~(v & 0xFFFF)) ^ (v & 0xFFFF0000u);
            return;
        case 0x1000F590:
            g_denable = v;
            return;
        default:
            break;
        }
        if ((ch = channel_of(addr, &off)) >= 0) {
            switch (off) {
            case 0x00:
                g_chan[ch].chcr = v;
                if (v & 0x100) {
                    start = ch;
                }
                break;
            case 0x10:
                g_chan[ch].madr = v;
                break;
            case 0x20:
                g_chan[ch].qwc = v;
                break;
            case 0x30:
                g_chan[ch].tadr = v;
                break;
            default:
                unknown("write", addr);
                break;
            }
        }
        else {
            unknown("write", addr);
        }
    }
    if (start >= 0) {
        // The transfer raises an interrupt whose handler (on this thread, as interrupts
        // are delivered here) may write these registers again; the mutex is recursive.
        std::lock_guard<std::recursive_mutex> lock(g_mutex);
        start_channel(start);
    }
}

namespace ps2 {

std::map<std::string, std::pair<long, double>> g_dma_waits; // caller -> count, ms

void dma_wait_idle(const char* why)
{
    std::unique_lock<std::mutex> lk(g_dma_m);
    if (std::this_thread::get_id() == g_dma_thread || g_dma_pending == 0) {
        return;
    }
    auto t0 = std::chrono::steady_clock::now();
    g_dma_idle_cv.wait(lk, [] { return g_dma_pending == 0; });
    ps2::HostAllocScope host_alloc; // the map allocates; keep it off the game heap
    auto& w = g_dma_waits[why];
    w.first++;
    auto waited = std::chrono::steady_clock::now() - t0;
    w.second += std::chrono::duration<double, std::milli>(waited).count();
    ps2::perf::add(ps2::perf::counters().ee_dma_wait_ns, static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(waited).count()));
}

bool dma_host_thread(unsigned long* out)
{
#ifndef _WIN32
    if (g_dma_pthread_set) {
        *out = static_cast<unsigned long>(g_dma_pthread);
        return true;
    }
#endif
    (void)out;
    return false;
}

double dma_wait_ms()
{
    std::lock_guard<std::mutex> lk(g_dma_m);
    double ms = 0;
    for (const auto& [why, w] : g_dma_waits) {
        ms += w.second;
    }
    return ms;
}

void dma_dump_waits()
{
    std::lock_guard<std::mutex> lk(g_dma_m);
    for (const auto& [why, w] : g_dma_waits) {
        ps2_log("[dma] waited for the DMA thread in %s: %ld times, %.0f ms", why.c_str(), w.first, w.second);
    }
}

} // namespace ps2
