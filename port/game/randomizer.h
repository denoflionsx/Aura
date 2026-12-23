// What a randomizer locks (randomizer.cpp; docs/randomizer-api.md, "Rules"), asked where the player
// chooses. Without rules in the save, what's given comes back.
#pragma once

int PC_RandomizerFirst();    // whether the player is asked for a program before the login
int PC_RandomizerLogin();    // ... at the desktop, each frame: 1 to wait, 2 its page is open, 0 nothing to ask
void PC_RandomizerPage();    // ... the open page, each frame
int PC_RandomizerLoginEnd(); // ... its page closed: 1 on to The World, 0 back to the desktop

void PC_RandomizerMembers(); // the menu thread, each pass: members a program changed

int PC_RuleTowns(int open);              // the servers the Chaos Gate offers, bits (open: townMoveFlag)
int PC_RuleMember(int id, int listed);   // whether cast member id can be invited
int PC_RuleAreaHidden(int code);         // whether an area is kept off the Word List
int PC_RuleKeyItem(int id, int count);   // how many of a key item the player is shown (the Ryu Books)
// The program's own entries in shops and trade lists ("Shops and trades"): items of a category no
// table has, each one's id its place in the save's stock. Kite gets nothing by buying one.
const int kStockCategory = 16;
const char* PC_StockName(int id);
const char* PC_StockText(int id); // (three lines, as an item's)
int PC_StockWorth(int id);        // its price; to a trader, what it's worth to them
int* PC_StockShop(int* own, int slots, int server, int kind);   // a shop's list with them after its own, -1 past the last (kind: 0 weapons, 1 items, 2 magic)
class ccItemList;
ccItemList* PC_StockTrades(ccItemList* own, int npc, int index); // a trader's sixteen offers (npc: 0 for member index), likewise in the free ones
void PC_StockTake(int id);        // bought, or traded for: gone for good
extern "C" int PC_StockInfo(int id, char* name, int name_size, char* lines, int line_size, int* price); // any thread's; 0 none

int PC_RuleClass();                      // the class Kite is to have, when he can change now; else -1
