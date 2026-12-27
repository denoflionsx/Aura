#include "portability.h"
#include "source/camera.h"
#include "source/ccSaveData.h"
#include "system/system.h"
#include <algorithm>
#include <cmath>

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
        PC_PadPress(PC_FreeCamera() && camID != 3 ? 2 : static_cast<unsigned short>(saveData->assignPADcamReset));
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
    if (camID == 1 && PC_FreeCamera()) {
        const auto& pad = ccSys->pad[0];
        const float movement = cosf(pad.dircR) * pad.powR * PC_DtScale();
        if (PC_StickZoom()) {
            scroll += movement * 0.25f;
        }
        else {
            vertical += movement * 2.0f;
        }
    }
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
    if (tilt || (sMousePitch && (mode == 1 || *pitch == sTilt))) {
        // Follow mode resets pitch each frame. Keep one angle unit off the pole.
        const int start = mode == 1 && sMousePitch ? sTilt : *pitch;
        sTilt = std::clamp(start + (mode == 2 ? -tilt : tilt), -0x3FFF, 0x3FFF);
        sMousePitch = true;
    }
    else {
        const int low = mode == 2 ? -0x1F00 : zoom ? static_cast<int>(896.0f - 896.0f * ((1950.0f - *zoom) / 1670.0f)) : 0;
        const int high = mode == 2 ? 0x1F00 : 0x1FFF;
        // Outside the stick's range, allow movement back toward it without snapping.
        const int previous = sMousePitch ? sTilt : low;
        sTilt = std::clamp<int>(*pitch, std::min(low, previous), std::max(high, previous));
        sMousePitch = sTilt < low || sTilt > high;
    }
    *pitch = static_cast<short>(sTilt);
    return sMousePitch;
}
