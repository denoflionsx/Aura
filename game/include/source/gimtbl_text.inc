// Field objects (treasure, food, idols, gates) and their entries

ccChar* ccEntryGimBox(ccEntry* entry);
ccChar* ccEntryGimCircle(ccEntry* entry);
ccChar* ccEntryGimGate(ccEntry* entry);
ccChar* ccEntryGimSymbol(ccEntry* entry);
ccChar* ccEntryGimEtc(ccEntry* entry);
ccChar* ccEntryGimFood(ccEntry* entry);
ccChar* ccEntryGimIdol(ccEntry* entry);
ccChar* ccEntryPgFlag(ccEntry* entry);

ccGimmickTable gimmickTbl[46] = {
    { { { "Treasure", "ITEM_T_BOX", 16384, 0, 0, 0, 0, 60.0f, 40.0f, 0 } }, { 0, ccEntryGimBox, 1, 0, 0, 0, 0, "", { 12, "XGBBOX0.CCS" } } },
    { { { "Risky Treasure", "TRAP_T_BOX", 32768, 1, 0, 0, 0, 60.0f, 40.0f, 0 } }, { 0, ccEntryGimBox, 1, 0, 0, 0, 0, "CLT_xgbbox00c1", { 12, "XGBBOX0.CCS" } } },
    { { { "Wooden Box", "ITEM_W_BOX", 65536, 2, 0, 0, 0, 100.0f, 40.0f, 0 } }, { 0, ccEntryGimBox, 1, 0, 0, 0, 0, "", { 12, "XGBCONT0.CCS" } } },
    { { { "Wooden Box", "TRAP_W_BOX", 131072, 3, 0, 0, 0, 100.0f, 40.0f, 0 } }, { 0, ccEntryGimBox, 1, 0, 0, 0, 0, "CLT_xgbcont0c1", { 12, "XGBCONT0.CCS" } } },
    { { { "Barrel", "ITEM_BARREL", 65536, 4, 0, 0, 0, 100.0f, 40.0f, 0 } }, { 0, ccEntryGimBox, 1, 0, 0, 0, 0, "", { 12, "XGBBUTT0.CCS" } } },
    { { { "Barrel", "TRAP_BARREL", 131072, 5, 0, 0, 0, 100.0f, 40.0f, 0 } }, { 0, ccEntryGimBox, 1, 0, 0, 0, 0, "CLT_xgbbutt0c1", { 12, "XGBBUTT0.CCS" } } },
    { { { "Virus Crystal", "VIRUS_CRYSTAL", 524288, 6, 0, 0, 0, 220.0f, 40.0f, 0 } }, { 0, ccEntryGimBox, 1, 0, 0, 0, 0, "", { 12, "XGVIRUS0.CCS" } } },
    { { { "Wooden Box", "OBJECT_00", 65536, 7, 0, 0, 0, 100.0f, 40.0f, 0 } }, { 0, ccEntryGimBox, 1, 0, 0, 0, 0, "", { 12, "XGBCONT0.CCS" } } },
    { { { "Barrel", "OBJECT_01", 65536, 8, 0, 0, 0, 100.0f, 40.0f, 0 } }, { 0, ccEntryGimBox, 1, 0, 0, 0, 0, "", { 12, "XGBBUTT0.CCS" } } },
    { { { "Jar", "OBJECT_02", 65536, 9, 0, 0, 0, 100.0f, 40.0f, 0 } }, { 0, ccEntryGimBox, 1, 0, 0, 0, 0, "", { 12, "XGBPOT1.CCS" } } },
    { { { "Urn", "OBJECT_03", 65536, 10, 0, 0, 0, 100.0f, 40.0f, 0 } }, { 0, ccEntryGimBox, 1, 0, 0, 0, 0, "", { 12, "XGBPOT0.CCS" } } },
    { { { "Skeleton", "OBJECT_04", 65536, 11, 0, 0, 0, 100.0f, 40.0f, 0 } }, { 0, ccEntryGimBox, 1, 0, 0, 0, 0, "", { 12, "XGBSKE1.CCS" } } },
    { { { "Warrior's Body", "OBJECT_05", 65536, 12, 0, 0, 0, 100.0f, 40.0f, 0 } }, { 0, ccEntryGimBox, 1, 0, 0, 0, 0, "", { 12, "XGBSKE0.CCS" } } },
    { { { "Egg", "OBJECT_06", 65536, 13, 0, 0, 0, 100.0f, 40.0f, 0 } }, { 0, ccEntryGimBox, 1, 0, 0, 0, 0, "", { 12, "XGBEGG0.CCS" } } },
    { { { "Small Eggs", "OBJECT_07", 65536, 14, 0, 0, 0, 100.0f, 40.0f, 0 } }, { 0, ccEntryGimBox, 1, 0, 0, 0, 0, "", { 12, "XGBEGG1.CCS" } } },
    { { { "Magic Portal", "MAGIC_CIRCLE", 0, 15, 0, 0, 0, 0.0f, 0.0f, 0 } }, { 0, ccEntryGimCircle, 1, 0, 0, 0, 0, "CLT_x031c2", { 12, "XMAGCIR.CCS" } } },
    { { { "Chaos Gate", "CHAOS_GATE", 8192, 16, 0, 0, 0, 100.0f, 60.0f, 0 } }, { 0, ccEntryGimGate, 1, 0, 0, 0, 0, "", { 12, "CHGATE.CCS" } } },
    { { { "Symbol", "SYMBOL", 262144, 17, 0, 0, 0, 220.0f, 40.0f, 0 } }, { 0, ccEntryGimSymbol, 1, 0, 0, 0, 0, "", { 12, "XGSYMBOL.CCS" } } },
    { { { "Symbol", "SYMBOL_OBJ", 262144, 18, 0, 0, 0, 60.0f, 200.0f, 0 } }, { 0, ccEntryGimSymbol, 1, 0, 0, 0, 0, "", { 12, "XGBBOX0.CCS" } } },
    { { { "\x83{\x83X\x97\\\x8D\x90", "WARNING", 0, 19, 0, 0, 0, 0.0f, 0.0f, 0 } }, { 0, ccEntryGimEtc, 1, 0, 0, 0, 0, "", { 12, "XGBBOX0.CCS" } } },
    { { { "Spring of Myst", "FOUNTAIN", 4194304, 20, 0, 0, 0, 0.0f, 500.0f, 0 } }, { 0, ccEntryGimEtc, 1, 0, 0, 0, 0, "", { 12, "XGWATER0.CCS" } } },
    { { { "\x93\xFC\x8C\xFB\x8D\x90\x92m", "ENTRANCE", 0, 21, 0, 0, 0, 0.0f, 0.0f, 0 } }, { 0, ccEntryGimEtc, 1, 0, 0, 0, 0, "", { 12, "XGBBOX0.CCS" } } },
    { { { "Golden Egg", "FOOD_00", 8388608, 22, 0, 0, 0, 60.0f, 60.0f, 0 } }, { 0, ccEntryGimFood, 1, 0, 0, 0, 0, "", { 12, "XGFOOD00.CCS" } } },
    { { { "Grunt Mints", "FOOD_01", 8388608, 23, 0, 0, 0, 60.0f, 60.0f, 0 } }, { 0, ccEntryGimFood, 1, 0, 0, 0, 0, "", { 12, "XGFOOD01.CCS" } } },
    { { { "Twilight Onion", "FOOD_02", 8388608, 24, 0, 0, 0, 60.0f, 60.0f, 0 } }, { 0, ccEntryGimFood, 1, 0, 0, 0, 0, "", { 12, "XGFOOD02.CCS" } } },
    { { { "Snakey Cactus", "FOOD_03", 8388608, 25, 0, 0, 0, 60.0f, 60.0f, 0 } }, { 0, ccEntryGimFood, 1, 0, 0, 0, 0, "", { 12, "XGFOOD03.CCS" } } },
    { { { "Oh No Melon", "FOOD_04", 8388608, 26, 0, 0, 0, 60.0f, 60.0f, 0 } }, { 0, ccEntryGimFood, 1, 0, 0, 0, 0, "", { 12, "XGFOOD04.CCS" } } },
    { { { "Cordyceps", "FOOD_05", 8388608, 27, 0, 0, 0, 60.0f, 60.0f, 0 } }, { 0, ccEntryGimFood, 1, 0, 0, 0, 0, "", { 12, "XGFOOD05.CCS" } } },
    { { { "White Cherry", "FOOD_06", 8388608, 28, 0, 0, 0, 60.0f, 60.0f, 0 } }, { 0, ccEntryGimFood, 1, 0, 0, 0, 0, "", { 12, "XGFOOD06.CCS" } } },
    { { { "Root Vegetable", "FOOD_07", 8388608, 29, 0, 0, 0, 60.0f, 60.0f, 0 } }, { 0, ccEntryGimFood, 1, 0, 0, 0, 0, "", { 12, "XGFOOD07.CCS" } } },
    { { { "La Pumpkin", "FOOD_08", 8388608, 30, 0, 0, 0, 60.0f, 60.0f, 0 } }, { 0, ccEntryGimFood, 1, 0, 0, 0, 0, "", { 12, "XGFOOD08.CCS" } } },
    { { { "Mushroom", "FOOD_09", 8388608, 31, 0, 0, 0, 60.0f, 60.0f, 0 } }, { 0, ccEntryGimFood, 1, 0, 0, 0, 0, "", { 12, "XGFOOD09.CCS" } } },
    { { { "Mandragora", "FOOD_0A", 8388608, 32, 0, 0, 0, 60.0f, 60.0f, 0 } }, { 0, ccEntryGimFood, 1, 0, 0, 0, 0, "", { 12, "XGFOOD0A.CCS" } } },
    { { { "Piney Apple", "FOOD_0B", 8388608, 33, 0, 0, 0, 60.0f, 60.0f, 0 } }, { 0, ccEntryGimFood, 1, 0, 0, 0, 0, "", { 12, "XGFOOD0B.CCS" } } },
    { { { "Immature Egg", "FOOD_0C", 8388608, 34, 0, 0, 0, 60.0f, 60.0f, 0 } }, { 0, ccEntryGimFood, 1, 0, 0, 0, 0, "", { 12, "XGFOOD0C.CCS" } } },
    { { { "Bear Cat Egg", "FOOD_0D", 8388608, 35, 0, 0, 0, 60.0f, 60.0f, 0 } }, { 0, ccEntryGimFood, 1, 0, 0, 0, 0, "", { 12, "XGFOOD0D.CCS" } } },
    { { { "Invisible Egg", "FOOD_0E", 8388608, 36, 0, 0, 0, 60.0f, 60.0f, 0 } }, { 0, ccEntryGimFood, 1, 0, 0, 0, 0, "", { 12, "XGFOOD0E.CCS" } } },
    { { { "Bloody Egg", "FOOD_0F", 8388608, 37, 0, 0, 0, 60.0f, 60.0f, 0 } }, { 0, ccEntryGimFood, 1, 0, 0, 0, 0, "", { 12, "XGFOOD0F.CCS" } } },
    { { { "Treasure", "IDOL_WATER", 1048576, 38, 0, 0, 0, 60.0f, 200.0f, 0 } }, { 0, ccEntryGimIdol, 1, 0, 0, 0, 0, "", { 12, "XGSABOD1.CCS" } } },
    { { { "Treasure", "IDOL_FIRE", 1048576, 39, 0, 0, 0, 60.0f, 200.0f, 0 } }, { 0, ccEntryGimIdol, 1, 0, 0, 0, 0, "", { 12, "XGSFBOD1.CCS" } } },
    { { { "Treasure", "IDOL_WOOD", 1048576, 40, 0, 0, 0, 60.0f, 200.0f, 0 } }, { 0, ccEntryGimIdol, 1, 0, 0, 0, 0, "", { 12, "XGSWBOD1.CCS" } } },
    { { { "Treasure", "IDOL_THUNDER", 1048576, 41, 0, 0, 0, 60.0f, 200.0f, 0 } }, { 0, ccEntryGimIdol, 1, 0, 0, 0, 0, "", { 12, "XGSLBOD1.CCS" } } },
    { { { "Treasure", "IDOL_SOIL", 1048576, 42, 0, 0, 0, 60.0f, 200.0f, 0 } }, { 0, ccEntryGimIdol, 1, 0, 0, 0, 0, "", { 12, "XGSEBOD1.CCS" } } },
    { { { "Treasure", "IDOL_DARK", 1048576, 43, 0, 0, 0, 60.0f, 200.0f, 0 } }, { 0, ccEntryGimIdol, 1, 0, 0, 0, 0, "", { 12, "XGSDBOD1.CCS" } } },
    { { { "Zeit Statue", "IDOL_TIME", 2097152, 44, 0, 0, 0, 200.0f, 200.0f, 0 } }, { 0, ccEntryGimIdol, 1, 0, 0, 0, 0, "", { 12, "XGSTBOD1.CCS" } } },
    { { { "\x8A\xF8\x82\xB6\x82\xE1\x83{\x83P", "PG_FLAG", 0, 45, 0, 0, 0, 200.0f, 200.0f, 0 } }, { 0, ccEntryPgFlag, 1, 0, 0, 0, 0, "", { 15, "XP_FLAG.CCS" } } },
};
