/* Town presence for the game's code (docs/online.md, milestone 2): a C view of online.h's
   presence functions, which the game (C++98, its own heap) can include. Implemented in
   port/net/online.cpp. Called from the game thread. */
#ifndef IMOQ_NET_PRESENCE_H
#define IMOQ_NET_PRESENCE_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct imoq_avatar_state {
    int area;     /* 0 town, 1 field, 2 dungeon (game->area) */
    int town;     /* game->town */
    int zone;     /* which field or dungeon: the keywords' seed (worldman->seed); 0 in towns */
    int floor;    /* dungeons: game->floor, game->block */
    int block;
    float pos[3]; /* world position */
    float dir[3]; /* rotation (ccChar::dirc), radians */
    int act;      /* 0 idle, 1 walk, 2 run */
    int hp, sp;   /* Kite's, for a party member's panel */
} imoq_avatar_state;

typedef struct imoq_remote {
    int peer;
    char name[32];
    int has_info;
    int body;       /* body id (port/game/body.cpp: kBodies) */
    short look[10]; /* port/game/appearance.cpp's look */
    int job;        /* class (0-5) */
    int weapon;     /* weapon id within the class, -1 none */
    int level, maxhp, maxsp; /* for the game's member panel */
    unsigned char elm[32];   /* Kite's base stats (ccSpcParam::elm) and armour (head, body, arm, */
    short equip[4];          /* leg): a party member is hit as they would be */
    int has_state;
    imoq_avatar_state state; /* drawn about 100 ms behind, interpolated */
} imoq_remote;

int imoq_online_active(void);
/* Sent reliably when it changes, and to newcomers; name: the character's, from the save, which the
   others show instead of the session name. */
void imoq_presence_info(int body, const short* look, int job, int weapon, int level, int maxhp, int maxsp, const char* name,
    const void* elm, const short* equip);
void imoq_presence_state(const imoq_avatar_state* s); /* sent unreliably; the caller paces it */
/* Pacing for the state sent every so often (presence, the field's enemies, the leader's NPC
   members): 1 when the kind's next send is due (20 a second by the clock, whatever the frame
   rate), 0 otherwise. Game thread only. */
enum { IMOQ_PACE_PRESENCE = 0, IMOQ_PACE_ENEMIES = 1, IMOQ_PACE_MEMBERS = 2 };
int imoq_net_pace(int kind);
void imoq_presence_away(void); /* out of The World (the desktop, the title): area -1, for the others */
int imoq_presence_remotes(imoq_remote* out, int max); /* how many were written */
/* The most other players a session has (a dedicated server's: 15 guests; a hosted one: 7): the
   size for imoq_presence_remotes' lists. */
#define IMOQ_MAX_REMOTES 15

/* Chat: a line Kite said (the game's chat menu) for the others; the next line to show as a
   bubble (peer, or -1 for our own Kite), 0 when there is none. */
void imoq_chat_say(const char* text);
void imoq_party_notice(const char* text); /* a system line in the chat window */
int imoq_chat_take(int* peer, char* text, int size);

/* Parties: the leader's Chaos Gate (keywords and server) for its members to follow; a member
   takes the next gate to follow (0 when there is none). */
void imoq_party_gate(int w0, int w1, int w2, int server);
int imoq_party_take_gate(int* w0, int* w1, int* w2, int* server);
/* Leader: it moved between a field and its dungeon's floors; member: takes the last such move
   (0 when there is none). */
void imoq_party_floor(int area, int dungeon, int floor, int zone);
int imoq_party_take_floor(int* area, int* dungeon, int* floor, int* zone);

/* Field combat (milestone 5): an enemy as the leader's game has it (laid out as online.cpp's
   message entry). The leader sends its enemies (zone, floor, block: where); a member takes the
   latest once (-1: nothing new). And the magic circles the leader opens (their position). */
#pragma pack(push, 1)
typedef struct imoq_enemy {
    unsigned short id;   /* the leader's number for it, while it lives */
    short kind;          /* enemyTbl index */
    unsigned char anim;  /* its animation (ccEnemy::anmNum) */
    unsigned char dead;  /* condition.dead */
    short hp, maxhp;
    short pp, ppcount;   /* protect points, and the time left with them broken (Data Drain) */
    float pos[3];
    float dir;           /* dirc[2] */
    unsigned int conditions; /* which conditions and stat changes it has (net_enemies.cpp) */
} imoq_enemy;
#pragma pack(pop)
void imoq_enemies_send(const imoq_enemy* list, int n, int zone, int floor, int block);
int imoq_enemies_take(imoq_enemy* out, int max, int* zone, int* floor, int* block);
void imoq_circle_open(const float* pos);
int imoq_circle_take(float* pos);
/* Hits (ccChar::EntryAffect: type t, parameters p0-p2): a member's on the leader's enemy id, sent
   to the leader (peer -1); the leader's enemy id's on a member's party member, sent to that
   member (peer), who takes it on Kite. Take: the next one that came (0 when there is none). */
/* An item the leader's game left (an enemy's drop, a circle's item): its entry, for each member
   to make its own (online.cpp's message layout). */
