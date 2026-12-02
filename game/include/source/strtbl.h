#ifndef STRTBL_H
#define STRTBL_H

class STREAMDATA {
public:
    /* 0x00 */ const char* name;
    /* 0x04 */ int ofs;
    /* 0x08 */ int size;
    /* 0x0C */ signed short type;
    /* 0x0E */ signed short flag;
    /* 0x10 */ unsigned int gzip; // Decompressed size
}; /* size 0x14 */

class ccGateHackOut {
public:
    /* 0x00 */ signed short areaNum;
    /* 0x02 */ signed short tblNum;
}; /* size 0x4 */

extern STREAMDATA str7000TblPre[];
STREAMDATA* ccGetGateHackTown(int town, bool crisis);
STREAMDATA* ccGetGateHackDestination(int area);
extern STREAMDATA* streamTbl[];
extern STREAMDATA* streamTblJp[];

int ccGetStreamCount();
// The table for stream code in the given voice language (0 Japanese, 1 English), or 0 if unknown
STREAMDATA* ccGetStreamData(int code, int voice);

#endif
