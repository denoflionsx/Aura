#ifndef EVMNG_H
#define EVMNG_H

class ccTscb;

void ccStartEventConvert();

void ccStartThEvent();
void ccEnableThEvent(int lv);
void ccDisableThEvent();
void ccStartEvent(int vol, int sf);
void ccThEvent(ccTscb* tscb);
void ccEntryEventMng();
void ccRegisterEventMng(int flag);
void ccSetGtHack();
int ccCheckGtHack();

void ccClearGtHack();
void ccEventFlagSet(int grp);
void ccEventStream(int num, int mf);

#endif
