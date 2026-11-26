// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 900000
#pragma name_counter 985 after 22
#pragma name_counter 1367 after 43
#include "source/namemsg.h"
#include "source/desktop_media.h"
#include "source/walltbl.h"

// Unlockable wallpapers
int ORIGINAL_WALL_1 = 49;
int ORIGINAL_WALL_2 = 50;
int ORIGINAL_WALL_3 = 51;
int MAX_WALL_NUM = ORIGINAL_WALL_1;

ccFileList wall00[2] = { { 3, "XDDWAL00.CCS" }, { -1, 0 } };
ccFileList wall01[2] = { { 3, "XDDWAL01.CCS" }, { -1, 0 } };
ccFileList wall02[2] = { { 3, "XDDWAL02.CCS" }, { -1, 0 } };
ccFileList wall03[2] = { { 3, "XDDWAL03.CCS" }, { -1, 0 } };
ccFileList wall04[2] = { { 3, "XDDWAL04.CCS" }, { -1, 0 } };
ccFileList wall05[2] = { { 3, "XDDWAL05.CCS" }, { -1, 0 } };
ccFileList wall06[2] = { { 3, "XDDWAL06.CCS" }, { -1, 0 } };
ccFileList wall07[2] = { { 3, "XDDWAL07.CCS" }, { -1, 0 } };
ccFileList wall08[2] = { { 3, "XDDWAL08.CCS" }, { -1, 0 } };
ccFileList wall09[2] = { { 3, "XDDWAL09.CCS" }, { -1, 0 } };
ccFileList wall10[2] = { { 3, "XDDWAL10.CCS" }, { -1, 0 } };
ccFileList wall11[2] = { { 3, "XDDWAL11.CCS" }, { -1, 0 } };
ccFileList wall12[2] = { { 3, "XDDWAL12.CCS" }, { -1, 0 } };
ccFileList wall13[2] = { { 3, "XDDWAL13.CCS" }, { -1, 0 } };
ccFileList wall14[2] = { { 3, "XDDWAL14.CCS" }, { -1, 0 } };
ccFileList wall15[2] = { { 3, "XDDWAL15.CCS" }, { -1, 0 } };
ccFileList wall16[2] = { { 3, "XDDWAL16.CCS" }, { -1, 0 } };
ccFileList wall17[2] = { { 3, "XDDWAL17.CCS" }, { -1, 0 } };
ccFileList wall18[2] = { { 3, "XDDWAL18.CCS" }, { -1, 0 } };
ccFileList wall19[2] = { { 3, "XDDWAL19.CCS" }, { -1, 0 } };
ccFileList wall20[2] = { { 3, "XDDWAL20.CCS" }, { -1, 0 } };
ccFileList wall21[2] = { { 3, "XDDWAL21.CCS" }, { -1, 0 } };
ccFileList wall22[2] = { { 3, "XDDWAL22.CCS" }, { -1, 0 } };
ccFileList wall23[2] = { { 3, "XDDWAL23.CCS" }, { -1, 0 } };
ccFileList wall24[2] = { { 3, "XDDWAL24.CCS" }, { -1, 0 } };
ccFileList wall25[2] = { { 3, "XDDWAL25.CCS" }, { -1, 0 } };
ccFileList wall26[2] = { { 3, "XDDWAL26.CCS" }, { -1, 0 } };
ccFileList wall27[2] = { { 3, "XDDWAL27.CCS" }, { -1, 0 } };
ccFileList wall28[2] = { { 3, "XDDWAL28.CCS" }, { -1, 0 } };
ccFileList wall29[2] = { { 3, "XDDWAL29.CCS" }, { -1, 0 } };
ccFileList wall30[2] = { { 3, "XDDWAL30.CCS" }, { -1, 0 } };
ccFileList wall31[2] = { { 3, "XDDWAL31.CCS" }, { -1, 0 } };
ccFileList wall32[2] = { { 3, "XDDWAL32.CCS" }, { -1, 0 } };
ccFileList wall33[2] = { { 3, "XDDWAL33.CCS" }, { -1, 0 } };
ccFileList wall34[2] = { { 3, "XDDWAL34.CCS" }, { -1, 0 } };
ccFileList wall35[2] = { { 3, "XDDWAL35.CCS" }, { -1, 0 } };
ccFileList wall36[2] = { { 3, "XDDWAL36.CCS" }, { -1, 0 } };
ccFileList wall37[2] = { { 3, "XDDWAL37.CCS" }, { -1, 0 } };
ccFileList wall38[2] = { { 3, "XDDWAL38.CCS" }, { -1, 0 } };
ccFileList wall39[2] = { { 3, "XDDWAL39.CCS" }, { -1, 0 } };
ccFileList wall40[2] = { { 3, "XDDWAL40.CCS" }, { -1, 0 } };
ccFileList wall41[2] = { { 3, "XDDWAL41.CCS" }, { -1, 0 } };
ccFileList wall42[2] = { { 3, "XDDWAL42.CCS" }, { -1, 0 } };
ccFileList wall43[2] = { { 3, "XDDWAL43.CCS" }, { -1, 0 } };
ccFileList wall44[2] = { { 3, "XDDWAL44.CCS" }, { -1, 0 } };
ccFileList wall45[2] = { { 3, "XDDWAL45.CCS" }, { -1, 0 } };
ccFileList wall46[2] = { { 3, "XDDWAL46.CCS" }, { -1, 0 } };
ccFileList wall47[2] = { { 3, "XDDWAL47.CCS" }, { -1, 0 } };
ccFileList wall48[2] = { { 3, "XDDWAL48.CCS" }, { -1, 0 } };
ccFileList wall0[2] = { { 3, "XDDWALL0.CCS" }, { -1, 0 } };
ccFileList wall1[2] = { { 3, "XDDWALL1.CCS" }, { -1, 0 } };
ccFileList wall2[2] = { { 3, "XDDWALL2.CCS" }, { -1, 0 } };

