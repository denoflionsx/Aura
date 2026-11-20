#ifndef STRTBL_H
#define STRTBL_H

class STREAMDATA {
public:
    /* 0x00 */ char* name;
    /* 0x04 */ int ofs;
    /* 0x08 */ int size;
    /* 0x0C */ signed short type;
    /* 0x0E */ signed short flag;
    /* 0x10 */ unsigned int gzip; // Decompressed size
}; /* size 0x14 */
#ifndef PC_PORT
typedef char check_size_STREAMDATA[sizeof(STREAMDATA) == 0x14 ? 1 : -1];
#endif

class ccGateHackOut {
public:
    /* 0x00 */ signed short areaNum;
    /* 0x02 */ signed short tblNum;
}; /* size 0x4 */

extern STREAMDATA str7000TblPre[];
extern STREAMDATA str7000TblTown[];
extern STREAMDATA str7000TblTownC[];
extern STREAMDATA str7000TblAfter[];
extern STREAMDATA* streamTbl[];
extern ccGateHackOut str7000Out[];
extern STREAMDATA str7000TblPreE[];
extern STREAMDATA str7000TblTownE[];
extern STREAMDATA str7000TblTownCE[];
extern STREAMDATA str7000TblAfterE[];
extern STREAMDATA* streamTblE[];
extern STREAMDATA strTitle2_1Tbl[];
extern STREAMDATA strTitle2_2Tbl[];
extern STREAMDATA strTitle3_1Tbl[];
extern STREAMDATA strTitle3_2Tbl[];
extern STREAMDATA strTitle4_1Tbl[];
extern STREAMDATA strTitle4_2Tbl[];
extern STREAMDATA str0695Tbl[];
extern STREAMDATA str0710Tbl[];
extern STREAMDATA str0770Tbl[];
extern STREAMDATA str0780Tbl[];
extern STREAMDATA str0820Tbl[];
extern STREAMDATA str0880Tbl[];
extern STREAMDATA str0885Tbl[];
extern STREAMDATA str0932Tbl[];
extern STREAMDATA str1040Tbl[];
extern STREAMDATA str1041Tbl[];
extern STREAMDATA str1050Tbl[];
extern STREAMDATA str1070Tbl[];
extern STREAMDATA str1090Tbl[];
extern STREAMDATA str1195Tbl[];
extern STREAMDATA str1200Tbl[];
extern STREAMDATA str1210Tbl[];
extern STREAMDATA str1250Tbl[];
extern STREAMDATA str1270Tbl[];
extern STREAMDATA str1280Tbl[];
extern STREAMDATA str1310Tbl[];
extern STREAMDATA str1420Tbl[];
extern STREAMDATA str1430Tbl[];
extern STREAMDATA str1460Tbl[];
extern STREAMDATA str1492Tbl[];
extern STREAMDATA str1500Tbl[];
extern STREAMDATA str1610Tbl[];
extern STREAMDATA str1620Tbl[];
extern STREAMDATA str1795Tbl[];
extern STREAMDATA str1800Tbl[];
extern STREAMDATA str1930Tbl[];
extern STREAMDATA str1940Tbl[];
extern STREAMDATA str1980Tbl[];
extern STREAMDATA str2020Tbl[];
extern STREAMDATA str2030Tbl[];
extern STREAMDATA str2031Tbl[];
extern STREAMDATA str2060Tbl[];
extern STREAMDATA str2061Tbl[];
extern STREAMDATA str2062Tbl[];
extern STREAMDATA str2070Tbl[];
extern STREAMDATA str9201Tbl[];
extern STREAMDATA str9202Tbl[];
extern STREAMDATA str9203Tbl[];
extern STREAMDATA str9204Tbl[];
extern STREAMDATA str9205Tbl[];
extern STREAMDATA str9206Tbl[];
extern STREAMDATA str9207Tbl[];
extern STREAMDATA str9301Tbl[];
extern STREAMDATA str9302Tbl[];
extern STREAMDATA str9303Tbl[];
extern STREAMDATA str9304Tbl[];
extern STREAMDATA str9401Tbl[];
extern STREAMDATA str9402Tbl[];
extern STREAMDATA str9408Tbl[];
extern STREAMDATA str9502Tbl[];
extern STREAMDATA str9503Tbl[];
extern STREAMDATA str9504Tbl[];
extern STREAMDATA str9505Tbl[];
extern STREAMDATA str9601Tbl[];
extern STREAMDATA str9602Tbl[];
extern STREAMDATA str9603Tbl[];
extern STREAMDATA str9604Tbl[];
extern STREAMDATA str9701Tbl[];
extern STREAMDATA str9702Tbl[];
extern STREAMDATA str9703Tbl[];
extern STREAMDATA str9704Tbl[];
extern STREAMDATA str9705Tbl[];
extern STREAMDATA str9706Tbl[];
extern STREAMDATA str9801Tbl[];
extern STREAMDATA str9802Tbl[];
extern STREAMDATA str9824Tbl[];
extern STREAMDATA str9902Tbl[];
extern STREAMDATA str9903Tbl[];
extern STREAMDATA str9912Tbl[];
extern STREAMDATA str9913Tbl[];
extern STREAMDATA str9922Tbl[];
extern STREAMDATA str9923Tbl[];
extern STREAMDATA str9932Tbl[];
extern STREAMDATA str9934Tbl[];
extern STREAMDATA str3001Tbl[];
extern STREAMDATA str3010Tbl[];
extern STREAMDATA str3020Tbl[];
extern STREAMDATA str3030Tbl[];
extern STREAMDATA str3040Tbl[];
extern STREAMDATA str3110Tbl[];
extern STREAMDATA str3111Tbl[];
extern STREAMDATA str3200Tbl[];
extern STREAMDATA str3340Tbl[];
extern STREAMDATA str3420Tbl[];
extern STREAMDATA str3430Tbl[];
extern STREAMDATA str3440Tbl[];
extern STREAMDATA str3450Tbl[];

#endif
