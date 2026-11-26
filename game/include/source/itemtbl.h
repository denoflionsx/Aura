// Original header name unknown
#ifndef ITEMTBL_H
#define ITEMTBL_H

class ccItemParam;

enum ItemCategoryLimit {
    RecoveryItemCount = 24,
    SpellItemCount = 72,
    UpgradeItemCount = 34,
    ToolItemCount = 3,
    TreasureItemCount = 22,
    EventItemCount = 291,
};

extern ccItemParam itemTblR[];
extern ccItemParam itemTblD[];
extern ccItemParam itemTblU[];
extern ccItemParam itemTblX[];
extern ccItemParam itemTblT[];
extern ccItemParam itemTblE[];

#endif
