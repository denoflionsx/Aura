#include "source/message.h"

#include "source/strmsg_text.inc"

ccEvMsgData* evStrMsgTbl[134] = {
    0,          0,          0, strMsg0090, strMsg0110, strMsg0120, 0, strMsg0150, strMsg0240, strMsg0250, strMsg0300, strMsg0301, strMsg0305, strMsg0350, strMsg0570,
    strMsg0580, strMsg0610, 0, 0,          0,          0,          0, 0,          0,          0,          0,          0,          0,          0,          0,
    0,          0,          0, 0,          0,          0,          0, 0,          0,          0,          0,          0,          0,          0,          0,
    0,          0,          0, 0,          0,          0,          0, 0,          0,          0,          0,          0,          0,          0,          0,
    0,          0,          0, 0,          0,          0,          0, 0,          0,          0,          0,          0,          0,          0,          0,
    0,          0,          0, 0,          0,          0,          0, 0,          0,          0,          0,          0,          0,          0,          0,
    0,          0,          0, 0,          0,          0,          0, 0,          0,          0,          0,          0,          0,          0,          0,
    0,          0,          0, 0,          0,          0,          0, 0,          0,          0,          0,          0,          0,          0,          0,
    0,          0,          0, 0,          0,          0,          0, 0,          0,          0,          0,          0,          0,          0,
};

ccEvMsgData* evStrMsgTblp[134] = {
    0,           0,           0,           strMsg0090p, strMsg0110p, strMsg0120p, 0, strMsg0150p, strMsg0240p, strMsg0250p, strMsg0300p, strMsg0301p, strMsg0305p,
    strMsg0350p, strMsg0570p, strMsg0580p, strMsg0610p, 0,           0,           0, 0,           0,           0,           0,           0,           0,
    0,           0,           0,           0,           0,           0,           0, 0,           0,           0,           0,           0,           0,
    0,           0,           0,           0,           0,           0,           0, 0,           0,           0,           0,           0,           0,
    0,           0,           0,           0,           0,           0,           0, 0,           0,           0,           0,           0,           0,
    0,           0,           0,           0,           0,           0,           0, 0,           0,           0,           0,           0,           0,
    0,           0,           0,           0,           0,           0,           0, 0,           0,           0,           0,           0,           0,
    0,           0,           0,           0,           0,           0,           0, 0,           0,           0,           0,           0,           0,
    0,           0,           0,           0,           0,           0,           0, 0,           0,           0,           0,           0,           0,
    0,           0,           0,           0,           0,           0,           0, 0,           0,           0,           0,           0,           0,
    0,           0,           0,           0,
};

#ifdef PC_PORT
#include "pc_text.h"
#include "source/strmsg_registry.inc" // (the asset overlay's text patching)
#endif
