#ifndef MAILTBL_H
#define MAILTBL_H

// Player reply; sentence holds `line` NUL-terminated lines
class ccReMailData {
public:
    /* 0x00 */ int mailFlg;
    /* 0x04 */ char* title;
    /* 0x08 */ char* from;
    /* 0x0C */ int line;
    /* 0x10 */ char* sentence;
}; /* size 0x14 */
#ifndef PC_PORT
typedef char check_size_ccReMailData[sizeof(ccReMailData) == 0x14 ? 1 : -1];
#endif

extern ccReMailData ReMail[];

class ccMailData {
public:
    /* 0x00 */ int NO;
    /* 0x04 */ int reFlg;
    /* 0x08 */ int mailFlg;
    /* 0x0C */ char* title;
    /* 0x10 */ char* from;
    /* 0x14 */ int fromNO;
    /* 0x18 */ int line;
    /* 0x1C */ char* sentence;
    /* 0x20 */ ccReMailData oneRes;
    /* 0x34 */ ccReMailData twoRes;
}; /* size 0x48 */
#ifndef PC_PORT
typedef char check_size_ccMailData[sizeof(ccMailData) == 0x48 ? 1 : -1];
#endif

extern ccMailData MailTbl[];

extern ccReMailData ReMailp[];
extern ccMailData MailTblp[];

#endif
