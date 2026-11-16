#include "ps2/ps2_log.h"

#include <cstdarg>
#include <cstdio>
#include <mutex>

static std::mutex g_log_mutex;

void ps2_log(const char* fmt, ...)
{
    std::lock_guard<std::mutex> lock(g_log_mutex);
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(stderr, fmt, ap);
    va_end(ap);
    std::fputc('\n', stderr);
    std::fflush(stderr);
}

void ps2_unimplemented(const char* name)
{
    ps2_log("[ps2] unimplemented: %s", name);
}
