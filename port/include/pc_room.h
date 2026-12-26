// Room changes in dungeons (issue #14: preloading rooms, a shorter wait): timing, with
// IMOQ_ROOM_TIMING=1 (port/game/room_timing.cpp).
#ifndef PC_ROOM_H
#define PC_ROOM_H

// A step of a scene change: "request" starts the clock; each later step logs the time since it,
// the frames since and the step's numbers (files and bytes read, ...).
void PC_RoomTime(const char* step, long long a = -1, long long b = -1);
int PC_RoomTiming(); // IMOQ_ROOM_TIMING is on

// Seamless door changes (port/game/room_carry.cpp), with Aura Settings' Room changes on Quick or
// Instant: DUNGEON::GotoNextRoom keeps Kite's facing (nxt[3]) and what carries on; SetCharPosition
// puts party member slot (1-3) behind Kite where they were (0: the game's place); ccPlayer::AnimCtrl
// carries his run's step on into the new room's first run or walk.
bool PC_RoomSeamless();
void PC_RoomDoorTaken(float* nxt);
int PC_RoomCarryMember(int slot, const float* kite, float facing, float* out);
void PC_RoomCarryPlaced();
void PC_RoomCarryAnim(int act, unsigned* frameNow);
// The picture through a door change: the old room's last held on screen from the door (no fade to
// black) until the new room has faded in (mother.cpp ccSetupGameCtrl: PC_RoomHoldEnd).
void PC_RoomHoldEnd();

#endif
