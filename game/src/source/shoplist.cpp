#include "source/shoplist.h"
#include "source/npcmsg.h"

// Item numbers hold the category in the high half and the item index in the low half.

#define COMMON_ITEM_SHOP_STOCK                                                                                                                                           \
    0x000A0003, 0x000A0004, 0x000A0005, 0x000D0000, 0x000D0001, 0x000D0002, 0x000A0006, 0x000A0007, 0x000A0008, 0x000A0009, 0x000A000A, 0x000A000B

#define SHOP_BANE_SCROLLS 0x000B002A, 0x000B002B, 0x000B002C, 0x000B002D, 0x000B002E, 0x000B002F

static int itemShopItemList_01[ShopStockSlots] = {
    0x000A0000, 0x000A0012, COMMON_ITEM_SHOP_STOCK, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
};

static int itemShopItemList_02[ShopStockSlots] = {
    0x000A0000, 0x000A0012, COMMON_ITEM_SHOP_STOCK, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
};

static int itemShopItemList_03[ShopStockSlots] = {
    0x000A0001, 0x000A0012, 0x000A0013, COMMON_ITEM_SHOP_STOCK, -1, -1, -1, -1, -1, -1, -1, -1, -1,
};

static int itemShopItemList_04[ShopStockSlots] = {
    0x000A0017, 0x000A0012, 0x000A0013, COMMON_ITEM_SHOP_STOCK, -1, -1, -1, -1, -1, -1, -1, -1, -1,
};

static int itemShopItemList_05[ShopStockSlots] = {
    0x000A0002, 0x000A0012, 0x000A0013, 0x000A0014, COMMON_ITEM_SHOP_STOCK, -1, -1, -1, -1, -1, -1, -1, -1,
};

int* itemShopItemList[imoq::kServerCount] = {
    itemShopItemList_01, itemShopItemList_02, itemShopItemList_03, itemShopItemList_04, itemShopItemList_05,
};

static int equipShopItemList_01[ShopStockSlots] = {
    0x00000000, 0x00000002, 0x00000003, 0x00010000, 0x00010003, 0x00020000, 0x00020001, 0x00020002, 0x00030000, 0x00030003, 0x00040000, 0x00040002,
    0x00050000, 0x00050001, 0x00060000, 0x00070000, 0x00080000, 0x00090000, -1,         -1,         -1,         -1,         -1,         -1,
};

static int equipShopItemList_02[ShopStockSlots] = {
    0x00000006, 0x00000007, 0x00010006, 0x00020006, 0x00020007, 0x00030006, 0x00040005, 0x00050006, 0x00060001, 0x00060015, 0x00060029, 0x00070002,
    0x00070016, 0x0007002A, 0x00080001, 0x00080015, 0x00080029, 0x00090002, 0x00090016, 0x0009002A, -1,         -1,         -1,         -1,
};

static int equipShopItemList_03[ShopStockSlots] = {
    0x00000011, 0x00000012, 0x0000003C, 0x00010012, 0x00020017, 0x00020018, 0x00020050, 0x00030012, 0x00040012, 0x00050012, 0x00060006, 0x0006001B,
    0x0006002E, 0x00070006, 0x0007001B, 0x0007002E, 0x00080006, 0x0008001B, 0x0008002E, 0x00090006, 0x0009001B, 0x0009002E, -1,         -1,
};

static int equipShopItemList_04[ShopStockSlots] = {
    0x0000001E, 0x0000001F, 0x00000020, 0x00010020, 0x00020029, 0x0002002A, 0x0002002B, 0x00030020, 0x00040020, 0x00050020, 0x0006000A, 0x0006001E,
    0x00060032, 0x0007000A, 0x0007001E, 0x00070032, 0x0008000A, 0x0008001E, 0x00080032, 0x0009000A, 0x0009001E, 0x00090032, -1,         -1,
};

static int equipShopItemList_05[ShopStockSlots] = {
    0x00000028, 0x00000029, 0x0000002A, 0x0001002A, 0x00020036, 0x00020037, 0x00020038, 0x0003002A, 0x0004002A, 0x0005002A, 0x0006000E, 0x00060022,
    0x00060036, 0x0007000E, 0x00070022, 0x00070036, 0x0008000E, 0x00080022, 0x00080036, 0x0009000E, 0x00090022, 0x00090036, -1,         -1,
};

