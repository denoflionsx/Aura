#ifndef SRDATA_H
#define SRDATA_H

class ccSRData {
public:
    /* 0x0 */ int x;
    /* 0x4 */ int y;
    /* 0x8 */ const char* str;
}; /* size 0xc */

class ccSRDataGrp {
public:
    /* 0x0 */ ccSRData* data;
    /* 0x4 */ int dataNum;
    /* 0x8 */ const char* bgName;
}; /* size 0xc */

extern ccSRDataGrp g_srDataGrp[];
extern ccSRDataGrp g_srDataGrpVol1[];
extern ccSRDataGrp g_srDataGrpVol2[];

#endif
