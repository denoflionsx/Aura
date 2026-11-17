// The IOP (I/O processor) side of the SDK. The PC port has no second processor: its
// work (disc, sound, memory card, pads) is done by the host, so the calls that manage
// the IOP itself succeed immediately. RPC services are replaced function by function.
#include "ps2/memory.h"
#include "ps2/iop.h"
#include "ps2/ps2_log.h"

#include "eetypes.h" // the SDK headers expect its types first
#include "sif.h"
#include "sifrpc.h"

#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <utility>

namespace {

std::mutex g_mutex;
std::map<unsigned int, ps2::RpcHandler> g_handlers;
std::map<unsigned int, sceSifServeData> g_servers; // one server record per bound service
std::set<std::pair<unsigned int, unsigned int>> g_reported;
// IOP heap addresses for sceSifAllocIopHeap, within the 2 MiB of IOP memory sound_rpc.cpp
// backs (the movie player's PCM ring is sent there). Freed blocks are reused.
unsigned int g_iop_heap = 0x00100000;
std::map<unsigned int, unsigned int> g_iop_used; // address -> size
std::multimap<unsigned int, unsigned int> g_iop_free; // size -> address

} // namespace

namespace ps2 {

void register_rpc(unsigned int service, RpcHandler handler)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_handlers[service] = handler;
}

} // namespace ps2

extern "C" {

void sceSifInitRpc(unsigned int)
{
}

// Rebooting with a new IOP image (IOPRP*.IMG) and waiting for it.
int sceSifRebootIop(const char* img)
{
    ps2_log("[iop] reboot with %s (nothing to do on PC)", img ? img : "default image");
    return 1;
}

int sceSifSyncIop(void)
{
    return 1;
}

int sceSifInitIopHeap(void)
{
    return 0;
}

// Resets the IOP file system after a reboot.
int sceFsReset(void)
{
    return 0;
}

// Module images live on the disc for the IOP; their services are replaced in the port.
int sceSifLoadModule(const char* filename, int, const char*)
{
    ps2_log("[iop] load module %s (replaced by the port)", filename ? filename : "?");
    return 1;
}

// IOP memory is never dereferenced on the EE side; it only travels back in RPC calls.
void* sceSifAllocIopHeap(unsigned int size)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    size = (size + 63) & ~63u;
    unsigned int addr;
    auto it = g_iop_free.lower_bound(size);
    if (it != g_iop_free.end()) {
        addr = it->second;
        size = it->first;
        g_iop_free.erase(it);
    }
    else {
        addr = g_iop_heap;
        g_iop_heap += size;
        if (g_iop_heap > 0x00200000) {
            ps2_log("[iop] IOP heap past 2 MiB (0x%x); SIF DMA there is dropped", g_iop_heap);
        }
    }
    g_iop_used[addr] = size;
    return reinterpret_cast<void*>(static_cast<__UINTPTR_TYPE__>(addr));
}

int sceSifFreeIopHeap(void* p)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    auto addr = static_cast<unsigned int>(reinterpret_cast<__UINTPTR_TYPE__>(p));
    auto it = g_iop_used.find(addr);
    if (it == g_iop_used.end()) {
        return -1;
    }
    g_iop_free.emplace(it->second, addr);
    g_iop_used.erase(it);
    return 0;
}

// SIF DMA to the IOP: handed to the sound driver (the only receiver), then complete.
unsigned int sceSifSetDma(sceSifDmaData* sdd, int len)
{
    ps2::HostAllocScope host_alloc;
    for (int i = 0; sdd && i < len; i++) {
        ps2::sound_sif_dma(static_cast<uint32_t>(sdd[i].addr), reinterpret_cast<const void*>(sdd[i].data), sdd[i].size);
    }
    return 1;
}

int sceSifDmaStat(unsigned int)
{
    return -1;
}

int sceSifBindRpc(sceSifClientData* cd, unsigned int request, unsigned int mode)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    sceSifServeData& server = g_servers[request];
    server.command = request;
    cd->command = request;
    cd->rpcd.mode = mode;
    cd->serve = &server;
    return 0;
}

// Calls run to completion before returning, so asynchronous callers see them finished.
int sceSifCallRpc(sceSifClientData* cd, unsigned int fno, unsigned int, void* send, int ssize, void* receive, int rsize, sceSifEndFunc end_func,
    void* end_para)
{
    ps2::HostAllocScope host_alloc;
    ps2::RpcHandler handler = nullptr;
    unsigned int service = cd ? cd->command : 0;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        auto it = g_handlers.find(service);
        if (it != g_handlers.end()) {
            handler = it->second;
        }
        else if (g_reported.insert({ service, fno }).second) {
            ps2_log("[iop] RPC service 0x%X function %u not implemented (replying with zeros)", service, fno);
        }
    }
    if (handler) {
        handler(fno, send, ssize, receive, rsize);
    }
    else if (receive && rsize > 0) {
        std::memset(receive, 0, static_cast<size_t>(rsize));
    }
    if (end_func) {
        end_func(end_para);
    }
    return 0;
}

int sceSifCheckStatRpc(sceSifRpcData*)
{
    return 0; // not busy
}

} // extern "C"
