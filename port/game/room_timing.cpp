// Scene change timing (pc_room.h).
#include "pc_room.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>

extern "C" void ps2_log(const char* fmt, ...);
extern "C" int g_swap_count; // (port/ps2/libgraph.cpp: the game's frames)

namespace {
std::chrono::steady_clock::time_point g_start;
std::chrono::steady_clock::time_point g_last;
unsigned g_start_frame;
bool g_door_used = true;
} // namespace

int PC_RoomTiming()
{
    static int on = -1;
    if (on < 0) {
        const char* e = std::getenv("IMOQ_ROOM_TIMING");
        on = e && *e && *e != '0' ? 1 : 0;
    }
    return on;
}

void PC_RoomTime(const char* step, long long a, long long b)
{
    if (!PC_RoomTiming()) {
        return;
    }
    auto now = std::chrono::steady_clock::now();
    unsigned frame = (unsigned)g_swap_count;
    if (step[0] == 'r' && step[1] == 'e' && step[2] == 'q') {
        bool door = step[7] == ':';
        if (door || now - g_start > std::chrono::seconds(2) || g_door_used) {
            g_start = g_last = now;
            g_start_frame = frame;
        }
        g_door_used = !door; // (the door's request is the next one's start; a plain one ends it)
    }
    double total = std::chrono::duration<double, std::milli>(now - g_start).count();
    double delta = std::chrono::duration<double, std::milli>(now - g_last).count();
    g_last = now;
    char extra[64] = "";
    if (a >= 0 && b >= 0) {
        std::snprintf(extra, sizeof extra, " (%lld, %lld)", a, b);
    }
    else if (a >= 0) {
        std::snprintf(extra, sizeof extra, " (%lld)", a);
    }
    ps2_log("[room] %8.1f ms  +%7.1f ms  %4u frames  %s%s", total, delta, frame - g_start_frame, step, extra);
}
