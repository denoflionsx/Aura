#ifndef ENELIST_H
#define ENELIST_H

#include "source/constants.h"

#include "source/entctrl.h"

#define ENEMY_LIST_CATEGORY_COUNT 7

extern ccEnemyList ccEnemyListInfo[imoq::kServerCount][ENEMY_LIST_CATEGORY_COUNT];
const ccEnemyList& Get_Enemy_List(int volume, int server, int category);

#endif
