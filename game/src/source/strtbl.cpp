// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 736
#pragma name_counter 877 after 140
#pragma name_counter 942 after 204
#include "source/strtbl.h"

#include "source/strtbl_files.inc"

STREAMDATA* streamTbl[134] = {
    strTitle1_1Tbl, strTitle1_2Tbl, str0001Tbl, str0090Tbl,  str0110Tbl, str0120Tbl, str0130Tbl,     str0150Tbl,     str0240Tbl,  str0250Tbl,     str0300Tbl,
    str0301Tbl,     str0305Tbl,     str0350Tbl, str0570Tbl,  str0580Tbl, str0610Tbl, str9101Tbl,     str9102Tbl,     strdummyTbl, str9104Tbl,     strTitle2_1Tbl,
    strTitle2_2Tbl, str0695Tbl,     str0710Tbl, str0770Tbl,  str0780Tbl, str0820Tbl, str0880Tbl,     str0885Tbl,     str0932Tbl,  str1040Tbl,     str1041Tbl,
    str1050Tbl,     str1070Tbl,     str1090Tbl, str9201Tbl,  str9202Tbl, str9203Tbl, str9204Tbl,     str9205Tbl,     str9206Tbl,  str9207Tbl,     str9301Tbl,
    str9302Tbl,     str9303Tbl,     str9304Tbl, strdummyTbl, str9902Tbl, str9903Tbl, strTitle3_1Tbl, strTitle3_2Tbl, str1195Tbl,  str1200Tbl,     str1210Tbl,
    str1250Tbl,     str1270Tbl,     str1280Tbl, str1310Tbl,  str1420Tbl, str1430Tbl, str1460Tbl,     str1492Tbl,     str1500Tbl,  str1610Tbl,     str1620Tbl,
    str9401Tbl,     str9402Tbl,     str9408Tbl, str9502Tbl,  str9503Tbl, str9504Tbl, str9505Tbl,     str9912Tbl,     str9913Tbl,  strTitle4_1Tbl, strTitle4_2Tbl,
    str1795Tbl,     str1800Tbl,     str1930Tbl, str1940Tbl,  str1980Tbl, str2020Tbl, str2030Tbl,     str2031Tbl,     str2060Tbl,  str2061Tbl,     str2062Tbl,
    str2070Tbl,     str9601Tbl,     str9602Tbl, str9603Tbl,  str9604Tbl, str9701Tbl, str9702Tbl,     str9703Tbl,     str9704Tbl,  str9705Tbl,     str9706Tbl,
    str9801Tbl,     str9802Tbl,     str9824Tbl, str9922Tbl,  str9923Tbl, str9932Tbl, str9934Tbl,     str6100Tbl,     str7000Tbl,  str8000Tbl,     str8100Tbl,
    str8200Tbl,     str8300Tbl,     str8801Tbl, str8802Tbl,  str8803Tbl, str8804Tbl, str8805Tbl,     str8806Tbl,     str8807Tbl,  str8808Tbl,     str3001Tbl,
    str3010Tbl,     str3020Tbl,     str3030Tbl, str3040Tbl,  str3110Tbl, str3111Tbl, str3200Tbl,     str3340Tbl,     str3420Tbl,  str3430Tbl,     str3440Tbl,
    str3450Tbl,     strdummyTbl,
};

ccGateHackOut str7000Out[28] = {
    { 19, 0 },   { 22, 1 },   { 23, 2 },   { 25, 3 },   { 27, 4 },   { 16, 5 },   { 44, 6 },   { 45, 7 },  { 46, 8 },  { 48, 9 },
    { 50, 10 },  { 52, 11 },  { 66, 12 },  { 71, 13 },  { 73, 14 },  { 74, 15 },  { 76, 16 },  { 77, 17 }, { 91, 18 }, { 100, 19 },
    { 101, 20 }, { 102, 21 }, { 103, 22 }, { 104, 23 }, { 105, 24 }, { 106, 25 }, { 108, 26 }, { -1, -1 },
};

#ifdef PC_PORT
#include "pc_text.h"
#include "source/strtbl_registry.inc" // (the asset overlay's text patching)
#endif
