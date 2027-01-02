// The game's online session (docs/online.md): started from the command line (--host,
// --join), shown in the overlay's Online window (F4). Later milestones read and send game
// messages through here.
#pragma once

#include "net/net.h"

#include <array>
#include <filesystem>
#include <cstdint>
#include <chrono>
#include <string>
#include <vector>

namespace online {

// Starts hosting or joining. Logs and returns false if the socket can't be opened.
bool start(const net::Config& config);
void stop();

// The lobby (--lobby): the session settings to use when hosting or joining from the overlay (the
// name, build and lobby address; set at startup), and the lobby's sessions, fetched in the
// background.
void set_defaults(const net::Config& config);
int character_state();
int character_serial(); // another session's or slot's character has another number
bool character_file(std::vector<uint8_t>* out);
bool character_send(bool first, bool quiet, const std::vector<uint8_t>& file);
// A server that runs our story from our own save, which stays ours (kServerShow): 0 none, 1 to be shown
// it, 2 shown, 3 answered; and showing it (changed: what we own since, for the story it runs).
int character_show_state();
bool character_show(bool changed, const std::vector<uint8_t>& file);
int character_reply(std::string* why);
// Character slots (an mmo server; docs/wire-protocol.md 7.12): the characters of the account this
// game's key opens there, one of which is chosen before entering The World.
struct Slot {
    bool used = false;
    bool typable = true; // its name can be typed in the menus (else DELETE confirms its deletion)
    std::string name;
    int level = 0, job = 0, volume = 0;
    int days = 0;        // since it was last saved
    bool latest = false; // the one saved last
};
struct Slots {
    int state = 0;       // 0 no server with slots, 1 not known yet, 2 to be chosen, 3 chosen
    int picked = 0;      // the slot chosen (1 and up)
    std::vector<Slot> slots;
    std::string note;    // what the server said of the last choice
    std::string code;    // a code that links another device, asked for with slot_code
    int code_minutes = 0;
    bool fresh = false;  // a new one must be a New Game's, not made from a save
};
Slots slots();
bool slot_pick(int slot);  // 1 and up; one other than the one chosen joins the server again
bool slot_auto();          // --slot's, else the one saved last, else the first empty one
bool slot_delete(int slot, const std::string& name);
bool slot_list();          // the list again, as the server has it now
bool slot_code();
bool slot_link(const std::string& code);
net::Config defaults();
void refresh_lobby();
struct LobbyView {
    bool busy = false;      // a refresh is running
    bool fetched = false;   // a refresh finished
    std::string error;      // why it failed
    std::vector<net::LobbySession> sessions;
};
LobbyView lobby_view();
bool host_session();                           // hosts with the defaults (listed on the lobby): a server beside this game
bool can_host();                               // not in a field or dungeon: a server can't take over what goes on there
bool join_lobby_session(const net::LobbySession& s); // joins one through the lobby
// The public lobby's address, and joining a server it lists, whichever lobby the player's own list is from.
std::string public_lobby_address();
bool join_public_session(const net::LobbySession& s);

struct Status {
    bool active = false;    // a session was started
    bool own_server = false; // of the server this game runs in the background, to host
    int server_peer = -1;   // the session's server, -1 until it says so
    std::vector<int> server_peers; // every dedicated server in the session (a hub and its instances)
    bool connected = false; // accepted by the host
    std::string address;    // where it is joining (through the lobby: "Name's session")
    unsigned port = 0;      // 0 through the lobby
    std::string name;
    std::string failed;     // why the session ended, if it did
    int quiet_ms = 0;       // joined: since the host was last heard (it sends every 100 ms)
    int timeout_ms = 0;     // the silence that ends the session
    std::vector<net::PeerInfo> peers;
    net::ModsOffer mods;    // the host plays with others and can send them (host/server_mods.h)
};
Status status();
void mods_get();
std::vector<uint8_t> mods_take();
void mods_refuse(const std::string& why = std::string());
net::Config session_config(); // the session's (or the last one's)

// What may be told about the session outside the game (the player's Discord status): never an
// address, nor a name that isn't in the public lobby's list of servers.
struct Shown {
    bool on = false;    // hosting, or joined
    std::string server; // its name, when it's a server the public lobby lists
    uint32_t session = 0; // and its number there (a friend joins by it: host/discord.cpp)
    int party = 0;      // how many players the party has, 0 in none
};
Shown shown();

// Town channels (an mmo server, docs/wire-protocol.md 7.10b): each town is split into copies;
// players in another channel aren't seen and don't hear our chat. From the server's latest kChannels.
struct Channels {
    bool known = false;        // a server-run session sent one
    int town = -1;             // our town (-1: not in one)
    int channel = 0;           // ours, 1 and up (0: not in a town)
    std::vector<int> players;  // each channel of the town's population (channel 1 first)
    int total = 0;             // players on the server ("N online")
    int cap = 0;               // a channel's size
};
Channels channels();
// Asks to move to channel n of this town (0: any with room; players.size() + 1: a new one); outside
// a town it's the wish for the next. False when not in a server-run session. The answer comes as a
// note in the log.
bool request_channel(int n);

// Town presence (milestone 2): each game publishes its player's look and where they are; the
// others show them as town avatars. Channel 1. Called from the game thread.
constexpr uint8_t kPresenceChannel = 1;

struct AvatarState {
    int32_t area = -1;     // 0 town, 1 field, 2 dungeon (game->area)
    int32_t town = -1;     // game->town
    int32_t zone = 0;      // which field or dungeon: the keywords' seed (worldman->seed); 0 in towns
    int32_t floor = -1;    // dungeons: floor and room (game->floor, game->block)
    int32_t block = -1;
    float pos[3] = {};     // world position
    float dir[3] = {};     // rotation (ccChar::dirc), radians
    int32_t act = 0;       // 0 idle, 1 walk, 2 run
    int32_t hp = 0, sp = 0; // Kite's, for a party member's panel
    int32_t server = 0;     // the game's server (Δ, Θ), which takes part in laying a field out
    int32_t event = 0;      // publishing: Kite is in an event area (its story is the party's own)
    int32_t story = -1;     // ... whose story the place follows there (the party's leader, or the
                            // player alone), -1 a place everyone shares (set when published)
};

// Plain data: the game thread fills a fixed array (its allocations go to the game's heap).
struct RemotePlayer {
    uint8_t peer = 0;
    char name[32] = {};
    bool has_info = false;
    int staff = 0;         // an mmo server's staff: 1 moderator, 2 game master, 3 admin
    int body = 0;          // body id (port/game/body.cpp: kBodies)
    int16_t look[10] = {};
    int job = 0;           // class (0-5)
    int weapon = -1;       // weapon id within the class, -1 none
    int level = 0, maxhp = 0, maxsp = 0; // for the game's member panel
    uint8_t elm[32] = {};  // Kite's base stats (ccSpcParam::elm) and armour, for a party member's
    int16_t equip[4] = {}; // hits (head, body, arm, leg)
    bool has_state = false;
    AvatarState state;     // drawn about 100 ms behind, interpolated
};

bool active();                                    // a session is running
bool started();                                   // status().active without the rest: one started (or failed)
uint64_t chat_seq();                              // lines ever added to the chat log (a new one: it grew)
// Sent reliably when it changes, and to newcomers; name: the character's, from the save.
void publish_info(int body, const int16_t* look, int job, int weapon, int level, int maxhp, int maxsp, const char* name, const void* elm,
    const int16_t* equip);
void publish_state(const AvatarState& s, bool reliable = false); // usually unreliable; the caller paces it
int remote_players(RemotePlayer* out, int max); // how many were written

// Chat (milestone 3), on the presence channel. Lines are printable ASCII (the game's font), at
// most kChatMax characters (the game's chat bubble).
constexpr size_t kChatMax = 70;
struct ChatLine {
    std::string name;
    std::string text;
    bool self = false;
    unsigned seq = 0; // counts up across the session (UI mods tell new lines by it)
    bool tell = false; // a private line (tell): to us from name, or from us (self) to `to`
    std::string to;
    std::string channel = "all"; // "all" (everyone), "party" (Kite's party), "tell"
    int staff = 0; // who says it is an mmo server's staff: 1 moderator, 2 game master, 3 admin
    unsigned colour = 0; // its own colour (0xRRGGBB, with 1 << 24), 0 the usual
    long long when = 0; // when it came in: the computer's clock (seconds since 1970; UI mods' line time)
};
void say(const std::string& text, bool bubble); // sends a line; bubble: also over our own Kite
// A private line to one player in the session (by name, any case), no bubble: nullptr when sent,
// else why not ("offline", "no such player", "that's you", "nothing to say").
const char* tell(const std::string& name, const std::string& text);
void note(const std::string& text); // a line of our own in the log (from "*"), not sent
// A line to Kite's party only (each member; bubble over our own Kite for them): nullptr when sent,
// else why not ("offline", "not in a party", "nothing to say").
const char* say_party(const std::string& text, bool bubble = true); // bubble: false when the game shows its own
const char* staff_tag(int staff); // "[GM] " and the like, "" for 0
std::vector<ChatLine> chat_log();               // the last lines, oldest first (none of a blocked player's)
// Blocking and reporting (an mmo server's: docs/mmo-admins.md, "Blocked players and reports"). The
// server keeps the list and holds back what they write; its answers come as its private lines.
// Names may have spaces. False when not in a server-run session.
bool moderated();
bool block(const std::string& name);
bool unblock(const std::string& name);
bool report(const std::string& name, const std::string& why);
size_t report_room(const std::string& name);    // how long `why` may be
std::vector<std::string> blocked();             // by the names they were blocked by
bool blocked_name(const std::string& name);     // whether a player of this name is one of them
// The terms of use for chat, mail and the board: accepted once on this device (imoq_terms.txt).
bool terms_accepted();
void accept_terms();
// The next line to show as a bubble: peer, or -1 for our own Kite. False when there is none.
bool take_bubble(int* peer, std::string* text);

// Parties (milestone 4): a leader and up to two members. The leader's Chaos Gate takes the
// members along (they warp with the same keywords).
constexpr int kPartyMax = 3;
// The game's own members (Mia, Elk) in our party take places too: how many there are, from the game
// each frame, and whether there's no place left for another player.
void set_party_own(int n);
bool party_full();
struct Party {
    bool in = false;          // we are in a party
    int leader = -1;          // its leader's peer id (ours when we lead)
    bool leading = false;
    std::vector<int> members; // everyone in it, leader first
    // The field's owner: the game that runs the party's enemies, drops and rolls; -1, the leader
    // (always, for now: the server branch plans a dedicated server in its place).
    int owner = -1;
};
Party party();
// The field's owner (docs/server.md): a dedicated server running the field Kite is in, else the
// party's; -1 none. The players sharing the field as its owner sees them (the server's there, else
// the party's members). The server: the field it runs and the players there (kServe).
int field_owner();
int field_owner_came(); // which server to come into view it is (0: no server): another for each copy of a field
std::vector<int> field_players();

// Script NPCs (docs/server-scripting.md, milestone 2). A dedicated server's scripts put, move and
// remove them (sent to every player, and to newcomers); a player's game takes them as town avatars
// (imoq_script_npcs: peer numbers from kNpcPeerBase, so they're never taken for players).
struct ScriptNpc {
    uint16_t id = 0;
    int body = 0;      // port/game/body.cpp kBodies
    std::string name;
    int town = 0;
    float pos[3] = {}, target[3] = {}; // where it is, where it heads (pos: standing)
    float speed = 0;   // units a second
    float dir = 0;     // facing while standing (radians, ccChar::dirc[2])
    int act = 0;       // standing: 0 idle, 1 walk, 2 run
    int look = 0;      // the server's NPC look it wears (net/looks.h set_npc_look: number + 1), 0 none
};
int npc_look(int server, int id); // a player: what a server's NPC wears (as ScriptNpc::look)

// Dialogue (milestone 3). A server: a line (ask 0) or a question (choices, at most 3 of 15
// characters) for a player, from its NPC; the talks to its NPCs and the answers, taken in order;
// where a player is (as their game last said). A player's game: its talk to a script NPC (its
// avatar's peer number), the first line or question waiting and its answer (choice from 1, 0
// backed out: sent for a question).
struct Dialog {
    int server = -1;
    uint16_t ask = 0, npc = 0;
    std::string name, text;
    std::vector<std::string> choices;
    uint32_t greyed = 0; // choices that can't be chosen, a bit each
    int own = 0;         // this game's own question (imoq_question): its tag, 0 a server's
};
void npc_talk(int avatar_peer);
bool dialog_front(Dialog* out);
void dialog_answer(int choice);

void inventory_send(const std::vector<std::array<int, 3>>& items);
bool take_item_order(int* category, int* id, int* count);
// cost: what the change takes with it (category, id, count each)
bool take_class_order(int* server, int* cls, int* ticket, std::vector<std::array<int, 3>>* cost);
struct Exchange {
    int server = -1, ticket = 0;
    std::vector<std::array<int, 3>> take, give; // (category, id, count) each
};
bool take_exchange(Exchange* out);
void exchange_answer(int server, int ticket, int result, int need);
void class_answer(int server, int ticket, int result, int need);
bool take_shop_order(uint16_t* npc, int* server, int* kind, std::vector<int>* items);
constexpr int kNpcPeerBase = 1 << 24;
// A player, with a hub in the session (hub_flags: its kServer flags, -1 none): the place their game
// is loading, for the hub to send an instance there; whether a server runs the place they're in.
int hub_flags();
void heading(int area, int zone, int floor, int block, int server, bool event);
bool place_served();
bool place_unserved(int area, int zone, int floor, int block); // the hub said no instance can run it (lately)
// Milestone 6b: whether this game leads the story of an event area an instance runs; an action
// Kite tried there, to the instance (operate_send); the instance takes them in order.
bool story_leading();
// Milestone 6c: a story's note (an instance's to the players in its event area, a player's to the
// instance); whose story this game follows there (the instance's peer, -2 none yet, -1 no instance's).
void story_note(int kind, const void* data, size_t size);
int story_server();
void operate_send(int num, int type, int code, const float* pos);
// A party's story (milestone 6): its leader's game sends it (the save's story part: net_story.cpp)
// as it heads into an event area; an instance takes the latest for a party (1; serial counts them).
void story_state(const void* data, int size);
void send_hp_delta(int amount, int kind);
int server_hp(int* hp, int* maxhp);
void send_sp_delta(int amount, int kind, int skill); // mmo-server: kSpDelta, kSp
void send_ai(const void* members, int n, int size); // mmo-server: kAi
int server_sp(int* sp, int* maxsp);
// Players' conditions kept by a server, the same way (notes: net_actions.cpp's ConditionNote).
void send_cond_up(int claims, const void* note, size_t size);
int server_cond(void* note, size_t size);
int self_id();                       // our peer id, -1 without a session

// Loot rolls (milestone 5): a drop someone opened, offered to the players there; each chooses
// need, greed or pass in the overlay, and the party leader decides (need beats greed, then the
// higher d100; ties roll again; nobody if all pass).
// Drops come back to back, so several rolls can be open at once, each chosen on its own.
struct LootPick {          // a player who rolls: their choice as it comes in, their roll once decided
    int peer = -1;
    std::string name;
    bool you = false;
    int choice = 0;        // 0 not yet, 1 need, 2 greed, 3 pass
    int roll = 0;          // 1-100 once decided (need or greed)
};
struct LootOffer {
    int id = 0;
    std::string name;     // the item
    int item = 0;         // category << 16 | id
    std::vector<LootPick> picks; // who rolls (the leader tells: older leaders don't, until the result)
    int winner = -1;      // decided: the winner's peer id, -1 nobody
    bool chosen = false;  // this player has chosen
    int choice = 0;       // 1 need, 2 greed, 3 pass
    bool decided = false;
    std::string result;   // when decided: who won, and everyone's choice and roll
    int seconds_left = 0; // undecided: until whoever hasn't chosen passes
    std::chrono::steady_clock::time_point at;
};
std::vector<LootOffer> loot_offers(); // the open offers, oldest first, and results for a while
void loot_choose(int id, int choice);
// Mail (milestone 6): mail to another player in the session, landing in their desktop mailbox;
// ours kept in imoq_mail.txt (next to the game), newest last.
struct Mail {
    std::string from, title, body; // body: lines separated by '\n'
    int face = 0;                  // the sender's body (the mailbox's photo)
    bool read = false;
};
const size_t kMailTitleMax = 24, kMailBodyMax = 400;
bool send_mail(int peer, const std::string& title, const std::string& body);
// An mmo server (protocol 4): players this game has heard of who aren't in view (in the session,
// or away: the server keeps mail for an account), by name; mail to one goes through the server
std::vector<std::string> known_players();
bool send_mail_known(const std::string& name, const std::string& title, const std::string& body);

// Board posts (milestone 6): to everyone in the session, and caught up with whoever joins; kept in
// imoq_bbs.txt. A thread is the posts with the same thread title.
struct BbsPost {
    std::string id;     // unique: the poster's name and when (no duplicates when caught up)
    std::string thread, title, author, body; // body: lines separated by '\n'
    bool read = false;
};
const size_t kBbsThreadMax = 30, kBbsTitleMax = 30, kBbsBodyMax = 600;
void post_bbs(const std::string& thread, const std::string& title, const std::string& body);
std::vector<BbsPost> bbs_posts();
void mark_bbs_read(int index);
// The board asks to write in a thread ("" a new one), or the mailbox a mail (imoq_board_ask): once,
// the overlay takes it; it answers when their own page may open (the terms accepted).
bool board_asked(std::string* thread, bool* mail);
void board_answer();
std::vector<Mail> mailbox();
void mark_mail_read(int index);

// For the game: a member's request (kind 1, to the leader), an offer (2) or a result (4).
struct LootEvent {
    int kind = 0, from = -1, id = 0, item = 0, winner = -1, n = 0;
    float pos[3] = {}; // where the box is (requests, offers)
    int players[4] = {}, choices[4] = {}, rolls[4] = {};
    std::string name;
};
void invite(int peer);               // the leader (or a player not yet in a party) invites peer
bool invite_pending(int* from, std::string* name); // an invitation waiting for an answer
void story_progress(int grp, uint64_t mask); // the game's main story, sent with our invitations
int invite_story(uint64_t* mask);            // ... the pending invitation's (-1: not told)
int lead_story(uint64_t* mask);              // ... the leader's, as the accepted invitation told it
void answer_invite(bool accept);
int invite_result(int peer); // 0 waiting, 1 joined, 2 declined, -1 not invited
// The answers to our invitations since the last call, whoever sent them (UI mods' on("party_invite")).
struct InviteAnswer {
    int peer = -1;
    std::string name;
    bool accepted = false;
    const char* reason = ""; // when not: "declined", "party full", "left"
};
std::vector<InviteAnswer> take_invite_answers();
// The same for the trades Kite asked for (UI mods' on("trade_request"), request 65): reason "declined",
// "busy" (another trade, or nothing they can trade), "left".
std::vector<InviteAnswer> take_trade_answers();
void leave_party(); // its leader: the party is broken up
void remove_member(int peer); // the leader removes a member
std::string player_name(int peer);
// Leader: its gate took it to keywords (w0, w1, w2) from server; the members follow.
void party_gate(int w0, int w1, int w2, int server);
// Member: a gate the leader took, to follow. False when there is none.
bool take_party_gate(int* w0, int* w1, int* w2, int* server);
// Leader: it went to another floor of a field's dungeon, into it or out to the field (area 1 or 2,
// zone: the keywords' seed); the members follow. Member: the last such move, or false.
void party_floor(int area, int dungeon, int floor, int zone);
bool take_party_floor(int* area, int* dungeon, int* floor, int* zone);

} // namespace online
