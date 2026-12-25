#include "portability.h"
#include "source/ccSaveData.h"
#include <algorithm>

extern "C" void imoq_mouse_take(float* yaw, float* pitch, float* zoom);
extern "C" int imoq_mouse_reset_take();
extern "C" void PC_PadPress(unsigned int bits);

namespace {
int sLessonTurn;
int sLessonZoom;
int sResetPending;
int sMode = -1;
}

int PC_MouseCameraLesson(int zoom, int reset)
{
    int& credit = zoom ? sLessonZoom : sLessonTurn;
    if (reset) {
        credit = 0;
    }
    const int amount = std::min(credit, 30);
    credit -= amount;
    return amount;
}

void PC_MouseCameraResetFrame()
{
    if (imoq_mouse_reset_take() > 0 && saveData) {
        sMode = -1;
        sResetPending = 1;
        PC_PadPress(static_cast<unsigned short>(saveData->assignPADcamReset));
    }
}

int PC_MouseCameraReset(int reset)
{
    const int pending = sResetPending;
    sResetPending = 0;
    return reset ? 0 : pending;
}

bool PC_MouseCamera(short* yaw, short* pitch, float* zoom, int mode)
{
    static float sYawRemainder, sPitchRemainder;
    static int sTilt;
    static bool sMousePitch;
    float horizontal, vertical, scroll;
    imoq_mouse_take(&horizontal, &vertical, &scroll);
    if (sMode != mode) {
        sMode = mode;
        sYawRemainder = sPitchRemainder = 0.0f;
        sMousePitch = false;
        if (mode == 2 && zoom) {
            *zoom = 0.0f;
        }
    }

    const int turn = PC_StepFrac(horizontal, &sYawRemainder);
    const int tilt = PC_StepFrac(vertical, &sPitchRemainder);
    if (turn || tilt) {
        sLessonTurn = std::min(sLessonTurn + 1, 4);
    }
    if (scroll != 0.0f && zoom) {
        if (mode == 2) {
            *zoom = std::clamp(*zoom + scroll / 30.0f, -25.0f, 30.0f);
        }
        else {
            *zoom = std::clamp(*zoom + scroll, 280.0f, 1950.0f);
            sLessonZoom += 30 * std::max(1, static_cast<int>(std::abs(scroll) / 120.0f + 0.5f));
        }
    }

    *yaw = static_cast<short>(*yaw + turn);
    if (mode != 1 && std::abs(*pitch - sTilt) > 2) {
        sMousePitch = false;
    }
    if (tilt || sMousePitch) {
        // Follow mode resets pitch each frame. Keep one angle unit off the pole.
        const int start = mode == 1 && sMousePitch ? sTilt : *pitch;
        sTilt = std::clamp(start + (mode == 2 ? -tilt : tilt), -0x3FFF, 0x3FFF);
        *pitch = static_cast<short>(sTilt);
        sMousePitch = true;
    }
    return sMousePitch;
}
