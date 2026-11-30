// Mouse look (docs: the right mouse button held turns the camera, the wheel zooms).
//
// The window code (host/input.cpp) adds up the mouse's movement in the game's angle units while
// the right button is held, and the wheel's notches as camera distance (ps2::mouse_add). The camera (camera.cpp) takes it each frame where it
// takes the right stick, so the mouse turns it directly, without the stick's dead zone and ramp
// (the following camera takes only the stick's turn, the mouse's tilt as well):
//   mode 0, the free camera (cameraPosCalc): turn, tilt and zoom;
//   mode 1, the following camera: turn, tilt and zoom. It sets its tilt each frame (0x5E8,
//   camera.cpp), so the mouse's goes on top of that and is kept here;
//   mode 2, first person (cameraSetEyeLevel): look around.
// Moving the mouse right looks right and down looks down (input.cpp: mouse_invert_y flips it).
#include "portability.h"
#include "source/ccSaveData.h"

namespace {
// The following camera's tilt from the mouse, over its own (0x5E8). camera.cpp then keeps the sum
// within its bounds (0x1FFF up, and down to a floor that rises as the camera comes in).
const int kFollowTilt = 0x5E8;
int g_follow_tilt;
// Carry sub-BAM fractional mouse deltas across high-FPS frames so slow sweeps never truncate to 0.
float g_rem_yaw;
float g_rem_pitch;
int g_rem_mode = -1;
// The tutorial's camera lesson (evmng.cpp, 0x25 and 0x26) counts 150 frames of L1/R1 or the stick
// (turning) and of the stick or L2/R2 (zooming). The mouse counts too: a frame for each frame it
// turned the camera, and a wheel notch as 30 frames (the wheel moves in steps, not a hold).
int g_lesson_turn;
int g_lesson_zoom;
}

int PC_MouseCameraLesson(int zoom, int reset)
{
    int& credit = zoom ? g_lesson_zoom : g_lesson_turn;
    if (reset) {
        credit = 0;
        return 0;
    }
    int n = credit < 30 ? credit : 30; // (at most a notch's worth a frame)
    credit -= n;
    return n;
}

extern "C" void imoq_mouse_take(float* yaw, float* pitch, float* zoom); // port/ps2/libpad.cpp
extern "C" int imoq_mouse_reset_take(); // ... the middle button's presses (the camera reset)
extern "C" void PC_PadPress(unsigned int bits); // ... a press of the pad's buttons, as the player's

namespace {
int g_reset_pending; // a middle-button reset not yet seen by the tutorial's lesson (PC_MouseCameraReset)
}

// Each game frame (debug_tools.cpp): the middle button's reset as the player's camera reset button
// (saveData->assignPADcamReset), so it works wherever that button does (issue #10).
void PC_MouseCameraResetFrame()
{
    if (imoq_mouse_reset_take() > 0 && saveData) {
        g_reset_pending = 1;
        PC_PadPress((unsigned)(unsigned short)saveData->assignPADcamReset);
    }
}

// The tutorial's camera lesson (evmng.cpp 0x27) waits for its own button (R2 or L1 by camera type):
// a middle-button reset counts too. reset: forget one pressed before the step.
int PC_MouseCameraReset(int reset)
{
    int r = g_reset_pending;
    g_reset_pending = 0;
    return reset ? 0 : r;
}

void PC_MouseCamera(short* yaw, short* pitch, float* dist, int mode)
{
    float y, p, z;
    imoq_mouse_take(&y, &p, &z);
    if (mode != g_rem_mode) {
        g_rem_yaw = g_rem_pitch = 0.0f;
        g_rem_mode = mode;
    }
    // (classic: whole units each call, as upstream)
    int iy = PC_DynamicTimestepActive() ? PC_StepFrac(y, &g_rem_yaw) : (int)y;
    int ip = PC_DynamicTimestepActive() ? PC_StepFrac(p, &g_rem_pitch) : (int)p;
    if (iy || ip) {
        g_lesson_turn = g_lesson_turn < 4 ? g_lesson_turn + 1 : 4;
    }
    if (z != 0.0f && dist) {
        int notches = (int)((z < 0 ? -z : z) / 120.0f + 0.5f); // (input.cpp: kZoomPerNotch)
        g_lesson_zoom += 30 * (notches > 0 ? notches : 1);
    }

    if (mode == 2) {
        // The view's own direction: right looks right, down looks down.
        *yaw = (short)(*yaw - iy);
        *pitch = (short)(*pitch - ip);
        return;
    }
    // The camera goes round Kite: turning it the other way about him looks right.
    *yaw = (short)(*yaw + iy);
    if (dist) {
        float d = *dist + z;
        *dist = d < 280.0f ? 280.0f : d > 1950.0f ? 1950.0f : d;
    }
    if (mode == 0) {
        *pitch = (short)(*pitch + ip);
        return;
    }
    // Kept between movements (the camera set its own again), within camera.cpp's bounds so moving
    // back starts at once: 0x1FFF up, and its floor, which rises as the camera comes in.
    int floor = dist ? (int)(896.0f - 896.0f * ((1950.0f - *dist) / (1950.0f - 280.0f))) : 0;
    g_follow_tilt += ip;
    if (kFollowTilt + g_follow_tilt > 0x1FFF) {
        g_follow_tilt = 0x1FFF - kFollowTilt;
    }
    if (kFollowTilt + g_follow_tilt < floor) {
        g_follow_tilt = floor - kFollowTilt;
    }
    *pitch = (short)(*pitch + g_follow_tilt);
}
