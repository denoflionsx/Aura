#include "system/font.h"
#include "system/sprite.h"
#include "system/system.h"
#include "system/thread.h"
#include "stdio.h"

class ccChunkIndex;

// FAKEMATCH
void ccThLoadStream(void* data)
{
}

// FAKEMATCH
static void DroppedDebugDisp(int* out)
{
    fflush(stdout);
    ccStartThread(ccThLoadStream, 2, 0x800);
    font->SetColor(7);
    font->SetType(0);
    out[0] = ccSys->count;
}

class ClearZBuffPos {
public:
    /* 0x00 */ sceGsXyz xyz;
    /* 0x08 */ ulong adrs;
}; /* size 0x10 */

class ClearZBuffGif0 {
public:
    /* 0x00 */ sceGsTest rgbaq;
    /* 0x08 */ ulong rgbaqAdrs;
    /* 0x10 */ sceGsTest test;
    /* 0x18 */ ulong testAdrs;
    /* 0x20 */ sceGsZbuf zbuf;
    /* 0x28 */ ulong zbufAdrs;
    /* 0x30 */ ClearZBuffPos pos[2];
}; /* size 0x50 */

class ClearZBuffVif0 {
public:
    /* 0x00 */ sceGifTag gif0Tag;
    /* 0x10 */ ClearZBuffGif0 gif0;
}; /* size 0x60 */

class ClearZBuffPacket {
public:
    /* 0x00 */ sceDmaTag nextTag;
    /* 0x10 */ unsigned int vif0Tag[4];
    /* 0x20 */ ClearZBuffVif0 vif0;
}; /* size 0x80 */

class ccDmaTagInfo {
public:
    /* 0x00 */ sceDmaTag* now;
    /* 0x04 */ sceDmaTag* next;
    /* 0x08 */ sceDmaTag* trans;
    /* 0x0C */ sceDmaTag* pushAdrs[4];
    /* 0x1C */ int pushNum;
    /* 0x20 */ int qwc;
    /* 0x24 */ char* tagName;
    /* 0x28 */ signed char tte;
    /* 0x29 */ signed char end;
    /* 0x2A */ signed char error;
} __attribute__((aligned(16))); /* size 0x30 */

class ccIndexSearchResult {
public:
    /* 0x00 */ ccChunkIndex** tbl;
    /* 0x04 */ unsigned short num;
    /* 0x06 */ unsigned short tblSize;
}; /* size 0x8 */

// FAKEMATCH
static void DroppedTypes(ClearZBuffPacket* zp, ccDmaTagInfo* ti, ccIndexSearchResult* sr, sceGsStoreImage* si)
{
    zp->vif0Tag[0] = 0;
    ti->pushNum = 0;
    sr->num = 0;
    si->finishaddr = 0x61;
}

// Unused; retail's link dropped them
unsigned int ccSysMenuItem::activeCol;
unsigned int ccSysMenuItem::normalCol;
unsigned int ccSysMenuItem::resetEvent;

void ccPrtChunkName(ccChunkIndex*)
{
}

int ccSysMenuItem::MenuFunc()
{
    switch (status) {
    case 0:
        font->SetColor(7);
        break;
    case 1:
        font->SetColor(2);
        break;
    case 2:
        font->SetColor(2);
        break;
    }

    font->SetPos(x, y);
    font->MakePacketStr(name, 0);
    return 0;
}

int ccSysMenuItemOnOff::MenuFunc()
{
    switch (status) {
    case 0:
        font->SetColor(7);
        break;
    case 1:
        font->SetColor(2);
        break;
    case 2:
        font->SetColor(2);
        break;
    }

    font->SetPos(x, y);
    font->MakePacketStr(name, 0);
    font->MakePacketStr((char*)(sw ? ":ON" : ":OFF"), 0);
    if (event & 0x2020) {
        sw = (sw + 1) & 1;
    }

    return 0;
}

int ccSysMenuItemPush::MenuFunc()
{
    switch (status) {
    case 0:
        font->SetColor(7);
        break;
    case 1:
        font->SetColor(2);
        break;
    case 2:
        font->SetColor(2);
        break;
    }

    font->SetPos(x, y);
    font->MakePacketStr(name, 0);
    if (event & 0x20) {
        if (func) {
            ((void (*)(ccSysMenuItemPush*))func)(this);
        }

        resetEvent = 0x800;
    }

    return 0;
}

int ccSysMenuItemSel::MenuFunc()
{
    switch (status) {
    case 0:
        font->SetColor(7);
        break;
    case 1:
        font->SetColor(2);
        break;
    case 2:
        font->SetColor(2);
        break;
    }

    font->SetPos(x, y);
    font->MakePacketStr(name, 0);
    if (swmes) {
        font->MakePacketStr(swmes[sw], 0);
        if (event & 0x2020) {
            sw = (sw + 1) % swnum;
        }

        if (event & 0x800) {
            if (func) {
                ((void (*)(ccSysMenuItemSel*))func)(this);
            }
        }
    }

    return 0;
}

inline int ccSysMenu::ItemFunc(short x, short y)
{
    int ret;
    int i;
    ccSysMenuItem* item;

    item = root;
    ret = 0;
    for (i = 0; item; i++) {
        item->x = x;
        item->y = y;
        if (i == activeItem) {
            item->event = event & (slong)0xFFFFFFFF;
            item->status = 1;
        }
        else {
            item->event = 0;
            item->status = 0;
        }

        ret |= item->MenuFunc();
        item = item->next;
        y += 12;
    }

    return ret;
}

int ccSysMenu::MenuFunc()
{
    int ret;

    if (event & 0x5000) {
        event &= ~0x2020;
    }

    ret = ItemFunc(this->x, this->y);
    if (!ret && !(event & 0xA860)) {
        if (event & 0x1000) {
            activeItem--;
            if (activeItem < 0) {
                activeItem = itemMax - 1;
            }
        }

        if (event & 0x4000) {
            activeItem++;
            if (activeItem > itemMax - 1) {
                activeItem = 0;
            }
        }
    }

    return 0;
}

int ccSysSubMenu::MenuFunc()
{
    int ret;

    switch (status) {
    case 0:
        font->SetColor(7);
        break;
    case 1:
        font->SetColor(2);
        break;
    case 2:
        font->SetColor(2);
        break;
    }

    font->SetPos(this->x, this->y);
    font->MakePacketStr(name, 0);
    font->SetPos(this->x + 72, this->y);
    font->MakePacketStr(">", 0);
    if (!flag) {
        if (event & 0x2020) {
            flag = 1;
            if (event & 0x800) {
                goto close;
            }
        }

        return 0;
    }

    ret = ItemFunc(this->x + 80, this->y);
    if (!ret) {
        if (event & 0x800) {
        close:
            flag = 0;
            activeItem = 0;
            return 0;
        }
        else if (event & 0x1000) {
            activeItem--;
            if (activeItem < 0) {
                activeItem = itemMax - 1;
            }
        }
        else if (event & 0x4000) {
            activeItem++;
            if (activeItem > itemMax - 1) {
                activeItem = 0;
            }
        }
        else if (event & 0x8000) {
            flag = 0;
        }
    }

    return 1;
}
