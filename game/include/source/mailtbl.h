#ifndef MAILTBL_H
#define MAILTBL_H

// Player reply; sentence holds `line` NUL-terminated lines
class ccReMailData {
public:
    /* 0x00 */ int mailFlg;
    /* 0x04 */ const char* title;
    /* 0x08 */ const char* from;
    /* 0x0C */ int line;
    /* 0x10 */ const char* sentence;
}; /* size 0x14 */

extern ccReMailData ReMail[];

class ccMailData {
public:
    /* 0x00 */ int NO;
    /* 0x04 */ int reFlg;
    /* 0x08 */ int mailFlg;
    /* 0x0C */ const char* title;
    /* 0x10 */ const char* from;
    /* 0x14 */ int fromNO;
    /* 0x18 */ int line;
    /* 0x1C */ const char* sentence;
    /* 0x20 */ ccReMailData oneRes;
    /* 0x34 */ ccReMailData twoRes;
}; /* size 0x48 */

extern ccMailData MailTbl[];

extern ccReMailData ReMailp[];
extern ccMailData MailTblp[];

// Entries in MailTbl (or MailTblp for the parody game)
int ccGetMailCount(bool parody);
int ccGetParodyMailCount();

#endif
