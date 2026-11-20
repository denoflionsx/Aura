#ifndef FILELIB_H
#define FILELIB_H

class ccFileList {
public:
    /* 0x0 */ int category; // -1 ends a list
    /* 0x4 */ char* name;
}; /* size 0x8 */

// DATA.BIN entry; flag is the decompressed size when gzipped
class FILEDATA {
public:
    /* 0x00 */ char fn[32];
    /* 0x20 */ int ofs;
    /* 0x24 */ int size;
    /* 0x28 */ int flag;
}; /* size 0x2c */
#ifndef PC_PORT
typedef char check_size_FILEDATA[sizeof(FILEDATA) == 0x2C ? 1 : -1];
#endif

void ccAddFileList(ccFileList* fl);
void ccAddFileListOne(ccFileList* fl);
void ccLoadFLAdd(ccFileList* fl);
void ccLoadFLAddOne(ccFileList* fl);
int ccFileListDeleteOne(ccFileList* fl);
void ccInitFileList();
void ccAddFileListName(int c, char* n);
void ccFileExistCheck(int loadtype);
void ccLoadResourceFL();

#endif
