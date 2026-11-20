// Town characters and their entries

ccChar* ccEntryRtownMerchant(ccEntry* entry);
ccChar* ccEntryRtownPC(ccEntry* entry);
ccChar* ccEntryDog(ccEntry* entry);
ccChar* ccEntryChibiGuso(ccEntry* entry);
extern ccEvMsgData weaponMsg[];
extern ccEvMsgData fairyMsg[];
extern ccEvMsgData itemMsg[];
extern ccEvMsgData magicMsg[];
extern ccEvMsgData recordMsg[];
extern ccEvMsgData breedMsg[];
extern ccEvMsgData sysopeMsg[];
extern ccEvMsgData pcMsg0[];
extern ccEvMsgData pcMsg1[];
extern ccEvMsgData pcMsg2[];
extern ccEvMsgData pcMsg3[];
extern ccEvMsgData pcMsg4[];
extern ccEvMsgData pcMsg5[];
extern ccEvMsgData pcMsg6[];
extern ccEvMsgData pcMsg7[];
extern ccEvMsgData pcMsg8[];
extern ccEvMsgData pcMsg9[];
extern ccEvMsgData pcMsg10[];
extern ccEvMsgData pcMsg11[];
extern ccEvMsgData pcMsg12[];
extern ccEvMsgData pcMsg13[];
extern ccEvMsgData pcMsg14[];
extern ccEvMsgData pcMsg15[];
extern ccEvMsgData pcMsg16[];
extern ccEvMsgData pcMsg17[];
extern ccEvMsgData pcMsg18[];
extern ccEvMsgData pcMsg19[];
extern ccEvMsgData pcMsg20[];
extern ccEvMsgData pcMsg21[];
extern ccEvMsgData pcMsg22[];
extern ccEvMsgData pcMsg23[];
extern ccEvMsgData pcMsg24[];
extern ccEvMsgData pcMsg25[];
extern ccEvMsgData pcMsg26[];
extern ccEvMsgData pcMsg27[];
extern ccEvMsgData pcMsg28[];
extern ccEvMsgData pcMsg29[];
extern ccEvMsgData pcMsg30[];
extern ccEvMsgData pcMsg31[];
extern ccEvMsgData pcMsg32[];
extern ccEvMsgData pcMsg33[];
extern ccEvMsgData pcMsg34[];
extern ccEvMsgData pcMsg35[];
extern ccEvMsgData tpcMsg0[];
extern ccEvMsgData tpcMsg1[];
extern ccEvMsgData tpcMsg2[];
extern ccEvMsgData tpcMsg3[];
extern ccEvMsgData tpcMsg4[];
extern ccEvMsgData tpcMsg5[];
extern ccEvMsgData tpcMsg6[];
extern ccEvMsgData tpcMsg7[];
extern ccEvMsgData inuMsg0[];
extern ccEvMsgData inuMsg1[];
extern ccEvMsgData inuMsg2[];
extern ccEvMsgData inuMsg3[];
extern ccEvMsgData kusoKizokuMsg[];
extern ccEvMsgData kusoIronMsg[];
extern ccEvMsgData poisonGusoMsg[];
extern ccEvMsgData kusoBoneMsg[];
extern ccEvMsgData suneGusoMsg[];
extern ccEvMsgData kusoAquaMsg[];
extern ccEvMsgData kusoMilkMsg[];
extern ccEvMsgData kusoRockerMsg[];
extern ccEvMsgData kusoWoodMsg[];
extern ccEvMsgData chibiMsg[];
extern ccEvMsgData chibiMsgB[];

