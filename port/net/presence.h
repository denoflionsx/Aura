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
    int server;   /* the game's server (game->server: Δ, Θ), which takes part in laying a field out */
    int event;    /* publishing: an event area (its story is the party's own) */
    int story;    /* whose story the place follows (the party's leader, or the player alone), -1 shared */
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
    int staff;               /* an mmo server's staff: 1 moderator, 2 game master, 3 admin; 0 none */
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
enum { IMOQ_PACE_PRESENCE = 0, IMOQ_PACE_ENEMIES = 1, IMOQ_PACE_MEMBERS = 2, IMOQ_PACE_AI = 3 };
int imoq_net_pace(int kind);
void imoq_presence_away(void); /* out of The World (the desktop, the title): area -1, for the others */
int imoq_presence_remotes(imoq_remote* out, int max); /* how many were written */
/* A dedicated server's script NPCs in towns (docs/server-scripting.md), as remotes to draw as town
   avatars: peer IMOQ_NPC_PEER_BASE and on (never a player's), has_info and has_state set, their
   position along their motion now. How many were written. */
#define IMOQ_NPC_PEER_BASE (1 << 24)
/* A script NPC's body past the players': the towns' shopkeepers, CTR1.CCS (the Administrator too) on. */
#define IMOQ_NPC_SHOP_BODY 200
#define IMOQ_NPC_SHOP_BODIES 4
/* The town avatars a game draws: other players (IMOQ_MAX_REMOTES), then script NPCs, at least this
   many (net_presence.cpp's slots; appearance.cpp's looks for them come first, net_members.cpp's after). */
#define IMOQ_NPC_AVATARS 8
#define IMOQ_AVATAR_SLOTS (IMOQ_MAX_REMOTES + IMOQ_NPC_AVATARS)
int imoq_script_npcs(imoq_remote* out, int max);
/* Their dialogue (milestone 3): Kite talked to one (its avatar's peer number); the first line or
   question waiting from a server (the NPC's name, the text, up to IMOQ_DIALOG_CHOICES choices of
   16 bytes each, those that can't be chosen (a bit each), its ask id: 0 a line); its answer (choice
   from 1, 0 backed out), which takes it off. */
#define IMOQ_DIALOG_CHOICES 24
void imoq_npc_talk(int avatar_peer);
int imoq_dialog_front(char* name, int name_size, char* text, int text_size, char* choices, int* nchoices, unsigned* greyed, int* ask);
void imoq_dialog_answer(int choice);
/* A question of this game's own in the same windows, in the game's text encoding (rows of at most 15
   bytes); its answer once given (1 yes, 0 no or backed out), with its tag. */
void imoq_question(const char* name, const char* text, const char* yes, const char* no, int tag);
int imoq_question_answer(int* tag, int* choice);
/* A number that's new each session: an answer to another session's question goes nowhere. */
int imoq_randomizer_session(void);
/* The randomizer API (port/game/randomizer.cpp): whether the server's program wants reports (0 no,
   else a number that's new each time it begins), its question whether to bind the save (taken once;
   each name at most size - 1 bytes; abilities: 1 the Data Drain; skip: the story steps to begin past),
   the next gift as it came (its bytes, 0 none), the rules likewise, a line in the chat window (colour: 1 << 24 | RGB, 0 the usual), and kRandomizer to the server. */
int imoq_randomizer_on(void);
int imoq_randomizer_hosted(void); // this game hosts, with the API on (imoq.ini's randomizer-api)
int imoq_randomizer_ask(int* number, char* program, char* world, char* seed, char* slot, int size, int* abilities, void* skip, int skip_size, int* nskip, void* members, int members_size, int* nmembers);
int imoq_randomizer_gift(void* out, int size);
int imoq_randomizer_rules(void* out, int size);
int imoq_randomizer_stock(void* out, int size); // the save it's for (u32), then its bytes, once all of it came; 0 none
void imoq_randomizer_note(const char* text, unsigned colour);
void imoq_randomizer_send(const void* data, int size);
/* Items and shops (milestone 4): the next item a server gives (count > 0) or takes (count < 0);
   what Kite carries, (category, id, count) triples, for the servers; the next shop a server opens
   (its NPC's avatar peer, the kind: 0 items, 1 equipment, 2 magic; up to 24 items, category << 16 | id). */
