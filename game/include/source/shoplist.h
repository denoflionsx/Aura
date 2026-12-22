#ifndef SHOPLIST_H
#define SHOPLIST_H

int** PC_InfectionShops(int kind); // port/game/infection_ap.cpp: Archipelago-Infection's stock (0 items, 1 weapons, 2 magic), or null

enum {
    ShopStockSlots = 24,
    ShopListSlots = 64 // with the weapons mods add (port/game/weapons.cpp)
};

extern int* itemShopItemList[];
extern int* equipShopItemList[];
extern int* magicShopItemList[];

#endif
