// What a randomizer locks (randomizer.cpp; docs/randomizer-api.md, "Rules"), asked where the player
// chooses. Without rules in the save, what's given comes back.
#pragma once

int PC_RuleTowns(int open);              // the servers the Chaos Gate offers, bits (open: townMoveFlag)
int PC_RuleMember(int id, int listed);   // whether cast member id can be invited
int PC_RuleAreaHidden(int code);         // whether an area is kept off the Word List
int PC_RuleKeyItem(int id, int count);   // how many of a key item the player is shown (the Ryu Books)
int PC_RuleClass();                      // the class Kite is to have, when he can change now; else -1
