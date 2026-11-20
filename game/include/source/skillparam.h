#ifndef SKILLPARAM_H
#define SKILLPARAM_H

#include "source/common.h"

class ccSkillParam {
public:
    /* 0x00 */ char* name;
    /* 0x04 */ char* filename;
    /* 0x08 */ signed short atk;
    /* 0x0A */ signed short hit;
    /* 0x0C */ ccAttribute attribute;
    /* 0x18 */ int condition;
    /* 0x1C */ float triggerRange;
    /* 0x20 */ float targetRange;
    /* 0x24 */ int targetType;
    /* 0x28 */ int cost;
    /* 0x2C */ int type;
    /* 0x30 */ signed short level;
    /* 0x32 */ signed short dmgRate;
    /* 0x34 */ char* str;
}; /* size 0x38 */

#ifndef PC_PORT
typedef char check_size_ccSkillParam[sizeof(ccSkillParam) == 0x38 ? 1 : -1];
#endif

#endif
