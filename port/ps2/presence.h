/* What the player's Discord status says (port/host/discord.cpp), from the game's thread: where Kite
   is, their level and class, and the party. The texts are the game's bytes, in its language. */
#ifndef IMOQ_PRESENCE_H
#define IMOQ_PRESENCE_H

typedef struct imoq_presence {
    int playing;      /* The World is running (also while it loads, or a scene plays without Kite) */
    int in_world;     /* Kite is there; else the rest is empty */
    int area;         /* 0 town, 1 field, 2 dungeon */
    int floor;        /* a dungeon's, from 1 */
    int level;
    char place[128];  /* the server's letter and the town's name or the area's keywords */
    char job[32];
    char members[2][40]; /* the party's, without Kite */
} imoq_presence;

#ifdef __cplusplus
namespace ps2 {
/* The game's thread, each buffer swap (libgraph.cpp): fills one now and then, once the host asks. */
void presence_poll();
/* The host: starts asking; the newest one (false: none yet). */
bool presence_get(imoq_presence* out);
} // namespace ps2
#endif

#endif
