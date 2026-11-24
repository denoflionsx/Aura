#include "ps2/pointer.h"

#include <chrono>
#include <mutex>

namespace ps2::pointer {

namespace {
std::mutex g_mutex;
bool g_moved, g_clicked;
float g_x, g_y, g_click_x, g_click_y;
std::chrono::steady_clock::time_point g_click_at; // (a click no screen took soon is dropped)
} // namespace

void move(float x, float y)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_moved = true;
    g_x = x;
    g_y = y;
}

void click(float x, float y)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_clicked = true;
    g_click_at = std::chrono::steady_clock::now();
    g_click_x = x;
    g_click_y = y;
}

} // namespace ps2::pointer

extern "C" int PC_PointerMoved(float* x, float* y)
{
    std::lock_guard<std::mutex> lock(ps2::pointer::g_mutex);
    if (!ps2::pointer::g_moved) {
        return 0;
    }
    ps2::pointer::g_moved = false;
    *x = ps2::pointer::g_x;
    *y = ps2::pointer::g_y;
    return 1;
}

extern "C" int PC_PointerClicked(float* x, float* y)
{
    std::lock_guard<std::mutex> lock(ps2::pointer::g_mutex);
    if (!ps2::pointer::g_clicked) {
        return 0;
    }
    ps2::pointer::g_clicked = false;
    if (std::chrono::steady_clock::now() - ps2::pointer::g_click_at > std::chrono::milliseconds(250)) {
        return 0;
    }
    *x = ps2::pointer::g_click_x;
    *y = ps2::pointer::g_click_y;
    return 1;
}