ccNpcTable npcTbl[175] = {
    { { { "Weapon Shop", "EQUIPSHOP", 256, 0, 0, 0, 0, 180.0f, 100.0f, weaponMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR1.CCS" } } },
    { { { "Elf's Haven", "FAIRYSHOP", 512, 1, 0, 0, 0, 180.0f, 100.0f, fairyMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR1.CCS" } } },
    { { { "Item Shop", "ITEMSHOP", 1024, 2, 0, 0, 0, 180.0f, 100.0f, itemMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR1.CCS" } } },
    { { { "Magic Shop", "MAGICSHOP", 2048, 3, 0, 0, 0, 180.0f, 100.0f, magicMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR1.CCS" } } },
    { { { "Recorder", "RECORDER", 4096, 4, 0, 0, 0, 180.0f, 100.0f, recordMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR1.CCS" } } },
    { { { "Weapon Shop", "EQUIPSHOP", 256, 5, 0, 0, 0, 180.0f, 100.0f, weaponMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR2.CCS" } } },
    { { { "Elf's Haven", "FAIRYSHOP", 512, 6, 0, 0, 0, 180.0f, 100.0f, fairyMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR2.CCS" } } },
    { { { "Item Shop", "ITEMSHOP", 1024, 7, 0, 0, 0, 180.0f, 100.0f, itemMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR2.CCS" } } },
    { { { "Magic Shop", "MAGICSHOP", 2048, 8, 0, 0, 0, 180.0f, 100.0f, magicMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR2.CCS" } } },
    { { { "Recorder", "RECORDER", 4096, 9, 0, 0, 0, 180.0f, 100.0f, recordMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR2.CCS" } } },
    { { { "Grunt Shop", "BREEDER", 134217728, 10, 0, 0, 0, 180.0f, 45.0f, breedMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR2.CCS" } } },
    { { { "Weapon Shop", "EQUIPSHOP", 256, 11, 0, 0, 0, 180.0f, 100.0f, weaponMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR3.CCS" } } },
    { { { "Elf's Haven", "FAIRYSHOP", 512, 12, 0, 0, 0, 180.0f, 100.0f, fairyMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR3.CCS" } } },
    { { { "Item Shop", "ITEMSHOP", 1024, 13, 0, 0, 0, 180.0f, 100.0f, itemMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR3.CCS" } } },
    { { { "Magic Shop", "MAGICSHOP", 2048, 14, 0, 0, 0, 180.0f, 100.0f, magicMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR3.CCS" } } },
    { { { "Recorder", "RECORDER", 4096, 15, 0, 0, 0, 180.0f, 100.0f, recordMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR3.CCS" } } },
    { { { "Grunt Shop", "BREEDER", 134217728, 16, 0, 0, 0, 180.0f, 45.0f, breedMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR3.CCS" } } },
    { { { "Weapon Shop", "EQUIPSHOP", 256, 17, 0, 0, 0, 180.0f, 100.0f, weaponMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR4.CCS" } } },
    { { { "Elf's Haven", "FAIRYSHOP", 512, 18, 0, 0, 0, 180.0f, 100.0f, fairyMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR4.CCS" } } },
    { { { "Item Shop", "ITEMSHOP", 1024, 19, 0, 0, 0, 180.0f, 100.0f, itemMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR4.CCS" } } },
    { { { "Magic Shop", "MAGICSHOP", 2048, 20, 0, 0, 0, 180.0f, 100.0f, magicMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR4.CCS" } } },
    { { { "Recorder", "RECORDER", 4096, 21, 0, 0, 0, 180.0f, 100.0f, recordMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR4.CCS" } } },
    { { { "Grunt Shop", "BREEDER", 134217728, 22, 0, 0, 0, 180.0f, 45.0f, breedMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR4.CCS" } } },
    { { { "Weapon Shop", "EQUIPSHOP", 256, 23, 0, 0, 0, 180.0f, 100.0f, weaponMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR2.CCS" } } },
    { { { "Elf's Haven", "FAIRYSHOP", 512, 24, 0, 0, 0, 180.0f, 100.0f, fairyMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR2.CCS" } } },
    { { { "Item Shop", "ITEMSHOP", 1024, 25, 0, 0, 0, 180.0f, 100.0f, itemMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR3.CCS" } } },
    { { { "Magic Shop", "MAGICSHOP", 2048, 26, 0, 0, 0, 180.0f, 100.0f, magicMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR3.CCS" } } },
    { { { "Recorder", "RECORDER", 4096, 27, 0, 0, 0, 180.0f, 100.0f, recordMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR4.CCS" } } },
    { { { "Grunt Shop", "BREEDER", 134217728, 28, 0, 0, 0, 180.0f, 45.0f, breedMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR4.CCS" } } },
    { { { "Administrator", "SYSOPE", 16, 29, 0, 0, 0, 180.0f, 45.0f, sysopeMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR1.CCS" } } },
    { { { "Wing", "PC0", 8, 30, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTBU2.CCS" } } },
    { { { "Macky", "PC1", 8, 31, 0, 0, 0, 180.0f, 45.0f, pcMsg1 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTWM3.CCS" } } },
    { { { "NOVA", "PC2", 8, 32, 0, 0, 0, 180.0f, 45.0f, pcMsg2 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_chb2bod1v2", { 10, "CTHB2.CCS" } } },
    { { { "Sachiko", "PC3", 8, 33, 0, 0, 0, 180.0f, 45.0f, pcMsg3 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTWM4.CCS" } } },
    { { { "Neja", "PC4", 8, 34, 0, 0, 0, 180.0f, 45.0f, pcMsg4 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTTU3.CCS" } } },
    { { { "Heavy", "PC5", 8, 35, 0, 0, 0, 180.0f, 45.0f, pcMsg5 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cwitbodyv1", { 10, "CTWIT.CCS" } } },
    { { { "Benkei", "PC6", 8, 36, 0, 0, 0, 180.0f, 45.0f, pcMsg6 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTH_K.CCS" } } },
    { { { "Hayate", "PC7", 8, 37, 0, 0, 0, 180.0f, 45.0f, pcMsg7 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTTU2.CCS" } } },
    { { { "Task", "PC8", 8, 38, 0, 0, 0, 180.0f, 45.0f, pcMsg8 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTLA1.CCS" } } },
    { { { "Hinata", "PC9", 8, 39, 0, 0, 0, 180.0f, 45.0f, pcMsg9 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTBU5.CCS" } } },
    { { { "A-Kichi", "PC10", 8, 40, 0, 0, 0, 180.0f, 45.0f, pcMsg10 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTWM1.CCS" } } },
    { { { "Cleama", "PC11", 8, 41, 0, 0, 0, 180.0f, 45.0f, pcMsg11 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTLA2.CCS" } } },
    { { { "Grid", "PC12", 8, 42, 0, 0, 0, 180.0f, 45.0f, pcMsg12 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cla1bod1v1", { 10, "CTLA1.CCS" } } },
    { { { "Quess", "PC13", 8, 43, 0, 0, 0, 180.0f, 45.0f, pcMsg13 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cwm4bodyv1", { 10, "CTWM4.CCS" } } },
    { { { "Nekoski", "PC14", 8, 44, 0, 0, 0, 180.0f, 45.0f, pcMsg14 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_ch_k1bodyv1", { 10, "CTH_K.CCS" } } },
    { { { "Gyokuro", "PC15", 8, 45, 0, 0, 0, 180.0f, 45.0f, pcMsg15 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cwm3bod1v1", { 10, "CTWM3.CCS" } } },
    { { { "Osugi", "PC16", 8, 46, 0, 0, 0, 180.0f, 45.0f, pcMsg16 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cbu2bodyv1", { 10, "CTBU2.CCS" } } },
    { { { "Acerola", "PC17", 8, 47, 0, 0, 0, 180.0f, 45.0f, pcMsg17 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTVAL.CCS" } } },
    { { { "Borscht", "PC18", 8, 48, 0, 0, 0, 180.0f, 45.0f, pcMsg18 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTBU4.CCS" } } },
    { { { "M-78", "PC19", 8, 49, 0, 0, 0, 180.0f, 45.0f, pcMsg19 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cbu4bodyv1", { 10, "CTBU4.CCS" } } },
    { { { "Yuckey", "PC20", 8, 50, 0, 0, 0, 180.0f, 45.0f, pcMsg20 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_wm1bodyv1", { 10, "CTWM1.CCS" } } },
    { { { "Nijukata", "PC21", 8, 51, 0, 0, 0, 180.0f, 45.0f, pcMsg21 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_chb2bod1v1", { 10, "CTHB2.CCS" } } },
    { { { "Hirami", "PC22", 8, 52, 0, 0, 0, 180.0f, 45.0f, pcMsg22 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cbu5bodyv1", { 10, "CTBU5.CCS" } } },
    { { { "Henako", "PC23", 8, 53, 0, 0, 0, 180.0f, 45.0f, pcMsg23 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTWM4.CCS" } } },
    { { { "BIG", "PC24", 8, 54, 0, 0, 0, 180.0f, 45.0f, pcMsg24 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cbu4bodyv2", { 10, "CTBU4.CCS" } } },
    { { { "Yuji", "PC25", 8, 55, 0, 0, 0, 180.0f, 45.0f, pcMsg25 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cbu2bodyv3", { 10, "CTBU2.CCS" } } },
    { { { "Cima", "PC26", 8, 56, 0, 0, 0, 180.0f, 45.0f, pcMsg26 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cva1all1v1", { 10, "CTVAL.CCS" } } },
    { { { "Koji", "PC27", 8, 57, 0, 0, 0, 180.0f, 45.0f, pcMsg27 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cwm3bod1v3", { 10, "CTWM3.CCS" } } },
    { { { "Crest", "PC28", 8, 58, 0, 0, 0, 180.0f, 45.0f, pcMsg28 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_ch_k1bodyv2", { 10, "CTH_K.CCS" } } },
    { { { "Mayunosuke", "PC29", 8, 59, 0, 0, 0, 180.0f, 45.0f, pcMsg29 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_chb2bod1v3", { 10, "CTHB2.CCS" } } },
    { { { "Mutsuki", "PC30", 8, 60, 0, 0, 0, 180.0f, 45.0f, pcMsg30 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cbu4bodyv4", { 10, "CTBU4.CCS" } } },
    { { { "Oborozukiyo", "PC31", 8, 61, 0, 0, 0, 180.0f, 45.0f, pcMsg31 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_ctu3bod1v4", { 10, "CTTU3.CCS" } } },
    { { { "Bell", "PC32", 8, 62, 0, 0, 0, 180.0f, 45.0f, pcMsg32 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_ctu2bodyv2", { 10, "CTTU2.CCS" } } },
    { { { "Cossack Leader", "PC33", 8, 63, 0, 0, 0, 180.0f, 45.0f, pcMsg33 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cwm3bod1v4", { 10, "CTWM3.CCS" } } },
    { { { "Alue", "PC34", 8, 64, 0, 0, 0, 180.0f, 45.0f, pcMsg34 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_wm1bodyv3", { 10, "CTWM1.CCS" } } },
    { { { "Alpha Ichigoro", "PC35", 8, 65, 0, 0, 0, 180.0f, 45.0f, pcMsg35 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cla1bod1v2", { 10, "CTLA1.CCS" } } },
    { { { "Alicia", "TPC0", 8, 66, 0, 0, 0, 180.0f, 45.0f, tpcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cbu5bodyv1", { 10, "CTBU5.CCS" } } },
    { { { "Stare", "TPC1", 8, 67, 0, 0, 0, 180.0f, 45.0f, tpcMsg1 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cwm4bodyv1", { 10, "CTWM4.CCS" } } },
    { { { "Flare", "TPC2", 8, 68, 0, 0, 0, 180.0f, 45.0f, tpcMsg2 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_ctu2bodyv2", { 10, "CTTU2.CCS" } } },
    { { { "Fool", "TPC3", 8, 69, 0, 0, 0, 180.0f, 45.0f, tpcMsg3 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cwm3bod1v2", { 10, "CTWM3.CCS" } } },
    { { { "Teria", "TPC4", 8, 70, 0, 0, 0, 180.0f, 45.0f, tpcMsg4 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cla2bodyv1", { 10, "CTLA2.CCS" } } },
    { { { "Waffle", "TPC5", 8, 71, 0, 0, 0, 180.0f, 45.0f, tpcMsg5 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_ctu3bod1v1", { 10, "CTTU3.CCS" } } },
    { { { "Cyan", "TPC6", 8, 72, 0, 0, 0, 180.0f, 45.0f, tpcMsg6 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTHB2.CCS" } } },
    { { { "Panta", "TPC7", 8, 73, 0, 0, 0, 180.0f, 45.0f, tpcMsg7 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_wm1bodyv2", { 10, "CTWM1.CCS" } } },
    { { { "Jutah", "TPC8", 8, 74, 0, 0, 0, 180.0f, 45.0f, tpcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_ctu3bod1v1", { 10, "CTTU3.CCS" } } },
    { { { "Annri", "TPC9", 8, 75, 0, 0, 0, 180.0f, 45.0f, tpcMsg1 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTWIT.CCS" } } },
    { { { "Benoit", "TPC10", 8, 76, 0, 0, 0, 180.0f, 45.0f, tpcMsg2 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_ctu3bod1v3", { 10, "CTTU3.CCS" } } },
    { { { "John", "TPC11", 8, 77, 0, 0, 0, 180.0f, 45.0f, tpcMsg3 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cbu4bodyv3", { 10, "CTBU4.CCS" } } },
    { { { "Micino", "TPC12", 8, 78, 0, 0, 0, 180.0f, 45.0f, tpcMsg4 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cbu5bodyv3", { 10, "CTBU5.CCS" } } },
    { { { "Tim", "TPC13", 8, 79, 0, 0, 0, 180.0f, 45.0f, tpcMsg5 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_wm1bodyv2", { 10, "CTWM1.CCS" } } },
    { { { "Edajima", "EVPC0", 8, 80, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTH_K.CCS" } } },
    { { { "Slayer", "EVPC1", 8, 81, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cbu2bodyv1", { 10, "CTBU2.CCS" } } },
    { { { "Apeiron", "EVPC2", 8, 82, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_ch_k1bodyv3", { 10, "CTH_K.CCS" } } },
    { { { "Bob", "EVPC3", 8, 83, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTLA1.CCS" } } },
    { { { "Erick", "EVPC4", 8, 84, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_ctu3bod1v5", { 10, "CTTU3.CCS" } } },
    { { { "Linda", "EVPC5", 8, 85, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cva1all1v1", { 10, "CTVAL.CCS" } } },
    { { { "Meg", "EVPC6", 8, 86, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cbu5bodyv2", { 10, "CTBU5.CCS" } } },
    { { { "Heril", "EVPC7", 8, 87, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTVAL.CCS" } } },
    { { { "Moeri", "EVPC8", 8, 88, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTTU2.CCS" } } },
    { { { "Meria", "EVPC9", 8, 89, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTWIT.CCS" } } },
    { { { "Yunore", "EVPC10", 8, 90, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cwm4bodyv2", { 10, "CTWM4.CCS" } } },
    { { { "Morgan", "EVPC11", 8, 91, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cbu4bodyv4", { 10, "CTBU4.CCS" } } },
    { { { "Nece", "EVPC12", 8, 92, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_wm1bodyv1", { 10, "CTWM1.CCS" } } },
    { { { "Sasaki", "EVPC13", 8, 93, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTWM3.CCS" } } },
    { { { "Q", "EVPC14", 8, 94, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cbu2bodyv2", { 10, "CTBU2.CCS" } } },
    { { { "Melon", "EVPC15", 8, 95, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTWM4.CCS" } } },
    { { { "Justice", "EVPC16", 8, 96, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTBU4.CCS" } } },
    { { { "Peace", "EVPC17", 8, 97, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_ch_k1bodyv1", { 10, "CTH_K.CCS" } } },
    { { { "Anne", "EVPC18", 8, 98, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_ctu3bod1v1", { 10, "CTTU3.CCS" } } },
    { { { "Bate", "EVPC19", 8, 99, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTH_K.CCS" } } },
    { { { "Catherine", "EVPC20", 8, 100, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cwm4bodyv2", { 10, "CTWM4.CCS" } } },
    { { { "Dick", "EVPC21", 8, 101, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cwm3bod1v1", { 10, "CTWM3.CCS" } } },
    { { { "Tartarga", "EVPC22", 8, 102, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTS1.CCS" } } },
    { { { "Culhwh", "EVPC23", 8, 103, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cts3bodyv1", { 10, "CTS3.CCS" } } },
    { { { "Spiritas", "EVPC24", 8, 104, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTS4.CCS" } } },
    { { { "Thea", "EVPC25", 8, 105, 0, 0, 0, 80.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTS2.CCS" } } },
    { { { "Dorin", "EVPC26", 8, 106, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTS3.CCS" } } },
    { { { "Sconk", "EVPC27", 8, 107, 0, 0, 0, 100.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTS5.CCS" } } },
    { { { "Toru", "EVPC31", 8, 108, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_ctu3bod1v4", { 10, "CTTU3.CCS" } } },
    { { { "Tsutomu", "EVPC32", 8, 109, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cwm3bod1v2", { 10, "CTWM3.CCS" } } },
    { { { "Kida", "EVPC33", 8, 110, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_wm1bodyv1", { 10, "CTWM1.CCS" } } },
    { { { "Akai", "EVPC34", 8, 111, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cla1bod1v2", { 10, "CTLA1.CCS" } } },
    { { { "Aoyama", "EVPC35", 8, 112, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_ch_k1bodyv1", { 10, "CTH_K.CCS" } } },
    { { { "Hybnos", "EVPC36", 8, 113, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cbu2bodyv2", { 10, "CTBU2.CCS" } } },
    { { { "Pina", "EVPC37", 8, 114, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cbu5bodyv1", { 10, "CTBU5.CCS" } } },
    { { { "Aqua Marine", "EVPC38", 8, 115, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTWM4.CCS" } } },
    { { { "Taro", "EVPC39", 8, 116, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTHB2.CCS" } } },
    { { { "Jiro", "EVPC40", 8, 117, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cbu2bodyv2", { 10, "CTBU2.CCS" } } },
    { { { "Hanako", "EVPC41", 8, 118, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_ctu2bodyv1", { 10, "CTTU2.CCS" } } },
    { { { "JJ", "EVPC42", 8, 119, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cla1bod1v1", { 10, "CTLA1.CCS" } } },
    { { { "Sieg", "EVPC43", 8, 120, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CBUZ.CCS" } } },
    { { { "Kaz", "EVPC44", 8, 121, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_wm1bodyv3", { 10, "CTWM1.CCS" } } },
    { { { "Tsukune", "EVPC45", 8, 122, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTBU4.CCS" } } },
    { { { "Martini", "EVPC46", 8, 123, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_ch_k1bodyv1", { 10, "CTH_K.CCS" } } },
    { { { "Anchovy", "EVPC47", 8, 124, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_ctu3bod1v5", { 10, "CTTU3.CCS" } } },
    { { { "Pancetta", "EVPC48", 8, 125, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cwm3bod1v2", { 10, "CTWM3.CCS" } } },
    { { { "2112", "EVPC49", 8, 126, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_chb2bod1v2", { 10, "CTHB2.CCS" } } },
    { { { "Sanche", "EVPC50", 8, 127, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "TEX_cla1bod1v2", { 10, "CTLA1.CCS" } } },
    { { { "Marlo", "EVSPC03", 8, 128, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 9, "CBU2BODY.CCS" } } },
    { { { "Sanjuro", "EVSPC04", 8, 129, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 9, "CHB2BODY.CCS" } } },
    { { { "Nuke Usagimaru", "EVSPC05", 8, 130, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 9, "CLA1BODY.CCS" } } },
    { { { "Balmung", "EVSPC06", 8, 131, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 9, "CBU1BODY.CCS" } } },
    { { { "Moonstone", "EVSPC07", 8, 132, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 9, "CTU3BODY.CCS" } } },
    { { { "Wiseman", "EVSPC09", 8, 133, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 9, "CWM3BODY.CCS" } } },
    { { { "Elk", "EVSPC10", 8, 134, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 9, "CWM1BODY.CCS" } } },
    { { { "Mistral", "EVSPC16", 8, 135, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 9, "CWM4BODY.CCS" } } },
    { { { "Aura", "EVSPC20", 8, 136, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "AUR1BODY.CCS" } } },
    { { { "Aura", "EVSPC21", 8, 137, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "AUR2BODY.CCS" } } },
    { { { "Sheraton", "WPC0", 8, 138, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTW3.CCS" } } },
    { { { "Plaird", "WPC1", 8, 139, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTW2.CCS" } } },
    { { { "Jinn", "WPC2", 8, 140, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CTW1.CCS" } } },
    { { { "Johnny", "NORA1", 67108864, 141, 0, 0, 0, 180.0f, 50.0f, inuMsg0 } }, { 0, ccEntryDog, 1, 0, 0, 0, 0, "", { 11, "CDOGBOD1.CCS" } } },
    { { { "Sal", "NORA2", 67108864, 142, 0, 0, 0, 180.0f, 50.0f, inuMsg1 } }, { 0, ccEntryDog, 1, 0, 0, 0, 0, "", { 11, "CDOGBOD1.CCS" } } },
    { { { "Lottel", "NORA3", 67108864, 143, 0, 0, 0, 180.0f, 50.0f, inuMsg2 } }, { 0, ccEntryDog, 1, 0, 0, 0, 0, "", { 11, "CDOGBOD1.CCS" } } },
    { { { "Suzie", "NORA4", 67108864, 144, 0, 0, 0, 180.0f, 50.0f, inuMsg3 } }, { 0, ccEntryDog, 1, 0, 0, 0, 0, "", { 11, "CDOGBOD1.CCS" } } },
    { { { "Noble Grunty", "INU0", 33554432, 145, 0, 0, 0, 180.0f, 50.0f, kusoKizokuMsg } }, { 0, ccEntryChibiGuso, 1, 0, 0, 0, 0, "", { 11, "CDOGBOD0.CCS" } } },
    { { { "Iron Grunty", "INU2", 33554432, 146, 0, 0, 0, 180.0f, 50.0f, kusoIronMsg } }, { 0, ccEntryChibiGuso, 1, 0, 0, 0, 0, "", { 11, "CDOGBOD2.CCS" } } },
    { { { "Poison Grunty", "INU3", 33554432, 147, 0, 0, 0, 180.0f, 50.0f, poisonGusoMsg } }, { 0, ccEntryChibiGuso, 1, 0, 0, 0, 0, "", { 11, "CDOGBOD3.CCS" } } },
    { { { "Bony Grunty", "INU4", 33554432, 148, 0, 0, 0, 180.0f, 50.0f, kusoBoneMsg } }, { 0, ccEntryChibiGuso, 1, 0, 0, 0, 0, "", { 11, "CDOGBOD4.CCS" } } },
    { { { "Snakey Grunty", "INU5", 33554432, 149, 0, 0, 0, 180.0f, 50.0f, suneGusoMsg } }, { 0, ccEntryChibiGuso, 1, 0, 0, 0, 0, "", { 11, "CDOGBOD5.CCS" } } },
    { { { "Aqua Grunty", "INU6", 33554432, 150, 0, 0, 0, 180.0f, 50.0f, kusoAquaMsg } }, { 0, ccEntryChibiGuso, 1, 0, 0, 0, 0, "", { 11, "CDOGBOD6.CCS" } } },
    { { { "Milky Grunty", "INU7", 33554432, 151, 0, 0, 0, 180.0f, 50.0f, kusoMilkMsg } }, { 0, ccEntryChibiGuso, 1, 0, 0, 0, 0, "", { 11, "CDOGBOD7.CCS" } } },
    { { { "Rocker Grunty", "INU8", 33554432, 152, 0, 0, 0, 180.0f, 50.0f, kusoRockerMsg } }, { 0, ccEntryChibiGuso, 1, 0, 0, 0, 0, "", { 11, "CDOGBOD8.CCS" } } },
    { { { "Woody Grunty", "INU9", 33554432, 153, 0, 0, 0, 180.0f, 50.0f, kusoWoodMsg } }, { 0, ccEntryChibiGuso, 1, 0, 0, 0, 0, "", { 11, "CDOGBOD9.CCS" } } },
    { { { "Little Grunty", "CHIBI1", 16777216, 154, 0, 0, 0, 70.0f, 50.0f, chibiMsg } }, { 0, ccEntryChibiGuso, 1, 0, 0, 0, 0, "", { 11, "CDOGBODA.CCS" } } },
    { { { "Little Grunty", "CHIBI2", 16777216, 155, 0, 0, 0, 100.0f, 50.0f, chibiMsg } }, { 0, ccEntryChibiGuso, 1, 0, 0, 0, 0, "", { 11, "CDOGBODA.CCS" } } },
    { { { "Grunty the Kid", "CHIBI3", 16777216, 156, 0, 0, 0, 80.0f, 50.0f, chibiMsgB } }, { 0, ccEntryChibiGuso, 1, 0, 0, 0, 0, "", { 11, "CDOGBODB.CCS" } } },
    { { { "Grunty the Kid", "CHIBI4", 16777216, 157, 0, 0, 0, 100.0f, 50.0f, chibiMsgB } }, { 0, ccEntryChibiGuso, 1, 0, 0, 0, 0, "", { 11, "CDOGBODB.CCS" } } },
    { { { "NPC", "NPC", 16, 158, 0, 0, 0, 180.0f, 45.0f, sysopeMsg } }, { 0, ccEntryRtownMerchant, 1, 0, 0, 0, 0, "", { 11, "CTR2.CCS" } } },
    { { { "Tsukasa", "TVPC0", 8, 159, 0, 0, 0, 180.0f, 45.0f, sysopeMsg } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CSIG_WM1.CCS" } } },
    { { { "Mimiru", "TVPC1", 8, 160, 0, 0, 0, 180.0f, 45.0f, sysopeMsg } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CSIG_HB1.CCS" } } },
    { { { "Bear", "TVPC2", 8, 161, 0, 0, 0, 180.0f, 45.0f, sysopeMsg } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CSIG_BU4.CCS" } } },
    { { { "Subaru", "TVPC3", 8, 162, 0, 0, 0, 180.0f, 45.0f, sysopeMsg } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CSIG_HA2.CCS" } } },
    { { { "Crim", "TVPC4", 8, 163, 0, 0, 0, 180.0f, 45.0f, sysopeMsg } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CSIG_LA1.CCS" } } },
    { { { "Silver Knight", "TVPC5", 8, 164, 0, 0, 0, 180.0f, 45.0f, sysopeMsg } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CSIG_BU2.CCS" } } },
    { { { "BT", "TVPC6", 8, 165, 0, 0, 0, 180.0f, 45.0f, sysopeMsg } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CSIG_WM3.CCS" } } },
    { { { "Sora", "TVPC7", 8, 166, 0, 0, 0, 180.0f, 45.0f, sysopeMsg } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CSIG_TU3.CCS" } } },
    { { { "A-20", "TVPC8", 8, 167, 0, 0, 0, 180.0f, 45.0f, sysopeMsg } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 10, "CSIG_TU2.CCS" } } },
    { { { "Piros", "EVSPC08", 8, 168, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 9, "CHA1BODY.CCS" } } },
    { { { "Natsume", "EVSPC11", 8, 169, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 9, "CTU2BODY.CCS" } } },
    { { { "Rachel", "EVSPC12", 8, 170, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 9, "CBU5BODY.CCS" } } },
    { { { "Gardenia", "EVSPC13", 8, 171, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 9, "CLA2BODY.CCS" } } },
    { { { "Terajima Ryoko", "EVSPC14", 8, 172, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 9, "CHA2BODY.CCS" } } },
    { { { "BlackRose", "EVSPC15", 8, 173, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 9, "CHB1BODY.CCS" } } },
    { { { "Helba", "EVSPC17", 8, 174, 0, 0, 0, 180.0f, 45.0f, pcMsg0 } }, { 0, ccEntryRtownPC, 1, 0, 0, 0, 0, "", { 9, "CWM2BODY.CCS" } } },
};
