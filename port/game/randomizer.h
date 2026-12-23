// What a randomizer locks (randomizer.cpp; docs/randomizer-api.md, "Rules"), asked where the player
// chooses. Without rules in the save, what's given comes back.
#pragma once

int PC_RandomizerFirst();    // whether the player is asked for a program before the login
int PC_RandomizerLogin();    // ... at the desktop, each frame: 1 to wait, 2 its page is open, 0 nothing to ask
void PC_RandomizerPage();    // ... the open page, each frame
int PC_RandomizerLoginEnd(); // ... its page closed: 1 on to The World, 0 back to the desktop

int PC_RuleTowns(int open);              // the servers the Chaos Gate offers, bits (open: townMoveFlag)
int PC_RuleMember(int id, int listed);   // whether cast member id can be invited
int PC_RuleAreaHidden(int code);         // whether an area is kept off the Word List
int PC_RuleKeyItem(int id, int count);   // how many of a key item the player is shown (the Ryu Books)
int PC_RuleClass();                      // the class Kite is to have, when he can change now; else -1
