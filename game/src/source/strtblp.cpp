// The compiler numbers of retail's private names (#pragma name_counter, see docs).
#pragma name_counter 736
#pragma name_counter 915 after 162
#include "source/strtbl.h"

#include "source/strtblp_files.inc"

STREAMDATA* streamTblE[134] = {
    strTitle1_1TblE, strTitle1_2TblE, str0001TblE, str0090TblE,  str0110TblE, str0120TblE, str0130TblE,    str0150TblE,    str0240TblE,  str0250TblE,    str0300TblE,
    str0301TblE,     str0305TblE,     str0350TblE, str0570TblE,  str0580TblE, str0610TblE, str9101TblE,    str9102TblE,    strdummyTblE, str9104TblE,    strTitle2_1Tbl,
    strTitle2_2Tbl,  str0695Tbl,      str0710Tbl,  str0770Tbl,   str0780Tbl,  str0820Tbl,  str0880Tbl,     str0885Tbl,     str0932Tbl,   str1040Tbl,     str1041Tbl,
    str1050Tbl,      str1070Tbl,      str1090Tbl,  str9201Tbl,   str9202Tbl,  str9203Tbl,  str9204Tbl,     str9205Tbl,     str9206Tbl,   str9207Tbl,     str9301Tbl,
    str9302Tbl,      str9303Tbl,      str9304Tbl,  strdummyTblE, str9902Tbl,  str9903Tbl,  strTitle3_1Tbl, strTitle3_2Tbl, str1195Tbl,   str1200Tbl,     str1210Tbl,
    str1250Tbl,      str1270Tbl,      str1280Tbl,  str1310Tbl,   str1420Tbl,  str1430Tbl,  str1460Tbl,     str1492Tbl,     str1500Tbl,   str1610Tbl,     str1620Tbl,
    str9401Tbl,      str9402Tbl,      str9408Tbl,  str9502Tbl,   str9503Tbl,  str9504Tbl,  str9505Tbl,     str9912Tbl,     str9913Tbl,   strTitle4_1Tbl, strTitle4_2Tbl,
    str1795Tbl,      str1800Tbl,      str1930Tbl,  str1940Tbl,   str1980Tbl,  str2020Tbl,  str2030Tbl,     str2031Tbl,     str2060Tbl,   str2061Tbl,     str2062Tbl,
    str2070Tbl,      str9601Tbl,      str9602Tbl,  str9603Tbl,   str9604Tbl,  str9701Tbl,  str9702Tbl,     str9703Tbl,     str9704Tbl,   str9705Tbl,     str9706Tbl,
    str9801Tbl,      str9802Tbl,      str9824Tbl,  str9922Tbl,   str9923Tbl,  str9932Tbl,  str9934Tbl,     str6100TblE,    str7000TblE,  str8000TblE,    str8100TblE,
    str8200TblE,     str8300TblE,     str8801TblE, str8802TblE,  str8803TblE, str8804TblE, str8805TblE,    str8806TblE,    str8807TblE,  str8808TblE,    str3001Tbl,
    str3010Tbl,      str3020Tbl,      str3030Tbl,  str3040Tbl,   str3110Tbl,  str3111Tbl,  str3200Tbl,     str3340Tbl,     str3420Tbl,   str3430Tbl,     str3440Tbl,
    str3450Tbl,      strdummyTblE,
};

#ifdef PC_PORT
#include "pc_text.h"
#include "source/strtblp_registry.inc" // (the asset overlay's text patching)
#endif
