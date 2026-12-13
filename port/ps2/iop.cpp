// The host handles IOP services synchronously.
#include "ps2/memory.h"
#include "ps2/iop.h"
#include "ps2/ps2_log.h"

#include "eetypes.h" // the SDK headers expect its types first
#include "sif.h"
#include "sifdev.h"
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

// An offset in IOP memory, never a host pointer.
int sceSifAllocIopHeap(unsigned int size)
{
    if (!size || size > ps2::kIopRamSize) {
        return -1;
    }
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
        if (size > ps2::kIopRamSize - g_iop_heap) {
            ps2_log("[iop] out of IOP memory (%u bytes requested)", size);
            return -1;
        }
        addr = g_iop_heap;
        g_iop_heap += size;
    }
    g_iop_used[addr] = size;
    return static_cast<int>(addr);
}

int sceSifFreeIopHeap(int address)
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_iop_used.find(address);
    if (it == g_iop_used.end()) {
        return -1;
    }
    g_iop_free.emplace(it->second, it->first);
    g_iop_used.erase(it);
    return 0;
}

// SIF DMA to the IOP: handed to the sound driver (the only receiver), then complete.
unsigned int sceSifSetDma(sceSifDmaData* sdd, int len)
{
    ps2::HostAllocScope host_alloc;
    for (int index = 0; sdd && index < len; index++) {
        ps2::sound_sif_dma(sdd[index].addr, sdd[index].data, sdd[index].size);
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
