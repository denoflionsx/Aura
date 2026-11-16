// Sampling profiler for debugging performance (Linux): SIGPROF every millisecond of CPU
// time records the interrupted instruction address. Driven from port/main.cpp by
// IMOQ_PROFILE=path, IMOQ_PROFILE_FROM=frame (default 0) and IMOQ_PROFILE_FRAMES=count;
// resolve the written "address count" lines with tools/profile_report.py.
#include "profile.h"

#if defined(__linux__) && defined(__x86_64__)
#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <sys/time.h>
#include <ucontext.h>
#include <execinfo.h>
#include <pthread.h>
#include <thread>
#include <vector>

namespace {

constexpr int kMaxSamples = 1 << 22;
uintptr_t g_samples[kMaxSamples];
std::atomic<int> g_count;

void on_prof(int, siginfo_t*, void* context)
{
    int i = g_count.fetch_add(1, std::memory_order_relaxed);
    if (i < kMaxSamples) {
        g_samples[i] = static_cast<uintptr_t>(static_cast<ucontext_t*>(context)->uc_mcontext.gregs[REG_RIP]);
    }
}

// Wall-clock stack sampling of one thread (blocked time included).
constexpr int kDepth = 14;
struct Stack {
    void* f[kDepth];
    int n;
};
std::vector<Stack> g_stacks;
std::atomic<int> g_stack_count;
std::atomic<bool> g_wall_run;
std::thread g_wall_thread;

void on_wall(int)
{
    int i = g_stack_count.fetch_add(1, std::memory_order_relaxed);
    if (i < static_cast<int>(g_stacks.size())) {
        g_stacks[i].n = backtrace(g_stacks[i].f, kDepth);
    }
}

} // namespace

void profile_wall_start(unsigned long thread)
{
    g_stacks.assign(200000, Stack {});
    struct sigaction sa = {};
    sa.sa_handler = on_wall;
    sa.sa_flags = SA_RESTART;
    sigaction(SIGRTMIN + 3, &sa, nullptr);
    g_wall_run = true;
    g_wall_thread = std::thread([thread] {
        while (g_wall_run) {
            pthread_kill(static_cast<pthread_t>(thread), SIGRTMIN + 3);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
}

void profile_wall_stop(const char* path)
{
    g_wall_run = false;
    if (g_wall_thread.joinable()) {
        g_wall_thread.join();
    }
    int n = std::min<int>(g_stack_count.load(), static_cast<int>(g_stacks.size()));
    if (std::FILE* f = std::fopen(path, "w")) {
        for (int i = 0; i < n; i++) {
            for (int k = 0; k < g_stacks[i].n; k++) {
                std::fprintf(f, "%lx ", reinterpret_cast<unsigned long>(g_stacks[i].f[k]));
            }
            std::fprintf(f, "\n");
        }
        std::fclose(f);
    }
    std::fprintf(stderr, "[profile] %d wall samples written to %s\n", n, path);
}

void profile_start()
{
    struct sigaction sa = {};
    sa.sa_sigaction = on_prof;
    sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigaction(SIGPROF, &sa, nullptr);
    itimerval t = {};
    t.it_interval.tv_usec = 1000;
    t.it_value.tv_usec = 1000;
    setitimer(ITIMER_PROF, &t, nullptr);
}

void profile_stop(const char* path)
{
    itimerval t = {};
    setitimer(ITIMER_PROF, &t, nullptr);
    int n = g_count.load();
    if (n > kMaxSamples) {
        n = kMaxSamples;
    }
    if (std::FILE* f = std::fopen(path, "w")) {
        for (int i = 0; i < n; i++) {
            std::fprintf(f, "%lx\n", static_cast<unsigned long>(g_samples[i]));
        }
        // Executable mappings, so tools/profile_report.py can name shared-library samples.
        if (std::FILE* maps = std::fopen("/proc/self/maps", "r")) {
            char line[512];
            while (std::fgets(line, sizeof(line), maps)) {
                if (std::strstr(line, " r-xp ")) {
                    std::fprintf(f, "# %s", line);
                }
            }
            std::fclose(maps);
        }
        std::fclose(f);
    }
    std::fprintf(stderr, "[profile] %d samples written to %s\n", n, path);
}

#else

void profile_wall_start(unsigned long)
{
}

void profile_wall_stop(const char*)
{
}

void profile_start()
{
}

void profile_stop(const char*)
{
}

#endif
