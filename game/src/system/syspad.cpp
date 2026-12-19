#include "libpad.h"
#include "math.h"
#include "system/system.h"
#include "system/thread.h"
#include "source/testhook.h"
#include <iterator>

unsigned char ccPad::actuaterSw = 1;

// Buttons ORed into each port's pad state every frame (same bit layout as ccPad::direct).
// External tools (for example PCSX2's PINE interface) write here to drive the game.
volatile unsigned int ccPadInject[2];
unsigned int PC_TestSpringPad(); // port/game/debug_tools.cpp
unsigned PC_FilterTargets(unsigned buttons);
void PC_TestTalkPad(); // port/game/debug_tools.cpp
static u_long128 dmaBuff0[16] __attribute__((aligned(64)));
static u_long128 dmaBuff1[16] __attribute__((aligned(64)));

// Stick angle per d-pad state (bits 12-15, active low); 4 = none
static const float dircTbl[16] = {
    4.0f, 3.1415927f, -1.5707964f, -2.3561945f, 0.0f, 4.0f, -0.7853982f, 4.0f, 1.5707964f, 2.3561945f, 4.0f, 4.0f, 0.7853982f, 4.0f, 4.0f, 4.0f,
};

static unsigned char padDeviceFlag;

static void SetAnalogStick(float* direction, unsigned char* power, int x, int y)
{
    x -= 128;
    y -= 128;
    if (!x && !y) {
        *direction = 0.0f;
        *power = 0;
        return;
    }

    *direction = atan2f(-x, y);
    // The host already applied both deadzones.
    const float radius = sqrtf(static_cast<float>(x * x + y * y));
    *power = radius >= 127.0f ? 255 : static_cast<unsigned char>(radius * (255.0f / 128.0f) + 0.5f);
}

void ccPad::Init(unsigned char _port, unsigned char _slot)
{
    int i;

    if (_port) {
        dmaBuff = dmaBuff1;
    }
    else {
        dmaBuff = dmaBuff0;
    }

    direct = 0;
    repeat = 0;
    unpush = 0;
    push = 0;
    dircR = 0.0f;
    dircL = 0.0f;
    powR = 0;
    powL = 0;
    connect = 0;
    port = _port;
    slot = _slot;
    repeatCnt = 0;
    for (i = 0; i < 12; i++) {
        pow[0] = 0;
    }

    status = 0;
    id = 0;
    press = 0;
    actFlag = 0;
    actErr = 0;
    actCtrlNum = 0;
    for (i = 0; i < std::ssize(actData); i++) {
        actData[i] = 0xFF;
    }

    for (i = 0; i < std::ssize(actCtrl); i++) {
        actCtrl[i].time = 0;
        actCtrl[i].act0 = 0;
        actCtrl[i].act1 = 0;
        actCtrl[i].issue = 0;
    }
}