int* equipShopItemList[imoq::kServerCount] = {
    equipShopItemList_01, equipShopItemList_02, equipShopItemList_03, equipShopItemList_04, equipShopItemList_05,
};

static int magicShopItemList_01[ShopStockSlots] = {
    0x000B0038, 0x000B0039, SHOP_BANE_SCROLLS, 0x000B0000, 0x000B0006, 0x000B000C, 0x000B0012, 0x000B0018, 0x000B001E, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
};

static int magicShopItemList_02[ShopStockSlots] = {
    0x000B0038, 0x000B0039, SHOP_BANE_SCROLLS, 0x000B0001, 0x000B0007, 0x000B000D, 0x000B0013, 0x000B0019, 0x000B001F, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
};

static int magicShopItemList_03[ShopStockSlots] = {
    0x000B0038, 0x000B003A, SHOP_BANE_SCROLLS, 0x000B0002, 0x000B0003, 0x000B0008, 0x000B0009, 0x000B000E, 0x000B000F, 0x000B0014,
    0x000B0015, 0x000B001A, 0x000B001B,        0x000B0020, 0x000B0021, -1,         -1,         -1,         -1,
};

static int magicShopItemList_04[ShopStockSlots] = {
    0x000B0038, 0x000B003A, SHOP_BANE_SCROLLS, 0x000B0004, 0x000B0005, 0x000B000A, 0x000B000B, 0x000B0010, 0x000B0011, 0x000B0016,
    0x000B0017, 0x000B001C, 0x000B001D,        0x000B0022, 0x000B0023, -1,         -1,         -1,         -1,
};

static int magicShopItemList_05[ShopStockSlots] = {
    0x000B0038, 0x000B003B, SHOP_BANE_SCROLLS, 0x000B003C, 0x000B003D, 0x000B003E, 0x000B003F, 0x000B0040, 0x000B0041, 0x000B0042,
    0x000B0043, 0x000B0044, 0x000B0045,        0x000B0046, 0x000B0047, -1,         -1,         -1,         -1,
};

int* magicShopItemList[imoq::kServerCount] = {
    magicShopItemList_01, magicShopItemList_02, magicShopItemList_03, magicShopItemList_04, magicShopItemList_05,
};

// ---- Vol. 1-3 tables (tools/gen_volume_tables.py: generated, edit the volN_ tables in mods) ----
extern int volumeNum;

static int vol1_itemShopItemList_04[ShopStockSlots] = {
    0x000A0002, 0x000A0012, 0x000A0013, 0x000A0003, 0x000A0004, 0x000A0005, 0x000D0000, 0x000D0001, 0x000D0002, 0x000A0006, 0x000A0007, 0x000A0008,
    0x000A0009, 0x000A000A, 0x000A000B, -1, -1, -1, -1, -1, -1, -1, -1, -1,
};

static int vol1_equipShopItemList_01[ShopStockSlots] = {
    0x00000000, 0x00000002, 0x00000003, 0x00010000, 0x00010003, 0x00020000, 0x00020001, 0x00020002, 0x00030000, 0x00030003, 0x00040000, 0x00040002,
    0x00050000, 0x00050001, 0x00060000, 0x00070000, 0x00080000, 0x00090000, -1, -1, -1, -1, -1, -1,
};

static int vol1_magicShopItemList_03[ShopStockSlots] = {
    0x000B0038, 0x000B003A, 0x000B0025, 0x000B0027, 0x000B002A, 0x000B002B, 0x000B002C, 0x000B002D, 0x000B002E, 0x000B002F, 0x000B0002, 0x000B0003,
    0x000B0008, 0x000B0009, 0x000B000E, 0x000B000F, 0x000B0014, 0x000B0015, 0x000B001A, 0x000B001B, 0x000B0020, 0x000B0021, -1, -1,
};

static int vol2_itemShopItemList_04[ShopStockSlots] = {
    0x000A0002, 0x000A0012, 0x000A0013, 0x000A0003, 0x000A0004, 0x000A0005, 0x000D0000, 0x000D0001, 0x000D0002, 0x000A0006, 0x000A0007, 0x000A0008,
    0x000A0009, 0x000A000A, 0x000A000B, -1, -1, -1, -1, -1, -1, -1, -1, -1,
};

