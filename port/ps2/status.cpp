#include "ps2/status.h"

#include "ps2/memory.h"

#include <mutex>

namespace ps2 {

namespace {
std::mutex g_mutex;
std::string g_status;
} // namespace

void status_set(const std::string& what)
{
    HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_status = what;
}

void status_progress(const std::string& stage, size_t done, size_t total, const std::string& item)
{
    HostAllocScope host_alloc;
    std::string s = stage;
    if (!item.empty()) {
        s += ": " + item;
    }
    if (total) {
        s += " (" + std::to_string(done) + " of " + std::to_string(total) + ")";
    }
    status_set(s);
}

std::string status_get()
{
    HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_status;
}

} // namespace ps2