void ccPad::Ctrl()
{
    int nowid;
    int stat;

    nowid = id;

    switch (connect) {
    case 2:
        press = 0;

        if (nowid == 4) {
            goto mode;
        }
        else if (nowid == 7) {
            goto pressMode;
        }
        else if (nowid == 5) {
            goto ready;
        }
        break;
    mode:

        connect = 0x10;
        [[fallthrough]];
    case 0x10:

        if (scePadInfoMode(port, slot, 4, -1) == 0) {
            goto actuator;
        }
        connect = 0x11;
        retry = 0;
        [[fallthrough]];
    case 0x11:

        if (scePadSetMainMode(port, slot, 1, 3) == 1) {
            connect = 0x12;
            break;
        }
        if (++retry > 20) {
            goto actuator;
        }
        break;
    case 0x12:

        stat = scePadGetReqState(port, slot);
        if (stat == 0) {
            connect = 2;
        }
        else if (stat == 1) {
            connect = 0x11;
        }
        break;
    pressMode:

        connect = 0x20;
        [[fallthrough]];
    case 0x20:

        if (scePadInfoPressMode(port, slot) != 1) {
            goto actuator;
        }
        connect = 0x21;
        retry = 0;
        [[fallthrough]];
    case 0x21:

        press = 1;

        if (scePadEnterPressMode(port, slot) == 1) {
            connect = 0x22;
            break;
        }
        if (++retry > 20) {
            goto ready;
        }
        break;
    case 0x22:

        stat = scePadGetReqState(port, slot);
        if (stat == 0) {
            goto actuator;
        }
        if (stat == 1) {
            connect = 0x21;
        }
        break;
    actuator:

        actFlag = 0;
        retry = 0;
        connect = 0x30;
        [[fallthrough]];
    case 0x30:

        if (status != 6) {
            if (++retry > 20) {
                goto ready;
            }
        }
        else {
            if (scePadInfoAct(port, slot, -1, 0) != 2) {
                goto ready;
            }
            if (scePadInfoAct(port, slot, 0, 1) != 1) {
                goto ready;
            }
            if (scePadInfoAct(port, slot, 1, 1) != 1) {
                goto ready;
            }
            if (scePadInfoAct(port, slot, 0, 2) != 2) {
                goto ready;
            }
            if (scePadInfoAct(port, slot, 1, 2) != 1) {
                goto ready;
            }
            if (scePadInfoAct(port, slot, 0, 3) != 0) {
                goto ready;
            }
            if (scePadInfoAct(port, slot, 1, 3) != 1) {
                goto ready;
            }
        }

        connect = 0x31;
        retry = 0;
        [[fallthrough]];
    case 0x31:

        actData[0] = 0;
        actData[1] = 1;
        if (scePadSetActAlign(port, slot, actData) == 1) {
            connect = 0x32;
            break;
        }
        if (++retry > 20) {
            goto ready;
        }
        break;
    case 0x32:

        stat = scePadGetReqState(port, slot);
        if (stat == 0) {
            actFlag = 1;

            actCtrlNum = 0;
            actCtrl[0].issue = 1;
            goto ready;
        }
        if (stat == 1) {
            connect = 0x31;
        }
        break;
    ready:

        connect = 0x40;
        [[fallthrough]];
    case 0x40:

        switch (actFlag) {
        case 1:
            if (actCtrlNum == 0) {
                if (actCtrl[0].issue) {
                    actCtrl[0].issue = 0;
                    actData[0] = 0;
                    actData[1] = 0;
                    actFlag = 2;
                }
            }
            else if (actCtrl[actCtrlNum].time >= 6 && actCtrl[actCtrlNum].issue) {
                actCtrl[actCtrlNum].issue = 0;
                actData[0] = actCtrl[actCtrlNum].act0;
                actData[1] = actCtrl[actCtrlNum].act1;
                actFlag = 3;
            }

            break;
        case 2:

            if (scePadSetActDirect(port, slot, actData) == 1) {
                actFlag = 4;
            }
            break;
        case 3:

            if (scePadSetActDirect(port, slot, actData) == 1) {
                actFlag = 4;
            }
            else {
                actFlag = 2;

                actErr++;
            }
            break;
        case 4:

            stat = scePadGetReqState(port, slot);
            if (stat == 0) {
                actFlag = 1;
            }
            else if (stat == 1) {
                actFlag = 1;

                actErr++;
            }
            break;
        }
        break;
    }
}

void ccPad::SetActuater(int act0, int act1, int time)
{
    int num;
    int i;
    int j;

    if (actuaterSw) {
        time = (time * 3 + 25) / 50;

        if (connect == 0x40 && actFlag) {
            num = actCtrlNum;

            for (i = num; i > 0; i--) {
                if (actCtrl[i].time <= time) {
                    for (j = i; j < num; j++) {
                        actCtrl[j] = actCtrl[j + 1];
                    }
                    num--;
                }
                else {
                    actCtrl[i].time = actCtrl[i].time - time;
                }
            }

            if (num < 3) {
                actCtrl[num].issue = 1;
                num++;

                actCtrl[num].time = time;
                actCtrl[num].act0 = act0;
                actCtrl[num].act1 = act1;
                actCtrl[num].issue = 1;
                actCtrlNum = num;
            }
        }
    }
}