int imoq_item_order(int* category, int* id, int* count);
void imoq_inventory(const int* triples, int n);
/* The next class change a server's script asks for (0 none), and our answer once it's done or
   refused (need: how many more bag slots the gear coming off needs). cost: the items it takes with
   it, (category, id, count) triples, up to IMOQ_EXCHANGE_ITEMS. */
#define IMOQ_EXCHANGE_ITEMS 8
enum { IMOQ_CLASS_DONE = 0, IMOQ_CLASS_BAG = 1, IMOQ_CLASS_SAME = 2, IMOQ_CLASS_PLACE = 3, IMOQ_CLASS_BUSY = 4, IMOQ_CLASS_MISSING = 5 };
int imoq_class_order(int* server, int* cls, int* ticket, int* cost, int* ncost);
void imoq_class_answer(int server, int ticket, int result, int need);
/* The next exchange a server's script asks for (0 none): what to take and what to give, triples as
   above, all of it or nothing; and our answer (need: how many more bag slots it needs). */
enum { IMOQ_EXCHANGE_DONE = 0, IMOQ_EXCHANGE_MISSING = 1, IMOQ_EXCHANGE_BAG = 2, IMOQ_EXCHANGE_BUSY = 3 };
int imoq_exchange_order(int* server, int* ticket, int* take, int* ntake, int* give, int* ngive);
void imoq_exchange_answer(int server, int ticket, int result, int need);
int imoq_shop_order(int* npc_peer, int* kind, int* items, int* n);
/* Server-side saves (online::character_state and its kin): 0 not with a server that keeps
   characters, 1 waiting for it, 2 it has none of ours, 3 it sent the one it keeps (take: into out,
   size bytes, the game's file layout); send: ours the first time (first) or a save of it; reply:
   1 the server kept it, 2 it refused (why), 0 nothing new. */
int imoq_character_state(void);
int imoq_character_serial(void); /* another session's, or slot's, character has another number */
int imoq_character_key(char* out, int size); /* the server's character as a file name (server, slot); 0 none */
int imoq_slot_auto(void); /* state 4, a character to be chosen: --slot's, else the one played last */
void imoq_online_leave(void); /* the session left (its pump stopped), as at exit */
void imoq_sleep_ms(int ms);
/* The server's copy of our character (its bytes into out, at most size): how many, 0 none. */
int imoq_character_take(unsigned char* out, int size);
int imoq_character_send(int kind, const unsigned char* file, int size);
int imoq_character_reply(char* why, int size);
/* A server that runs our story from our own save, which stays ours: 0 none, 1 to be shown it, 2 shown,
   3 it answered; show (changed: what we have since then). */
int imoq_character_show_state(void);
int imoq_character_show(int changed, const unsigned char* file, int size);
/* Whether a game can be hosted from where Kite is: not from a field or dungeon. */
void imoq_host_from(int here);
int imoq_host_session(void); /* as the overlay's button (IMOQ_TEST_HOST_AT) */
/* The most other players a game sees at once: every local id but the server's and its own
   (net::kMaxPeers - 1: an mmo server's view, 31; a player host or the engine server has at most 15
   guests); the size for imoq_presence_remotes' lists and the town avatars. */
#define IMOQ_MAX_REMOTES 31

/* Chat: a line for everyone; an order Kite gave in the game's chat menu, for the players in his
   party (party chat), kept to this game without any; the next line to show as a bubble (peer, or
   -1 for our own Kite), 0 when there is none. */
void imoq_chat_say(const char* text);
void imoq_chat_order(const char* text);
void imoq_party_notice(const char* text); /* a system line in the chat window */
int imoq_chat_take(int* peer, char* text, int size);

/* Parties: the leader's Chaos Gate (keywords and server) for its members to follow; a member
   takes the next gate to follow (0 when there is none). */
void imoq_party_gate(int w0, int w1, int w2, int server);
/* Town channels at the Chaos Gate (an mmo server: docs/wire-protocol.md 7.10b). ask: asks for town's
   channels (1 asked, 0 no channels here); listing: their players into players (at most max) and
   the channel size, the count, or -1 while not here yet; wish: channel n of town for the warp (0
   any with room, one past the last a new one). */
