// Original header name unknown
#ifndef USEITEM_H
#define USEITEM_H

class ccChar;

int ccCheckItemUseful(int ca, int id);
int ccCheckSkillUseful(int sid);
void ccUseItemRequest(ccChar* cp, ccChar* tp, int itemID, int pn);

#endif
