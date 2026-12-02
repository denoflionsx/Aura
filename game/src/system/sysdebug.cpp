#include "system/font.h"
#include "system/sprite.h"
#include "system/system.h"
#include "system/thread.h"
#include "stdio.h"

class ccChunkIndex;

// Unused
unsigned int ccSysMenuItem::activeCol;
unsigned int ccSysMenuItem::normalCol;
unsigned int ccSysMenuItem::resetEvent;

void ccPrtChunkName(ccChunkIndex*)
{
}

// Sets the font color for the item's status
static inline void SetItemColor(ccSysMenuItem* item)
{
    switch (item->status) {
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
}

// Draws the item's name at its position in its status color
static inline void DrawItemName(ccSysMenuItem* item)
{
    SetItemColor(item);
    font->SetPos(item->x, item->y);
    font->MakePacketStr(item->name, 0);
}

int ccSysMenuItem::MenuFunc()
{
    DrawItemName(this);

    return 0;
}

int ccSysMenuItemOnOff::MenuFunc()
{
    SetItemColor(this);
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
    SetItemColor(this);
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
    SetItemColor(this);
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
            unsigned int mask = 0xFFFFFFFFU;
            item->event = event & mask;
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

    if (!ret) {
        if (!(event & 0xA860)) {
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
    }
    return 0;
}

int ccSysSubMenu::MenuFunc()
{
    DrawItemName(this);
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

    if (!ItemFunc(this->x + 80, this->y)) {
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