#pragma pack(push, 1)
typedef struct imoq_drop {
    short type, id, entRoot, drop; /* drop: the leader's number for it (loot rolls) */
    int param[4];
    float pos[3];
    float dir;
} imoq_drop;
#pragma pack(pop)
void imoq_drop_send(const imoq_drop* d);
/* Loot rolls (need or greed, chosen in the overlay): the leader offers drop id (item: the game's
   category << 16 | id, and its name) to players; a member asks the leader to, for a drop opened
   in its game. Events for the game: 1 a member's request (leader), 2 an offer (open the box), 4
   the result (winner -1: nobody; each player's choice 1 need, 2 greed, 3 pass, and d100). */
/* Field items (milestone 5): one used here (kind: the item's id in its category, 13; where, and
   the position it was used at) for the rest of the party; take: the next one another used. */
void imoq_field_send(int kind, int zone, int floor, int block, const float* pos);
int imoq_field_take(int* kind, int* zone, int* floor, int* block, float* pos);
/* Trades (milestone 6), with another party member. Send to peer: kind 1 asks for their list, 2
   our list (n items, up to 16), 3 an offer (items[0] wanted, items[1..n] given, n up to 3), 4
   the result (1 done, 2 declined, 3 couldn't), 6 the trade closed without an offer. Take: those
   that came (from). */
typedef struct imoq_trade_item {
    short category, id, num;
} imoq_trade_item;
typedef struct imoq_trade_event {
    int kind, from, result, n;
    imoq_trade_item items[17];
} imoq_trade_event;
void imoq_trade_send(int peer, int kind, const imoq_trade_item* items, int n, int result);
int imoq_trade_take(imoq_trade_event* e);
/* Mail (milestone 6): this player's mail from other players (imoq_mail.txt), oldest first; one's
   title, sender, body (lines split at '\n'), the sender's body (its photo) and whether read. */
int imoq_mail_count(void);
int imoq_mail_get(int i, char* title, int tsize, char* from, int fsize, char* body, int bsize, int* face, int* read);
void imoq_mail_read(int i);
/* Board posts (milestone 6): the board's posts, oldest first (imoq_bbs.txt); one's thread title,
   title, author, body (lines split at '\n') and whether read. */
int imoq_bbs_count(void);
int imoq_bbs_get(int i, char* thread, int thsize, char* title, int tsize, char* author, int asize, char* body, int bsize, int* read);
void imoq_bbs_read(int i);
int imoq_self_id(void);
void imoq_loot_start(int id, int item, const float* pos, const char* name, const int* players, int n);
void imoq_loot_request(int id, int item, const float* pos, const char* name);
typedef struct imoq_loot_event {
    int kind, from, id, item, winner, n;
    float pos[3]; /* the box (requests, offers) */
    int players[4], choices[4], rolls[4];
    char name[48];
} imoq_loot_event;
int imoq_loot_take(imoq_loot_event* e);
void imoq_loot_choose(int id, int choice); /* this player's: 1 need, 2 greed, 3 pass */
int imoq_drop_take(imoq_drop* d);
void imoq_affect_send(int peer, int id, int t, int p0, int p1, int p2);
int imoq_affect_take(int* peer, int* id, int* t, int* p0, int* p1, int* p2);
int imoq_party_in(void);
/* What Kite does and has (port/game/net_actions.cpp: kind 1 a skill request, 2 his conditions),
   sent reliably to the rest of the party; take: the next that came (its size, -1 none). */
void imoq_member_send(int kind, const void* data, int size);
void imoq_member_send_fast(int kind, const void* data, int size); /* unreliable: the latest state */
int imoq_member_take(int* peer, int* kind, void* data, int max);

/* Native invitations: whether we can invite (not in a party, or leading one with room);
   whether peer is in our party; invite peer; its answer (0 waiting, 1 joined, 2 declined, -1
   not invited); an invitation for us (its sender, name filled; -1 none); our answer. */
int imoq_party_can_invite(void);
int imoq_party_has(int peer);
void imoq_party_invite(int peer);
int imoq_party_invite_result(int peer);
int imoq_party_invite_from(char* name, int size);
void imoq_party_answer(int yes);
/* The main story's progress (port/game/net_story.cpp: PC_StoryProgress), published by the game
   and sent with its invitations; the pending invitation's (-1: not told, an older build). */
void imoq_story_progress(int grp, unsigned long long mask);
int imoq_party_invite_story(unsigned long long* mask);
/* ... the leader's, as the invitation this game accepted told it (-1: untold) */
int imoq_party_lead_story(unsigned long long* mask);

/* Leaving: the others in our party (their peer ids); whether we lead it, and its leader; the
   leader removes a member; leave (or, leading, break up) the party; a player's name. */
int imoq_party_members(int* out, int max);
int imoq_party_leading(void);
int imoq_party_leader(void);
/* The party's field owner: the game running its enemies, drops and rolls (the leader, for now;
   -1 without a party); whether this game is it. */
int imoq_field_owner(void);
int imoq_field_owning(void);
void imoq_party_remove(int peer);
void imoq_party_leave(void);
void imoq_player_name(int peer, char* name, int size);

#ifdef __cplusplus
}
#endif

#endif
