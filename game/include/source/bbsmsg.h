#ifndef BBSMSG_H
#define BBSMSG_H

// Board post; message holds maxLines NUL-terminated lines
class ccBBSMsgList {
public:
    /* 0x00 */ int dateindex;
    /* 0x04 */ const char* title;
    /* 0x08 */ const char* transname;
    /* 0x0C */ int maxLines;
    /* 0x10 */ const char* message;
}; /* size 0x14 */

class ccBBSThreadList {
public:
    /* 0x00 */ const char* title;
    /* 0x04 */ ccBBSMsgList* msgList;
    /* 0x08 */ int msgNum;
}; /* size 0xc */

extern ccBBSThreadList bbsThreadTbl[];
extern ccBBSThreadList bbsThreadTblP[];

int ccGetBbsThreadCount(bool parody);

#endif