int imoq_channels_ask(int town);
int imoq_channels_listing(int town, int* players, int max, int* cap);
void imoq_channel_wish(int town, int n);
int imoq_party_take_gate(int* w0, int* w1, int* w2, int* server);
/* An mmo server's staff (docs/mmo-admins.md): where Kite is to go (port/game/net_move.cpp); takes
   the last such move (0 when there is none). */
typedef struct imoq_move {
    int area, town, zone, floor, block; /* as imoq_avatar_state's */
    int dungeon;    /* which of the field's dungeons */
    int server;     /* the game's server the place is on */
    float pos[3];
    int keep_party; /* to someone of Kite's party: he stays in it */
} imoq_move;
int imoq_move_take(imoq_move* m);
/* The tag before a staff member's name ("[GM] "), "" for everyone else. */
const char* imoq_staff_tag(int peer);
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
/* The answer to a trade Kite asked for (the Party menu's Trade or a UI mod's trade_request, request
   65), for UI mods' on("trade_request"): accepted (their list came), else reason ("declined",
   "busy", "left"; a static string). */
void imoq_trade_request_answer(int peer, int accepted, const char* reason);
/* Mail (milestone 6): this player's mail from other players (imoq_mail.txt), oldest first; one's
   title, sender, body (lines split at '\n'), the sender's body (its photo) and whether read. */
int imoq_mail_count(void);
int imoq_mail_get(int i, char* title, int tsize, char* from, int fsize, char* body, int bsize, int* face, int* read);
void imoq_mail_read(int i);
/* Writing one (port/game/write_page.cpp): the players it can go to, sorted (the count), sending it to
   one by name (0: they can't be reached), and this player's own body, for the photo. */
int imoq_mail_people(char (*names)[40], int most);
int imoq_mail_send(const char* to, const char* title, const char* body);
int imoq_mail_face(void);
/* Board posts (milestone 6): the board's posts, oldest first (imoq_bbs.txt); one's thread title,
   title, author, body (lines split at '\n') and whether read. */
int imoq_bbs_count(void);
int imoq_bbs_get(int i, char* thread, int thsize, char* title, int tsize, char* author, int asize, char* body, int bsize, int* read);
void imoq_bbs_read(int i);
void imoq_bbs_post(const char* thread, const char* title, const char* body);
/* The page for writing: asked for (thread: "" a new one, 0 takes it back; mail: the mailbox's), then 1 once it may open. */
void imoq_board_ask(const char* thread, int mail);
int imoq_board_answer(void);
int imoq_board_online(void); /* connected: a post would reach the others */
int imoq_self_id(void);
void imoq_loot_start(int id, int item, const float* pos, const char* name, const int* players, int n);
void imoq_loot_request(int id, int item, const float* pos, const char* name);
/* A dungeon statue used at pos (and the n <= 3 items this game drew), for a server owner to roll for (kLoot 7). */
void imoq_statue_used(const float* pos, const int* items, int n);
/* A breakable broken at pos gave item (kLoot 8), and a Zeit Statue used at pos, frames after
   leaving town, gave n (<= 5) prizes (kLoot 9): for a server owner to count. */
void imoq_broke(const float* pos, int item);
void imoq_time_idol(const float* pos, int frames, const int* items, int n);
/* Grunty food picked up at pos gave item (kLoot 10), and a Spring of Myst at pos took item thrown
   and gave item gift (kLoot 11): for a server owner to count. */
void imoq_food_picked(const float* pos, int item);
void imoq_spring_gift(const float* pos, int thrown, int gift);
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
void imoq_party_own(int n); /* how many of the game's own members (NPCs) are in Kite's party */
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
/* The field's owner: the game running its enemies, drops and rolls (a dedicated server running
   the field Kite is in, else the party's leader; -1 none); whether this game is it. */
int imoq_field_owner(void);
int imoq_field_owner_came(void); // online.h: field_owner_came
int imoq_field_kinds(int zone, int floor, int block, float width, float height, const short* kinds, int n, int story, int volume, int dungeon); /* mmo-server: the field's loaded enemy kinds (kind, animation mask pairs) and story flags (crisis bit 0, isHacked << 4), to a server owner; in a dungeon (volume >= 0) also the volume and which dungeon */
int imoq_owner_is_server(void);
int imoq_field_owning(void);
/* The players sharing the field with this game as its owner sees them (others: their peer ids);
   whether peer is one. A dedicated server: the field it runs (on 0: none) and its players there. */
