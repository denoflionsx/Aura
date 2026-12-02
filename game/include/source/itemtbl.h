#ifndef ITEMTBL_H
#define ITEMTBL_H

#include <span>

class ccItemParam;

extern ccItemParam itemTblR[];
extern ccItemParam itemTblD[];
extern ccItemParam itemTblU[];
extern ccItemParam itemTblX[];
extern ccItemParam itemTblT[];
extern ccItemParam itemTblE[];

std::span<ccItemParam> ccGetItemTable(int category);
int ccGetItemCount(int category);
int ccGetKeyItemPage(int id);

#endif