void ccPad::Read()
{
    unsigned int p0;
    int pf;
    int nowid;
    if (connect != 0) {
        if (connect != 0x50) {
            p0 = 0;
            dircR = 0.0f;
            dircL = 0.0f;
            powR = 0;
            powL = 0;
            pf = 0;

            status = scePadGetState(port, slot);
            switch (status) {
            case 0:

                connect = 1;
                id = 0;
                break;
            case 6:
            case 2:

                if (scePadRead(port, slot, data) == 0) {
                    break;
                }

                nowid = data[1] >> 4;

                if (connect == 1 || (nowid != id && nowid == 7)) {
                    connect = 2;
                    id = nowid;
                    break;
                }
                if (connect == 0x40 && press == 1 && data[1] == 0x73) {
                    connect = 2;
                    id = nowid;
                    break;
                }

                if (connect != 0x40) {
                    break;
                }
                p0 = ((data[2] << 8) | data[3]) ^ 0xFFFF;
                if (port == 0) {
                    p0 = PC_FilterTargets(p0);
                }

                if (data[1] == 0x79) {
                    int i;
                    pf = 1;
                    for (i = 0; i < std::ssize(pow); i++) {
                        pow[i] = data[8 + i];
                    }
                }

                if (nowid == 5 || nowid == 7) {
                    SetAnalogStick(&dircL, &powL, data[6], data[7]);
                    if (!powL || (powL < 64 && (p0 & 0xF000))) {
                        if (dircTbl[(p0 >> 12) & 0xF] == 4.0f) {
                            dircL = 0.0f;
                            powL = 0;
                        }
                        else {
                            dircL = dircTbl[(p0 >> 12) & 0xF];
                            powL = 0xFF;
                        }
                    }

                    else if (powL >= 64 && !(p0 & 0xF000)) {
                        if (dircL > 2.7488937f) {
                            p0 |= 0x1000;
                        }
                        else if (dircL > 1.9634955f) {
                            p0 |= 0x9000;
                        }
                        else if (dircL > 1.1780972f) {
                            p0 |= 0x8000;
                        }
                        else if (dircL > 0.3926991f) {
                            p0 |= 0xC000;
                        }
                        else if (dircL > -0.3926991f) {
                            p0 |= 0x4000;
                        }
                        else if (dircL > -1.1780972f) {
                            p0 |= 0x6000;
                        }
                        else if (dircL > -1.9634955f) {
                            p0 |= 0x2000;
                        }
                        else if (dircL > -2.7488937f) {
                            p0 |= 0x2000;
                        }
                        else {
                            p0 |= 0x1000;
                        }
                    }

                    SetAnalogStick(&dircR, &powR, data[4], data[5]);
                }
                else {
                    if (dircTbl[(p0 >> 12) & 0xF] == 4.0f) {
                        dircL = 0.0f;
                        powL = 0;
                    }
                    else {
                        dircL = dircTbl[(p0 >> 12) & 0xF];
                        powL = 0xFF;
                    }

                    dircR = 0.0f;
                    powR = 0;
                }
                break;
            }

            if (pf == 0) {
                int i;
                for (i = 0; i < std::ssize(pow); i++) {
                    pow[i] = 0;
                }
            }

            if (port == 0) {
                PC_TestTalkPad(); // (port/game/debug_tools.cpp: IMOQ_TEST_TALK's presses)
            }
            if (port < std::ssize(ccPadInject)) {
                p0 |= ccPadInject[port];
            }
            if (port == 0) {
                p0 |= ccTestTakePadTap();
                p0 |= PC_TestSpringPad();
            }
            push = ~direct & p0;
            unpush = direct & ~p0;
            PC_PadAccumEdge(port, push);
            if (p0 && p0 == direct) {
                if (!PC_IsFixedTick()) {
                    repeat = 0;
                }
                else if (repeatCnt < 15) {
                    repeatCnt++;
                    repeat = 0;
                }
                else {
                    repeat = p0;
                }
            }
            else {
                repeat = p0;
                repeatCnt = 0;
            }
            direct = p0;
        }
    }
}

inline int PortOpen(ccPad* pad)
{
    int r;

    r = scePadPortOpen(pad->port, pad->slot, pad->dmaBuff);
    if (r == 1) {
        pad->connect = 1;
    }

    return r;
}

inline int PortClose(ccPad* pad)
{
    int r;

    r = scePadPortClose(pad->port, pad->slot);
    if (r == 1) {
        pad->connect = 0x50;
    }

    return r;
}

void ccPadThread(ccTscb* tscb)
{
    ccPad* pad0;
    ccPad* pad1;
    tscb->name = "PAD";
    tscb->mask |= 3;

    pad0 = &ccSys->pad[0];
    pad1 = &ccSys->pad[1];

    while (scePadInit(0) != 1) {
        tscb->Breath(1);
    }

    scePadSetWarningLevel(0);

    while (PortOpen(pad0) != 1) {
        tscb->Breath(1);
    }
    while (PortOpen(pad1) != 1) {
        tscb->Breath(1);
    }

    padDeviceFlag = 1;

    while (padDeviceFlag != 2) {
        pad0->Ctrl();
        pad1->Ctrl();
        tscb->Breath(1);
    }

    while (PortClose(pad0) != 1) {
        tscb->Breath(1);
    }
    while (PortClose(pad1) != 1) {
        tscb->Breath(1);
    }

    while (scePadEnd() != 1) {
        tscb->Breath(1);
    }
    padDeviceFlag = 3;
}