int imoq_field_players(int* out, int max);
int imoq_field_has(int peer);
/* A player with a hub in the session (flags: 1 a hub, 2 it runs event areas too; -1 no hub): the
   place their game is loading; whether a server runs the place they're in. */
int imoq_hub_flags(void);
void imoq_heading(int area, int zone, int floor, int block, int server, int event);
int imoq_place_served(void);
int imoq_place_unserved(int area, int zone, int floor, int block); /* the hub said none of its instances can run it now */
unsigned imoq_clock_ms(void);
void imoq_debug_places(void); /* logs where Kite and the servers are, as this game sees them */ /* a wall clock (ms), for waits on the network */
/* Milestone 6b: whether this game leads the story of the event area an instance runs here; the
   actions Kite tries there (ccEvent::CheckOperate's number, the target's kinds, story id and
   position), sent to the instance, which takes them. */
int imoq_story_leading(void);
/* Milestone 6c: a story's note (an instance's to the players in its event area, read as party notes;
   a player's to the instance); whose story this game follows there (the instance's peer, -2 while
   none runs it yet, -1 the party's way). */
void imoq_story_note(int kind, const void* data, int size);
int imoq_story_server(void);
/* The mmo-server branch, milestone 7d: the server running this game's story everywhere (its peer, -1
   none: the game runs its own), and what the game tells it: a section of what the conditions read
   (kStoryFacts), a step it has played or couldn't (kStoryDone), a story change made outside events
   (kStoryInput: 0 a BBS post's state, 1 a mail's, 2 a news item's, 3 whether this game has the party's leader's story
   in place of its own). */
int imoq_story_host(void);
void imoq_story_facts_send(int section, const void* data, int size);
void imoq_story_done_send(int grp, int ev, int played);
void imoq_story_input_send(int kind, int a, int b, int value);
void imoq_operate_send(int num, int type, int code, const float* pos);
/* A party's story (milestone 6): the leader's game sends its save's story part as it heads into an
   event area; an instance takes the latest for a party's story (1 when there is one that size). */
void imoq_story_state(const void* data, int size);
/* ... a party's, as it came (at most size bytes into out): how many, 0 none yet */
/* Players' HP kept by a dedicated server: the server sends a player theirs and takes the changes
   they report; a player reports the changes the server didn't make, and reads what it last said
   (returns ms since, -1 none). */
void imoq_hp_delta_send(int amount, int kind);
/* What a reported change says it was (the server judges each kind: docs/server.md). */
enum { IMOQ_HP_LOSS = 0, IMOQ_HP_HEAL = 1, IMOQ_HP_REVIVE = 2, IMOQ_HP_OTHER = 3 };
/* Players' conditions kept by a dedicated server, as for HP: a player sends Kite's condition note
   with what changed it (claims), the server takes them and sends a player theirs, a player reads
   the server's (returns ms since, -1 none). */
enum { IMOQ_COND_CURE = 1, IMOQ_COND_SKILL = 2 };
void imoq_cond_up_send(int claims, const void* note, int size);
int imoq_cond_server(void* note, int size);
int imoq_hp_server(int* hp, int* maxhp);
/* Players' SP kept by the mmo server (kSp, kSpDelta), as HP: a player reports the changes the server
   didn't make (a skill's cost with the skill, an item's gain, another gain, a loss, a skill an item
   cast, SP a skill or condition gave), and reads what it last said (returns ms since, -1 none). */
enum { IMOQ_SP_SPEND = 0, IMOQ_SP_ITEM = 1, IMOQ_SP_OTHER = 2, IMOQ_SP_LOSS = 3, IMOQ_SP_SCROLL = 4, IMOQ_SP_GIVEN = 5 };
void imoq_sp_delta_send(int amount, int kind, int skill);
int imoq_sp_server(int* sp, int* maxsp);
/* A player's AI party members, to the mmo server running their field (kAi): n of 68 bytes each
   (net_enemies.cpp lays them out), which its enemies choose as they choose players. */
void imoq_ai_send(const void* members, int n, int size);
void imoq_party_remove(int peer);
void imoq_party_leave(void);
void imoq_player_name(int peer, char* name, int size);

#ifdef __cplusplus
}
#endif

#endif
