#ifndef SHOPLIST_H
#define SHOPLIST_H

enum {
    ShopStockSlots = 24,
    ShopListSlots = 64 // with the weapons mods add (port/game/weapons.cpp)
};

extern int* itemShopItemList[];
extern int* equipShopItemList[];
extern int* magicShopItemList[];

#endif