WallData WallTbl[53] = {
    { "Image 01", 0, wall00, "xddwal00", "ANM_xddwal00_a", "Yoshiyuki Sadamoto\0Kite Color" },
    { "Image 02", 1, wall01, "xddwal01", "ANM_xddwal01_a", "Yoshiyuki Sadamoto\0Kite Rough 1" },
    { "Image 03", 2, wall02, "xddwal02", "ANM_xddwal02_a", "Yoshiyuki Sadamoto\0Kite Rough 2" },
    { "Image 04", 3, wall03, "xddwal03", "ANM_xddwal03_a", "Yoshiyuki Sadamoto\0Orca Color" },
    { "Image 05", 4, wall04, "xddwal04", "ANM_xddwal04_a", "Yoshiyuki Sadamoto\0Orca Rough 1" },
    { "Image 06", 5, wall05, "xddwal05", "ANM_xddwal05_a", "Yoshiyuki Sadamoto\0Orca Rough 2" },
    { "Image 07", 6, wall06, "xddwal06", "ANM_xddwal06_a", "Yoshiyuki Sadamoto\0BlackRose Color" },
    { "Image 08", 7, wall07, "xddwal07", "ANM_xddwal07_a", "Yoshiyuki Sadamoto\0BlackRose Rough 1" },
    { "Image 09", 8, wall08, "xddwal08", "ANM_xddwal08_a", "Rei Isumi\0BlackRose and Kite 1" },
    { "Image 10", 9, wall09, "xddwal09", "ANM_xddwal09_a", "Rei Isumi\0BlackRose and Kite 2" },
    { "Image 11", 10, wall10, "xddwal10", "ANM_xddwal10_a", "Liminality\0Color Illustration 1" },
    { "Image 12", 11, wall11, "xddwal11", "ANM_xddwal11_a", "SIGN\0Color Illustration 1" },
    { "Image 13", 12, wall12, "xddwal12", "ANM_xddwal12_a", "SIGN\0Color Illustration 2" },
    { "Image 14", 13, wall13, "xddwal13", "ANM_xddwal13_a", "Yoshiyuki Sadamoto\0Balmung Color" },
    { "Image 15", 14, wall14, "xddwal14", "ANM_xddwal14_a", "Yoshiyuki Sadamoto\0Balmung Rough" },
    { "Image 16", 15, wall15, "xddwal15", "ANM_xddwal15_a", "Yoshiyuki Sadamoto\0Elk Color 1" },
    { "Image 17", 16, wall16, "xddwal16", "ANM_xddwal16_a", "Yoshiyuki Sadamoto\0Elk Color 2" },
    { "Image 18", 17, wall17, "xddwal17", "ANM_xddwal17_a", "Yoshiyuki Sadamoto\0Elk Rough" },
    { "Image 19", 18, wall18, "xddwal18", "ANM_xddwal18_a", "Yoshiyuki Sadamoto\0Mia Color" },
    { "Image 20", 19, wall19, "xddwal19", "ANM_xddwal19_a", "Yoshiyuki Sadamoto\0Mia Rough" },
    { "Image 21", 20, wall20, "xddwal20", "ANM_xddwal20_a", "Yoshiyuki Sadamoto\0Aura Color" },
    { "Image 22", 21, wall21, "xddwal21", "ANM_xddwal21_a", "Rei Isumi\0Kite Color" },
    { "Image 23", 22, wall22, "xddwal22", "ANM_xddwal22_a", "Liminality\0Color Illustration 2" },
    { "Image 24", 23, wall23, "xddwal23", "ANM_xddwal23_a", "Liminality\0Color Illustration 3" },
    { "Image 25", 24, wall24, "xddwal24", "ANM_xddwal24_a", "SIGN\0Color Illustration 3" },
    { "Image 26", 25, wall25, "xddwal25", "ANM_xddwal25_a", "Yoshiyuki Sadamoto\0Helba Color" },
    { "Image 27", 26, wall26, "xddwal26", "ANM_xddwal26_a", "Yoshiyuki Sadamoto\0Sanjuro Color" },
    { "Image 28", 27, wall27, "xddwal27", "ANM_xddwal27_a", "Yoshiyuki Sadamoto\0Gardenia Color" },
    { "Image 29", 28, wall28, "xddwal28", "ANM_xddwal28_a", "Yoshiyuki Sadamoto\0Moonstone Color" },
    { "Image 30", 29, wall29, "xddwal29", "ANM_xddwal29_a", "Yoshiyuki Sadamoto\0Mistral Color" },
    { "Image 31", 30, wall30, "xddwal30", "ANM_xddwal30_a", "Yoshiyuki Sadamoto\0Mistral Rough" },
    { "Image 32", 31, wall31, "xddwal31", "ANM_xddwal31_a", "Yoshiyuki Sadamoto\0Piros Color" },
    { "Image 33", 32, wall32, "xddwal32", "ANM_xddwal32_a", "Yoshiyuki Sadamoto\0Piros Rough" },
    { "Image 34", 33, wall33, "xddwal33", "ANM_xddwal33_a", "Rei Isumi\0BlackRose Color" },
    { "Image 35", 34, wall34, "xddwal34", "ANM_xddwal34_a", "Liminality\0Color Illustration 4" },
    { "Image 36", 35, wall35, "xddwal35", "ANM_xddwal35_a", "SIGN\0Color Illustration 4" },
    { "Image 37", 36, wall36, "xddwal36", "ANM_xddwal36_a", "Yoshiyuki Sadamoto\0Orca Color 2" },
    { "Image 38", 37, wall37, "xddwal37", "ANM_xddwal37_a", "Yoshiyuki Sadamoto\0Wiseman Color" },
    { "Image 39", 38, wall38, "xddwal38", "ANM_xddwal38_a", "Yoshiyuki Sadamoto\0Wiseman Rough" },
    { "Image 40", 39, wall39, "xddwal39", "ANM_xddwal39_a", "Yoshiyuki Sadamoto\0Natsume Color" },
    { "Image 41", 40, wall40, "xddwal40", "ANM_xddwal40_a", "Yoshiyuki Sadamoto\0Nuke Usagimaru Color" },
    { "Image 42", 41, wall41, "xddwal41", "ANM_xddwal41_a", "Yoshiyuki Sadamoto\0Rachel Color" },
    { "Image 43", 42, wall42, "xddwal42", "ANM_xddwal42_a", "Yoshiyuki Sadamoto\0Marlo Color" },
    { "Image 44", 43, wall43, "xddwal43", "ANM_xddwal43_a", "Yoshiyuki Sadamoto\0Terashima Ryoko Color" },
    { "Image 45", 44, wall44, "xddwal44", "ANM_xddwal44_a", "\x96\xA2\x92\xE8\0\x96\xA2\x92\xE8" },
    { "Image 46", 45, wall45, "xddwal45", "ANM_xddwal45_a", "\x96\xA2\x92\xE8\0\x96\xA2\x92\xE8" },
    { "Image 47", 46, wall46, "xddwal46", "ANM_xddwal46_a", "\x96\xA2\x92\xE8\0\x96\xA2\x92\xE8" },
    { "Image 48", 47, wall47, "xddwal47", "ANM_xddwal47_a", "\x96\xA2\x92\xE8\0\x96\xA2\x92\xE8" },
    { "Image 49", 48, wall48, "xddwal48", "ANM_xddwal48_a", "\x96\xA2\x92\xE8\0\x96\xA2\x92\xE8" },
    { "Original 01", 49, wall0, "xddwall0", "ANM_xddwall0", "ALTIMIT\0Orange Blossom" },
    { "Original 02", 50, wall1, "xddwall1", "ANM_xddwall1", "ALTIMIT\0Red Eye" },
    { "Original 03", 51, wall2, "xddwall2", "ANM_xddwall2", "ALTIMIT\0Blue Moon" },
    { DESKTOP_MEDIA_END, -1, 0, "", 0, 0 },
};
