// Room changes in dungeons (issue #14: preloading rooms, a shorter wait): timing, with
// IMOQ_ROOM_TIMING=1 (port/game/room_timing.cpp).
#ifndef PC_ROOM_H
#define PC_ROOM_H

// A step of a scene change: "request" starts the clock; each later step logs the time since it,
// the frames since and the step's numbers (files and bytes read, ...).
void PC_RoomTime(const char* step, long long a = -1, long long b = -1);
int PC_RoomTiming(); // IMOQ_ROOM_TIMING is on

#endif