static int vol2_equipShopItemList_01[ShopStockSlots] = {
    0x00000000, 0x00000002, 0x00000003, 0x00010000, 0x00010003, 0x00020000, 0x00020001, 0x00020002, 0x00030000, 0x00030003, 0x00040000, 0x00040002,
    0x00050000, 0x00050001, 0x00060000, 0x00070000, 0x00080000, 0x00090000, -1, -1, -1, -1, -1, -1,
};

static int vol2_magicShopItemList_03[ShopStockSlots] = {
    0x000B0038, 0x000B003A, 0x000B0025, 0x000B0027, 0x000B002A, 0x000B002B, 0x000B002C, 0x000B002D, 0x000B002E, 0x000B002F, 0x000B0002, 0x000B0003,
    0x000B0008, 0x000B0009, 0x000B000E, 0x000B000F, 0x000B0014, 0x000B0015, 0x000B001A, 0x000B001B, 0x000B0020, 0x000B0021, -1, -1,
};

static int vol3_equipShopItemList_01[ShopStockSlots] = {
    0x00000000, 0x00000002, 0x00000003, 0x00010000, 0x00010003, 0x00020000, 0x00020001, 0x00020002, 0x00030000, 0x00030003, 0x00040000, 0x00040002,
    0x00050000, 0x00050001, 0x00060000, 0x00070000, 0x00080000, 0x00090000, -1, -1, -1, -1, -1, -1,
};

int* vol1_equipShopItemList[imoq::kServerCount] = {
    vol1_equipShopItemList_01, equipShopItemList_02, equipShopItemList_03, equipShopItemList_04, equipShopItemList_05,
};

int* vol1_itemShopItemList[imoq::kServerCount] = {
    itemShopItemList_01, itemShopItemList_02, itemShopItemList_03, vol1_itemShopItemList_04, itemShopItemList_05,
};

int* vol1_magicShopItemList[imoq::kServerCount] = {
    magicShopItemList_01, magicShopItemList_02, vol1_magicShopItemList_03, magicShopItemList_04, magicShopItemList_05,
};

int* vol2_equipShopItemList[imoq::kServerCount] = {
    vol2_equipShopItemList_01, equipShopItemList_02, equipShopItemList_03, equipShopItemList_04, equipShopItemList_05,
};

int* vol2_itemShopItemList[imoq::kServerCount] = {
    itemShopItemList_01, itemShopItemList_02, itemShopItemList_03, vol2_itemShopItemList_04, itemShopItemList_05,
};

int* vol2_magicShopItemList[imoq::kServerCount] = {
    magicShopItemList_01, magicShopItemList_02, vol2_magicShopItemList_03, magicShopItemList_04, magicShopItemList_05,
};

int* vol3_equipShopItemList[imoq::kServerCount] = {
    vol3_equipShopItemList_01, equipShopItemList_02, equipShopItemList_03, equipShopItemList_04, equipShopItemList_05,
};

// itemShopItemList for the current volume (volumeNum): its own if it had one in retail, else the next one's.
decltype(&itemShopItemList[0]) itemShopItemListVol()
{
    if (auto infection = PC_InfectionShops(0)) {
        return infection;
    }
    switch (volumeNum) {
    case 1:
        return vol1_itemShopItemList;
    case 2:
        return vol2_itemShopItemList;
    }
    return itemShopItemList;
}

// equipShopItemList for the current volume (volumeNum): its own if it had one in retail, else the next one's.
decltype(&equipShopItemList[0]) equipShopItemListVol()
{
    if (auto infection = PC_InfectionShops(1)) {
        return infection;
    }
    switch (volumeNum) {
    case 1:
        return vol1_equipShopItemList;
    case 2:
        return vol2_equipShopItemList;
    case 3:
        return vol3_equipShopItemList;
    }
    return equipShopItemList;
}

// magicShopItemList for the current volume (volumeNum): its own if it had one in retail, else the next one's.
decltype(&magicShopItemList[0]) magicShopItemListVol()
{
    if (auto infection = PC_InfectionShops(2)) {
        return infection;
    }
    switch (volumeNum) {
    case 1:
        return vol1_magicShopItemList;
    case 2:
        return vol2_magicShopItemList;
    }
    return magicShopItemList;
}

// ---- end of the Vol. 1-3 tables ----

#include "pc_text.h"
#include "source/shoplist_registry.inc" // (the asset overlay's text patching)
