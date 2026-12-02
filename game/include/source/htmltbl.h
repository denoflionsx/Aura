#ifndef HTMLTBL_H
#define HTMLTBL_H

#include "source/filelib.h"

class HtmlData {
public:
    /* 0x00 */ int No;
    /* 0x04 */ int flg;
    /* 0x08 */ const char* title;
    /* 0x0C */ const char* ccsName;
    /* 0x10 */ const char* chunk;
    /* 0x14 */ ccFileList* html;
    /* 0x18 */ int hight;
}; /* size 0x1c */

extern HtmlData HtmlTbl[];
int ccGetHtmlCount();

#endif
