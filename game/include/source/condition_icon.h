#ifndef CONDITION_ICON_H
#define CONDITION_ICON_H

#include "source/common.h"

static inline int IconNo(int i, const ccCondition* const& con, const ccBattleAbility* bta, const ccAttribute* atr)
{
    const float normal_speed = 1.0f;
    int n1 = -1;

    switch (i) {
    case 0:
        if (con->poison) {
            n1 = 0;
        }
        break;
    case 1:
        if (con->curse) {
            n1 = 6;
        }
        break;
    case 2:
        if (con->paralysis) {
            n1 = 1;
        }
        break;
    case 3:
        if (con->sleep) {
            n1 = 5;
        }
        break;
    case 4:
        if (con->confusion) {
            n1 = 4;
        }
        break;
    case 5:
        if (con->charm) {
            n1 = 3;
        }
        break;
    case 6:
        if (con->speed) {
            if (con->speedValue < normal_speed) {
                n1 = 2;
            }
            else if (con->speedValue > normal_speed) {
                n1 = 22;
            }
        }
        break;
    case 7:
        if (bta->pAtk < 0) {
            n1 = 7;
        }
        else if (bta->pAtk > 0) {
            n1 = 23;
        }
        break;
    case 8:
        if (bta->pDef < 0) {
            n1 = 8;
        }
        else if (bta->pDef > 0) {
            n1 = 24;
        }
        break;
    case 9:
        if (bta->pHit < 0) {
            n1 = 9;
        }
        else if (bta->pHit > 0) {
            n1 = 25;
        }
        break;
    case 10:
        if (bta->mAtk < 0) {
            n1 = 10;
        }
        else if (bta->mAtk > 0) {
            n1 = 26;
        }
        break;
    case 11:
        if (bta->mDef < 0) {
            n1 = 11;
        }
        else if (bta->mDef > 0) {
            n1 = 27;
        }
        break;
    case 12:
        if (bta->mHit < 0) {
            n1 = 12;
        }
        else if (bta->mHit > 0) {
            n1 = 28;
        }
        break;
    case 13:
        if (atr->soil < 0) {
            n1 = 13;
        }
        else if (atr->soil > 0) {
            n1 = 29;
        }
        break;
    case 14:
        if (atr->water < 0) {
            n1 = 14;
        }
        else if (atr->water > 0) {
            n1 = 30;
        }
        break;
    case 15:
        if (atr->fire < 0) {
            n1 = 15;
        }
        else if (atr->fire > 0) {
            n1 = 31;
        }
        break;
    case 16:
        if (atr->wind < 0) {
            n1 = 16;
        }
        else if (atr->wind > 0) {
            n1 = 32;
        }
        break;
    case 17:
        if (atr->thunder < 0) {
            n1 = 17;
        }
        else if (atr->thunder > 0) {
            n1 = 33;
        }
        break;
    case 18:
        if (atr->dark < 0) {
            n1 = 18;
        }
        else if (atr->dark > 0) {
            n1 = 34;
        }
        break;
    case 19:
        if (con->regeneHP) {
            n1 = 20;
        }
        break;
    case 20:
        if (con->regeneSP) {
            n1 = 21;
        }
        break;
    }

    return n1;
}

#endif
