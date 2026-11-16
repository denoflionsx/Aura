// IMOQ_HEAP_TRACK=N (Linux, leak hunting): host allocations of at least N bytes made through
// the global operator new (port/game/allocator.cpp) are remembered with their call stack
// until freed; imoq_heap_track_dump() (IMOQ_MEM_LOG) lists the stacks holding the most.
#include <cstddef>
#include <cstdlib>

#ifdef __linux__
#include <execinfo.h>

#include <algorithm>
#include <cstdio>
#include <map>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace {

struct Tracked {
    std::size_t size;
    void* stack[12];
    int depth;
};
std::mutex g_m;
std::unordered_map<void*, Tracked>* g_live;
thread_local bool t_busy; // the tracker's own allocations aren't tracked

} // namespace

extern "C" std::size_t imoq_heap_track_threshold()
{
    static const std::size_t n = [] {
        const char* e = std::getenv("IMOQ_HEAP_TRACK");
        return e ? static_cast<std::size_t>(std::atol(e)) : 0;
    }();
    return n;
}

extern "C" void imoq_heap_track_alloc(void* p, std::size_t size)
{
    if (t_busy) {
        return;
    }
    t_busy = true;
    Tracked t;
    t.size = size;
    t.depth = backtrace(t.stack, 12);
    {
        std::lock_guard<std::mutex> lk(g_m);
        if (!g_live) {
            g_live = new std::unordered_map<void*, Tracked>;
        }
        (*g_live)[p] = t;
    }
    t_busy = false;
}

extern "C" void imoq_heap_track_free(void* p)
{
    if (t_busy) {
        return;
    }
    t_busy = true;
    {
        std::lock_guard<std::mutex> lk(g_m);
        if (g_live) {
            g_live->erase(p);
        }
    }
    t_busy = false;
}

extern "C" void imoq_heap_track_dump()
{
    if (!imoq_heap_track_threshold()) {
        return;
    }
    t_busy = true;
    {
        std::lock_guard<std::mutex> lk(g_m);
        if (g_live) {
            // By the call stack below operator new.
            std::map<std::vector<void*>, std::pair<std::size_t, std::size_t>> by_stack;
            std::size_t total = 0;
            for (const auto& kv : *g_live) {
                const Tracked& t = kv.second;
                std::vector<void*> key(t.stack + std::min(t.depth, 2), t.stack + t.depth);
                auto& e = by_stack[key];
                e.first += t.size;
                e.second++;
                total += t.size;
            }
            std::vector<std::pair<std::size_t, std::map<std::vector<void*>, std::pair<std::size_t, std::size_t>>::const_iterator>> order;
            for (auto it = by_stack.cbegin(); it != by_stack.cend(); ++it) {
                order.push_back({ it->second.first, it });
            }
            std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
            std::fprintf(stderr, "[heap] %zu MB live in tracked allocations\n", total >> 20);
            for (std::size_t i = 0; i < order.size() && i < 8; i++) {
                std::fprintf(stderr, "[heap] %zu MB in %zu blocks:", order[i].first >> 20, order[i].second->second.second);
                for (void* a : order[i].second->first) {
                    std::fprintf(stderr, " %p", a);
                }
                std::fprintf(stderr, "\n");
            }
        }
    }
    t_busy = false;
}

#else
extern "C" std::size_t imoq_heap_track_threshold()
{
    return 0;
}
extern "C" void imoq_heap_track_alloc(void*, std::size_t) { }
extern "C" void imoq_heap_track_free(void*) { }
extern "C" void imoq_heap_track_dump() { }
#endif
