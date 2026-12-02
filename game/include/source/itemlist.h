#ifndef ITEMLIST_H
#define ITEMLIST_H

// Entries in each item-drop list; rolls index by area level and floor and clamp to the last entry.
inline constexpr int kItemDropListLength = 130;

extern int* ItemBoxList[];
extern int* idolItemList[];
extern int* idolSubItemList[];

#endif
