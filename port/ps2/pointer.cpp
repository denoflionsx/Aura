#include "include/pc_frames.h"
#include "ps2/pointer.h"

#include <mutex>


namespace ps2::pointer {

// Several of the game's threads may read the pointer each frame (the desktop's stays alive under
// The World), so reading doesn't take an event: a click or a right-click is seen by every reader
// for exactly the game frame after it came (each screen reads once a frame, so once), a move for
// that frame and the next. Wheel notches are taken a step at a time (PC_WheelStep), and dropped
// when none was taken for 15 frames.
namespace {
std::mutex g_mutex;
float g_x, g_y, g_click_x, g_click_y;
int g_moved_at = -10, g_click_at = -10, g_back_at = -10; // the frame each came in
int g_wheel; // notches not taken yet: negative up
bool g_held;                  // the left button is down (pressed over the picture)
float g_drag_x, g_drag_y;     // how far the mouse moved while held, not taken yet
int g_wheel_at = -10;
int g_list_at = -10; // the frame a list last asked for wheel steps

int now()
{
    return gSwapCount.load();
}
} // namespace

void move(float x, float y)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_held) {
        g_drag_x += x - g_x;
        g_drag_y += y - g_y;
    }
    g_moved_at = now();
    g_x = x;
    g_y = y;
}

void click(float x, float y)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_held = true;
    g_drag_x = g_drag_y = 0.0f;
    g_x = x;
    g_y = y;
    g_click_at = now();
    g_click_x = x;
    g_click_y = y;
}

void back()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_back_at = now();
}

void wheel(int notches)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (now() - g_wheel_at > 15 || (g_wheel < 0) != (notches < 0)) {
        g_wheel = 0; // (stale, or turned the other way)
    }
    g_wheel += notches;
    g_wheel_at = now();
}

void release()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_held = false;
}

bool list_open()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return now() - g_list_at <= 3;
}

} // namespace ps2::pointer

extern "C" int PC_PointerDrag(float* dx, float* dy)
{
    std::lock_guard<std::mutex> lock(ps2::pointer::g_mutex);
    *dx = ps2::pointer::g_drag_x;
    *dy = ps2::pointer::g_drag_y;
    ps2::pointer::g_drag_x = ps2::pointer::g_drag_y = 0.0f;
    return ps2::pointer::g_held ? 1 : 0;
}

extern "C" int PC_WheelStep(int dir)
{
    std::lock_guard<std::mutex> lock(ps2::pointer::g_mutex);
    ps2::pointer::g_list_at = ps2::pointer::now();
    if (!ps2::pointer::g_wheel || ps2::pointer::now() - ps2::pointer::g_wheel_at > 15) {
        ps2::pointer::g_wheel = 0;
        return 0;
    }
    if ((dir < 0) != (ps2::pointer::g_wheel < 0)) {
        return 0;
    }
    ps2::pointer::g_wheel -= dir < 0 ? -1 : 1;
    return 1;
}

extern "C" int PC_PointerBack(void)
{
    std::lock_guard<std::mutex> lock(ps2::pointer::g_mutex);
    return ps2::pointer::now() == ps2::pointer::g_back_at + 1 ? 1 : 0;
}

extern "C" int PC_PointerMoved(float* x, float* y)
{
    std::lock_guard<std::mutex> lock(ps2::pointer::g_mutex);
    int age = ps2::pointer::now() - ps2::pointer::g_moved_at;
    if (age < 1 || age > 2) {
        return 0;
    }
    *x = ps2::pointer::g_x;
    *y = ps2::pointer::g_y;
    return 1;
}

extern "C" int PC_PointerClicked(float* x, float* y)
{
    std::lock_guard<std::mutex> lock(ps2::pointer::g_mutex);
    if (ps2::pointer::now() != ps2::pointer::g_click_at + 1) {
        return 0;
    }
    *x = ps2::pointer::g_click_x;
    *y = ps2::pointer::g_click_y;
    return 1;
}
