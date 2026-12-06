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
// A hub's instance with nothing to run (no place assigned, no field): its loop may idle (N3).
// idle_wait sleeps until `until` or until it's assigned one, whichever is first.
bool instance_idle();
void idle_wait(std::chrono::steady_clock::time_point until);

// The lobby (--lobby): the session settings to use when hosting or joining from the overlay (the
// name, build and lobby address; set at startup), and the lobby's sessions, fetched in the
// background.
void set_defaults(const net::Config& config);
// Server-side saves (docs/server-scripting.md). A dedicated server: whether it keeps players'
// characters, in <data>/characters/ (before start). A player: 0 not with a server that keeps them,
// 1 waiting for it, 2 it has none of ours (we send ours entering The World), 3 it sent the one it
// keeps (character_file); character_send: our character the first time, or a save of it;
// character_reply: 1 the server kept it, 2 it refused (why), 0 nothing new.
void set_characters(bool keep, const std::filesystem::path& data);
int character_state();
bool character_file(std::vector<uint8_t>* out);
bool character_send(bool first, const std::vector<uint8_t>& file);
int character_reply(std::string* why);
// A dedicated server's hub (Config::instances): how it starts an instance, the arguments after
// the executable (the disc, --instance, --join to the hub and so on; "{n}" in one becomes the
// instance's number), and its memory card folder (copied into each instance's own folder).
void set_instance_launch(const std::vector<std::string>& args, const std::string& memcard);
net::Config defaults();
void refresh_lobby();
struct LobbyView {
    bool busy = false;      // a refresh is running
    bool fetched = false;   // a refresh finished
    std::string error;      // why it failed
    std::vector<net::LobbySession> sessions;
};
LobbyView lobby_view();
bool host_session();                           // hosts with the defaults (listed on the lobby)
bool join_lobby_session(const net::LobbySession& s); // joins one through the lobby

struct Status {
    bool active = false;    // a session was started
    bool host = false;
    bool dedicated = false; // we are a dedicated server (docs/server.md)
    int server_peer = -1;   // guest: the session's dedicated server, -1 when the host is a player
    std::vector<int> server_peers; // every dedicated server in the session (a hub and its instances)
    bool connected = false; // host: always; guest: accepted by the host
    std::string address;    // guest: where it is joining (through the lobby: "Name's session")
    unsigned port = 0;      // 0 through the lobby
    std::string name;
    std::string failed;     // why the session ended, if it did
    std::string lobby;      // host: whether the lobby lists us (empty without a lobby)
    std::vector<net::PeerInfo> peers;
};
Status status();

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
    long long when = 0; // when it came in: the computer's clock (seconds since 1970; UI mods' line time)
};
void say(const std::string& text, bool bubble); // sends a line; bubble: also over our own Kite
// A private line to one player in the session (by name, any case), no bubble: nullptr when sent,
// else why not ("offline", "no such player", "that's you", "nothing to say").
const char* tell(const std::string& name, const std::string& text);
void note(const std::string& text); // a line of our own in the log (from "*"), not sent
// A line to Kite's party only (each member; bubble over our own Kite for them): nullptr when sent,
// else why not ("offline", "not in a party", "nothing to say").
const char* say_party(const std::string& text);
std::vector<ChatLine> chat_log();               // the last lines, oldest first
// The next line to show as a bubble: peer, or -1 for our own Kite. False when there is none.
bool take_bubble(int* peer, std::string* text);

// Parties (milestone 4): a leader and up to two members. The leader's Chaos Gate takes the
// members along (they warp with the same keywords).
constexpr int kPartyMax = 3;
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
std::vector<int> field_players();
void serve_place(bool on, int area, int zone, int floor, int block, int story, const int* players, int n);
// A dedicated server's part (docs/server.md, milestone 5): 0 on its own (it runs where most players
// are), 1 a hub (it runs no field: its instances do), 2 an instance (it runs what the hub assigned).
int server_role();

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
void npc_put(const ScriptNpc& n);
int npc_look(int server, int id); // a player: what a server's NPC wears (as ScriptNpc::look)
void npc_remove(uint16_t id);
void npc_clear();
size_t npc_out_count(); // (tests)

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
};
void dialog_send(int peer, uint16_t ask, uint16_t npc, const std::string& name, const std::string& text, const std::vector<std::string>& choices);
bool take_talk(int* peer, uint16_t* npc);
// A dedicated server's scripts' session events: a player joined (kind 0: their first look, with
// their character's name), left (1), or arrived somewhere (2: place = area (0 town, 1 field, 2
// dungeon), town (in towns, else -1), zone, floor, block; server, the game's).
struct ScriptEvent {
    int kind = 0;
    int peer = -1;
    std::string name;
    int place[5] = { -1, -1, -1, -1, -1 };
    int server = 0;
};
bool take_script_event(ScriptEvent* out);
bool take_dialog_answer(int* peer, uint16_t* ask, int* choice);
bool player_place(int peer, std::string* name, int* area, int* town, float* pos);
void npc_talk(int avatar_peer);
bool dialog_front(Dialog* out);
void dialog_answer(int choice);

// Items and shops (milestone 4). A server: an item given to or taken from a player (sent to their
// game, which applies it; the copy below updated at once), what their game last said they carry
// (-1: it hasn't said), and a shop for them from its NPC (kind 0 items, 1 equipment, 2 magic; up
// to 24 (category, id)). inventory_put: a player's items (what kInventory carries; tests). A
// player's game: what it carries (sent to the servers), and the server's item and shop orders.
void item_send(int peer, bool give, int category, int id, int count);
int item_count(int peer, int category, int id);
void inventory_put(int peer, const std::vector<std::array<int, 3>>& items);
void shop_send(int peer, uint16_t npc, int kind, const std::vector<std::pair<int, int>>& items);
void inventory_send(const std::vector<std::array<int, 3>>& items);
bool take_item_order(int* category, int* id, int* count);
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
bool serving_story(); // an instance: it runs a party's event area now
void operate_send(int num, int type, int code, const float* pos);
bool operate_take(int* num, int* type, int* code, float* pos);
// A party's story (milestone 6): its leader's game sends it (the save's story part: net_story.cpp)
// as it heads into an event area; an instance takes the latest for a party (1; serial counts them).
void story_state(const void* data, int size);
int story_state_take(int story, void* out, int size, unsigned* serial);
// An instance: the place the hub assigned it (false: none; it waits in town).
bool assigned(int* area, int* zone, int* floor, int* block, int* server, int* story);
// Players' HP kept by a server (docs/server.md): it sends a player theirs; a player reports the
// changes it didn't make; the player reads what it last said (ms since, -1 none).
void send_hp(int peer, int hp, int maxhp);
bool take_hp_delta(int* peer, int* amount, int* kind);
void send_hp_delta(int amount, int kind);
int server_hp(int* hp, int* maxhp);
// Players' conditions kept by a server, the same way (notes: net_actions.cpp's ConditionNote).
void send_cond_up(int claims, const void* note, size_t size);
bool take_cond_up(int* peer, int* claims, void* note, size_t size);
void send_cond(int peer, const void* note, size_t size);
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
void leave_party();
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
