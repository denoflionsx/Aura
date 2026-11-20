// Original header name unknown
#ifndef LOADDISP_H
#define LOADDISP_H

ccTscb* ccLoadDispInit();
void ccLoadDispThDel(void*);
void ccLoadDispTh(void* data);
int ccLoadDispCheck();

#endif
