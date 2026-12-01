#ifndef CHARITEM_H
#define CHARITEM_H

#include "source/ccSaveData.h"

extern ccItemList playerDefaultImportantItemList[24];

ccItemList* ccGetPlayerDefaultItemList(int vol);
ccItemList* ccGetSpcDefaultItemList(int vol, int charId);

#endif
