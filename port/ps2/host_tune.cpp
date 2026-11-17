// Windows scheduling hints for the threads that pace the game (IMOQ_WIN_TUNE=0 turns them off):
// the process opts out of power throttling (EcoQoS lowers the clock of threads Windows deems
// background), and the DMA and GS parse threads run above normal priority so other work
// (driver threads, the compositor) preempts them less. Nothing to do elsewhere.
#include "ps2/ps2.h"

#include <cstdlib>

#ifdef _WIN32
// windows.h would clash with the EE kernel names elsewhere in the port; declare only these.
extern "C" __declspec(dllimport) void* __stdcall GetCurrentThread(void);
extern "C" __declspec(dllimport) int __stdcall SetThreadPriority(void* thread, int priority);
extern "C" __declspec(dllimport) void* __stdcall GetCurrentProcess(void);
extern "C" __declspec(dllimport) int __stdcall SetProcessInformation(void* process, int info_class, void* info, unsigned long size);
#endif

namespace ps2 {

#ifdef _WIN32
namespace {
bool tune_on()
{
    static const bool on = [] {
        const char* e = std::getenv("IMOQ_WIN_TUNE");
        return !(e && e[0] == '0');
    }();
    return on;
}
} // namespace
#endif

void host_tune_process()
{
#ifdef _WIN32
    if (!tune_on()) {
        return;
    }
    struct {
        unsigned long version, control_mask, state_mask;
    } throttling = { 1, 0x1 | 0x4, 0 }; // PROCESS_POWER_THROTTLING_EXECUTION_SPEED | IGNORE_TIMER_RESOLUTION: off
    SetProcessInformation(GetCurrentProcess(), 4 /* ProcessPowerThrottling */, &throttling, sizeof(throttling));
#endif
}

void host_tune_pacing_thread()
{
#ifdef _WIN32
    if (tune_on()) {
        SetThreadPriority(GetCurrentThread(), 1 /* THREAD_PRIORITY_ABOVE_NORMAL */);
    }
#endif
}

} // namespace ps2
