// libdma: the DMA controller, run synchronously on the calling thread.
// Channel 2 (GIF) feeds the GS directly; channels 0 and 1 feed the VIF units
// (port/ps2/vif.cpp), which run VU microprograms and forward DIRECT data to the GS.
#include "ps2/gs.h"
#include "ps2/kernel.h"
#include "ps2/memory.h"
#include "ps2/ps2.h"
#include "ps2/ps2_log.h"
#include "ps2/vif.h"

#include "libdma.h"
#include "pc_guest_ptr.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace {

enum Channel { VIF0 = 0, VIF1 = 1, GIF = 2, FROM_IPU = 3, TO_IPU = 4, SIF0 = 5, SIF1 = 6, SIF2 = 7, FROM_SPR = 8, TO_SPR = 9 };

sceDmaChan g_chan[10];
std::recursive_mutex g_mutex;

int channel_index(const sceDmaChan* d)
{
    for (int i = 0; i < 10; i++) {
        if (d == &g_chan[i]) {
            return i;
        }
    }
    return -1;
}

// A dedicated server (--server, docs/server.md) draws nothing: the GS's and VU1's work is dropped
// here, where everything drawn passes (GIF and VIF1, tags' VIF codes included). VIF0 stays: VU0
// can be game logic.
bool dropped(int ch)
{
    return (ch == GIF || ch == VIF1) && ps2::server_mode();
}

void deliver(int ch, const void* data, uint32_t qwc)
{
    if (!qwc) {
        return;
    }
    if (reinterpret_cast<uintptr_t>(data) < 0x10000) {
        // A tag pointing at address 0: on the PS2 that reads low (kernel) memory.
        PS2_UNIMPLEMENTED("DMA transfer from address 0 (skipped)");
        return;
    }
    if (dropped(ch)) {
        return;
    }
    switch (ch) {
    case GIF:
        gs::gif_transfer(data, qwc);
        break;
    case VIF0:
    case VIF1:
        ps2::vif::feed(ch, static_cast<const uint32_t*>(data), static_cast<size_t>(qwc) * 4, 0);
        break;
    default:
        PS2_UNIMPLEMENTED("DMA to channels other than VIF1/GIF");
        break;
    }
}

// Source-chain mode, starting at `tag`. Reports where the chain stopped the way the
// channel registers do: the last tag's low word (CHCR's TAG field is its top half) and
// MADR just past the data last transferred.
struct ChainEnd {
    uint32_t tag_lo = 0;
    const uint64_t* madr = nullptr;
};

// IMOQ_TRACE_DMA=1 logs every chain tag (debugging).
bool trace_dma()
{
    static const bool on = std::getenv("IMOQ_TRACE_DMA") != nullptr;
    return on;
}

ChainEnd run_chain(int ch, const uint64_t* tag, bool tte, bool tie)
{
    ps2::HostAllocScope host_alloc; // payload buffers belong to the host heap
    ps2::vif::BatchScope vif_batch;
    ChainEnd result;
    if (trace_dma()) {
        ps2_log("[dma] ch%d chain start %p", ch, static_cast<const void*>(tag));
    }
    const uint64_t* stack[2] = {};
    int sp = 0;
    for (int guard = 0; guard < 1 << 20; guard++) {
        uint64_t lo = tag[0];
        uint32_t qwc = static_cast<uint32_t>(lo & 0xffff);
        uint32_t id = static_cast<uint32_t>((lo >> 28) & 7);
        uint32_t addr = static_cast<uint32_t>((lo >> 32) & 0xfffffff0u);
        const uint64_t* data = tag + 2;
        const uint64_t* next = nullptr;
        bool end = false;
        if (trace_dma()) {
            ps2_log("[dma]   tag %p id %u qwc %u addr %08x irq %u", static_cast<const void*>(tag), id, qwc, addr, static_cast<unsigned>((lo >> 31) & 1));
        }

        if (tte && (ch == VIF0 || ch == VIF1) && !dropped(ch)) {
            // With TTE, the upper 64 bits of the tag are VIF codes (often starting a
            // command whose data is this tag's transfer).
            ps2::vif::feed(ch, reinterpret_cast<const uint32_t*>(tag) + 2, 2, 2);
        }
        switch (id) {
        case 0: // refe
            data = static_cast<const uint64_t*>(ps2::dma_address_to_host(addr));
            end = true;
            break;
        case 1: // cnt
            next = data + qwc * 2;
            break;
        case 2: // next
            next = static_cast<const uint64_t*>(ps2::dma_address_to_host(addr));
            break;
        case 3: // ref
        case 4: // refs
            data = static_cast<const uint64_t*>(ps2::dma_address_to_host(addr));
            next = tag + 2;
            break;
        case 5: // call
            if (sp < 2) {
                stack[sp++] = data + qwc * 2;
            }
            next = static_cast<const uint64_t*>(ps2::dma_address_to_host(addr));
            break;
        case 6: // ret
            if (sp > 0) {
                next = stack[--sp];
            }
            else {
                end = true;
            }
            break;
        default: // end
            end = true;
            break;
        }
        deliver(ch, data, qwc);
        result.tag_lo = static_cast<uint32_t>(lo);
        result.madr = qwc ? data + qwc * 2 : data;
        bool irq = (lo >> 31) & 1;
        if (end || reinterpret_cast<uintptr_t>(next) < 0x10000 || (irq && tie)) {
            return result;
        }
        tag = next;
    }
    ps2_log("[dma] channel %d: chain did not terminate", ch);
    return result;
}

} // namespace

sceDmaChan* sceDmaGetChan(int id)
{
    return id >= 0 && id < 10 ? &g_chan[id] : nullptr;
}

void sceDmaSend(sceDmaChan* d, void* tag)
{
    int ch = channel_index(d);
    if (ch < 0) {
        return;
    }
    ps2::dma_wait_idle("sceDmaSend"); // runs here, after any display list already started
    {
        std::lock_guard<std::recursive_mutex> lock(g_mutex);
        if (!tag || !ps2::is_dma_addressable(tag)) {
            ps2_log("[dma] invalid tag %p (expected guest memory below 256 MiB)", tag);
            return;
        }
        // sceDmaSend always starts the channel in source-chain mode.
        run_chain(ch, static_cast<const uint64_t*>(tag), d->chcr.TTE, d->chcr.TIE);
        if (ch == GIF) {
            gs::gif_path_end(3);
        }
        d->chcr.STR = 0;
    }
    ps2::raise_dmac(ch);
}

int sceDmaReset(int)
{
    ps2::dma_wait_idle("sceDmaReset");
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    std::memset(g_chan, 0, sizeof(g_chan));
    ps2::vif::reset();
    return 0;
}

namespace ps2 {

DmaChainEnd dma_run_chain(int channel, uint32_t tadr, bool tte, bool tie)
{
    DmaChainEnd out;
    if (channel < 0 || channel >= 10) {
        return out;
    }
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    ChainEnd end = run_chain(channel, static_cast<const uint64_t*>(dma_address_to_host(tadr)), tte, tie);
    if (channel == GIF) {
        gs::gif_path_end(3);
    }
    out.tag_lo = end.tag_lo;
    out.madr = PC_Guest_Address(end.madr);
    return out;
}

} // namespace ps2
