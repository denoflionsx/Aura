// The game's online session (docs/online.md): started from the command line (--host,
// --join), shown in the overlay's Online window (F4). Later milestones read and send game
// messages through here.
#pragma once

#include "net/net.h"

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
