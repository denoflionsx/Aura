// The game's online session: see online.h.
#include "net/online.h"
#include "net/looks.h"
#include "net/presence.h"

#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "net/spawn.h"

#include <atomic>
#include <chrono>
#include <ctime>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <tuple>
#include <filesystem>
#include <algorithm>
#include <array>
#include <random>
#include <map>
#include <mutex>
#include <condition_variable>
#include <thread>

namespace online {

namespace {

std::mutex g_mutex;
net::Session* g_session; // guarded by g_mutex
net::Config g_config;
std::string g_failed;
std::thread g_pump;
net::Config g_defaults; // set_defaults
std::mutex g_lobby_mutex;
online::LobbyView g_lobby;
std::thread g_lobby_thread;
std::atomic<bool> g_quit { false };

// Presence (guarded by g_mutex). Messages: a type byte, then a fixed little-endian record.
// kChat: the type byte, then the text. Parties: kInvite (to the invited), kAnswer (1 accept, 0
// decline), kParty (the leader's list: leader, count, members), kLeave, kGate (w0, w1, w2, server),
// kFloor (area, dungeon, floor, zone: where the leader went in a field's dungeon).
enum : uint8_t { kInfo = 1, kState = 2, kChat = 3, kInvite = 4, kAnswer = 5, kParty = 6, kLeave = 7, kGate = 8, kFloor = 9, kEnemies = 10, kCircle = 11, kAffect = 12, kDrop = 13, kLoot = 14, kField = 15, kTrade = 16, kMail = 17, kBbs = 18, kMember = 19, kServer = 20, kServe = 21, kHp = 22, kHpDelta = 23, kCondUp = 24, kCond = 25, kAssign = 26, kHeading = 27, kStoryState = 28, kOperate = 29, kNpc = 30, kTalk = 31, kDialog = 32, kDialogAnswer = 33, kInventory = 34, kGiveItem = 35, kTakeItem = 36, kShop = 37, kAccount = 38, kCharacter = 39, kCharacterUp = 40, kNoInstance = 41 };
// kServer: a dedicated server (docs/server.md) tells each newcomer it is one, so guests leave it
// out of the players (remote_players); then flags (1): kServerHub (a hub: its instances run the
// fields), kServerAnyArea (its instances run event areas: a party's story there is theirs; on
// unless IMOQ_SERVER_EVENT_AREAS=0, or for a server on its own with IMOQ_SERVER_ANY_AREA=1).
// kHeading (a player to the hub, milestone 5): the place their game is loading (area, zone (4),
// floor, block, the game's server), before they're there, so an instance is on its way.
// kServe (docs/server.md, milestone 4): where the dedicated server runs a field: on (0 none), area,
// zone (4), floor, block; sent to everyone when it changes and every two seconds. A guest in that
// place has the server as its field's owner, ahead of a party's leader.
// kHp (server to a player there): their HP as the server keeps it (2), and its most (2). kHpDelta
// (a player to the server): a change to Kite's HP the server didn't make: its amount (2, signed)
// and what it says it was (1: kHpLoss, kHpHeal, kHpRevive, kHpOther), which the server judges.
// kCondUp (a player to the server): Kite's conditions (a condition note: net_actions.cpp) with
// what changed them, if this game knows (1: claims); kCond (the server to a player there): their
// conditions as the server keeps them.
// kAssign (a hub to its instance, milestone 5): the place it is to run: on (0 none: back to town),
// area, zone (4), floor, block, the game's server.
const uint8_t kServerHub = 1, kServerAnyArea = 2, kServerKeeps = 4;
// Server-side saves (docs/server-scripting.md): a server that keeps players' characters says so in
// kServer (kServerKeeps, then its id: 16 bytes, made once and kept in its data folder). kAccount (a
// player to it): their key for that server (16 bytes, made once per server id and kept beside the
// game, server-keys.txt). kCharacter (the server to them): what (1: kCharNew, none yet: they send
// theirs; kCharKept, a part of the one it keeps: part (1), parts (1), bytes; kCharSaved, their save
// was kept; kCharRefused, the reason's text). kCharacterUp (a player to it): what (1: kUpFirst,
// their character the first time; kUpSave, a save), part (1), parts (1), bytes. Saves are the game's
// file layout, in parts of kCharPart: Infection's (PC_SAVE_FILE_SIZE, as servers kept them before
// the four volumes), or the four volumes' slot (PC_SAVE_SLOT_FILE_SIZE) and its extension after it.
const uint8_t kCharNew = 0, kCharKept = 1, kCharSaved = 2, kCharRefused = 3, kUpFirst = 0, kUpSave = 1;
const size_t kCharPart = 1000, kCharFile = 0x8530, kCharFileMax = 0x8530 + 0x854 + 0x4000; // (ccSaveData.h, savext.h)
bool char_size_ok(size_t n)
{
    return n >= kCharFile && n <= kCharFileMax;
}
// kStoryState (milestone 6): a party's story as its leader's save has it (story_state), for the
// instance running their event area: the story (1: the leader's peer), the part (1) and how many
// (1), then up to kStoryPart bytes. The leader sends it to the hub, the hub to the instance.
const size_t kStoryPart = 960;
// kOperate (milestone 6b: a party's leader to the instance running its event area's story): an
// action Kite tried (ccEvent::CheckOperate's number, 1), and what he had targeted: its kinds (4),
// its id to the story (2, -1 none) and where it stands (12).
struct Operate {
    int num, type, code;
    float pos[3];
};
std::deque<Operate> g_operates;                    // an instance: the leader's actions, to try here
// The party's field owner (Party::owner, sent in kParty) sends the enemies, drops, circles and
// loot results, and takes the hits on its enemies and the loot requests and choices. Today it is
// always the leader; the server branch plans a dedicated server in its place.

// Field combat (docs/online.md, milestone 5): the leader's enemies, sent to its members about 15
// times a second (unreliable; each snapshot replaces the last), and the magic circles it opens.
#pragma pack(push, 1)
struct EnemyMsgHead {
    uint8_t type; // kEnemies
    uint8_t count;
    int8_t floor;
    int8_t block;
    int32_t zone;
    uint32_t seq;
};
struct EnemyMsgEntry {
    uint16_t id;
    int16_t kind;
    uint8_t anim;
    uint8_t dead;
    int16_t hp, maxhp;
    int16_t pp, ppcount; // protect points, and the broken window (Data Drain)
    float pos[3];
    float dir;
    uint32_t conditions; // which conditions and stat changes it has (net_enemies.cpp: cond_bits)
};
#pragma pack(pop)
const int kMaxNetEnemies = 29; // fits one message (kMaxMessage)
#pragma pack(push, 1)
struct InfoMsg {
    uint8_t type;
    uint8_t body;
    int16_t look[10];
    int8_t job;
    int16_t weapon;
    int16_t level, maxhp, maxsp;
    char name[24]; // the player's character name, from their save
    uint8_t elm[32];   // Kite's base battle stats, attributes and tolerances (ccSpcParam::elm)
    int16_t equip[4];  // and armour (head, body, arm, leg): a party member hit works out as theirs
};
struct StateMsg {
    uint8_t type;
    uint8_t act;
    int8_t area;
    int8_t town;
    int32_t zone;
    int8_t floor;
    int8_t block;
    int16_t hp, sp;
    uint32_t time_ms; // sender's clock
    float pos[3];
    float dir[3];
    int8_t server; // the game's server (Δ, Θ: game->server), which takes part in laying a field out
    int8_t story;  // an event area: whose story the place follows (AvatarState::story), else -1
};
#pragma pack(pop)

struct Sample {
    uint32_t time_ms;
    AvatarState state;
};
struct Remote {
    std::string name;
    uint32_t player = 0; // protocol 4: the lasting player id (an mmo server's account), 0 unknown
    bool has_info = false;
    InfoMsg info {};
    std::deque<Sample> samples; // oldest first
    uint32_t newest_ms = 0;
    std::chrono::steady_clock::time_point newest_arrival;
    bool scripted = false;      // a dedicated server: its scripts were told they joined
    int place[5] = { -1, -1, -1, -1, -1 }; // ... and the place they were last told of (area, town, zone, floor, block)
};
std::map<uint8_t, Remote> g_remotes;
std::deque<online::ScriptEvent> g_script_events; // a dedicated server: players' joins, leaves and arrivals, for its scripts
int g_server_peer = -1;                            // guest: the session's first dedicated server (its hub, usually), -1 none
bool is_server_locked(int peer);

// Script NPCs (docs/server-scripting.md, milestone 2): a dedicated server's scripts' characters in
// towns, sent reliably when they appear, change or go (kNpc). Their motion is sent, not their
// position: where they start, where they head and how fast, so each game moves them along it.
#pragma pack(push, 1)
struct NpcMsg {
    uint8_t type;  // kNpc
    uint8_t flags; // 1 gone, 2 every one of this server's gone (a reload)
    uint16_t id;
    uint8_t body;  // port/game/body.cpp kBodies
    int8_t town;
    uint8_t act;   // standing still: 0 idle, 1 walk, 2 run
    uint8_t look;  // its server's NPC look it wears (net/looks.cpp: number + 1), 0 its body's own
    char name[24];
    float pos[3];    // where it was when sent
    float target[3]; // where it heads (pos: standing)
    float speed;     // units a second
    float dir;       // facing (radians, as ccChar::dirc[2]) while standing
};
#pragma pack(pop)
std::map<uint16_t, NpcMsg> g_npcs_out; // a server: its scripts' NPCs, for newcomers
struct NpcIn {
    NpcMsg m;
    int from;
    std::chrono::steady_clock::time_point at;
};
std::map<int, NpcIn> g_npcs_in; // a player: the servers' NPCs, by (server, id)
// Dialogue (milestone 3): kTalk (a player used the action button on a script NPC: its id),
// kDialog (the server: a line or a question for that player: ask id, 0 for a line; the NPC's id;
// its name; the text; the choices), kDialogAnswer (the player: ask id, choice from 1, 0 backed out).
struct TalkIn {
    int peer;
    uint16_t npc;
};
std::deque<TalkIn> g_talks;                                 // a server: talks to its NPCs
std::deque<std::tuple<int, uint16_t, int>> g_dialog_answers; // ... and answers (peer, ask, choice)
std::deque<Dialog> g_dialogs;                               // a player: lines and questions to show
// Items and shops (milestone 4): kInventory (a player's game: what it carries, a (category u8,
// id u16, count u8) for each it has, when that changes), kGiveItem and kTakeItem (the server:
// category, id, count), kShop (the server: the NPC's id, the kind (0 items, 1 equipment, 2 magic)
// and up to 24 (category, id)).
std::map<int, std::map<uint32_t, int>> g_inventories; // a server: each player's items, as their game says
struct ItemOrder {
    int server, category, id, count; // count < 0: take
};
std::deque<ItemOrder> g_item_orders;  // a player: items the server gives or takes
struct ShopOrder {
    int server = -1;
    uint16_t npc = 0;
    int kind = 0;
    std::vector<int> items; // (category << 16 | id)
};
std::deque<ShopOrder> g_shop_orders; // a player: shops a server opens

// Server-side saves. A server's side:
bool g_keep_chars = false;                // it keeps players' characters (set_characters)
std::filesystem::path g_char_dir;         // ... in <data>/characters/
std::array<uint8_t, 16> g_server_id {};   // ... and is known to players' games by this
struct CharPeer {
    bool keyed = false;
    std::array<uint8_t, 16> key {};
    bool kept = false;                    // it has a character for them
    std::vector<uint8_t> up;              // the parts of what they're sending
    int up_what = -1, up_next = 0, up_parts = 0;
};
std::map<int, CharPeer> g_char_peers;
// A player's side:
bool g_char_keeps = false;                // the server keeps characters (kServerKeeps)
std::array<uint8_t, 16> g_char_server {}; // ... its id
int g_char_state = 0;                     // 0 none, 1 waiting for it, 2 new (send ours), 3 kept (g_char_file)
std::vector<uint8_t> g_char_file;         // the character it keeps for us
std::vector<uint8_t> g_char_in;           // ... its parts coming
std::vector<uint8_t> g_char_sent;         // our last save sent, kept as ours once the server says so
std::deque<std::pair<int, std::string>> g_char_replies; // (1 saved, 2 refused: why)
uint32_t g_host_joined_ms = 0;            // a guest: when the host joined us (its kServer comes right after)
// A place in a field: a dungeon's floor and block count, a field's don't (-1).
struct FieldPlace {
    bool on = false;
    int area = 0, zone = 0, floor = -1, block = -1;
    int story = -1; // an event area: whose story it follows (each party has its own), -1 shared
    bool operator==(const FieldPlace& o) const
    {
        return on == o.on && area == o.area && zone == o.zone && story == o.story && (area != 2 || (floor == o.floor && block == o.block));
    }
};
FieldPlace g_served;                               // the server: where it runs a field
std::map<int, FieldPlace> g_servers;               // every dedicated server (kServer) and where it runs a field (kServe)
std::vector<int> g_served_players;                 // the server: the players there (serve_place)
uint32_t g_served_sent_ms;                         // the server: kServe last sent
struct HpDelta {
    int peer, amount, kind;
};
struct CondUp {
    int peer, claims;
    std::vector<uint8_t> note;
};
std::deque<CondUp> g_cond_ups;                     // the server: players' conditions as they reported them
std::vector<uint8_t> g_cond_server;                // guest: the server's word on Kite's conditions
uint32_t g_cond_ms;                                // ... when it came
std::deque<HpDelta> g_hp_deltas;                   // the server: changes players reported
bool g_hp_have = false;                            // guest: the server's word on Kite's HP came
int g_hp_server = 0, g_hp_server_max = 0;          // ... what it says
uint32_t g_hp_ms;                                  // ... when it came
FieldPlace g_self_place;                           // guest: where Kite is (publish_state)
// A hub's instances (milestone 5): game processes it starts, each running one place for it.
struct Instance {
    int n = 0;                                     // its number: its folder and name
    long long handle = 0;                          // the process (spawn.h)
    int peer = -1;                                 // in the session (-1: not yet)
    uint32_t started_ms = 0;
    FieldPlace place;                              // what it was assigned (on false: nothing)
    int server = 0;                                // ... the game's server there
    uint32_t empty_ms = 0;                         // since when nobody is there (0: someone is)
    uint32_t idle_ms = 0;                          // unassigned since
    uint32_t sent_ms = 0;                          // kAssign last sent
};
std::vector<Instance> g_instances;
std::vector<std::string> g_instance_args;          // set_instance_launch
std::string g_instance_key;                        // ... and the key its instances join with (net::Config::instance_key)
std::atomic<int> g_refused_claims { 0 };           // guests' kServer dropped (start: guest_filter)
std::string g_instance_card;
uint32_t g_hub_ms;                                 // the hub's last look at its places
bool g_hub_due;                                    // ... wanted now (a player's heading came): not on the 500 ms tick
int g_spawn_failures = 0;                          // instances in a row that ended within 30 s of starting
uint32_t g_spawn_after_ms = 0;                     // no instance is started before this (backing off)
std::vector<std::pair<FieldPlace, uint32_t>> g_no_instance_sent; // the hub: places it said no instance can run, when
FieldPlace g_no_instance;                          // a player: the place the hub said no instance can run (kNoInstance)
uint32_t g_no_instance_ms = 0;                     //  ... when it said so
FieldPlace g_assigned;                             // an instance: what the hub assigned it
std::condition_variable g_assigned_cv;             // ... notified when that changes (idle_wait)
struct Heading {
    FieldPlace place;
    int server;
    std::chrono::steady_clock::time_point at;
};
std::map<int, Heading> g_headings;                 // the hub: where players' games are loading (kHeading)
int g_hub_flags = -1;                              // guest: the hub's kServer flags, -1 no hub
uint32_t g_leave_ms;                               // a server whose game left The World: since (0: not)
struct StoryState {
    std::vector<std::vector<uint8_t>> parts;       // coming in
    std::vector<uint8_t> whole;                    // the latest whole one
    uint32_t serial = 0;                           // how many wholes came
};
std::map<int, StoryState> g_stories;               // the hub and an instance: each party's story
void send_story(int peer, int story);
int g_assigned_server = 0;
std::deque<ChatLine> g_chat;                       // the log
uint64_t g_chat_seq = 0;                           // lines added to it ever (chat_seq)
void log_line(const std::string& name, const std::string& text, bool self, bool tell = false, const std::string& to = "", const char* channel = "all");
constexpr uint8_t kTell = 41;      // a private line: the type byte, then the text (to one peer; after the server branch's types)
// Protocol 4 (an mmo server: docs/wire-protocol.md section 7.7): a chat line from someone out of
// view in the same place [kSaid, player u32, name str8, text str8]; a tell by lasting player id
// [kTellTo, player u32, text str8] to the server, [kTellTo, player u32, name str8, text str8] from
// it (player 0 and "not here": undelivered)
constexpr uint8_t kSaid = 50;
constexpr uint8_t kTellTo = 51;
// Players known by lasting id though out of view (from kSaid and kTellTo, and players who left the
// view), by lower-case name: a tell to them goes as kTellTo
std::map<std::string, std::pair<uint32_t, std::string>> g_known_players;
constexpr uint8_t kPartyChat = 42; // a line to the party: as kTell, to each member (the host relays it as any message to one peer)
Party g_party;
int g_invite_from = -1;                            // a pending invitation's sender
int g_invite_story = -1;                           // ... its main story (see story_progress), -1 not told
uint64_t g_invite_story_mask;
int g_story = -1;                                  // our own, as the game publishes it
int g_lead_story = -1;                             // the leader's, as its invitation (accepted) told it
uint64_t g_lead_story_mask;
uint64_t g_story_mask;
std::vector<int> g_invited;                        // leader: invitations sent, not answered
std::map<int, int> g_invite_result;                // invited peer: 0 waiting, 1 joined, 2 declined
bool g_gate_pending = false;                       // member: a gate to follow
int g_gate[4];
bool g_floor_pending = false;                      // member: a floor (or the field) to follow
int g_floor[4];
std::vector<EnemyMsgEntry> g_enemies;              // member: the leader's latest enemies
bool g_enemies_have = false, g_enemies_new = false;
uint32_t g_enemies_seq = 0;
int g_enemies_zone = 0, g_enemies_floor = -1, g_enemies_block = -1;
std::deque<std::array<float, 3>> g_circles;        // member: circles the leader opened
struct Affect {
    int peer, id, t, p[3];
};
std::deque<Affect> g_affects;                      // hits from the others, to apply here
// What another player's Kite does and has (port/game/net_actions.cpp: kind 1 a skill request, 2
// its conditions), for their party member here; the game's own layout, opaque to this file.
struct MemberNote {
    int peer, kind;
    std::vector<uint8_t> data;
};
std::deque<MemberNote> g_member_notes;
std::deque<std::vector<uint8_t>> g_drops;          // member: items the leader's game left
// Loot rolls (need or greed): a drop opened by anyone is offered to the players there; each
// chooses in the overlay; the leader rolls and decides (need beats greed, then the higher d100).
// kLoot messages: 1 request (member to leader: id, item, name), 2 offer (leader to members: id,
// item, name, players), 3 choice (member to leader: id, choice), 4 result (leader to members:
// id, item, winner, then each player, choice and roll), 5 choices so far (leader to members, after
// the offer and as each comes in: id, n, then each player and choice, 0 not yet; older games
// ignore it).
const int kLootPlayers = 4;
const int kLootSeconds = 30; // then whoever hasn't chosen passes
struct LootRoll {                                  // leader: a roll under way
    int id = 0, item = 0;
    std::string name;
    std::vector<int> players;
    std::map<int, int> choices;                    // player: 1 need, 2 greed, 3 pass
    std::chrono::steady_clock::time_point start;
};
std::vector<LootRoll> g_rolls;
struct FieldUse {                                  // a field item another player used
    int kind, zone, floor, block;
    float pos[3];
};
std::deque<FieldUse> g_field_uses;
// Trades: 1 list request, 2 list (n, then category, id, count each), 3 offer (what we want, then
// n and what we give), 4 result (1 done, 2 declined, 3 couldn't), 6 closed without an offer:
// events for the game, which asks with its own yes or no.
struct TradeEvent {
    int kind, from, result, n;
    int16_t items[17][3]; // kind 2: the list; kind 3: [0] wanted, [1..n] given
};
std::deque<TradeEvent> g_trade_events;
// Mail: ours, as imoq_mail.txt has it (one line each: read, face, from, title, body; tabs between,
// the body's lines joined by \x1f).
std::vector<Mail> g_mail;
std::vector<BbsPost> g_bbs;                        // the board, as imoq_bbs.txt has it
bool g_bbs_loaded = false;
const char* kBbsFile = "imoq_bbs.txt";
bool g_mail_loaded = false;
const char* kMailFile = "imoq_mail.txt";

std::deque<LootEvent> g_loot_events;               // for the game: requests, offers, results
std::vector<LootOffer> g_offers;                   // for the overlay: open offers, then their results
std::string g_self_name; // ours, from the save (publish_info)

void send_to(int peer, const std::vector<uint8_t>& m)
{
    if (g_session) {
        g_session->send((uint8_t)peer, kPresenceChannel, m.data(), m.size(), true);
    }
}

void party_log(const std::string& text);

// ---- Server-side saves: the server's store and the players' keys ----

} // namespace
} // namespace online
// port/game/net_saves.cpp: whether a save may be a server's character (and, given the one it
// keeps, the next save of it); why not, in why.
extern "C" int PC_CharacterCheck(const unsigned char* file, const unsigned char* before, char* why, int size);
namespace online {
namespace {

std::string hex_of(const uint8_t* b, size_t n)
{
    static const char* d = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; i++) {
        s += d[b[i] >> 4];
        s += d[b[i] & 15];
    }
    return s;
}

bool hex_to(const std::string& s, uint8_t* out, size_t n)
{
    if (s.size() != n * 2) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        int v = 0;
        for (int k = 0; k < 2; k++) {
            char c = s[i * 2 + k];
            int x = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (x < 0) {
                return false;
            }
            v = v << 4 | x;
        }
        out[i] = (uint8_t)v;
    }
    return true;
}

void random_bytes(uint8_t* out, size_t n)
{
    std::random_device rd;
    for (size_t i = 0; i < n; i++) {
        out[i] = (uint8_t)rd();
    }
}

// Where the server keeps a key's character: named by two hashes of the key (the file holds the key
// too, checked on reading).
std::filesystem::path char_path(const std::array<uint8_t, 16>& key)
{
    uint64_t a = 0xcbf29ce484222325ull, b = 0x84222325cbf29ce4ull;
    for (uint8_t v : key) {
        a = (a ^ v) * 0x100000001b3ull;
        b = (b + v) * 0xff51afd7ed558ccdull;
        b ^= b >> 29;
    }
    uint8_t h[16];
    std::memcpy(h, &a, 8);
    std::memcpy(h + 8, &b, 8);
    return g_char_dir / (hex_of(h, 16) + ".sav");
}

// 1: the key's character in *file; 0: none; -1: another key's file (refused).
int char_load(const std::array<uint8_t, 16>& key, std::vector<uint8_t>* file)
{
    std::FILE* f = std::fopen(char_path(key).string().c_str(), "rb");
    if (!f) {
        return 0;
    }
    std::vector<uint8_t> d(16 + kCharFileMax + 1);
    size_t n = std::fread(d.data(), 1, d.size(), f);
    std::fclose(f);
    if (n < 16 || !char_size_ok(n - 16) || std::memcmp(d.data(), key.data(), 16) != 0) {
        return -1;
    }
    file->assign(d.begin() + 16, d.begin() + n);
    return 1;
}

bool char_store(const std::array<uint8_t, 16>& key, const std::vector<uint8_t>& file)
{
    std::error_code ec;
    std::filesystem::create_directories(g_char_dir, ec);
    std::filesystem::path p = char_path(key), tmp = p;
    tmp += ".tmp";
    std::FILE* f = std::fopen(tmp.string().c_str(), "wb");
    if (!f) {
        return false;
    }
    bool ok = std::fwrite(key.data(), 1, 16, f) == 16 && std::fwrite(file.data(), 1, file.size(), f) == file.size();
    ok = std::fclose(f) == 0 && ok;
    if (ok) {
        std::filesystem::rename(tmp, p, ec);
        ok = !ec;
    }
    return ok;
}

// A save in parts of kCharPart: kCharacter (a server's, kCharKept) or kCharacterUp (a player's).
void send_parts(int peer, uint8_t type, uint8_t what, const std::vector<uint8_t>& file)
{
    size_t parts = (file.size() + kCharPart - 1) / kCharPart;
    for (size_t i = 0; i < parts; i++) {
        std::vector<uint8_t> m = { type, what, (uint8_t)i, (uint8_t)parts };
        size_t at = i * kCharPart, n = std::min(kCharPart, file.size() - at);
        m.insert(m.end(), file.begin() + at, file.begin() + at + n);
        send_to(peer, m);
    }
}

void char_reply(int peer, uint8_t what, const std::string& why = std::string())
{
    std::vector<uint8_t> m = { kCharacter, what };
    m.insert(m.end(), why.begin(), why.end());
    send_to(peer, m);
}

// The server: a player's character or save, all its parts in: checked, then kept (or refused).
void char_take(int peer, CharPeer& c)
{
    const char* name = g_remotes.count((uint8_t)peer) ? g_remotes[(uint8_t)peer].name.c_str() : "?";
    std::vector<uint8_t> before;
    int got = char_load(c.key, &before);
    std::string why;
    if (!char_size_ok(c.up.size())) {
        why = "the save isn't whole";
    }
    else if (got < 0) {
        why = "the server can't read the character it keeps for you";
    }
    else if (c.up_what == kUpFirst && got > 0) {
        why = "this server already keeps a character of yours";
    }
    else if (c.up_what == kUpSave && got == 0) {
        why = "this server keeps no character of yours to save";
    }
    else {
#ifdef IMOQ_BUILD_GAME
        char text[160] = "";
        if (!PC_CharacterCheck(c.up.data(), got > 0 ? before.data() : nullptr, text, sizeof text)) {
            why = text;
        }
#else
        why = "character validation requires the game";
#endif
    }
    if (why.empty() && !char_store(c.key, c.up)) {
        why = "the server couldn't write it";
    }
    if (!why.empty()) {
        ps2_log("[characters] %s's %s refused: %s", name, c.up_what == kUpFirst ? "character" : "save", why.c_str());
        char_reply(peer, kCharRefused, why);
    }
    else {
        ps2_log("[characters] %s's %s kept", name, c.up_what == kUpFirst ? "character (their first time here)" : "save");
        c.kept = true;
        char_reply(peer, kCharSaved);
    }
    c.up.clear();
    c.up_what = -1;
}

// A player: their key for the server with this id (made the first time, kept in server-keys.txt).
std::array<uint8_t, 16> char_key(const std::array<uint8_t, 16>& server)
{
    std::string id = hex_of(server.data(), 16);
    std::array<uint8_t, 16> key {};
    std::vector<std::string> lines;
    if (std::FILE* f = std::fopen("server-keys.txt", "rb")) {
        char line[256];
        while (std::fgets(line, sizeof line, f)) {
            std::string l(line);
            while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) {
                l.pop_back();
            }
            if (l.size() == 65 && l.compare(0, 32, id) == 0 && hex_to(l.substr(33), key.data(), 16)) {
                std::fclose(f);
                return key;
            }
            lines.push_back(l);
        }
        std::fclose(f);
    }
    random_bytes(key.data(), 16);
    if (std::FILE* f = std::fopen("server-keys.txt", "ab")) {
        std::fprintf(f, "%s %s\n", id.c_str(), hex_of(key.data(), 16).c_str());
        std::fclose(f);
    }
    ps2_log("[characters] a new key for this server (server-keys.txt: keep it, it's your character there)");
    return key;
}

// The field's owner: a dedicated server running the field Kite is in (kServe), else the party's
// (Party::owner, else its leader); -1: none (alone, or no field). On the server, itself while it
// runs a field.
int owner_locked()
{
    if (g_config.dedicated) {
        return g_served.on && g_session ? (int)g_session->self() : -1;
    }
    if (g_self_place.on) { // a dedicated server (a hub's instance) running the field Kite is in
        for (auto& [peer, place] : g_servers) {
            if (place.on && place == g_self_place) {
                return peer;
            }
        }
    }
    return !g_party.in ? -1 : g_party.owner >= 0 ? g_party.owner : g_party.leader;
}

bool owning_locked()
{
    return g_session && owner_locked() >= 0 && owner_locked() == (int)g_session->self();
}

bool is_server_locked(int peer)
{
    return g_servers.count(peer) != 0;
}

// In an event area, whose story Kite's place follows: the party's leader's, or ours alone.
int story_peer_locked()
{
    return g_party.in && g_party.leader >= 0 ? g_party.leader : g_session ? (int)g_session->self() : -1;
}

// Whether peer shares the field with this game as its owner sees it: the server's players there,
// else the party's members.
bool field_player_locked(int peer)
{
    const std::vector<int>& v = g_config.dedicated ? g_served_players : g_party.members;
    return std::find(v.begin(), v.end(), peer) != v.end();
}

// The field's owner: to every player sharing it but itself (the server's players, or the party).
void send_owned(const std::vector<uint8_t>& m, bool reliable = true)
{
    int self = g_session ? (int)g_session->self() : -1;
    for (int id : g_config.dedicated ? g_served_players : g_party.members) {
        if (id != self && g_session) {
            g_session->send((uint8_t)id, kPresenceChannel, m.data(), m.size(), reliable);
        }
    }
}

// Leader: tells every member the party as it is now: its leader, members, and field owner (0xFF:
// the leader).
void broadcast_party()
{
    std::vector<uint8_t> m = { kParty, (uint8_t)g_party.leader, (uint8_t)g_party.members.size() };
    for (int id : g_party.members) {
        m.push_back((uint8_t)id);
    }
    m.push_back((uint8_t)(g_party.owner >= 0 ? g_party.owner : 0xFF));
    for (int id : g_party.members) {
        if (id != g_party.leader) {
            send_to(id, m);
        }
    }
}

void party_log(const std::string& text)
{
    ps2_log("[party] %s", text.c_str());
    log_line("*", text, false);
}

std::string name_of(int peer)
{
    auto it = g_remotes.find((uint8_t)peer);
    return it != g_remotes.end() ? it->second.name : "player " + std::to_string(peer);
}

void disband(const char* why)
{
    if (g_party.in) {
        party_log(why);
    }
    g_party = Party();
    g_invited.clear();
}

// A peer is gone (left the session or the party).
void drop_member(int peer)
{
    if (!g_party.in) {
        return;
    }
    if (peer == g_party.leader && !g_party.leading) {
        disband("The party's leader left; the party is over.");
        return;
    }
    auto& v = g_party.members;
    auto it = std::find(v.begin(), v.end(), peer);
    if (it == v.end()) {
        return;
    }
    v.erase(it);
    party_log(name_of(peer) + " left the party.");
    if (g_party.leading) {
        if (v.size() <= 1) {
            g_party = Party(); // just us
        }
        else {
            broadcast_party();
        }
    }
}
std::deque<std::pair<int, std::string>> g_bubbles; // lines for the game to show (peer, -1 us)

// Printable ASCII only (the game's font), '\n' kept (a script's line break), any length.
std::string clean_text(const std::string& in)
{
    std::string out;
    for (char c : in) {
        out += (c >= 32 && c < 127) || c == '\n' ? c : '?';
    }
    return out;
}

// Printable ASCII only (the game's font), at most kChatMax characters.
std::string clean(const std::string& in)
{
    std::string out;
    for (char c : in) {
        if (out.size() >= kChatMax) {
            break;
        }
        out += (c >= 32 && c < 127) ? c : '?';
    }
    return out;
}

void log_line(const std::string& name, const std::string& text, bool self, bool tell, const std::string& to, const char* channel)
{
    ChatLine l;
    l.name = name;
    l.text = text;
    l.self = self;
    l.tell = tell;
    l.to = to;
    l.channel = tell ? "tell" : channel;
    static unsigned seq;
    l.seq = ++seq;
    l.when = static_cast<long long>(std::time(nullptr));
    g_chat.push_back(l);
    g_chat_seq++;
    while (g_chat.size() > 50) {
        g_chat.pop_front();
    }
}
bool g_have_info = false;
InfoMsg g_info {};
const auto g_epoch = std::chrono::steady_clock::now();
constexpr int kDelayMs = 100; // others are drawn this far behind their newest state

uint32_t now_ms()
{
    return (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - g_epoch).count();
}

// ---- Loot rolls (g_mutex held) ----

std::string self_name()
{
    return g_self_name.empty() ? std::string("You") : g_self_name;
}

std::string loot_player_name(int peer)
{
    // Players may share a name (the same save on two copies): this player's own line says so.
    return g_session && peer == (int)g_session->self() ? self_name() + " (you)" : name_of(peer);
}


std::string pick_name(int peer)
{
    return g_session && peer == (int)g_session->self() ? self_name() : name_of(peer);
}

LootOffer* offer_of(int id)
{
    for (LootOffer& o : g_offers) {
        if (o.id == id) {
            return &o;
        }
    }
    return nullptr;
}

// Who rolls for offer id and what each has chosen so far (0: not yet), for mods (game.loot).
void show_picks(int id, const int* players, const int* choices, int n)
{
    LootOffer* o = offer_of(id);
    if (!o || o->decided) {
        return;
    }
    std::vector<LootPick> picks;
    for (int i = 0; i < n; i++) {
        LootPick p;
        p.peer = players[i];
        p.name = pick_name(p.peer);
        p.you = g_session && p.peer == (int)g_session->self();
        p.choice = choices[i] >= 0 && choices[i] <= 3 ? choices[i] : 0;
        if (p.you && o->chosen && p.choice == 0) {
            p.choice = o->choice; // (ours, already sent: the leader hasn't had it yet)
        }
        picks.push_back(p);
    }
    o->picks = picks;
}

// Leader: roll r's choices so far, to the players in it, and to our own offer.
void send_picks(const LootRoll& r)
{
    int players[kLootPlayers] = {}, choices[kLootPlayers] = {};
    int n = (int)std::min(r.players.size(), (size_t)kLootPlayers);
    std::vector<uint8_t> m = { kLoot, 5, (uint8_t)(r.id & 0xFF), (uint8_t)(r.id >> 8), (uint8_t)n };
    for (int i = 0; i < n; i++) {
        auto it = r.choices.find(r.players[i]);
        players[i] = r.players[i];
        choices[i] = it != r.choices.end() ? it->second : 0;
        m.push_back((uint8_t)players[i]);
        m.push_back((uint8_t)choices[i]);
    }
    int self = g_session ? (int)g_session->self() : -1;
    for (int p : r.players) {
        if (p != self) {
            send_to(p, m);
        }
    }
    show_picks(r.id, players, choices, n);
}

void show_offer(int id, const std::string& name, int item)
{
    if (offer_of(id)) {
        return;
    }
    LootOffer o;
    o.id = id;
    o.name = name;
    o.item = item;
    o.at = std::chrono::steady_clock::now();
    g_offers.push_back(o);
    while (g_offers.size() > 16) { // far more than come at once: the oldest go
        g_offers.erase(g_offers.begin());
    }
}

void show_result(const LootEvent& ev)
{
    static const char* kChoice[4] = { "-", "need", "greed", "pass" };
    std::string text = ev.winner >= 0 ? loot_player_name(ev.winner) + " wins" : std::string("Nobody wanted it");
    for (int i = 0; i < ev.n; i++) {
        int c = ev.choices[i] >= 0 && ev.choices[i] <= 3 ? ev.choices[i] : 0;
        text += "\n  " + loot_player_name(ev.players[i]) + ": " + kChoice[c];
        if (c == 1 || c == 2) {
            text += " " + std::to_string(ev.rolls[i]);
        }
    }
    for (LootOffer& o : g_offers) {
        if (o.id == ev.id) {
            o.decided = true;
            o.result = text;
            o.winner = ev.winner;
            o.picks.clear();
            for (int i = 0; i < ev.n; i++) {
                LootPick p;
                p.peer = ev.players[i];
                p.name = pick_name(p.peer);
                p.you = g_session && p.peer == (int)g_session->self();
                p.choice = ev.choices[i] >= 1 && ev.choices[i] <= 3 ? ev.choices[i] : 3;
                p.roll = p.choice <= 2 ? ev.rolls[i] : 0;
                o.picks.push_back(p);
            }
            o.at = std::chrono::steady_clock::now();
        }
    }
    ps2_log("[loot] %s: %s", ev.name.c_str(), text.c_str());
}

// Leader: everyone has chosen (or the time is up): the d100s and the winner, to everyone.
void decide(LootRoll& r)
{
    static std::mt19937 rng((uint32_t)std::chrono::steady_clock::now().time_since_epoch().count());
    std::uniform_int_distribution<int> d100(1, 100);
    LootEvent ev;
    ev.kind = 4;
    ev.id = r.id;
    ev.item = r.item;
    ev.name = r.name;
    ev.n = (int)std::min(r.players.size(), (size_t)kLootPlayers);
    int best_choice = 3, best_roll = 0;
    for (int i = 0; i < ev.n; i++) {
        ev.players[i] = r.players[i];
        auto it = r.choices.find(r.players[i]);
        ev.choices[i] = it != r.choices.end() ? it->second : 3;
        ev.rolls[i] = d100(rng);
        if (ev.choices[i] < best_choice) {
            best_choice = ev.choices[i];
        }
    }
    if (best_choice <= 2) {
        // The best choice's highest roll; ties among it roll again.
        for (;;) {
            best_roll = 0;
            int count = 0;
            for (int i = 0; i < ev.n; i++) {
                if (ev.choices[i] == best_choice && ev.rolls[i] > best_roll) {
                    best_roll = ev.rolls[i];
                    count = 1;
                    ev.winner = ev.players[i];
                }
                else if (ev.choices[i] == best_choice && ev.rolls[i] == best_roll) {
                    count++;
                }
            }
            if (count == 1) {
                break;
            }
            for (int i = 0; i < ev.n; i++) {
                if (ev.choices[i] == best_choice && ev.rolls[i] == best_roll) {
                    ev.rolls[i] = d100(rng);
                }
            }
        }
    }
    std::vector<uint8_t> m = { kLoot, 4, (uint8_t)(r.id & 0xFF), (uint8_t)(r.id >> 8) };
    int32_t item = r.item;
    m.insert(m.end(), (uint8_t*)&item, (uint8_t*)&item + 4);
    m.push_back((uint8_t)(int8_t)ev.winner);
    m.push_back((uint8_t)ev.n);
    for (int i = 0; i < ev.n; i++) {
        m.push_back((uint8_t)ev.players[i]);
        m.push_back((uint8_t)ev.choices[i]);
        m.push_back((uint8_t)ev.rolls[i]);
    }
    m.push_back((uint8_t)r.name.size());
    m.insert(m.end(), r.name.begin(), r.name.end());
    send_owned(m);
    g_loot_events.push_back(ev);
    show_result(ev);
}

void record_choice(int id, int player, int choice)
{
    for (size_t i = 0; i < g_rolls.size(); i++) {
        LootRoll& r = g_rolls[i];
        if (r.id != id || std::find(r.players.begin(), r.players.end(), player) == r.players.end()) {
            continue;
        }
        r.choices[player] = choice;
        if (r.choices.size() >= r.players.size()) {
            decide(r);
            g_rolls.erase(g_rolls.begin() + i);
        }
        else {
            send_picks(r);
        }
        return;
    }
}

void expire_rolls()
{
    auto now = std::chrono::steady_clock::now();
    for (size_t i = 0; i < g_rolls.size();) {
        if (now - g_rolls[i].start > std::chrono::seconds(kLootSeconds)) {
            decide(g_rolls[i]); // whoever hasn't chosen passes
            g_rolls.erase(g_rolls.begin() + i);
        }
        else {
            i++;
        }
    }
}

std::string read_name(const std::vector<uint8_t>& d, size_t at)
{
    if (at >= d.size()) {
        return std::string();
    }
    size_t n = std::min((size_t)d[at], d.size() - at - 1);
    return clean(std::string(d.begin() + at + 1, d.begin() + at + 1 + n));
}

void loot_message(int peer, const std::vector<uint8_t>& d)
{
    int kind = d[1];
    int id = d[2] | (d[3] << 8);
    int32_t item = 0;
    if (d.size() >= 8) {
        std::memcpy(&item, d.data() + 4, 4);
    }
    if (kind == 1 && owning_locked() && d.size() >= 21) { // a member opened a box
        LootEvent ev;
        ev.kind = 1;
        ev.from = peer;
        ev.id = id;
        ev.item = item;
        std::memcpy(ev.pos, d.data() + 8, 12);
        ev.name = read_name(d, 20);
        g_loot_events.push_back(ev);
    }
    else if (kind == 2 && !owning_locked() && peer == owner_locked() && d.size() >= 21) { // an offer
        LootEvent ev;
        ev.kind = 2;
        ev.id = id;
        ev.item = item;
        std::memcpy(ev.pos, d.data() + 8, 12);
        ev.name = read_name(d, 20);
        g_loot_events.push_back(ev);
        show_offer(id, ev.name, item);
    }
    else if (kind == 5 && !owning_locked() && peer == owner_locked() && d.size() >= 5) { // choices so far
        int players[kLootPlayers] = {}, choices[kLootPlayers] = {};
        int n = std::min((int)d[4], kLootPlayers);
        if (d.size() < 5 + 2 * (size_t)n) {
            return;
        }
        for (int i = 0; i < n; i++) {
            players[i] = d[5 + 2 * i];
            choices[i] = d[6 + 2 * i];
        }
        show_picks(id, players, choices, n);
    }
    else if (kind == 3 && owning_locked() && d.size() >= 5) { // a member's choice
        record_choice(id, peer, d[4]);
    }
    else if (kind == 4 && !owning_locked() && peer == owner_locked() && d.size() >= 10) { // the result
        LootEvent ev;
        ev.kind = 4;
        ev.id = id;
        ev.item = item;
        ev.winner = (int8_t)d[8];
        ev.n = std::min((int)d[9], kLootPlayers);
        size_t at = 10;
        for (int i = 0; i < ev.n && at + 2 < d.size(); i++, at += 3) {
            ev.players[i] = d[at];
            ev.choices[i] = d[at + 1];
            ev.rolls[i] = d[at + 2];
        }
        ev.name = read_name(d, at);
        g_loot_events.push_back(ev);
        show_result(ev);
    }
}

// ---- Mail (g_mutex held) ----

void load_mail()
{
    if (g_mail_loaded) {
        return;
    }
    g_mail_loaded = true;
    std::FILE* f = std::fopen(kMailFile, "r");
    if (!f) {
        return;
    }
    char buf[2048];
    while (std::fgets(buf, sizeof buf, f)) {
        std::string line = buf;
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) {
            line.pop_back();
        }
        std::vector<std::string> part;
        size_t from = 0;
        for (size_t tab; (tab = line.find('\t', from)) != std::string::npos; from = tab + 1) {
            part.push_back(line.substr(from, tab - from));
        }
        part.push_back(line.substr(from));
        if (part.size() != 5) {
            continue;
        }
        Mail m;
        m.read = part[0] == "1";
        m.face = std::atoi(part[1].c_str());
        m.from = part[2];
        m.title = part[3];
        m.body = part[4];
        for (char& c : m.body) {
            c = c == '\x1f' ? '\n' : c;
        }
        g_mail.push_back(m);
    }
    std::fclose(f);
}

void save_mail()
{
    std::FILE* f = std::fopen(kMailFile, "w");
    if (!f) {
        ps2_log("[mail] can't write %s", kMailFile);
        return;
    }
    for (const Mail& m : g_mail) {
        std::string body = m.body;
        for (char& c : body) {
            c = c == '\n' ? '\x1f' : c == '\t' ? ' ' : c;
        }
        std::fprintf(f, "%d\t%d\t%s\t%s\t%s\n", m.read ? 1 : 0, m.face, m.from.c_str(), m.title.c_str(), body.c_str());
    }
    std::fclose(f);
}

// ---- Board (g_mutex held) ----

std::string join_lines(const std::string& s)
{
    std::string o = s;
    for (char& c : o) {
        c = c == '\n' ? '\x1f' : c == '\t' ? ' ' : c;
    }
    return o;
}

void load_bbs()
{
    if (g_bbs_loaded) {
        return;
    }
    g_bbs_loaded = true;
    std::FILE* f = std::fopen(kBbsFile, "r");
    if (!f) {
        return;
    }
    char buf[4096];
    while (std::fgets(buf, sizeof buf, f)) {
        std::string line = buf;
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) {
            line.pop_back();
        }
        std::vector<std::string> part;
        size_t from = 0;
        for (size_t tab; (tab = line.find('\t', from)) != std::string::npos; from = tab + 1) {
            part.push_back(line.substr(from, tab - from));
        }
        part.push_back(line.substr(from));
        if (part.size() != 6) {
            continue;
        }
        BbsPost p;
        p.read = part[0] == "1";
        p.id = part[1];
        p.thread = part[2];
        p.title = part[3];
        p.author = part[4];
        p.body = part[5];
        for (char& c : p.body) {
            c = c == '\x1f' ? '\n' : c;
        }
        g_bbs.push_back(p);
    }
    std::fclose(f);
}

void save_bbs()
{
    std::FILE* f = std::fopen(kBbsFile, "w");
    if (!f) {
        ps2_log("[bbs] can't write %s", kBbsFile);
        return;
    }
    for (const BbsPost& p : g_bbs) {
        std::fprintf(f, "%d\t%s\t%s\t%s\t%s\t%s\n", p.read ? 1 : 0, join_lines(p.id).c_str(), join_lines(p.thread).c_str(),
            join_lines(p.title).c_str(), join_lines(p.author).c_str(), join_lines(p.body).c_str());
    }
    std::fclose(f);
}

std::vector<uint8_t> bbs_message(const BbsPost& p)
{
    std::vector<uint8_t> m = { kBbs };
    for (const std::string* s : { &p.id, &p.thread, &p.title, &p.author }) {
        m.push_back((uint8_t)std::min(s->size(), (size_t)255));
        m.insert(m.end(), s->begin(), s->begin() + std::min(s->size(), (size_t)255));
    }
    m.push_back((uint8_t)(p.body.size() & 0xFF));
    m.push_back((uint8_t)(p.body.size() >> 8));
    m.insert(m.end(), p.body.begin(), p.body.end());
    return m;
}

// A newcomer gets the board's latest posts (they keep what they don't have).
bool g_bbs_dirty = false; // posts arrived since the board file was written (the pump writes it)

void send_bbs_all(int peer)
{
    load_bbs();
    size_t first = g_bbs.size() > 100 ? g_bbs.size() - 100 : 0;
    for (size_t i = first; i < g_bbs.size(); i++) {
        std::vector<uint8_t> m = bbs_message(g_bbs[i]);
        g_session->send((uint8_t)peer, kPresenceChannel, m.data(), m.size(), true);
    }
}

// Board catch-up when a peer joins: the host sends its newest posts to the joiner, and a guest
// sends its own to the host only (the host passes on those it didn't have). Every peer used to
// send its 100 to every peer it saw join, and each to it: about 2,200 messages for a join into a
// session of 12, nearly all duplicates, ahead of the joiner's own setup.
void bbs_catch_up(int peer)
{
    if (g_session && g_session->protocol() >= 4) {
        return; // (an mmo server keeps the board and sends it at login)
    }
    if (g_config.host || peer == net::kHost) {
        send_bbs_all(peer);
    }
}

void on_message(const net::Event& e)
{
    if (e.channel != kPresenceChannel || e.data.empty()) {
        return;
    }
    if ((e.data[0] == kSaid || e.data[0] == kTellTo) && e.peer == net::kHost && g_session && g_session->protocol() >= 4) {
        // (from the server, about someone maybe out of view: no Remote for them)
        size_t at = 5;
        auto str8 = [&](std::string* out) {
            if (at >= e.data.size() || at + 1 + e.data[at] > e.data.size()) {
                return false;
            }
            out->assign(e.data.begin() + at + 1, e.data.begin() + at + 1 + e.data[at]);
            at += 1 + e.data[at];
            return true;
        };
        uint32_t player = 0;
        std::string name, text;
        if (e.data.size() < 5) {
            return;
        }
        std::memcpy(&player, e.data.data() + 1, 4);
        if (!str8(&name) || !str8(&text)) {
            return;
        }
        name = clean(name).substr(0, 24);
        text = clean(text);
        if (text.empty()) {
            return;
        }
        if (player != 0 && !name.empty()) {
            std::string key = name;
            for (char& c : key) {
                c = (char)std::tolower((unsigned char)c);
            }
            g_known_players[key] = { player, name };
        }
        if (e.data[0] == kSaid) {
            ps2_log("[chat] %s (out of view): %s", name.c_str(), text.c_str());
            log_line(name, text, false);
        }
        else if (player == 0) {
            ps2_log("[chat] tell not delivered: %s", text.c_str());
            log_line("*", text, false);
        }
        else {
            ps2_log("[chat] %s (tell): %s", name.c_str(), text.c_str());
            log_line(name, text, false, true);
        }
        return;
    }
    Remote& r = g_remotes[e.peer];
    // A private line: the log only, no bubble. Type 41 is also the hub's kNoInstance (below): a
    // dedicated server sends no tells, so from one it's that.
    if (e.data[0] == kTell && !is_server_locked(e.peer)) {
        std::string text = clean(std::string(e.data.begin() + 1, e.data.end()));
        if (!text.empty()) {
            ps2_log("[chat] %s (tell): %s", r.name.c_str(), text.c_str());
            log_line(r.name, text, false, true);
        }
        return;
    }
    if (e.data[0] == kPartyChat) { // (a party line: only from a member of our party; its bubble too)
        bool member = g_party.in && std::find(g_party.members.begin(), g_party.members.end(), (int)e.peer) != g_party.members.end();
        std::string text = clean(std::string(e.data.begin() + 1, e.data.end()));
        if (member && !text.empty()) {
            ps2_log("[chat] %s (party): %s", r.name.c_str(), text.c_str());
            log_line(r.name, text, false, false, "", "party");
            g_bubbles.emplace_back(e.peer, text);
            while (g_bubbles.size() > 16) {
                g_bubbles.pop_front();
            }
        }
        return;
    }
    if (e.data[0] == kChat) {
        std::string text = clean(std::string(e.data.begin() + 1, e.data.end()));
        if (!text.empty()) {
            ps2_log("[chat] %s: %s", r.name.c_str(), text.c_str());
            log_line(r.name, text, false);
            g_bubbles.emplace_back(e.peer, text);
            while (g_bubbles.size() > 16) { // nobody in the world to show them
                g_bubbles.pop_front();
            }
        }
        return;
    }
    switch (e.data[0]) {
    case kHp: // the server: Kite's HP as it keeps it
        if (e.peer == owner_locked() && is_server_locked(e.peer) && e.data.size() == 5) {
            int16_t v[2];
            std::memcpy(v, e.data.data() + 1, 4);
            g_hp_server = v[0];
            g_hp_server_max = v[1];
            g_hp_have = true;
            g_hp_ms = now_ms();
        }
        return;
    case kCondUp: // a player: their conditions
        if (g_config.dedicated && field_player_locked(e.peer) && e.data.size() >= 2 && e.data.size() <= 2 + 256 && g_cond_ups.size() < 64) {
            g_cond_ups.push_back(CondUp { e.peer, e.data[1], std::vector<uint8_t>(e.data.begin() + 2, e.data.end()) });
        }
        return;
    case kCond: // the server: Kite's conditions as it keeps them
        if (e.peer == owner_locked() && is_server_locked(e.peer) && e.data.size() >= 1 && e.data.size() <= 1 + 256) {
            g_cond_server.assign(e.data.begin() + 1, e.data.end());
            g_cond_ms = now_ms();
        }
        return;
    case kHpDelta: // a player: a change to their HP the server didn't make
        if (g_config.dedicated && field_player_locked(e.peer) && e.data.size() == 4 && g_hp_deltas.size() < 256) {
            int16_t v;
            std::memcpy(&v, e.data.data() + 1, 2);
            g_hp_deltas.push_back(HpDelta { e.peer, v, e.data[3] });
        }
        return;
    case kServe:
        if (is_server_locked(e.peer) && e.data.size() == 1 + 1 + 1 + 4 + 1 + 1 + 1) {
            FieldPlace p;
            p.on = e.data[1] != 0;
            p.area = (int8_t)e.data[2];
            std::memcpy(&p.zone, e.data.data() + 3, 4);
            p.floor = (int8_t)e.data[7];
            p.block = (int8_t)e.data[8];
            p.story = (int8_t)e.data[9];
            if (!(p == g_servers[e.peer])) {
                ps2_log(p.on ? "[online] server %d runs area %d zone %d floor %d room %d" : "[online] server %d runs no field", e.peer, p.area, p.zone,
                    p.floor, p.block);
            }
            g_servers[e.peer] = p;
        }
        return;
    case kNoInstance: // the hub: no instance can run this place now
        if (e.peer == net::kHost && e.data.size() == 8) {
            FieldPlace p;
            p.on = true;
            p.area = (int8_t)e.data[1];
            std::memcpy(&p.zone, e.data.data() + 2, 4);
            p.floor = (int8_t)e.data[6];
            p.block = (int8_t)e.data[7];
            g_no_instance = p;
            g_no_instance_ms = now_ms();
        }
        return;
    case kHeading: // a player: the place their game is loading
        if (g_config.dedicated && g_config.host && e.data.size() == 10) {
            Heading h;
            h.place.story = (int8_t)e.data[9];
            h.place.on = true;
            h.place.area = (int8_t)e.data[1];
            std::memcpy(&h.place.zone, e.data.data() + 2, 4);
            h.place.floor = (int8_t)e.data[6];
            h.place.block = (int8_t)e.data[7];
            h.server = (int8_t)e.data[8];
            h.at = std::chrono::steady_clock::now();
            g_headings[e.peer] = h;
            g_hub_due = true; // (an instance for it now, while their game loads: N4)
        }
        return;
    case kStoryState: // a party's story: from its leader (to the hub), or the hub (to an instance)
        if (g_config.dedicated && e.data.size() >= 4 && e.data.size() <= 4 + kStoryPart && e.data[3] > 0 && e.data[2] < e.data[3]
            && ((g_config.host && (int8_t)e.data[1] == (int)e.peer) || (!g_config.host && e.peer == net::kHost))) {
            int story = (int8_t)e.data[1];
            StoryState& st = g_stories[story];
            if (st.parts.size() != e.data[3]) {
                st.parts.assign(e.data[3], {});
            }
            st.parts[e.data[2]].assign(e.data.begin() + 4, e.data.end());
            if (e.data[2] + 1 == e.data[3]) { // the last part: whole now
                st.whole.clear();
                for (auto& part : st.parts) {
                    st.whole.insert(st.whole.end(), part.begin(), part.end());
                }
                st.serial++;
                ps2_log("[%s] party %d's story came (%zu bytes)", g_config.host ? "hub" : "instance", story, st.whole.size());
                for (Instance& in : g_instances) { // the hub: on to the instances running their places
                    if (in.place.on && in.place.story == story) {
                        send_story(in.peer, story);
                    }
                }
            }
        }
        return;
    case kOperate: // the party's leader: an action, for the story
        if (g_config.dedicated && g_served.on && e.peer == g_served.story && e.data.size() == 1 + 1 + 4 + 2 + 12 && g_operates.size() < 32) {
            Operate o;
            o.num = (int8_t)e.data[1];
            std::memcpy(&o.type, e.data.data() + 2, 4);
            int16_t code;
            std::memcpy(&code, e.data.data() + 6, 2);
            o.code = code;
            std::memcpy(o.pos, e.data.data() + 8, 12);
            g_operates.push_back(o);
        }
        return;
    case kAssign: // the hub: the place to run
        if (g_config.dedicated && !g_config.host && e.peer == net::kHost && e.data.size() == 11) {
            FieldPlace p;
            p.on = e.data[1] != 0;
            p.area = p.on ? (int8_t)e.data[2] : 0;
            std::memcpy(&p.zone, e.data.data() + 3, 4);
            p.zone = p.on ? p.zone : 0;
            p.floor = p.on ? (int8_t)e.data[7] : -1;
            p.block = p.on ? (int8_t)e.data[8] : -1;
            p.story = p.on ? (int8_t)e.data[10] : -1;
            if (!(p == g_assigned)) {
                ps2_log(p.on ? "[instance] assigned area %d zone %d floor %d room %d" : "[instance] assigned nothing: to town", p.area, p.zone, p.floor,
                    p.block);
            }
            g_assigned = p;
            g_assigned_server = (int8_t)e.data[9];
            g_assigned_cv.notify_all();
        }
        return;
    case kInventory:
        if (g_config.dedicated && e.data.size() >= 2 && e.data.size() == 2 + (size_t)e.data[1] * 4) {
            std::map<uint32_t, int>& inv = g_inventories[e.peer];
            inv.clear();
            for (size_t i = 0; i < e.data[1]; i++) {
                const uint8_t* q = &e.data[2 + i * 4];
                inv[(uint32_t)q[0] << 16 | (uint32_t)(q[1] | q[2] << 8)] = q[3];
            }
        }
        return;
    case kGiveItem:
    case kTakeItem:
        if (!g_config.dedicated && is_server_locked(e.peer) && e.data.size() == 5 && g_item_orders.size() < 64) {
            int count = e.data[4];
            g_item_orders.push_back({ e.peer, e.data[1], e.data[2] | e.data[3] << 8, e.data[0] == kGiveItem ? count : -count });
        }
        return;
    case kShop:
        if (!g_config.dedicated && is_server_locked(e.peer) && e.data.size() >= 5 && e.data.size() == 5 + (size_t)e.data[4] * 3 && e.data[4] <= 24
            && g_shop_orders.size() < 4) {
            ShopOrder o;
            o.server = e.peer;
            o.npc = (uint16_t)(e.data[1] | e.data[2] << 8);
            o.kind = e.data[3] % 3;
            for (size_t i = 0; i < e.data[4]; i++) {
                const uint8_t* q = &e.data[5 + i * 3];
                o.items.push_back(q[0] << 16 | (q[1] | q[2] << 8));
            }
            g_shop_orders.push_back(o);
        }
        return;
    case kAccount:
        if (g_config.dedicated && g_keep_chars && e.data.size() == 17) {
            CharPeer& c = g_char_peers[e.peer];
            std::memcpy(c.key.data(), &e.data[1], 16);
            c.keyed = true;
            std::vector<uint8_t> file;
            int got = char_load(c.key, &file);
            c.kept = got > 0;
            if (got > 0) {
                ps2_log("[characters] %s: sending the character this server keeps", r.name.c_str());
                send_parts(e.peer, kCharacter, kCharKept, file);
            }
            else if (got == 0) {
                ps2_log("[characters] %s: no character here yet (theirs is taken when they enter The World)", r.name.c_str());
                char_reply(e.peer, kCharNew);
            }
            else {
                char_reply(e.peer, kCharRefused, "the server can't read the character it keeps for you");
            }
        }
        return;
    case kCharacterUp:
        if (g_config.dedicated && g_keep_chars && e.data.size() >= 4) {
            auto it = g_char_peers.find(e.peer);
            if (it == g_char_peers.end() || !it->second.keyed) {
                return;
            }
            CharPeer& c = it->second;
            int what = e.data[1], part = e.data[2], parts = e.data[3];
            if (part == 0) {
                c.up.clear();
                c.up_what = what;
                c.up_next = 0;
                c.up_parts = parts;
            }
            if (what != c.up_what || part != c.up_next || parts != c.up_parts || c.up.size() + e.data.size() - 4 > kCharFileMax) {
                c.up_what = -1; // (out of order or too long: dropped; their game is told by no reply)
                return;
            }
            c.up.insert(c.up.end(), e.data.begin() + 4, e.data.end());
            if (++c.up_next == c.up_parts) {
                char_take(e.peer, c);
            }
        }
        return;
    case kCharacter:
        if (!g_config.dedicated && is_server_locked(e.peer) && e.peer == g_server_peer && e.data.size() >= 2) {
            switch (e.data[1]) {
            case kCharNew:
                g_char_state = 2;
                break;
            case kCharKept:
                if (e.data.size() >= 4) {
                    if (e.data[2] == 0) {
                        g_char_in.clear();
                    }
                    g_char_in.insert(g_char_in.end(), e.data.begin() + 4, e.data.end());
                    if (e.data[2] + 1 == e.data[3]) {
                        if (char_size_ok(g_char_in.size())) {
                            g_char_file = g_char_in;
                            g_char_state = 3;
                            ps2_log("[characters] the server sent the character it keeps for you");
                        }
                        g_char_in.clear();
                    }
                }
                break;
            case kCharSaved:
                if (!g_char_sent.empty()) {
                    g_char_file = g_char_sent;
                    g_char_sent.clear();
                    g_char_state = 3;
                }
                if (g_char_replies.size() < 8) {
                    g_char_replies.emplace_back(1, std::string());
                }
                break;
            case kCharRefused:
                g_char_sent.clear();
                if (g_char_replies.size() < 8) {
                    g_char_replies.emplace_back(2, clean_text(std::string(e.data.begin() + 2, e.data.begin() + std::min<size_t>(e.data.size(), 2 + 150))));
                }
                break;
            }
        }
        return;
    case kTalk:
        if (g_config.dedicated && e.data.size() == 3 && g_talks.size() < 64) {
            g_talks.push_back({ e.peer, (uint16_t)(e.data[1] | e.data[2] << 8) });
        }
        return;
    case kDialogAnswer:
        if (g_config.dedicated && e.data.size() == 4 && g_dialog_answers.size() < 64) {
            g_dialog_answers.emplace_back(e.peer, (uint16_t)(e.data[1] | e.data[2] << 8), e.data[3]);
        }
        return;
    case kDialog:
        // ask u16, npc u16, name (24), text length u16, text, choice count u8, (length u8, text)...
        if (!g_config.dedicated && is_server_locked(e.peer) && e.data.size() >= 1 + 2 + 2 + 24 + 2 + 1 && g_dialogs.size() < 16) {
            const auto& d = e.data;
            Dialog g;
            g.server = e.peer;
            g.ask = (uint16_t)(d[1] | d[2] << 8);
            g.npc = (uint16_t)(d[3] | d[4] << 8);
            g.name = std::string(reinterpret_cast<const char*>(&d[5]), strnlen(reinterpret_cast<const char*>(&d[5]), 24));
            size_t at = 5 + 24;
            size_t len = d[at] | d[at + 1] << 8;
            at += 2;
            if (len > 600 || at + len + 1 > d.size()) {
                return;
            }
            g.text = clean_text(std::string(reinterpret_cast<const char*>(&d[at]), len));
            at += len;
            size_t n = std::min<size_t>(d[at++], 3);
            for (size_t i = 0; i < n && at < d.size(); i++) {
                size_t l = d[at++];
                if (at + l > d.size()) {
                    return;
                }
                g.choices.push_back(clean_text(std::string(reinterpret_cast<const char*>(&d[at]), l)).substr(0, 15));
                at += l;
            }
            g.name = clean_text(g.name);
            g_dialogs.push_back(g);
        }
        return;
    case kNpc:
        if (!g_config.dedicated && is_server_locked(e.peer) && e.data.size() == sizeof(NpcMsg)) {
            NpcMsg m;
            std::memcpy(&m, e.data.data(), sizeof m);
            m.name[sizeof m.name - 1] = 0;
            if (m.flags & 2) {
                for (auto it = g_npcs_in.begin(); it != g_npcs_in.end();) {
                    it = it->second.from == e.peer ? g_npcs_in.erase(it) : std::next(it);
                }
            }
            int key = e.peer << 16 | m.id;
            if (m.flags & 1) {
                g_npcs_in.erase(key);
            }
            else if (!(m.flags & 2) && (g_npcs_in.count(key) || g_npcs_in.size() < 256)) {
                g_npcs_in[key] = { m, e.peer, std::chrono::steady_clock::now() };
            }
        }
        return;
    case kServer:
        if (!is_server_locked(e.peer)) {
            ps2_log("[online] %s is a dedicated server", r.name.c_str());
            g_servers[e.peer] = FieldPlace();
        }
        if (g_server_peer < 0 || e.peer < g_server_peer) {
            g_server_peer = e.peer; // the hub (the host) before its instances
        }
        if (e.data.size() >= 2 && (e.data[1] & kServerHub)) {
            g_hub_flags = e.data[1];
        }
        if (e.data.size() >= 18 && (e.data[1] & kServerKeeps) && e.peer == g_server_peer && !g_char_keeps && !g_config.dedicated) {
            // It keeps characters: our key for it, and it sends the one it keeps (or asks for ours).
            g_char_keeps = true;
            std::memcpy(g_char_server.data(), &e.data[2], 16);
            g_char_state = 1;
            std::array<uint8_t, 16> key = char_key(g_char_server);
            std::vector<uint8_t> m = { kAccount };
            m.insert(m.end(), key.begin(), key.end());
            send_to(e.peer, m);
            ps2_log("[characters] %s keeps players' characters", r.name.c_str());
        }
        break;
    case kInvite:
        if (!g_party.in && g_invite_from < 0) {
            g_invite_from = e.peer;
            g_invite_story = -1; // an older build's invitation: its story untold
            if (e.data.size() >= 10) {
                g_invite_story = e.data[1];
                std::memcpy(&g_invite_story_mask, e.data.data() + 2, 8);
            }
            if (e.data.size() >= 12) { // (the volume times 1000 plus the group: two bytes)
                g_invite_story = e.data[10] | e.data[11] << 8;
            }
            party_log(r.name + " invites you to their party."); // asked in the party menu (net_party.cpp)
        }
        else { // busy: decline
            send_to(e.peer, { kAnswer, 0 });
        }
        return;
    case kAnswer: {
        auto it = std::find(g_invited.begin(), g_invited.end(), (int)e.peer);
        if (it == g_invited.end() || e.data.size() < 2) {
            return;
        }
        g_invited.erase(it);
        if (!e.data[1]) {
            party_log(r.name + " declined.");
            g_invite_result[e.peer] = 2;
            return;
        }
        if (!g_party.in) { // the first one to join makes us a party
            g_party.in = true;
            g_party.leading = true;
            g_party.leader = g_session->self();
            g_party.members = { g_party.leader };
        }
        if (!g_party.leading || (int)g_party.members.size() >= kPartyMax) {
            send_to(e.peer, { kLeave });
            g_invite_result[e.peer] = 2;
            return;
        }
        g_invite_result[e.peer] = 1;
        g_party.members.push_back(e.peer);
        party_log(r.name + " joined the party.");
        broadcast_party();
        return;
    }
    case kParty: {
        if (e.data.size() < 3 || e.data.size() < 3u + e.data[2]) {
            return;
        }
        if (g_config.dedicated) {
            return; // a server is in no party
        }
        bool was = g_party.in;
        g_party.in = true;
        g_party.leading = false;
        g_party.leader = e.data[1];
        g_party.members.assign(e.data.begin() + 3, e.data.begin() + 3 + e.data[2]);
        size_t at = 3u + e.data[2];
        int owner = at < e.data.size() && e.data[at] != 0xFF ? e.data[at] : -1;
        g_party.owner = owner;
        if (!was) {
            party_log("You joined " + r.name + "'s party.");
        }
        return;
    }
    case kLeave:
        if (g_party.in && !g_party.leading && e.peer == g_party.leader) {
            disband("You are no longer in the party.");
        }
        else {
            drop_member(e.peer);
        }
        return;
    case kGate:
        if (g_party.in && !g_party.leading && e.peer == g_party.leader && e.data.size() == 1 + 4 * 4) {
            std::memcpy(g_gate, e.data.data() + 1, sizeof g_gate);
            g_gate_pending = true;
            party_log(r.name + " is gating out: following.");
        }
        return;
    case kFloor:
        if (g_party.in && !g_party.leading && e.peer == g_party.leader && e.data.size() == 1 + 4 * 4) {
            std::memcpy(g_floor, e.data.data() + 1, sizeof g_floor);
            g_floor_pending = true;
        }
        return;
    case kEnemies:
        if (!owning_locked() && e.peer == owner_locked() && e.data.size() >= sizeof(EnemyMsgHead)) {
            EnemyMsgHead h;
            std::memcpy(&h, e.data.data(), sizeof h);
            if (h.count <= kMaxNetEnemies && e.data.size() == sizeof h + h.count * sizeof(EnemyMsgEntry)
                && (!g_enemies_have || (int32_t)(h.seq - g_enemies_seq) > 0)) {
                g_enemies_seq = h.seq;
                g_enemies_have = true;
                g_enemies_new = true;
                g_enemies_zone = h.zone;
                g_enemies_floor = h.floor;
                g_enemies_block = h.block;
                g_enemies.resize(h.count);
                std::memcpy(g_enemies.data(), e.data.data() + sizeof h, h.count * sizeof(EnemyMsgEntry));
            }
        }
        return;
    case kMember: // kind, then what a party member's Kite did or has (net_actions.cpp); or a story's
                  // note between an instance and the players in its event area (milestone 6c)
        if (e.data.size() >= 2 && e.data.size() <= 2 + 256
            && ((g_party.in && std::find(g_party.members.begin(), g_party.members.end(), (int)e.peer) != g_party.members.end())
                || (!g_config.dedicated && is_server_locked(e.peer) && g_self_place.on && g_servers[e.peer] == g_self_place)
                || (g_config.dedicated && g_served.on && (int)e.peer == g_served.story))) {
            if (g_member_notes.size() < 256) {
                g_member_notes.push_back(MemberNote { e.peer, e.data[1], std::vector<uint8_t>(e.data.begin() + 2, e.data.end()) });
            }
        }
        else if (!g_config.dedicated && is_server_locked(e.peer)) { // a story's note not for this place
            static int logged;
            const FieldPlace& p = g_servers[e.peer];
            if (logged++ < 20) {
                ps2_log("[online] server %d's note %d not taken: it runs %d/%d/%d/%d/%d story %d, Kite is at %d/%d/%d/%d/%d story %d", e.peer, e.data[1], p.on,
                    p.area, p.zone, p.floor, p.block, p.story, g_self_place.on, g_self_place.area, g_self_place.zone, g_self_place.floor, g_self_place.block,
                    g_self_place.story);
            }
        }
        return;
    case kAffect: // a hit: the field's owner to a player (on its Kite), or a player's to the owner (on an enemy)
        if (owner_locked() >= 0 && e.data.size() == 1 + 2 + 4 * 2 && (e.peer == owner_locked() || field_player_locked(e.peer))) {
            uint16_t id;
            int16_t v[4];
            std::memcpy(&id, e.data.data() + 1, 2);
            std::memcpy(v, e.data.data() + 3, 8);
            if (g_affects.size() < 256) {
                g_affects.push_back(Affect { e.peer, id, v[0], { v[1], v[2], v[3] } });
            }
        }
        return;
    case kBbs: // id, thread, title, author (a byte count first each), body (a two-byte count)
        if (e.data.size() >= 6) {
            size_t at = 1;
            auto field = [&](size_t len_bytes) -> std::string {
                if (at + len_bytes > e.data.size()) {
                    return std::string();
                }
                size_t n = e.data[at] | (len_bytes == 2 ? e.data[at + 1] << 8 : 0);
                at += len_bytes;
                n = std::min(n, e.data.size() - at);
                std::string s(e.data.begin() + at, e.data.begin() + at + n);
                at += n;
                return s;
            };
            BbsPost p;
            p.id = field(1);
            p.thread = clean(field(1)).substr(0, kBbsThreadMax);
            p.title = clean(field(1)).substr(0, kBbsTitleMax);
            p.author = clean(field(1));
            std::string body = field(2);
            for (char c : body) {
                if (p.body.size() < kBbsBodyMax) {
                    p.body += c == '\n' || (c >= 32 && c < 127) ? c : '?';
                }
            }
            load_bbs();
            bool known = p.id.empty() || p.thread.empty();
            for (const BbsPost& q : g_bbs) {
                known = known || q.id == p.id;
            }
            if (!known) {
                g_bbs.push_back(p);
                g_bbs_dirty = true;
                ps2_log("[bbs] %s posted in %s: %s", p.author.c_str(), p.thread.c_str(), p.title.c_str());
                if (g_config.host && g_session) { // the others learn it from the host (bbs_catch_up)
                    std::vector<uint8_t> m = bbs_message(p);
                    for (const auto& [id, r] : g_remotes) {
                        if (id != e.peer) {
                            g_session->send((uint8_t)id, kPresenceChannel, m.data(), m.size(), true);
                        }
                    }
                }
            }
        }
        return;
    case kMail: // face, title, from, body (each a byte count first; the body's two)
        if (e.data.size() >= 6) {
            size_t at = 2;
            auto field = [&](size_t len_bytes) -> std::string {
                if (at + len_bytes > e.data.size()) {
                    return std::string();
                }
                size_t n = e.data[at] | (len_bytes == 2 ? e.data[at + 1] << 8 : 0);
                at += len_bytes;
                n = std::min(n, e.data.size() - at);
                std::string s(e.data.begin() + at, e.data.begin() + at + n);
                at += n;
                return s;
            };
            Mail m;
            m.face = e.data[1];
            m.title = clean(field(1)).substr(0, kMailTitleMax);
            m.from = clean(field(1));
            std::string body = field(2);
            m.body.clear();
            for (char c : body) { // the game's font: printable ASCII, and line breaks
                if (m.body.size() < kMailBodyMax) {
                    m.body += c == '\n' || (c >= 32 && c < 127) ? c : '?';
                }
            }
            load_mail();
            g_mail.push_back(m);
            save_mail();
            ps2_log("[mail] from %s: %s", m.from.c_str(), m.title.c_str());
            log_line(m.from, "sent you mail: " + m.title, false);
        }
        return;
    case kTrade:
        if (e.data.size() >= 2 && g_trade_events.size() < 32 && std::find(g_party.members.begin(), g_party.members.end(), (int)e.peer) != g_party.members.end()) {
            TradeEvent t {};
            t.kind = e.data[1];
            t.from = e.peer;
            const uint8_t* d = e.data.data() + 2;
            size_t left = e.data.size() - 2;
            auto item = [&](int16_t* out) {
                if (left < 5) {
                    return false;
                }
                out[0] = (int8_t)d[0];
                std::memcpy(&out[1], d + 1, 2);
                std::memcpy(&out[2], d + 3, 2);
                d += 5;
                left -= 5;
                return true;
            };
            bool ok = true;
            if (t.kind == 2 && left >= 1) {
                t.n = std::min((int)d[0], 16);
                d++;
                left--;
                for (int i = 0; i < t.n && ok; i++) {
                    ok = item(t.items[i]);
                }
            }
            else if (t.kind == 3) {
                ok = item(t.items[0]) && left >= 1;
                if (ok) {
                    t.n = std::min((int)d[0], 3);
                    d++;
                    left--;
                    for (int i = 1; i <= t.n && ok; i++) {
                        ok = item(t.items[i]);
                    }
                }
            }
            else if (t.kind == 4 && left >= 1) {
                t.result = d[0];
            }
            if (ok && ((t.kind >= 1 && t.kind <= 4) || t.kind == 6 || t.kind == 7)) {
                g_trade_events.push_back(t);
            }
        }
        return;
    case kField: // kind, zone, floor, block, position
        if (g_party.in && e.data.size() == 1 + 1 + 4 + 2 + 12 && g_field_uses.size() < 32) {
            FieldUse u;
            u.kind = e.data[1];
            std::memcpy(&u.zone, e.data.data() + 2, 4);
            u.floor = (int8_t)e.data[6];
            u.block = (int8_t)e.data[7];
            std::memcpy(u.pos, e.data.data() + 8, 12);
            g_field_uses.push_back(u);
        }
        return;
    case kLoot:
        if (owner_locked() >= 0 && e.data.size() >= 4) {
            loot_message(e.peer, e.data);
        }
        return;
    case kDrop:
        if (!owning_locked() && e.peer == owner_locked() && e.data.size() > 1 && g_drops.size() < 64) {
            g_drops.emplace_back(e.data.begin() + 1, e.data.end());
        }
        return;
    case kCircle:
        if (!owning_locked() && e.peer == owner_locked() && e.data.size() == 1 + 3 * 4) {
            std::array<float, 3> p;
            std::memcpy(p.data(), e.data.data() + 1, sizeof(float) * 3);
            g_circles.push_back(p);
        }
        return;
    }
    if (e.data[0] == kInfo && e.data.size() == sizeof(InfoMsg)) {
        std::memcpy(&r.info, e.data.data(), sizeof(InfoMsg));
        r.info.name[sizeof r.info.name - 1] = 0;
        if (r.info.name[0]) { // their character's name from now on
            r.name = r.info.name;
        }
        r.has_info = true;
        if (g_config.dedicated && !r.scripted && !g_servers.count(e.peer) && r.info.name[0] && g_script_events.size() < 256) {
            r.scripted = true; // (a player, with their character's name: the scripts' "join")
            online::ScriptEvent ev;
            ev.kind = 0;
            ev.peer = e.peer;
            ev.name = r.name;
            g_script_events.push_back(ev);
        }
        looks::set_body(e.peer, r.info.body);
    }
    else if (e.data[0] == kState && e.data.size() == sizeof(StateMsg)) {
        StateMsg m;
        std::memcpy(&m, e.data.data(), sizeof m);
        if (!r.samples.empty() && (int32_t)(m.time_ms - r.newest_ms) <= 0) {
            return; // late or repeated
        }
        Sample s;
        s.time_ms = m.time_ms;
        s.state.area = m.area;
        s.state.town = m.town;
        s.state.zone = m.zone;
        s.state.floor = m.floor;
        s.state.block = m.block;
        s.state.act = m.act;
        s.state.hp = m.hp;
        s.state.sp = m.sp;
        s.state.server = m.server;
        s.state.story = m.story;
        std::memcpy(s.state.pos, m.pos, sizeof m.pos);
        std::memcpy(s.state.dir, m.dir, sizeof m.dir);
        r.samples.push_back(s);
        while (r.samples.size() > 16) {
            r.samples.pop_front();
        }
        r.newest_ms = m.time_ms;
        r.newest_arrival = std::chrono::steady_clock::now();
        int place[5] = { s.state.area, s.state.area == 0 ? s.state.town : -1, s.state.zone, s.state.floor, s.state.block };
        if (r.scripted && s.state.area >= 0 && std::memcmp(place, r.place, sizeof place) != 0 && g_script_events.size() < 256) {
            std::memcpy(r.place, place, sizeof place); // (somewhere new: the scripts' "enter")
            online::ScriptEvent ev;
            ev.kind = 2;
            ev.peer = e.peer;
            ev.name = r.name;
            std::memcpy(ev.place, place, sizeof place);
            ev.server = s.state.server;
            g_script_events.push_back(ev);
        }
    }
}

float lerp_angle(float a, float b, float t)
{
    const float two_pi = 6.28318530718f;
    float d = std::fmod(b - a, two_pi);
    if (d > two_pi / 2) {
        d -= two_pi;
    }
    if (d < -two_pi / 2) {
        d += two_pi;
    }
    return a + d * t;
}

// r's state at its own time newest - kDelayMs, carried forward by the time since that arrived.
AvatarState sample_at(const Remote& r)
{
    const auto since = std::chrono::steady_clock::now() - r.newest_arrival;
    int64_t target = (int64_t)r.newest_ms - kDelayMs + std::chrono::duration_cast<std::chrono::milliseconds>(since).count();
    if (target >= (int64_t)r.newest_ms) {
        return r.samples.back().state;
    }
    for (size_t i = r.samples.size(); i-- > 1;) {
        const Sample& a = r.samples[i - 1];
        const Sample& b = r.samples[i];
        if ((int64_t)a.time_ms <= target && target <= (int64_t)b.time_ms) {
            float t = b.time_ms == a.time_ms ? 1.0f : (float)(target - a.time_ms) / (float)(b.time_ms - a.time_ms);
            if (a.state.area != b.state.area || a.state.town != b.state.town || a.state.zone != b.state.zone || a.state.floor != b.state.floor
                || a.state.block != b.state.block) {
                return t < 0.5f ? a.state : b.state;
            }
            AvatarState s = b.state;
            for (int k = 0; k < 3; k++) {
                s.pos[k] = a.state.pos[k] + (b.state.pos[k] - a.state.pos[k]) * t;
                s.dir[k] = lerp_angle(a.state.dir[k], b.state.dir[k], t);
            }
            s.act = t < 0.5f ? a.state.act : b.state.act;
            return s;
        }
    }
    return r.samples.front().state;
}

void invite_locked(int peer);

// IMOQ_AUTO_PARTY (testing, scripted runs): "lead" invites every other player in the session
// once it has their look; "join" accepts the first invitation. With g_mutex held.
void auto_party()
{
    static const char* mode = std::getenv("IMOQ_AUTO_PARTY");
    if (!mode || !*mode || !g_session || g_config.dedicated) {
        return;
    }
    if (std::strcmp(mode, "join") == 0) {
        if (!g_party.in && g_invite_from >= 0) {
            int from = g_invite_from;
            g_invite_from = -1;
            send_to(from, { kAnswer, 1 });
            ps2_log("[party] IMOQ_AUTO_PARTY: accepting %s's invitation", name_of(from).c_str());
        }
        return;
    }
    if (std::strcmp(mode, "lead") != 0 || (g_party.in && !g_party.leading) || (int)g_party.members.size() >= kPartyMax) {
        return;
    }
    for (auto& [id, r] : g_remotes) {
        bool asked = std::find(g_invited.begin(), g_invited.end(), (int)id) != g_invited.end() || g_invite_result.count(id);
        bool member = std::find(g_party.members.begin(), g_party.members.end(), (int)id) != g_party.members.end();
        if (!is_server_locked(id) && r.has_info && !asked && !member) {
            ps2_log("[party] IMOQ_AUTO_PARTY: inviting %s", r.name.c_str());
            invite_locked(id);
        }
    }
}

// ---- A hub and its instances (docs/server.md, milestone 5) ----

std::string instance_name(int n)
{
    return g_config.name + " instance " + std::to_string(n);
}

// A party's story, as the hub has it, to an instance (or the leader's own to the hub: peer kHost).
void send_story_bytes(int peer, int story, const std::vector<uint8_t>& whole)
{
    size_t n = (whole.size() + kStoryPart - 1) / kStoryPart;
    for (size_t i = 0; i < n && n < 256; i++) {
        size_t at = i * kStoryPart, len = std::min(kStoryPart, whole.size() - at);
        std::vector<uint8_t> m(4 + len);
        m[0] = kStoryState;
        m[1] = (uint8_t)(int8_t)story;
        m[2] = (uint8_t)i;
        m[3] = (uint8_t)n;
        std::memcpy(m.data() + 4, whole.data() + at, len);
        g_session->send((uint8_t)peer, kPresenceChannel, m.data(), m.size(), true);
    }
}

void send_story(int peer, int story)
{
    auto it = g_stories.find(story);
    if (peer >= 0 && g_session && it != g_stories.end() && !it->second.whole.empty()) {
        send_story_bytes(peer, story, it->second.whole);
    }
}

void send_assign(Instance& in)
{
    if (in.peer < 0 || !g_session) {
        return;
    }
    std::vector<uint8_t> m(1 + 1 + 1 + 4 + 1 + 1 + 1 + 1);
    m[0] = kAssign;
    m[1] = in.place.on ? 1 : 0;
    m[2] = (uint8_t)(int8_t)in.place.area;
    std::memcpy(m.data() + 3, &in.place.zone, 4);
    m[7] = (uint8_t)(int8_t)in.place.floor;
    m[8] = (uint8_t)(int8_t)in.place.block;
    m[9] = (uint8_t)(int8_t)in.server;
    m[10] = (uint8_t)(int8_t)in.place.story;
    g_session->send((uint8_t)in.peer, kPresenceChannel, m.data(), m.size(), true);
    in.sent_ms = now_ms();
}

void assign(Instance& in, const FieldPlace& p, int server)
{
    if (p.on) {
        ps2_log("[hub] instance %d (player %d): area %d zone %d floor %d room %d (story %d)", in.n, in.peer, p.area, p.zone, p.floor, p.block, p.story);
    }
    else {
        ps2_log("[hub] instance %d (player %d): nothing to run", in.n, in.peer);
    }
    in.place = p;
    in.server = server;
    in.empty_ms = 0;
    in.idle_ms = p.on ? 0 : now_ms();
    if (p.on && p.story >= 0) {
        send_story(in.peer, p.story); // first, so the instance has it before it goes in
    }
    send_assign(in);
}

bool spawn_instance()
{
    int n = 1;
    for (bool taken = true; taken; n += taken ? 1 : 0) {
        taken = false;
        for (const Instance& in : g_instances) {
            taken = taken || in.n == n;
        }
    }
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path dir = fs::absolute(fs::path("instances") / std::to_string(n), ec);
    fs::create_directories(dir / "memcard", ec);
    fs::copy(g_instance_card, dir / "memcard", fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    if (ec) {
        ps2_log("[hub] couldn't copy the memory card %s for instance %d: %s", g_instance_card.c_str(), n, ec.message().c_str());
    }
    std::vector<std::string> args;
    for (std::string a : g_instance_args) {
        size_t at = a.find("{n}");
        if (at != std::string::npos) {
            a.replace(at, 3, std::to_string(n));
        }
        args.push_back(a);
    }
    args.push_back("--name");
    args.push_back(instance_name(n));
    Instance in;
    in.n = n;
    in.started_ms = now_ms();
    in.idle_ms = in.started_ms;
    in.handle = spawn::start(spawn::self_exe(), args, dir.string(), { "IMOQ_MEMCARD=" + (dir / "memcard").string(), "IMOQ_NO_LOG_FILE=1", "IMOQ_INSTANCE_KEY=" + g_instance_key },
        (dir / "imoq.log").string());
    if (!in.handle) {
        ps2_log("[hub] couldn't start instance %d", n);
        return false;
    }
    ps2_log("[hub] started instance %d (its log: %s)", n, (dir / "imoq.log").string().c_str());
    g_instances.push_back(in);
    return true;
}

void stop_instance(size_t i)
{
    ps2_log("[hub] stopping instance %d", g_instances[i].n);
    spawn::stop(g_instances[i].handle);
    g_instances.erase(g_instances.begin() + i);
}

// Every half second: each place a player is in gets an instance (the one running a room of the
// same dungeon or field first, so a party moving on takes theirs along); one waits ready while
// there's room for it; a place empty for 15 seconds is let go; a spare idle for two minutes stops.
void hub_tick()
{
    uint32_t t = now_ms();
    if (!g_session || !g_config.dedicated || !g_config.host || g_config.instances <= 0 || (t - g_hub_ms < 500 && !g_hub_due)) {
        return;
    }
    g_hub_ms = t;
    g_hub_due = false;
    for (size_t i = 0; i < g_instances.size();) { // ended (or never came)
        Instance& in = g_instances[i];
        bool late = in.peer < 0 && t - in.started_ms > 120000;
        if (!spawn::running(in.handle) || late) {
            ps2_log("[hub] instance %d %s", in.n, late ? "never joined" : "ended");
            if (late) {
                spawn::stop(in.handle);
            }
            if (late || t - in.started_ms < 30000) {
                // One that fails at start would be started again every half second for ever
                // (each a copied memory card and a new process): wait longer after each.
                g_spawn_failures++;
                uint32_t wait = std::min<uint32_t>(1000u << std::min(g_spawn_failures - 1, 6), 60000);
                g_spawn_after_ms = t + wait;
                ps2_log("[hub] instance %d didn't last (%d in a row): the next starts in %u s%s", in.n, g_spawn_failures, wait / 1000,
                    g_spawn_failures == 3 ? " (its log says why: instances/<n>/imoq.log)" : "");
            }
            g_instances.erase(g_instances.begin() + i);
            continue;
        }
        i++;
    }
    // The places players are in: each one's newest word, where they are (presence) or where
    // their game is loading (kHeading).
    std::vector<std::pair<FieldPlace, int>> places;
    for (auto it = g_headings.begin(); it != g_headings.end();) {
        it = g_remotes.count(it->first) ? std::next(it) : g_headings.erase(it);
    }
    for (auto& [id, r] : g_remotes) {
        if (is_server_locked(id)) {
            continue;
        }
        FieldPlace p;
        int server = 0;
        auto h = g_headings.find(id);
        if (h != g_headings.end() && (r.samples.empty() || h->second.at > r.newest_arrival)) {
            p = h->second.place;
            server = h->second.server;
        }
        else if (!r.samples.empty()) {
            const AvatarState& s = r.samples.back().state;
            p.on = s.area == 1 || s.area == 2;
            p.area = s.area;
            p.zone = s.zone;
            p.floor = s.area == 2 ? s.floor : -1;
            p.block = s.area == 2 ? s.block : -1;
            p.story = p.on ? s.story : -1;
            server = s.server;
        }
        bool have = !p.on;
        for (auto& q : places) {
            have = have || q.first == p;
        }
        if (!have) {
            places.push_back({ p, server });
        }
    }
    auto occupied = [&](const FieldPlace& p) {
        for (auto& q : places) {
            if (q.first == p) {
                return true;
            }
        }
        return false;
    };
    for (Instance& in : g_instances) {
        if (in.place.on) {
            if (occupied(in.place)) {
                in.empty_ms = 0;
            }
            else if (!in.empty_ms) {
                in.empty_ms = t;
            }
            else if (t - in.empty_ms > 15000) {
                assign(in, FieldPlace(), 0);
            }
        }
        if (in.peer >= 0 && t - in.sent_ms > 5000) {
            send_assign(in); // again now and then (an instance that restarted its session)
        }
    }
    for (auto& [p, server] : places) {
        bool served = false;
        for (Instance& in : g_instances) {
            served = served || (in.place.on && in.place == p);
        }
        if (served) {
            continue;
        }
        // Which: 0 the one running this party's story elsewhere, now empty (it has played their
        // story so far); 1 a free one in this dungeon or field, 2 one whose place emptied there,
        // 3 any free one, 4 any whose place emptied.
        Instance* best = nullptr;
        int best_rank = 5;
        for (Instance& in : g_instances) {
            if (in.peer < 0) {
                continue;
            }
            auto it = g_servers.find(in.peer);
            bool near = (in.place.on && in.place.zone == p.zone) || (!in.place.on && it != g_servers.end() && it->second.on && it->second.zone == p.zone);
            int rank = !in.place.on ? (near ? 1 : 3) : in.empty_ms ? (near ? 2 : 4) : 5;
            if (p.story >= 0 && in.place.on && in.empty_ms && in.place.story == p.story) {
                rank = 0;
            }
            if (rank < best_rank) {
                best = &in;
                best_rank = rank;
            }
        }
        if (best) {
            assign(*best, p, server);
        }
        else if (g_instance_args.empty() || (int)g_instances.size() >= g_config.instances || static_cast<int32_t>(t - g_spawn_after_ms) < 0) {
            // None free and none can start now (N6): the players loading there are told, rather than
            // each waiting out its 15 s (PC_NetServerWaitOver). Again every 5 s while it lasts.
            auto sent = std::find_if(g_no_instance_sent.begin(), g_no_instance_sent.end(), [&](const auto& q) { return q.first == p; });
            if (sent == g_no_instance_sent.end() || t - sent->second >= 5000) {
                uint8_t m[8] = { kNoInstance, (uint8_t)(int8_t)p.area, 0, 0, 0, 0, (uint8_t)(int8_t)p.floor, (uint8_t)(int8_t)p.block };
                std::memcpy(m + 2, &p.zone, 4);
                if (g_session) {
                    g_session->send(net::kBroadcast, kPresenceChannel, m, sizeof m, true);
                }
                if (sent == g_no_instance_sent.end()) {
                    g_no_instance_sent.push_back({ p, t });
                    ps2_log("[hub] no instance free for area %d zone %d floor %d room %d: its players are told", p.area, p.zone, p.floor, p.block);
                }
                else {
                    sent->second = t;
                }
            }
        }
    }
    g_no_instance_sent.erase(std::remove_if(g_no_instance_sent.begin(), g_no_instance_sent.end(), [&](const auto& q) { return t - q.second > 15000; }), g_no_instance_sent.end());
    // The least (instances_min) run from the start; when every one is busy another starts, up to
    // the most (instances), so one is always ready (an instance takes a while to start).
    int spare = 0;
    for (const Instance& in : g_instances) {
        spare += !in.place.on ? 1 : 0;
    }
    int total = (int)g_instances.size();
    if (!g_instance_args.empty() && total < g_config.instances && (total < g_config.instances_min || spare == 0)
        && static_cast<int32_t>(t - g_spawn_after_ms) >= 0) {
        spawn_instance();
    }
    // A spare unused for two minutes stops, down to the least, keeping one ready.
    for (size_t i = 0; i < g_instances.size(); i++) {
        Instance& in = g_instances[i];
        if (!in.place.on && in.peer >= 0 && in.idle_ms && t - in.idle_ms > 120000 && total > g_config.instances_min && spare > 1) {
            stop_instance(i);
            break; // (one a tick)
        }
    }
}

// Until the game reads events itself (town presence, milestone 2), log them.
void pump()
{
    uint32_t last_periodic = 0;
    while (!g_quit) {
        // Messages are handled as they come; the rest (looks transfers, the auto party, the test
        // party) on the old 50 ms rhythm, so looks don't send faster than before.
        bool periodic = now_ms() - last_periodic >= 50;
        if (periodic) {
            last_periodic = now_ms();
        }
        {
            ps2::HostAllocScope host;
            std::lock_guard<std::mutex> lock(g_mutex);
            // IMOQ_TEST_PARTY (testing, docs/testing.md): the host invites the first player once
            // both are in The World, and an invitation is accepted, so a test has a party.
            // IMOQ_TEST_PARTY=invite: invitations aren't accepted here; the game asks (the party
            // menu's question), for a test of answering it.
            static const char* test_party_env = std::getenv("IMOQ_TEST_PARTY");
            static const bool test_party = test_party_env != nullptr;
            static const bool test_accept = test_party && std::strcmp(test_party_env, "invite") != 0;
            if (test_party && g_session) {
                static bool invited = false;
                if (g_invite_from >= 0 && test_accept) {
                    send_to(g_invite_from, { kAnswer, 1 });
                    g_lead_story = g_invite_story;
                    g_lead_story_mask = g_invite_story_mask;
                    g_invite_from = -1;
                }
                else if (!invited && g_config.host && !g_party.in && g_have_info && !g_remotes.empty() && g_remotes.begin()->second.has_info) {
                    invite_locked(g_remotes.begin()->first);
                    invited = true;
                }
            }
            static int refused_logged;
            if (g_refused_claims != refused_logged) {
                refused_logged = g_refused_claims;
                ps2_log("[online] a player claimed to be a server: refused (%d so far)", refused_logged);
            }
            net::Event e;
            while (g_session && g_session->poll(&e)) {
                switch (e.type) {
                case net::Event::Joined:
                    ps2_log("[online] %s %s (player %d%s)", e.text.c_str(), e.in_view ? "came into view" : "joined", e.peer,
                        e.player ? (", id " + std::to_string(e.player)).c_str() : "");
                    g_remotes[e.peer].name = e.text;
                    g_remotes[e.peer].player = e.player;
                    if (!g_config.host && e.peer == 0) {
                        g_host_joined_ms = std::max<uint32_t>(1, now_ms());
                    }
                    for (Instance& in : g_instances) { // one of a hub's instances
                        if (in.peer < 0 && e.instance && e.text == instance_name(in.n)) { // (joined with the key: the name is the hub's)
                            in.peer = e.peer;
                            in.idle_ms = now_ms();
                            g_spawn_failures = 0; // (instances start: no more backing off)
                            ps2_log("[hub] instance %d joined as player %d", in.n, e.peer);
                            send_assign(in);
                        }
                    }
                    bbs_catch_up(e.peer); // and catch up with the board
                    looks::on_joined(g_session, e.peer); // and learn which looks we share
                    if (g_config.dedicated) { // a server, not a player: the newcomer leaves us out
                        const char* any = std::getenv("IMOQ_SERVER_ANY_AREA");
                        const char* off = std::getenv("IMOQ_SERVER_EVENT_AREAS");
                        bool events = g_config.host && g_config.instances > 0 ? !(off && *off == '0') : any && *any && *any != '0';
                        uint8_t m[18] = { kServer, (uint8_t)((g_config.host && g_config.instances > 0 ? kServerHub : 0)
                                                       | (events ? kServerAnyArea : 0) | (g_keep_chars && g_config.host ? kServerKeeps : 0)) };
                        std::memcpy(m + 2, g_server_id.data(), 16);
                        g_session->send(e.peer, kPresenceChannel, m, g_keep_chars && g_config.host ? 18 : 2, true);
                        for (const auto& [id, n] : g_npcs_out) { // and its scripts' NPCs (after kServer: only a server's are taken)
                            g_session->send(e.peer, kPresenceChannel, &n, sizeof n, true);
                        }
                    }
                    if (g_have_info) { // newcomers learn our look
                        g_session->send(e.peer, kPresenceChannel, &g_info, sizeof g_info, true);
                    }
                    break;
                case net::Event::Left:
                    ps2_log("[online] player %d left%s%s", e.peer, e.text.empty() ? "" : ": ", e.text.c_str());
                    if (e.in_view && g_remotes.count(e.peer) && g_remotes[e.peer].player && !g_remotes[e.peer].name.empty()) {
                        // (still in the session: a tell can still reach them by lasting id)
                        std::string key = g_remotes[e.peer].name;
                        for (char& c : key) {
                            c = (char)std::tolower((unsigned char)c);
                        }
                        g_known_players[key] = { g_remotes[e.peer].player, g_remotes[e.peer].name };
                    }
                    drop_member(e.peer);
                    looks::on_left(e.peer);
                    if (g_invite_from == e.peer) {
                        g_invite_from = -1;
                    }
                    if (g_config.dedicated && g_remotes.count(e.peer) && g_remotes[e.peer].scripted && g_script_events.size() < 256) {
                        online::ScriptEvent ev;
                        ev.kind = 1;
                        ev.peer = e.peer;
                        ev.name = g_remotes[e.peer].name;
                        g_script_events.push_back(ev);
                    }
                    g_remotes.erase(e.peer);
                    g_servers.erase(e.peer);
                    for (auto it = g_npcs_in.begin(); it != g_npcs_in.end();) {
                        it = it->second.from == e.peer ? g_npcs_in.erase(it) : std::next(it);
                    }
                    for (Instance& in : g_instances) {
                        if (in.peer == e.peer) { // (its process ends or is gone: hub_tick)
                            in.peer = -1;
                            in.place = FieldPlace();
                            in.started_ms = now_ms();
                        }
                    }
                    g_char_peers.erase(e.peer);
                    if (g_server_peer == e.peer) {
                        if (g_char_keeps) { // (the server that keeps our character: gone)
                            g_char_keeps = false;
                            g_char_state = 0;
                        }
                        g_server_peer = g_servers.empty() ? -1 : g_servers.begin()->first;
                    }
                    break;
                case net::Event::Failed:
                    ps2_log("[online] session ended: %s", e.text.c_str());
                    g_failed = e.text;
                    break;
                case net::Event::Message:
                    if (e.channel == looks::kChannel) {
                        looks::on_message(g_session, e);
                    }
                    else {
                        on_message(e);
                    }
                    break;
                }
            }
            if (g_session && periodic) {
                looks::tick(g_session);
            }
            if (g_hub_due) {
                hub_tick();
            }
        }
        if (periodic) {
            ps2::HostAllocScope host;
            std::lock_guard<std::mutex> lock(g_mutex);
            auto_party();
            hub_tick();
            if (g_bbs_dirty) { // (once per batch, not per post)
                g_bbs_dirty = false;
                save_bbs();
            }
            if (g_leave_ms) { // a server leaving: once its players have left its place (they replay its last events), or a minute
                int here = 0;
                for (auto& [id, r] : g_remotes) {
                    if (!is_server_locked(id) && !r.samples.empty() && g_served.on) {
                        const AvatarState& s = r.samples.back().state;
                        FieldPlace p;
                        p.on = s.area == 1 || s.area == 2;
                        p.area = s.area;
                        p.zone = s.zone;
                        p.floor = s.area == 2 ? s.floor : -1;
                        p.block = s.area == 2 ? s.block : -1;
                        p.story = p.on ? s.story : -1;
                        here += p == g_served ? 1 : 0;
                    }
                }
                if (!here || now_ms() - g_leave_ms > 60000) {
                    ps2_log("[server] %s: this server ends", here ? "a minute gone" : "its players have gone on");
                    std::fflush(stderr);
                    delete g_session; // (its goodbye)
                    g_session = nullptr;
                    std::_Exit(0);
                }
            }
        }
        // Until a message comes, or the periodic work is due (a fixed 50 ms sleep made every
        // message wait up to 50 ms here: a hit, a snapshot, a party answer).
        uint32_t since = now_ms() - last_periodic;
        int wait = since >= 50 ? 1 : static_cast<int>(50 - since);
        if (g_session) {
            g_session->wait(wait);
        }
        else {
            std::this_thread::sleep_for(std::chrono::milliseconds(wait));
        }
    }
}

} // namespace

// Host: players' state at full rate only to those in the same place (area, town, field or dungeon,
// floor), and about once a second to the rest (N1: the host relayed every player's 20 a second to
// everyone). A player's place is the one its last state message named; one not known yet gets all.
std::function<bool(uint8_t, uint8_t, uint8_t, const std::vector<uint8_t>&)> state_relay_filter()
{
    struct Place {
        bool known = false;
        int8_t area = -1, town = -1, floor = -1;
        int32_t zone = 0;
    };
    struct Table {
        Place place[256];
        uint32_t sent_ms[net::kMaxPeers + 1][net::kMaxPeers + 1] = {};
    };
    auto t = std::make_shared<Table>(); // (only touched under the session's lock)
    return [t](uint8_t from, uint8_t to, uint8_t channel, const std::vector<uint8_t>& data) {
        if (channel != kPresenceChannel || data.size() != sizeof(StateMsg) || data[0] != kState) {
            return true;
        }
        StateMsg m;
        std::memcpy(&m, data.data(), sizeof m);
        Place& p = t->place[from];
        p.known = true, p.area = m.area, p.town = m.town, p.zone = m.zone, p.floor = m.floor;
        const Place& q = t->place[to];
        if (!q.known || (q.area == p.area && q.town == p.town && q.zone == p.zone && q.floor == p.floor)) {
            return true;
        }
        if (from > net::kMaxPeers || to > net::kMaxPeers) {
            return true;
        }
        uint32_t now = now_ms(), &last = t->sent_ms[from][to];
        if (now - last < 1000) {
            return false;
        }
        last = now;
        return true;
    };
}

bool instance_idle()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_session && g_config.dedicated && !g_config.host && !g_assigned.on && !g_served.on;
}

void idle_wait(std::chrono::steady_clock::time_point until)
{
    std::unique_lock<std::mutex> lock(g_mutex);
    g_assigned_cv.wait_until(lock, until, [] { return g_assigned.on; });
}

bool start(const net::Config& config_in)
{
    stop();
    ps2::HostAllocScope host;
    net::Config config = config_in;
    const char* key = std::getenv("IMOQ_INSTANCE_KEY"); // (a hub's instance: its hub's key, in its environment)
    if (!config.host && config.instance_key.empty() && key && *key) {
        config.instance_key = key;
    }
    if (config.host) {
        std::lock_guard<std::mutex> lock(g_mutex);
        config.instance_key = g_instance_key; // (a hub's; empty otherwise)
    }
    if (config.host) {
        // Only a hub's own instances (joined with its key) are servers among the guests: anyone
        // else's claim (kServer) is dropped here, so no game takes them for one (and everything
        // only a server may send follows from that: is_server_locked).
        config.guest_filter = [](uint8_t, bool instance, uint8_t channel, const std::vector<uint8_t>& data) {
            if (!instance && channel == kPresenceChannel && !data.empty() && data[0] == kServer) {
                g_refused_claims++;
                return false;
            }
            return true;
        };
    }
    if (config.host && !std::getenv("IMOQ_NET_RELAY_ALL")) { // (a fresh one each session: places start unknown)
        config.relay_filter = state_relay_filter();
    }
    net::Session* s = new net::Session;
    std::string err;
    if (!s->start(config, &err)) {
        ps2_log("[online] %s", err.c_str());
        std::lock_guard<std::mutex> lock(g_mutex);
        g_config = config;
        g_failed = err;
        delete s;
        return false;
    }
    if (config.dedicated) {
        ps2_log("[online] dedicated server on UDP port %u: %s", config.port, config.name.c_str());
    }
    else if (config.host) {
        ps2_log("[online] hosting on UDP port %u as %s", config.port, config.name.c_str());
    }
    else if (!config.lobby_session) {
        ps2_log("[online] joining %s:%u as %s", config.address.c_str(), config.port, config.name.c_str());
    }
    if (config.host && !config.lobby.empty()) {
        ps2_log("[online] listing the session on the lobby %s", config.lobby.c_str());
    }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_session = s;
        g_config = config;
        g_failed.clear();
        if (config.dedicated) { // listed under its own name: it has no player
            s->set_listing_name(config.name);
        }
        else if (config.host && !g_self_name.empty()) { // hosted from the Online window: a save is loaded
            s->set_listing_name(g_self_name);
        }
    }
    g_quit = false;
    g_pump = std::thread(pump);
    return true;
}

void stop()
{
    g_quit = true;
    if (g_pump.joinable()) {
        g_pump.join();
    }
    if (g_lobby_thread.joinable()) { // a lobby refresh ends within about two seconds
        g_lobby_thread.join();
    }
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    delete g_session; // its destructor says goodbye to the others
    g_session = nullptr;
    if (g_bbs_dirty) {
        g_bbs_dirty = false;
        save_bbs();
    }
    looks::reset();
    g_remotes.clear();
    g_known_players.clear();
    g_server_peer = -1;
    g_servers.clear();
    g_char_peers.clear();
    g_char_keeps = false;
    g_char_state = 0;
    g_char_in.clear();
    g_char_sent.clear();
    g_host_joined_ms = 0;
    for (Instance& in : g_instances) {
        spawn::stop(in.handle);
    }
    g_instances.clear();
    g_assigned = FieldPlace();
    g_headings.clear();
    g_hub_flags = -1;
    g_stories.clear();
    g_operates.clear();
    g_bubbles.clear();
    g_party = Party();
    g_invited.clear();
    g_invite_from = -1;
    g_gate_pending = false;
    g_floor_pending = false;
    g_enemies.clear();
    g_enemies_have = g_enemies_new = false;
    g_circles.clear();
    g_affects.clear();
    g_member_notes.clear();
    g_drops.clear();
    g_rolls.clear();
    g_field_uses.clear();
    g_hp_deltas.clear();
    g_hp_have = false;
    g_cond_ups.clear();
    g_cond_server.clear();
    g_trade_events.clear();
    g_loot_events.clear();
    g_offers.clear();
}

Status status()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    Status st;
    st.active = g_session != nullptr || !g_failed.empty();
    st.host = g_config.host;
    st.dedicated = g_config.dedicated;
    st.server_peer = g_server_peer;
    for (auto& [peer, place] : g_servers) {
        st.server_peers.push_back(peer);
    }
    st.address = g_config.lobby_session ? g_config.address + "'s session" : g_config.address;
    st.port = g_config.lobby_session ? 0 : g_config.port;
    st.name = g_config.name;
    st.failed = g_failed;
    if (g_session) {
        st.connected = g_session->connected();
        st.peers = g_session->peers();
        st.lobby = g_session->lobby_status();
    }
    return st;
}

void set_instance_launch(const std::vector<std::string>& args, const std::string& memcard)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_instance_args = args;
    g_instance_card = memcard;
    if (g_instance_key.empty()) { // (random each run: only the instances this hub starts have it)
        std::random_device rd;
        char hex[33];
        for (int i = 0; i < 4; i++) {
            std::snprintf(hex + i * 8, 9, "%08x", static_cast<unsigned>(rd()));
        }
        g_instance_key = hex;
    }
}

void npc_put(const ScriptNpc& n)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    NpcMsg m {};
    m.type = kNpc;
    m.id = n.id;
    m.body = (uint8_t)n.body;
    m.town = (int8_t)n.town;
    m.act = (uint8_t)n.act;
    m.look = (uint8_t)n.look;
    std::snprintf(m.name, sizeof m.name, "%s", n.name.c_str());
    for (int k = 0; k < 3; k++) {
        m.pos[k] = n.pos[k];
        m.target[k] = n.target[k];
    }
    m.speed = n.speed;
    m.dir = n.dir;
    g_npcs_out[n.id] = m;
    if (g_session) {
        g_session->send(net::kBroadcast, kPresenceChannel, &m, sizeof m, true);
    }
}

int npc_look(int server, int id)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    for (const auto& [key, in] : g_npcs_in) {
        if (in.from == server && in.m.id == id) {
            return in.m.look;
        }
    }
    return 0;
}

void npc_remove(uint16_t id)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_npcs_out.find(id);
    if (it == g_npcs_out.end()) {
        return;
    }
    NpcMsg m = it->second;
    m.flags = 1;
    g_npcs_out.erase(it);
    if (g_session) {
        g_session->send(net::kBroadcast, kPresenceChannel, &m, sizeof m, true);
    }
}

void dialog_send(int peer, uint16_t ask, uint16_t npc, const std::string& name, const std::string& text, const std::vector<std::string>& choices)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session) {
        return;
    }
    std::vector<uint8_t> m = { kDialog, (uint8_t)ask, (uint8_t)(ask >> 8), (uint8_t)npc, (uint8_t)(npc >> 8) };
    char nm[24] = {};
    std::snprintf(nm, sizeof nm, "%s", name.c_str());
    m.insert(m.end(), nm, nm + 24);
    std::string t = text.substr(0, 600);
    m.push_back((uint8_t)t.size());
    m.push_back((uint8_t)(t.size() >> 8));
    m.insert(m.end(), t.begin(), t.end());
    m.push_back((uint8_t)std::min<size_t>(choices.size(), 3));
    for (size_t i = 0; i < choices.size() && i < 3; i++) {
        std::string c = choices[i].substr(0, 15);
        m.push_back((uint8_t)c.size());
        m.insert(m.end(), c.begin(), c.end());
    }
    g_session->send((uint8_t)peer, kPresenceChannel, m.data(), m.size(), true);
}

bool take_script_event(ScriptEvent* out)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_script_events.empty()) {
        return false;
    }
    *out = g_script_events.front();
    g_script_events.pop_front();
    return true;
}

bool take_talk(int* peer, uint16_t* npc)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_talks.empty()) {
        return false;
    }
    *peer = g_talks.front().peer;
    *npc = g_talks.front().npc;
    g_talks.pop_front();
    return true;
}

bool take_dialog_answer(int* peer, uint16_t* ask, int* choice)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_dialog_answers.empty()) {
        return false;
    }
    std::tie(*peer, *ask, *choice) = g_dialog_answers.front();
    g_dialog_answers.pop_front();
    return true;
}

bool player_place(int peer, std::string* name, int* area, int* town, float* pos)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_remotes.find((uint8_t)peer);
    if (it == g_remotes.end() || it->second.samples.empty()) {
        return false;
    }
    const AvatarState& st = it->second.samples.back().state;
    *name = it->second.name;
    *area = st.area;
    *town = st.town;
    for (int k = 0; k < 3; k++) {
        pos[k] = st.pos[k];
    }
    return true;
}

bool dialog_front(Dialog* out)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_dialogs.empty()) {
        return false;
    }
    *out = g_dialogs.front();
    return true;
}

void dialog_answer(int choice)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_dialogs.empty()) {
        return;
    }
    Dialog g = g_dialogs.front();
    g_dialogs.pop_front();
    if (g.ask && g_session) {
        uint8_t m[4] = { kDialogAnswer, (uint8_t)g.ask, (uint8_t)(g.ask >> 8), (uint8_t)std::clamp(choice, 0, 3) };
        g_session->send((uint8_t)g.server, kPresenceChannel, m, 4, true);
    }
}

void npc_talk(int avatar_peer)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    int key = avatar_peer - kNpcPeerBase;
    if (key < 0 || !g_npcs_in.count(key) || !g_session) {
        return;
    }
    uint16_t id = (uint16_t)(key & 0xFFFF);
    uint8_t m[3] = { kTalk, (uint8_t)id, (uint8_t)(id >> 8) };
    g_session->send((uint8_t)(key >> 16), kPresenceChannel, m, 3, true);
}

void item_send(int peer, bool give, int category, int id, int count)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    std::map<uint32_t, int>& inv = g_inventories[peer]; // (kept as it will be: the game says so soon after)
    int& have = inv[(uint32_t)category << 16 | (uint32_t)id];
    have = std::clamp(have + (give ? count : -count), 0, 99);
    if (g_session) {
        uint8_t m[5] = { give ? kGiveItem : kTakeItem, (uint8_t)category, (uint8_t)id, (uint8_t)(id >> 8), (uint8_t)count };
        g_session->send((uint8_t)peer, kPresenceChannel, m, 5, true);
    }
}

int item_count(int peer, int category, int id)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    auto p = g_inventories.find(peer);
    if (p == g_inventories.end()) {
        return -1; // (their game hasn't said yet)
    }
    auto it = p->second.find((uint32_t)category << 16 | (uint32_t)id);
    return it == p->second.end() ? 0 : it->second;
}

void inventory_put(int peer, const std::vector<std::array<int, 3>>& items)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    std::map<uint32_t, int>& inv = g_inventories[peer];
    inv.clear();
    for (const auto& it : items) {
        inv[(uint32_t)it[0] << 16 | (uint32_t)it[1]] = it[2];
    }
}

void shop_send(int peer, uint16_t npc, int kind, const std::vector<std::pair<int, int>>& items)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session) {
        return;
    }
    std::vector<uint8_t> m = { kShop, (uint8_t)npc, (uint8_t)(npc >> 8), (uint8_t)kind, (uint8_t)std::min<size_t>(items.size(), 24) };
    for (size_t i = 0; i < items.size() && i < 24; i++) {
        m.push_back((uint8_t)items[i].first);
        m.push_back((uint8_t)items[i].second);
        m.push_back((uint8_t)(items[i].second >> 8));
    }
    g_session->send((uint8_t)peer, kPresenceChannel, m.data(), m.size(), true);
}

void inventory_send(const std::vector<std::array<int, 3>>& items)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || g_server_peer < 0) {
        return; // (only a server keeps it)
    }
    size_t n = std::min<size_t>(items.size(), 250);
    std::vector<uint8_t> m = { kInventory, (uint8_t)n };
    for (size_t i = 0; i < n; i++) {
        m.push_back((uint8_t)items[i][0]);
        m.push_back((uint8_t)items[i][1]);
        m.push_back((uint8_t)(items[i][1] >> 8));
        m.push_back((uint8_t)std::clamp(items[i][2], 0, 255));
    }
    for (const auto& [peer, place] : g_servers) {
        g_session->send((uint8_t)peer, kPresenceChannel, m.data(), m.size(), true);
    }
}

bool take_item_order(int* category, int* id, int* count)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_item_orders.empty()) {
        return false;
    }
    *category = g_item_orders.front().category;
    *id = g_item_orders.front().id;
    *count = g_item_orders.front().count;
    g_item_orders.pop_front();
    return true;
}

bool take_shop_order(uint16_t* npc, int* server, int* kind, std::vector<int>* items)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_shop_orders.empty()) {
        return false;
    }
    *npc = g_shop_orders.front().npc;
    *server = g_shop_orders.front().server;
    *kind = g_shop_orders.front().kind;
    *items = g_shop_orders.front().items;
    g_shop_orders.pop_front();
    return true;
}

size_t npc_out_count()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_npcs_out.size();
}

void npc_clear()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_npcs_out.clear();
    NpcMsg m {};
    m.type = kNpc;
    m.flags = 2;
    if (g_session) {
        g_session->send(net::kBroadcast, kPresenceChannel, &m, sizeof m, true);
    }
}

// Where an NPC is now along its motion (pos toward target at speed since `secs`), its facing
// and animation.
void npc_now(const NpcMsg& m, double secs, float* pos, float* dir, int* act)
{
    float d[3] = { m.target[0] - m.pos[0], m.target[1] - m.pos[1], m.target[2] - m.pos[2] };
    float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    float go = m.speed > 0 ? static_cast<float>(m.speed * secs) : len;
    if (len < 0.001f || go >= len) {
        for (int k = 0; k < 3; k++) {
            pos[k] = m.target[k];
        }
        *dir = len >= 0.001f ? std::atan2(d[0], -d[1]) : m.dir; // (as it arrived: facing on)
        *act = m.act;
        return;
    }
    for (int k = 0; k < 3; k++) {
        pos[k] = m.pos[k] + d[k] * (go / len);
    }
    *dir = std::atan2(d[0], -d[1]); // (fellow.cpp's facing: atan2(dx, -dy))
    *act = m.speed >= 250.0f ? 2 : 1;
}

int script_npcs(imoq_remote* out, int max)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_config.dedicated) {
        return 0;
    }
    auto now = std::chrono::steady_clock::now();
    int n = 0;
    for (const auto& [key, in] : g_npcs_in) {
        if (n >= max) {
            break;
        }
        const NpcMsg& m = in.m;
        imoq_remote& o = out[n++];
        std::memset(&o, 0, sizeof o);
        o.peer = kNpcPeerBase + (in.from << 16 | m.id);
        std::snprintf(o.name, sizeof o.name, "%s", m.name);
        o.has_info = 1;
        o.body = m.body < 18 ? m.body : 0;
        static const short identity[10] = { 0, 100, 100, 0, 100, 100, 0, 100, 100, 0 };
        std::memcpy(o.look, identity, sizeof o.look);
        o.job = 0;
        o.weapon = -1;
        o.level = 1;
        for (int k = 0; k < 4; k++) {
            o.equip[k] = -1;
        }
        o.has_state = 1;
        o.state.area = 0;
        o.state.town = m.town;
        o.state.zone = 0;
        o.state.floor = -1;
        o.state.block = -1;
        o.state.server = m.town;
        o.state.story = -1;
        float dir;
        npc_now(m, std::chrono::duration<double>(now - in.at).count(), o.state.pos, &dir, &o.state.act);
        o.state.dir[2] = dir;
    }
    return n;
}

int server_role()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return !g_config.dedicated ? 0 : !g_config.host ? 2 : g_config.instances > 0 ? 1 : 0;
}

bool assigned(int* area, int* zone, int* floor, int* block, int* server, int* story)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    *area = g_assigned.area;
    *zone = g_assigned.zone;
    *floor = g_assigned.floor;
    *block = g_assigned.block;
    *server = g_assigned_server;
    *story = g_assigned.story;
    return g_assigned.on;
}

void set_defaults(const net::Config& config)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_defaults = config;
}

void set_characters(bool keep, const std::filesystem::path& data)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_keep_chars = keep;
    if (!keep) {
        return;
    }
    g_char_dir = data / "characters";
    std::error_code ec;
    std::filesystem::create_directories(g_char_dir, ec);
    std::filesystem::path idf = g_char_dir / "server-id";
    bool have = false;
    if (std::FILE* f = std::fopen(idf.string().c_str(), "rb")) {
        char line[64] = "";
        have = std::fgets(line, sizeof line, f) && hex_to(std::string(line, strnlen(line, 32)), g_server_id.data(), 16);
        std::fclose(f);
    }
    if (!have) {
        random_bytes(g_server_id.data(), 16);
        if (std::FILE* f = std::fopen(idf.string().c_str(), "wb")) {
            std::fprintf(f, "%s\n", hex_of(g_server_id.data(), 16).c_str());
            std::fclose(f);
        }
    }
    ps2_log("[characters] this server keeps players' characters, in %s", g_char_dir.string().c_str());
}

int character_state()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || !g_failed.empty() || g_config.dedicated) {
        return 0; // (an instance plays no character of its own)
    }
    if (g_char_state == 0 && !g_config.host && (g_host_joined_ms == 0 || now_ms() - g_host_joined_ms < 1500)) {
        return 1; // (joining: whether the host keeps characters isn't known yet)
    }
    return g_char_state;
}

bool character_file(std::vector<uint8_t>* out)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_char_state != 3) {
        return false;
    }
    *out = g_char_file;
    return true;
}

bool character_send(bool first, const std::vector<uint8_t>& file)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || !g_char_keeps || g_server_peer < 0 || !char_size_ok(file.size())) {
        return false;
    }
    g_char_sent = file;
    send_parts(g_server_peer, kCharacterUp, first ? kUpFirst : kUpSave, file);
    return true;
}

int character_reply(std::string* why)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_char_replies.empty()) {
        return 0;
    }
    int r = g_char_replies.front().first;
    *why = g_char_replies.front().second;
    g_char_replies.pop_front();
    return r;
}

net::Config defaults()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_defaults;
}

void refresh_lobby()
{
    ps2::HostAllocScope host;
    net::Config d = defaults();
    {
        std::lock_guard<std::mutex> lock(g_lobby_mutex);
        if (g_lobby.busy || d.lobby.empty()) {
            return;
        }
        g_lobby.busy = true;
    }
    if (g_lobby_thread.joinable()) {
        g_lobby_thread.join();
    }
    g_lobby_thread = std::thread([d] {
        ps2::HostAllocScope host;
        std::vector<net::LobbySession> v;
        std::string err;
        bool ok = net::lobby_list(d.lobby, d.build, &v, &err);
        std::lock_guard<std::mutex> lock(g_lobby_mutex);
        g_lobby.busy = false;
        g_lobby.fetched = true;
        g_lobby.error = ok ? std::string() : err;
        g_lobby.sessions = std::move(v);
    });
}

LobbyView lobby_view()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_lobby_mutex);
    return g_lobby;
}

bool host_session()
{
    net::Config c = defaults();
    c.host = true;
    c.lobby_session = 0;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!g_self_name.empty()) {
            c.name = g_self_name;
        }
    }
    return start(c);
}

bool join_lobby_session(const net::LobbySession& s)
{
    net::Config c = defaults();
    c.host = false;
    c.lobby_session = s.id;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!g_self_name.empty()) {
            c.name = g_self_name;
        }
    }
    c.address = s.name; // shown as where we're joining
    ps2_log("[online] joining %s's session %u through the lobby %s", s.name.c_str(), s.id, c.lobby.c_str());
    return start(c);
}

bool active()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_session != nullptr;
}

bool started()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_session != nullptr || !g_failed.empty();
}

uint64_t chat_seq()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_chat_seq;
}


void publish_info(int body, const int16_t* look, int job, int weapon, int level, int maxhp, int maxsp, const char* name, const void* elm,
    const int16_t* equip)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_config.dedicated) { // a server's Kite is hidden: never shown to anyone
        return;
    }
    InfoMsg m {};
    m.type = kInfo;
    m.body = (uint8_t)body;
    std::memcpy(m.look, look, sizeof m.look);
    m.job = (int8_t)job;
    m.weapon = (int16_t)weapon;
    m.level = (int16_t)level;
    m.maxhp = (int16_t)maxhp;
    m.maxsp = (int16_t)maxsp;
    std::snprintf(m.name, sizeof m.name, "%s", name ? clean(name).c_str() : "");
    if (elm) {
        std::memcpy(m.elm, elm, sizeof m.elm);
    }
    if (equip) {
        std::memcpy(m.equip, equip, sizeof m.equip);
    }
    g_self_name = m.name;
    if (g_session && g_config.host && g_self_name[0]) {
        g_session->set_listing_name(g_self_name); // listed on the lobby once a save is loaded
    }
    if (g_have_info && std::memcmp(&m, &g_info, sizeof m) == 0) {
        return;
    }
    g_info = m;
    g_have_info = true;
    if (g_session) {
        g_session->send(net::kBroadcast, kPresenceChannel, &m, sizeof m, true);
    }
}

void publish_state(const AvatarState& s, bool reliable)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || g_config.dedicated) {
        return;
    }
    g_self_place.on = s.area == 1 || s.area == 2;
    g_self_place.area = s.area;
    g_self_place.zone = s.zone;
    g_self_place.floor = s.floor;
    g_self_place.block = s.block;
    g_self_place.story = s.event ? story_peer_locked() : -1;
    StateMsg m {};
    m.story = (int8_t)g_self_place.story;
    m.type = kState;
    m.act = (uint8_t)s.act;
    m.area = (int8_t)s.area;
    m.town = (int8_t)s.town;
    m.zone = s.zone;
    m.floor = (int8_t)s.floor;
    m.block = (int8_t)s.block;
    m.hp = (int16_t)s.hp;
    m.sp = (int16_t)s.sp;
    m.server = (int8_t)s.server;
    m.time_ms = now_ms();
    std::memcpy(m.pos, s.pos, sizeof m.pos);
    std::memcpy(m.dir, s.dir, sizeof m.dir);
    g_session->send(net::kBroadcast, kPresenceChannel, &m, sizeof m, reliable);
}

void say(const std::string& raw, bool bubble)
{
    ps2::HostAllocScope host;
    std::string text = clean(raw);
    if (text.empty()) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_config.dedicated) {
        return;
    }
    if (g_session) {
        std::vector<uint8_t> m;
        m.push_back(kChat);
        m.insert(m.end(), text.begin(), text.end());
        g_session->send(net::kBroadcast, kPresenceChannel, m.data(), m.size(), true);
    }
    log_line(g_self_name.empty() ? g_config.name : g_self_name, text, true);
    if (bubble) {
        g_bubbles.emplace_back(-1, text);
        while (g_bubbles.size() > 16) {
            g_bubbles.pop_front();
        }
    }
}

const char* say_party(const std::string& raw)
{
    ps2::HostAllocScope host;
    std::string text = clean(raw);
    if (text.empty()) {
        return "nothing to say";
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session) {
        return "offline";
    }
    if (!g_party.in || g_party.members.size() < 2) {
        return "not in a party";
    }
    std::vector<uint8_t> m;
    m.push_back(kPartyChat);
    m.insert(m.end(), text.begin(), text.end());
    for (int p : g_party.members) {
        if (p != (int)g_session->self()) {
            g_session->send((uint8_t)p, kPresenceChannel, m.data(), m.size(), true);
        }
    }
    log_line(g_self_name.empty() ? g_config.name : g_self_name, text, true, false, "", "party");
    g_bubbles.emplace_back(-1, text); // (over our own Kite: the members see it on theirs)
    while (g_bubbles.size() > 16) {
        g_bubbles.pop_front();
    }
    return nullptr;
}

void note(const std::string& text)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    log_line("*", text, false);
}

const char* tell(const std::string& name, const std::string& raw)
{
    ps2::HostAllocScope host;
    std::string text = clean(raw);
    if (text.empty()) {
        return "nothing to say";
    }
    auto lower = [](std::string s) {
        for (char& c : s) {
            c = (char)std::tolower((unsigned char)c);
        }
        return s;
    };
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session) {
        return "offline";
    }
    std::string self = g_self_name.empty() ? g_config.name : g_self_name;
    int peer = -1;
    std::string shown;
    for (const auto& [id, r] : g_remotes) { // (another player first: one may share our name)
        if (peer < 0 && !r.name.empty() && lower(r.name) == lower(name)) {
            peer = id;
            shown = r.name;
        }
    }
    if (peer < 0 && lower(name) != lower(self) && g_session->protocol() >= 4) {
        // An mmo server: someone out of view, by lasting id, if we've heard of them
        auto it = g_known_players.find(lower(name));
        if (it != g_known_players.end()) {
            std::string t = text.substr(0, 255);
            std::vector<uint8_t> m = { kTellTo };
            m.insert(m.end(), (const uint8_t*)&it->second.first, (const uint8_t*)&it->second.first + 4);
            m.push_back((uint8_t)t.size());
            m.insert(m.end(), t.begin(), t.end());
            g_session->send(net::kHost, kPresenceChannel, m.data(), m.size(), true);
            log_line(self, text, true, true, it->second.second);
            return nullptr;
        }
    }
    if (peer < 0) {
        return lower(name) == lower(self) ? "that's you" : "no such player";
    }
    std::vector<uint8_t> m;
    m.push_back(kTell);
    m.insert(m.end(), text.begin(), text.end());
    g_session->send((uint8_t)peer, kPresenceChannel, m.data(), m.size(), true);
    log_line(self, text, true, true, shown);
    return nullptr;
}

Party party()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_party;
}

int field_owner()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return owner_locked();
}

int hub_flags()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_session ? g_hub_flags : -1;
}

void heading(int area, int zone, int floor, int block, int server, bool event)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || g_config.dedicated) {
        return;
    }
    g_self_place.on = area == 1 || area == 2;
    g_self_place.area = area;
    g_self_place.zone = zone;
    g_self_place.floor = floor;
    g_self_place.block = block;
    g_self_place.story = event ? story_peer_locked() : -1;
    std::vector<uint8_t> m(10);
    m[0] = kHeading;
    m[9] = (uint8_t)(int8_t)g_self_place.story;
    m[1] = (uint8_t)(int8_t)area;
    std::memcpy(m.data() + 2, &zone, 4);
    m[6] = (uint8_t)(int8_t)floor;
    m[7] = (uint8_t)(int8_t)block;
    m[8] = (uint8_t)(int8_t)server;
    g_session->send(net::kHost, kPresenceChannel, m.data(), m.size(), true);
}

void story_state(const void* data, int size)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || g_config.dedicated || g_hub_flags < 0 || size <= 0 || story_peer_locked() != (int)g_session->self()) {
        return; // (only a party's leader, or a player alone, has a story to send)
    }
    const uint8_t* b = static_cast<const uint8_t*>(data);
    send_story_bytes(net::kHost, story_peer_locked(), std::vector<uint8_t>(b, b + size));
}

int story_state_take(int story, void* out, int size, unsigned* serial)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_stories.find(story);
    if (it == g_stories.end() || it->second.whole.empty() || (int)it->second.whole.size() > size) {
        return 0;
    }
    std::memcpy(out, it->second.whole.data(), it->second.whole.size());
    *serial = it->second.serial;
    return (int)it->second.whole.size();
}

bool story_leading()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || g_config.dedicated || !g_self_place.on || g_self_place.story != (int)g_session->self()) {
        return false;
    }
    int o = owner_locked();
    return o >= 0 && is_server_locked(o);
}

void operate_send(int num, int type, int code, const float* pos)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    int o = owner_locked();
    if (!g_session || o < 0 || !is_server_locked(o)) {
        return;
    }
    std::vector<uint8_t> m(1 + 1 + 4 + 2 + 12);
    m[0] = kOperate;
    m[1] = (uint8_t)(int8_t)num;
    std::memcpy(m.data() + 2, &type, 4);
    int16_t c = (int16_t)code;
    std::memcpy(m.data() + 6, &c, 2);
    std::memcpy(m.data() + 8, pos, 12);
    g_session->send((uint8_t)o, kPresenceChannel, m.data(), m.size(), true);
}

bool operate_take(int* num, int* type, int* code, float* pos)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_operates.empty()) {
        return false;
    }
    const Operate& o = g_operates.front();
    *num = o.num;
    *type = o.type;
    *code = o.code;
    std::memcpy(pos, o.pos, 12);
    g_operates.pop_front();
    return true;
}

bool place_unserved(int area, int zone, int floor, int block)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_no_instance_ms || now_ms() - g_no_instance_ms > 10000) {
        return false;
    }
    const FieldPlace& p = g_no_instance;
    return p.area == area && p.zone == zone && (area != 2 || (p.floor == floor && p.block == block));
}

bool place_served()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    int o = owner_locked();
    return o >= 0 && is_server_locked(o);
}

std::vector<int> field_players()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_config.dedicated ? g_served_players : g_party.members;
}

int self_id()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_session ? g_session->self() : -1;
}

void invite(int peer)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    invite_locked(peer);
}

namespace {
void invite_locked(int peer)
{
    if (!g_session || (g_party.in && !g_party.leading) || (int)g_party.members.size() >= kPartyMax) {
        return;
    }
    if (std::find(g_invited.begin(), g_invited.end(), peer) == g_invited.end()) {
        g_invited.push_back(peer);
    }
    // With our main story's progress: the invited game warns its player if theirs is behind.
    std::vector<uint8_t> m = { kInvite };
    if (g_story >= 0) {
        m.push_back((uint8_t)g_story);
        m.resize(12);
        std::memcpy(m.data() + 2, &g_story_mask, 8);
        m[10] = (uint8_t)(g_story & 0xFF);
        m[11] = (uint8_t)(g_story >> 8 & 0xFF);
    }
    send_to(peer, m);
    g_invite_result[peer] = 0;
    party_log("You invited " + name_of(peer) + ".");
}
} // namespace

int invite_result(int peer)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_invite_result.find(peer);
    return it == g_invite_result.end() ? -1 : it->second;
}

void story_progress(int grp, uint64_t mask)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_story = grp;
    g_story_mask = mask;
}

int lead_story(uint64_t* mask)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    *mask = g_lead_story_mask;
    return g_lead_story;
}

int invite_story(uint64_t* mask)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    *mask = g_invite_story_mask;
    return g_invite_from >= 0 ? g_invite_story : -1;
}

bool invite_pending(int* from, std::string* name)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_invite_from < 0) {
        return false;
    }
    *from = g_invite_from;
    *name = name_of(g_invite_from);
    return true;
}

void answer_invite(bool accept)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_invite_from < 0) {
        return;
    }
    send_to(g_invite_from, { kAnswer, (uint8_t)(accept ? 1 : 0) });
    if (accept) {
        g_lead_story = g_invite_story;
        g_lead_story_mask = g_invite_story_mask;
    }
    if (!accept) {
        party_log("You declined " + name_of(g_invite_from) + "'s invitation.");
    }
    g_invite_from = -1;
}

void leave_party()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_party.in) {
        return;
    }
    for (int id : g_party.members) {
        if (id != g_session->self()) {
            send_to(id, { kLeave });
        }
    }
    disband(g_party.leading ? "You broke up the party." : "You left the party.");
}

void remove_member(int peer)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_party.in || !g_party.leading || peer == g_party.leader) {
        return;
    }
    send_to(peer, { kLeave }); // from the leader: they are out
    drop_member(peer);
}

std::string player_name(int peer)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    return name_of(peer);
}

void party_gate(int w0, int w1, int w2, int server)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_party.in || !g_party.leading) {
        return;
    }
    int v[4] = { w0, w1, w2, server };
    std::vector<uint8_t> m(1 + sizeof v);
    m[0] = kGate;
    std::memcpy(m.data() + 1, v, sizeof v);
    for (int id : g_party.members) {
        if (id != g_party.leader) {
            send_to(id, m);
        }
    }
    party_log("Gating out with the party.");
}

bool take_party_gate(int* w0, int* w1, int* w2, int* server)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_gate_pending) {
        return false;
    }
    g_gate_pending = false;
    *w0 = g_gate[0];
    *w1 = g_gate[1];
    *w2 = g_gate[2];
    *server = g_gate[3];
    return true;
}

void party_floor(int area, int dungeon, int floor, int zone)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_party.in || !g_party.leading) {
        return;
    }
    int v[4] = { area, dungeon, floor, zone };
    std::vector<uint8_t> m(1 + sizeof v);
    m[0] = kFloor;
    std::memcpy(m.data() + 1, v, sizeof v);
    for (int id : g_party.members) {
        if (id != g_party.leader) {
            send_to(id, m);
        }
    }
}

// Leader: its enemies now, to every member.
void send_enemies(const EnemyMsgEntry* list, int n, int zone, int floor, int block)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || !owning_locked() || (g_config.dedicated ? g_served_players.empty() : g_party.members.size() < 2)) {
        return;
    }
    static uint32_t seq;
    n = n < kMaxNetEnemies ? n : kMaxNetEnemies;
    EnemyMsgHead h = { kEnemies, (uint8_t)n, (int8_t)floor, (int8_t)block, zone, ++seq };
    std::vector<uint8_t> m(sizeof h + n * sizeof(EnemyMsgEntry));
    std::memcpy(m.data(), &h, sizeof h);
    std::memcpy(m.data() + sizeof h, list, n * sizeof(EnemyMsgEntry));
    send_owned(m, false);
}

// Member: the leader's latest enemies, once each (-1: nothing new).
int take_enemies(EnemyMsgEntry* out, int max, int* zone, int* floor, int* block)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_enemies_new) {
        return -1;
    }
    g_enemies_new = false;
    int n = (int)g_enemies.size() < max ? (int)g_enemies.size() : max;
    std::memcpy(out, g_enemies.data(), n * sizeof(EnemyMsgEntry));
    *zone = g_enemies_zone;
    *floor = g_enemies_floor;
    *block = g_enemies_block;
    return n;
}

void send_circle(const float* pos)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!owning_locked()) {
        return;
    }
    std::vector<uint8_t> m(1 + 3 * 4);
    m[0] = kCircle;
    std::memcpy(m.data() + 1, pos, 3 * 4);
    send_owned(m);
}

// A hit, to peer (-1: the field's owner): on enemy id (a player's to the owner) or by it (the
// owner's to a player's Kite).
void send_affect(int peer, int id, int t, int p0, int p1, int p2)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (owner_locked() < 0) {
        return;
    }
    int to = peer < 0 ? owner_locked() : peer;
    uint16_t i16 = (uint16_t)id;
    int16_t v[4] = { (int16_t)t, (int16_t)p0, (int16_t)p1, (int16_t)p2 };
    std::vector<uint8_t> m(1 + 2 + 8);
    m[0] = kAffect;
    std::memcpy(m.data() + 1, &i16, 2);
    std::memcpy(m.data() + 3, v, 8);
    send_to(to, m);
}

// The server: player peer's HP as it keeps it, to them.
void send_hp(int peer, int hp, int maxhp)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || !g_config.dedicated) {
        return;
    }
    int16_t v[2] = { (int16_t)hp, (int16_t)maxhp };
    std::vector<uint8_t> m(1 + 4);
    m[0] = kHp;
    std::memcpy(m.data() + 1, v, 4);
    send_to(peer, m);
}

// Players' conditions kept by a server: a player's game sends Kite's (with claims), the server
// takes them and sends a player theirs; a player reads what it last said.
void send_cond_up(int claims, const void* note, size_t size)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    int owner = owner_locked();
    if (!g_session || owner < 0 || !is_server_locked(owner) || size > 256) {
        return;
    }
    std::vector<uint8_t> m(2 + size);
    m[0] = kCondUp;
    m[1] = (uint8_t)claims;
    std::memcpy(m.data() + 2, note, size);
    send_to(owner, m);
}

bool take_cond_up(int* peer, int* claims, void* note, size_t size)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    while (!g_cond_ups.empty() && g_cond_ups.front().note.size() != size) {
        g_cond_ups.pop_front(); // not this build's layout
    }
    if (g_cond_ups.empty()) {
        return false;
    }
    *peer = g_cond_ups.front().peer;
    *claims = g_cond_ups.front().claims;
    std::memcpy(note, g_cond_ups.front().note.data(), size);
    g_cond_ups.pop_front();
    return true;
}

void send_cond(int peer, const void* note, size_t size)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || !g_config.dedicated || size > 256) {
        return;
    }
    std::vector<uint8_t> m(1 + size);
    m[0] = kCond;
    std::memcpy(m.data() + 1, note, size);
    send_to(peer, m);
}

int server_cond(void* note, size_t size)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    int owner = owner_locked();
    if (g_cond_server.size() != size || owner < 0 || !is_server_locked(owner)) {
        return -1;
    }
    std::memcpy(note, g_cond_server.data(), size);
    return (int)(now_ms() - g_cond_ms);
}

// The server: the next change a player reported (false: none).
bool take_hp_delta(int* peer, int* amount, int* kind)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_hp_deltas.empty()) {
        return false;
    }
    *peer = g_hp_deltas.front().peer;
    *amount = g_hp_deltas.front().amount;
    *kind = g_hp_deltas.front().kind;
    g_hp_deltas.pop_front();
    return true;
}

// A player in a server's field: a change to Kite's HP the server didn't make, to it.
void send_hp_delta(int amount, int kind)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    int owner = owner_locked();
    if (!g_session || owner < 0 || !is_server_locked(owner) || amount == 0) {
        return;
    }
    int16_t v = (int16_t)(amount > 32767 ? 32767 : amount < -32768 ? -32768 : amount);
    std::vector<uint8_t> m(1 + 2 + 1);
    m[0] = kHpDelta;
    std::memcpy(m.data() + 1, &v, 2);
    m[3] = (uint8_t)kind;
    send_to(owner, m);
}

// A player in a server's field: Kite's HP as the server keeps it, and how long ago that came (-1:
// it hasn't, or the server doesn't run this field).
int server_hp(int* hp, int* maxhp)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    int owner = owner_locked();
    if (!g_hp_have || owner < 0 || !is_server_locked(owner)) {
        return -1;
    }
    *hp = g_hp_server;
    *maxhp = g_hp_server_max;
    return (int)(now_ms() - g_hp_ms);
}

// The server: the field it runs now (on false: none) and the players there; kServe to everyone
// when it changes and every two seconds.
void serve_place(bool on, int area, int zone, int floor, int block, int story, const int* players, int n)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || !g_config.dedicated) {
        return;
    }
    FieldPlace p;
    p.on = on;
    p.area = on ? area : 0;
    p.zone = on ? zone : 0;
    p.floor = on ? floor : -1;
    p.block = on ? block : -1;
    p.story = on ? story : -1;
    g_served_players.assign(players, players + (on ? n : 0));
    uint32_t t = now_ms();
    if (p == g_served && t - g_served_sent_ms < 2000) {
        return;
    }
    if (!(p == g_served)) {
        ps2_log(on ? "[server] running area %d zone %d floor %d room %d (story %d) for %d player(s)" : "[server] running no field", p.area, p.zone, p.floor,
            p.block, p.story, n);
    }
    g_served = p;
    g_served_sent_ms = t;
    std::vector<uint8_t> m(1 + 1 + 1 + 4 + 1 + 1 + 1);
    m[0] = kServe;
    m[1] = p.on ? 1 : 0;
    m[2] = (uint8_t)(int8_t)p.area;
    std::memcpy(m.data() + 3, &p.zone, 4);
    m[7] = (uint8_t)(int8_t)p.floor;
    m[8] = (uint8_t)(int8_t)p.block;
    m[9] = (uint8_t)(int8_t)p.story;
    g_session->send(net::kBroadcast, kPresenceChannel, m.data(), m.size(), true);
}

// What Kite (or, leading, the party's other characters) did or has, to the rest of the party;
// reliable, or unreliable for the latest state.
// A story's note (milestone 6c): an instance's to every player (each takes those of its place), a
// player's to the instance running its event area.
void story_note(int kind, const void* data, size_t size)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || size > 256) {
        return;
    }
    std::vector<uint8_t> m(2 + size);
    m[0] = kMember;
    m[1] = (uint8_t)kind;
    std::memcpy(m.data() + 2, data, size);
    if (g_config.dedicated) {
        if (g_served.on && g_served.story >= 0) {
            g_session->send(net::kBroadcast, kPresenceChannel, m.data(), m.size(), true);
        }
        else {
            static int logged;
            if (logged++ < 20) {
                ps2_log("[instance] story note %d not sent: running %d story %d", kind, g_served.on, g_served.story);
            }
        }
        return;
    }
    int o = owner_locked();
    if (o >= 0 && is_server_locked(o)) {
        send_to(o, m);
    }
}

// Whose story this game follows in its event area (milestone 6c): with a hub running event areas,
// the instance running ours (its peer), -2 while none does yet; -1 the party's way (no instance's).
bool serving_story()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_config.dedicated && g_served.on && g_served.story >= 0;
}

int story_server()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || g_config.dedicated || g_hub_flags < 0 || !(g_hub_flags & kServerAnyArea) || !g_self_place.on || g_self_place.story < 0) {
        return -1;
    }
    int o = owner_locked();
    return o >= 0 && is_server_locked(o) ? o : -2;
}

void send_member_note(int kind, const void* data, size_t size, bool reliable = true)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_party.in || !g_session || size > 256) {
        return;
    }
    std::vector<uint8_t> m(2 + size);
    m[0] = kMember;
    m[1] = (uint8_t)kind;
    std::memcpy(m.data() + 2, data, size);
    int self = g_session->self();
    for (int id : g_party.members) {
        if (id != self) {
            if (reliable) {
                send_to(id, m);
            }
            else {
                g_session->send((uint8_t)id, kPresenceChannel, m.data(), m.size(), false);
            }
        }
    }
}

int take_member_note(int* peer, int* kind, void* data, size_t max)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_member_notes.empty()) {
        return -1;
    }
    MemberNote n = std::move(g_member_notes.front());
    g_member_notes.pop_front();
    *peer = n.peer;
    *kind = n.kind;
    size_t k = std::min(max, n.data.size());
    std::memcpy(data, n.data.data(), k);
    return (int)k;
}

bool take_affect(int* peer, int* id, int* t, int* p0, int* p1, int* p2)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_affects.empty()) {
        return false;
    }
    Affect a = g_affects.front();
    g_affects.pop_front();
    *peer = a.peer;
    *id = a.id;
    *t = a.t;
    *p0 = a.p[0];
    *p1 = a.p[1];
    *p2 = a.p[2];
    return true;
}

void send_drop(const void* d, size_t size)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!owning_locked()) {
        return;
    }
    std::vector<uint8_t> m(1 + size);
    m[0] = kDrop;
    std::memcpy(m.data() + 1, d, size);
    send_owned(m);
}

bool take_drop(void* d, size_t size)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    while (!g_drops.empty() && g_drops.front().size() != size) {
        g_drops.pop_front(); // not this build's layout
    }
    if (g_drops.empty()) {
        return false;
    }
    std::memcpy(d, g_drops.front().data(), size);
    g_drops.pop_front();
    return true;
}

// Leader: the drop id (item, its name) opened, offered to players (its own id among them).
void loot_start(int id, int item, const float* pos, const std::string& name, const std::vector<int>& players)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!owning_locked() || !g_session) {
        return;
    }
    LootRoll r;
    r.id = id;
    r.item = item;
    r.name = clean(name).substr(0, 40);
    r.players.assign(players.begin(), players.begin() + std::min(players.size(), (size_t)kLootPlayers));
    r.start = std::chrono::steady_clock::now();
    g_rolls.push_back(r);
    std::vector<uint8_t> m = { kLoot, 2, (uint8_t)(id & 0xFF), (uint8_t)(id >> 8) };
    int32_t i32 = item;
    m.insert(m.end(), (uint8_t*)&i32, (uint8_t*)&i32 + 4);
    m.insert(m.end(), (const uint8_t*)pos, (const uint8_t*)pos + 12);
    m.push_back((uint8_t)r.name.size());
    m.insert(m.end(), r.name.begin(), r.name.end());
    int self = g_session->self();
    for (int p : r.players) { // only those there roll
        if (p != self) {
            send_to(p, m);
        }
    }
    if (std::find(r.players.begin(), r.players.end(), self) == r.players.end()) {
        send_picks(r); // (who rolls, to them)
        return; // the owner is away from the box: nothing to ask here
    }
    LootEvent ev;
    ev.kind = 2;
    ev.id = id;
    ev.item = item;
    std::memcpy(ev.pos, pos, 12);
    ev.name = r.name;
    g_loot_events.push_back(ev);
    show_offer(id, r.name, item);
    send_picks(r);
}

// Member: the drop id opened here (item, its name), for the leader to offer.
void loot_request(int id, int item, const float* pos, const std::string& name)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (owner_locked() < 0 || owning_locked()) {
        return;
    }
    std::string n = clean(name).substr(0, 40);
    std::vector<uint8_t> m = { kLoot, 1, (uint8_t)(id & 0xFF), (uint8_t)(id >> 8) };
    int32_t i32 = item;
    m.insert(m.end(), (uint8_t*)&i32, (uint8_t*)&i32 + 4);
    m.insert(m.end(), (const uint8_t*)pos, (const uint8_t*)pos + 12);
    m.push_back((uint8_t)n.size());
    m.insert(m.end(), n.begin(), n.end());
    send_to(owner_locked(), m);
}

std::vector<LootOffer> loot_offers()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_party.leading) {
        expire_rolls();
    }
    auto now = std::chrono::steady_clock::now();
    for (size_t i = 0; i < g_offers.size();) {
        LootOffer& o = g_offers[i];
        auto age = now - o.at;
        // A result is shown for a while; an offer whose result never came (the leader left) goes
        // a while after its time.
        if ((o.decided && age > std::chrono::seconds(8)) || (!o.decided && age > std::chrono::seconds(kLootSeconds + 15))) {
            g_offers.erase(g_offers.begin() + i);
            continue;
        }
        if (!o.decided) {
            long left = kLootSeconds - (long)std::chrono::duration_cast<std::chrono::seconds>(age).count();
            o.seconds_left = left > 0 ? (int)left : 0;
        }
        i++;
    }
    return g_offers;
}

void loot_choose(int id, int choice)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    LootOffer* offer = nullptr;
    for (LootOffer& o : g_offers) {
        if (o.id == id) {
            offer = &o;
        }
    }
    if (!offer || offer->chosen || offer->decided || owner_locked() < 0 || !g_session) {
        return;
    }
    offer->chosen = true;
    offer->choice = choice;
    for (LootPick& p : offer->picks) {
        if (p.you) {
            p.choice = choice;
        }
    }
    if (owning_locked()) {
        record_choice(id, g_session->self(), choice);
    }
    else {
        send_to(owner_locked(), std::vector<uint8_t> { kLoot, 3, (uint8_t)(id & 0xFF), (uint8_t)(id >> 8), (uint8_t)choice });
    }
}

bool take_loot_event(LootEvent* out)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_party.leading) {
        expire_rolls();
    }
    if (g_loot_events.empty()) {
        return false;
    }
    *out = g_loot_events.front();
    g_loot_events.pop_front();
    return true;
}

// A field item used here (kind: its id), for every other player in the party.
void send_field(int kind, int zone, int floor, int block, const float* pos)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_party.in || !g_session) {
        return;
    }
    std::vector<uint8_t> m(1 + 1 + 4 + 2 + 12);
    m[0] = kField;
    m[1] = (uint8_t)kind;
    std::memcpy(m.data() + 2, &zone, 4);
    m[6] = (uint8_t)(int8_t)floor;
    m[7] = (uint8_t)(int8_t)block;
    std::memcpy(m.data() + 8, pos, 12);
    int self = g_session->self();
    for (int id : g_party.members) {
        if (id != self) {
            send_to(id, m);
        }
    }
}

bool take_field(int* kind, int* zone, int* floor, int* block, float* pos)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_field_uses.empty()) {
        return false;
    }
    FieldUse u = g_field_uses.front();
    g_field_uses.pop_front();
    *kind = u.kind;
    *zone = u.zone;
    *floor = u.floor;
    *block = u.block;
    std::memcpy(pos, u.pos, 12);
    return true;
}

// ---- Trades ----

void put_item(std::vector<uint8_t>& m, const int16_t* it)
{
    m.push_back((uint8_t)(int8_t)it[0]);
    m.insert(m.end(), (const uint8_t*)&it[1], (const uint8_t*)&it[1] + 2);
    m.insert(m.end(), (const uint8_t*)&it[2], (const uint8_t*)&it[2] + 2);
}

void trade_send(int peer, int kind, const int16_t (*items)[3], int n, int extra)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_party.in) {
        return;
    }
    std::vector<uint8_t> m = { kTrade, (uint8_t)kind };
    if (kind == 2) {
        m.push_back((uint8_t)n);
        for (int i = 0; i < n; i++) {
            put_item(m, items[i]);
        }
    }
    else if (kind == 3) {
        put_item(m, items[0]);
        m.push_back((uint8_t)n);
        for (int i = 1; i <= n; i++) {
            put_item(m, items[i]);
        }
    }
    else if (kind == 4) {
        m.push_back((uint8_t)extra);
    }
    send_to(peer, m);
}

bool trade_take(TradeEvent* out)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_trade_events.empty()) {
        return false;
    }
    *out = g_trade_events.front();
    g_trade_events.pop_front();
    return true;
}

bool send_mail(int peer, const std::string& title, const std::string& body)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || g_remotes.find((uint8_t)peer) == g_remotes.end()) {
        return false;
    }
    std::string t = clean(title).substr(0, kMailTitleMax), from = g_self_name.empty() ? std::string("Player") : g_self_name;
    std::string b = body.substr(0, kMailBodyMax);
    std::vector<uint8_t> m = { kMail, (uint8_t)(g_have_info ? g_info.body : 0) };
    m.push_back((uint8_t)t.size());
    m.insert(m.end(), t.begin(), t.end());
    m.push_back((uint8_t)from.size());
    m.insert(m.end(), from.begin(), from.end());
    m.push_back((uint8_t)(b.size() & 0xFF));
    m.push_back((uint8_t)(b.size() >> 8));
    m.insert(m.end(), b.begin(), b.end());
    send_to(peer, m);
    ps2_log("[mail] sent to %s: %s", name_of(peer).c_str(), t.c_str());
    return true;
}

std::vector<Mail> mailbox()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    load_mail();
    return g_mail;
}

void mark_mail_read(int index)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    load_mail();
    if (index >= 0 && index < (int)g_mail.size() && !g_mail[index].read) {
        g_mail[index].read = true;
        save_mail();
    }
}

void post_bbs(const std::string& thread, const std::string& title, const std::string& body)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    load_bbs();
    BbsPost p;
    p.author = g_self_name.empty() ? std::string("Player") : g_self_name;
    p.id = p.author + "@" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    p.thread = clean(thread).substr(0, kBbsThreadMax);
    p.title = clean(title).substr(0, kBbsTitleMax);
    for (char c : body) {
        if (p.body.size() < kBbsBodyMax) {
            p.body += c == '\n' || (c >= 32 && c < 127) ? c : '?';
        }
    }
    p.read = true; // our own
    g_bbs.push_back(p);
    save_bbs();
    if (g_session) {
        std::vector<uint8_t> m = bbs_message(p);
        // (protocol 4: the server keeps the board and gives the post to everyone in the session)
        g_session->send(g_session->protocol() >= 4 ? net::kHost : net::kBroadcast, kPresenceChannel, m.data(), m.size(), true);
    }
    ps2_log("[bbs] posted in %s: %s", p.thread.c_str(), p.title.c_str());
}

std::vector<BbsPost> bbs_posts()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    load_bbs();
    return g_bbs;
}

void mark_bbs_read(int index)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    load_bbs();
    if (index >= 0 && index < (int)g_bbs.size() && !g_bbs[index].read) {
        g_bbs[index].read = true;
        save_bbs();
    }
}

bool take_circle(float* pos)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_circles.empty()) {
        return false;
    }
    std::memcpy(pos, g_circles.front().data(), 3 * 4);
    g_circles.pop_front();
    return true;
}

bool take_party_floor(int* area, int* dungeon, int* floor, int* zone)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_floor_pending) {
        return false;
    }
    g_floor_pending = false;
    *area = g_floor[0];
    *dungeon = g_floor[1];
    *floor = g_floor[2];
    *zone = g_floor[3];
    return true;
}

std::vector<ChatLine> chat_log()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    return std::vector<ChatLine>(g_chat.begin(), g_chat.end());
}

bool take_bubble(int* peer, std::string* text)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_bubbles.empty()) {
        return false;
    }
    *peer = g_bubbles.front().first;
    *text = g_bubbles.front().second;
    g_bubbles.pop_front();
    return true;
}

int remote_players(RemotePlayer* out, int max)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    int n = 0;
    for (auto& [id, r] : g_remotes) {
        if (n >= max) {
            break;
        }
        if (is_server_locked(id)) { // a server: not a player
            continue;
        }
        RemotePlayer& p = out[n++];
        p = RemotePlayer();
        p.peer = id;
        std::snprintf(p.name, sizeof p.name, "%s", r.name.c_str());
        p.has_info = r.has_info;
        p.body = r.info.body;
        std::memcpy(p.look, r.info.look, sizeof p.look);
        p.job = r.info.job;
        p.weapon = r.info.weapon;
        p.level = r.info.level;
        p.maxhp = r.info.maxhp;
        p.maxsp = r.info.maxsp;
        std::memcpy(p.elm, r.info.elm, sizeof p.elm);
        std::memcpy(p.equip, r.info.equip, sizeof p.equip);
        p.has_state = !r.samples.empty();
        if (p.has_state) {
            p.state = sample_at(r);
        }
    }
    return n;
}

} // namespace online

// The C view for the game (net/presence.h).
#include "net/presence.h"

// Bounds for other players' indices into the game's tables (port/game/net_valid.cpp).
extern "C" int PC_NetBodyValid(int body);
extern "C" int PC_NetClassValid(int job);
extern "C" int PC_NetWeaponValid(int job, int weapon);
extern "C" int PC_NetArmourValid(int slot, int id);

extern "C" int imoq_online_active(void)
{
    return online::active() ? 1 : 0;
}

// State sends by the clock: counted in frames (every other one), they followed the frame rate,
// 30 a second at 60 fps, 72 at 144 Hz and hundreds uncapped, to every peer.
extern "C" int imoq_net_pace(int kind)
{
    constexpr uint32_t kPeriodMs = 50; // 20 a second (others are drawn kDelayMs behind)
    static uint32_t last[3];
    if (kind < 0 || kind >= 3) {
        return 1;
    }
    uint32_t t = online::now_ms();
    if (last[kind] && t - last[kind] < kPeriodMs) {
        return 0;
    }
    // On schedule, not drifting late by up to a frame each time (unless it fell well behind).
    last[kind] = last[kind] && t - last[kind] < 2 * kPeriodMs ? last[kind] + kPeriodMs : std::max<uint32_t>(t, 1);
    return 1;
}

extern "C" void imoq_presence_info(int body, const short* look, int job, int weapon, int level, int maxhp, int maxsp, const char* name,
    const void* elm, const short* equip)
{
    int16_t l[10];
    for (int i = 0; i < 10; i++) {
        l[i] = look[i];
    }
    online::publish_info(body, l, job, weapon, level, maxhp, maxsp, name, elm, equip);
}

extern "C" void imoq_presence_away(void)
{
    online::AvatarState a; // area -1: nowhere the others are; reliable, being the last for a while
    online::publish_state(a, true);
}

extern "C" void imoq_presence_state(const imoq_avatar_state* s)
{
    online::AvatarState a;
    a.area = s->area;
    a.town = s->town;
    a.zone = s->zone;
    a.floor = s->floor;
    a.block = s->block;
    a.act = s->act;
    a.hp = s->hp;
    a.sp = s->sp;
    a.server = s->server;
    a.event = s->event;
    for (int k = 0; k < 3; k++) {
        a.pos[k] = s->pos[k];
        a.dir[k] = s->dir[k];
    }
    online::publish_state(a);
}

extern "C" int imoq_item_order(int* category, int* id, int* count)
{
    return online::take_item_order(category, id, count) ? 1 : 0;
}

extern "C" void imoq_inventory(const int* triples, int n)
{
    ps2::HostAllocScope host;
    std::vector<std::array<int, 3>> items;
    for (int i = 0; i < n; i++) {
        items.push_back({ triples[i * 3], triples[i * 3 + 1], triples[i * 3 + 2] });
    }
    online::inventory_send(items);
}

extern "C" void imoq_sleep_ms(int ms)
{
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

extern "C" void imoq_online_leave(void)
{
    online::stop();
}

extern "C" int imoq_character_state()
{
    return online::character_state();
}

extern "C" int imoq_character_take(unsigned char* out, int size)
{
    ps2::HostAllocScope host;
    std::vector<uint8_t> f;
    if (!online::character_file(&f) || (int)f.size() > size) {
        return 0;
    }
    std::memcpy(out, f.data(), f.size());
    return (int)f.size();
}

extern "C" int imoq_character_send(int first, const unsigned char* file, int size)
{
    ps2::HostAllocScope host;
    return online::character_send(first != 0, std::vector<uint8_t>(file, file + size)) ? 1 : 0;
}

extern "C" int imoq_character_reply(char* why, int size)
{
    ps2::HostAllocScope host;
    std::string w;
    int r = online::character_reply(&w);
    if (r) {
        std::snprintf(why, size, "%s", w.c_str());
    }
    return r;
}

extern "C" int imoq_shop_order(int* npc_peer, int* kind, int* items, int* n)
{
    ps2::HostAllocScope host;
    uint16_t npc;
    int server;
    std::vector<int> list;
    if (!online::take_shop_order(&npc, &server, kind, &list)) {
        return 0;
    }
    *npc_peer = online::kNpcPeerBase + (server << 16 | npc);
    *n = static_cast<int>(std::min<size_t>(list.size(), 24));
    for (int i = 0; i < *n; i++) {
        items[i] = list[i];
    }
    return 1;
}

extern "C" void imoq_npc_talk(int avatar_peer)
{
    online::npc_talk(avatar_peer);
}

extern "C" int imoq_dialog_front(char* name, int name_size, char* text, int text_size, char* choices, int* nchoices, int* ask)
{
    ps2::HostAllocScope host;
    online::Dialog d;
    if (!online::dialog_front(&d)) {
        return 0;
    }
    std::snprintf(name, name_size, "%s", d.name.c_str());
    std::snprintf(text, text_size, "%s", d.text.c_str());
    *nchoices = static_cast<int>(d.choices.size());
    for (size_t i = 0; i < d.choices.size() && i < 3; i++) {
        std::snprintf(choices + i * 16, 16, "%s", d.choices[i].c_str());
    }
    *ask = d.ask;
    return 1;
}

extern "C" void imoq_dialog_answer(int choice)
{
    online::dialog_answer(choice);
}

extern "C" int imoq_script_npcs(imoq_remote* out, int max)
{
    return online::script_npcs(out, max);
}

extern "C" int imoq_presence_remotes(imoq_remote* out, int max)
{
    static_assert(IMOQ_MAX_REMOTES >= net::kMaxPlayerGuests, "presence.h: a list for every other peer");
    online::RemotePlayer r[IMOQ_MAX_REMOTES];
    int n = online::remote_players(r, max < IMOQ_MAX_REMOTES ? max : IMOQ_MAX_REMOTES);
    for (int i = 0; i < n; i++) {
        imoq_remote& o = out[i];
        o.peer = r[i].peer;
        std::snprintf(o.name, sizeof o.name, "%s", r[i].name);
        o.has_info = r[i].has_info;
        o.body = r[i].body;
        for (int k = 0; k < 10; k++) {
            o.look[k] = r[i].look[k];
        }
        o.job = r[i].job;
        o.weapon = r[i].weapon;
        // (what another game sent, kept within this one's tables: a body, class, weapon or armour
        // it doesn't have becomes Kite's, the first class's, none)
        if (!PC_NetBodyValid(o.body)) {
            o.body = 0;
        }
        if (!PC_NetClassValid(o.job)) {
            o.job = 0;
        }
        if (!PC_NetWeaponValid(o.job, o.weapon)) {
            o.weapon = -1;
        }
        o.level = r[i].level;
        o.maxhp = r[i].maxhp;
        o.maxsp = r[i].maxsp;
        std::memcpy(o.elm, r[i].elm, sizeof o.elm);
        for (int k = 0; k < 4; k++) {
            o.equip[k] = PC_NetArmourValid(k, r[i].equip[k]) ? r[i].equip[k] : -1;
        }
        o.has_state = r[i].has_state;
        o.state.area = r[i].state.area;
        o.state.town = r[i].state.town;
        o.state.zone = r[i].state.zone;
        o.state.floor = r[i].state.floor;
        o.state.block = r[i].state.block;
        o.state.act = r[i].state.act;
        o.state.hp = r[i].state.hp;
        o.state.server = r[i].state.server;
        o.state.story = r[i].state.story;
        o.state.sp = r[i].state.sp;
        for (int k = 0; k < 3; k++) {
            o.state.pos[k] = r[i].state.pos[k];
            o.state.dir[k] = r[i].state.dir[k];
        }
    }
    return n;
}

extern "C" void imoq_chat_say(const char* text)
{
    online::say(text, false);
}

// The game (port/game/net_story.cpp): a line for the chat window from the game itself, as the
// party's are (a solo area's message).
extern "C" void imoq_party_notice(const char* text)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(online::g_mutex);
    online::party_log(text ? text : "");
}

extern "C" int imoq_chat_take(int* peer, char* text, int size)
{
    ps2::HostAllocScope host;
    std::string t;
    if (!online::take_bubble(peer, &t)) {
        return 0;
    }
    std::snprintf(text, size, "%s", t.c_str());
    return 1;
}

extern "C" void imoq_party_gate(int w0, int w1, int w2, int server)
{
    online::party_gate(w0, w1, w2, server);
}

extern "C" void imoq_party_floor(int area, int dungeon, int floor, int zone)
{
    online::party_floor(area, dungeon, floor, zone);
}

extern "C" int imoq_party_take_floor(int* area, int* dungeon, int* floor, int* zone)
{
    return online::take_party_floor(area, dungeon, floor, zone) ? 1 : 0;
}

static_assert(sizeof(imoq_enemy) == sizeof(online::EnemyMsgEntry) + 0, "imoq_enemy mirrors EnemyMsgEntry");

extern "C" void imoq_enemies_send(const imoq_enemy* list, int n, int zone, int floor, int block)
{
    online::send_enemies((const online::EnemyMsgEntry*)list, n, zone, floor, block);
}

extern "C" int imoq_enemies_take(imoq_enemy* out, int max, int* zone, int* floor, int* block)
{
    return online::take_enemies((online::EnemyMsgEntry*)out, max, zone, floor, block);
}

extern "C" void imoq_circle_open(const float* pos)
{
    online::send_circle(pos);
}

extern "C" int imoq_circle_take(float* pos)
{
    return online::take_circle(pos) ? 1 : 0;
}

extern "C" void imoq_field_send(int kind, int zone, int floor, int block, const float* pos)
{
    online::send_field(kind, zone, floor, block, pos);
}

extern "C" int imoq_field_take(int* kind, int* zone, int* floor, int* block, float* pos)
{
    return online::take_field(kind, zone, floor, block, pos) ? 1 : 0;
}

extern "C" void imoq_trade_send(int peer, int kind, const imoq_trade_item* items, int n, int result)
{
    int16_t it[17][3];
    for (int i = 0; i < 17 && i < (kind == 3 ? n + 1 : n); i++) {
        it[i][0] = items[i].category;
        it[i][1] = items[i].id;
        it[i][2] = items[i].num;
    }
    online::trade_send(peer, kind, it, n, result);
}

extern "C" int imoq_trade_take(imoq_trade_event* e)
{
    online::TradeEvent t;
    if (!online::trade_take(&t)) {
        return 0;
    }
    e->kind = t.kind;
    e->from = t.from;
    e->result = t.result;
    e->n = t.n;
    for (int i = 0; i < 17; i++) {
        e->items[i].category = t.items[i][0];
        e->items[i].id = t.items[i][1];
        e->items[i].num = t.items[i][2];
    }
    return 1;
}

extern "C" int imoq_mail_count(void)
{
    return (int)online::mailbox().size();
}

extern "C" int imoq_mail_get(int i, char* title, int tsize, char* from, int fsize, char* body, int bsize, int* face, int* read)
{
    std::vector<online::Mail> mb = online::mailbox();
    if (i < 0 || i >= (int)mb.size()) {
        return 0;
    }
    std::snprintf(title, tsize, "%s", mb[i].title.c_str());
    std::snprintf(from, fsize, "%s", mb[i].from.c_str());
    std::snprintf(body, bsize, "%s", mb[i].body.c_str());
    *face = PC_NetBodyValid(mb[i].face) ? mb[i].face : 0; // (a body this game has: the photo)
    *read = mb[i].read ? 1 : 0;
    return 1;
}

extern "C" void imoq_mail_read(int i)
{
    online::mark_mail_read(i);
}

extern "C" int imoq_bbs_count(void)
{
    return (int)online::bbs_posts().size();
}

extern "C" int imoq_bbs_get(int i, char* thread, int thsize, char* title, int tsize, char* author, int asize, char* body, int bsize, int* read)
{
    std::vector<online::BbsPost> b = online::bbs_posts();
    if (i < 0 || i >= (int)b.size()) {
        return 0;
    }
    std::snprintf(thread, thsize, "%s", b[i].thread.c_str());
    std::snprintf(title, tsize, "%s", b[i].title.c_str());
    std::snprintf(author, asize, "%s", b[i].author.c_str());
    std::snprintf(body, bsize, "%s", b[i].body.c_str());
    *read = b[i].read ? 1 : 0;
    return 1;
}

extern "C" void imoq_bbs_read(int i)
{
    online::mark_bbs_read(i);
}

extern "C" int imoq_self_id(void)
{
    return online::self_id();
}

extern "C" void imoq_loot_start(int id, int item, const float* pos, const char* name, const int* players, int n)
{
    ps2::HostAllocScope host;
    online::loot_start(id, item, pos, name ? name : "", std::vector<int>(players, players + n));
}

extern "C" void imoq_loot_request(int id, int item, const float* pos, const char* name)
{
    online::loot_request(id, item, pos, name ? name : "");
}

extern "C" void imoq_loot_choose(int id, int choice)
{
    online::loot_choose(id, choice);
}

extern "C" int imoq_loot_take(imoq_loot_event* e)
{
    online::LootEvent ev;
    if (!online::take_loot_event(&ev)) {
        return 0;
    }
    e->kind = ev.kind;
    e->from = ev.from;
    e->id = ev.id;
    e->item = ev.item;
    e->winner = ev.winner;
    e->n = ev.n;
    for (int k = 0; k < 3; k++) {
        e->pos[k] = ev.pos[k];
    }
    for (int i = 0; i < 4; i++) {
        e->players[i] = ev.players[i];
        e->choices[i] = ev.choices[i];
        e->rolls[i] = ev.rolls[i];
    }
    std::snprintf(e->name, sizeof e->name, "%s", ev.name.c_str());
    return 1;
}

extern "C" void imoq_drop_send(const imoq_drop* d)
{
    online::send_drop(d, sizeof *d);
}

extern "C" int imoq_drop_take(imoq_drop* d)
{
    return online::take_drop(d, sizeof *d) ? 1 : 0;
}

extern "C" void imoq_affect_send(int peer, int id, int t, int p0, int p1, int p2)
{
    online::send_affect(peer, id, t, p0, p1, p2);
}

extern "C" int imoq_affect_take(int* peer, int* id, int* t, int* p0, int* p1, int* p2)
{
    return online::take_affect(peer, id, t, p0, p1, p2) ? 1 : 0;
}

extern "C" void imoq_story_note(int kind, const void* data, int size)
{
    online::story_note(kind, data, size > 0 ? (size_t)size : 0);
}

extern "C" int imoq_serving_story(void)
{
    return online::serving_story() ? 1 : 0;
}

extern "C" int imoq_story_server(void)
{
    return online::story_server();
}

extern "C" void imoq_member_send(int kind, const void* data, int size)
{
    online::send_member_note(kind, data, size > 0 ? (size_t)size : 0);
}

extern "C" void imoq_member_send_fast(int kind, const void* data, int size)
{
    online::send_member_note(kind, data, size > 0 ? (size_t)size : 0, false);
}

extern "C" int imoq_member_take(int* peer, int* kind, void* data, int max)
{
    return online::take_member_note(peer, kind, data, max > 0 ? (size_t)max : 0);
}

extern "C" int imoq_party_take_gate(int* w0, int* w1, int* w2, int* server)
{
    return online::take_party_gate(w0, w1, w2, server) ? 1 : 0;
}

extern "C" int imoq_party_in(void)
{
    return online::party().in ? 1 : 0;
}

// Native party invitations (port/game/net_party.cpp, menu.cpp).
extern "C" int imoq_party_can_invite(void)
{
    online::Party p = online::party();
    return (!p.in || (p.leading && (int)p.members.size() < online::kPartyMax)) ? 1 : 0;
}

extern "C" int imoq_party_has(int peer)
{
    online::Party p = online::party();
    return std::find(p.members.begin(), p.members.end(), peer) != p.members.end() ? 1 : 0;
}

extern "C" void imoq_party_invite(int peer)
{
    online::invite(peer);
}

extern "C" int imoq_party_invite_result(int peer)
{
    return online::invite_result(peer);
}

extern "C" int imoq_party_invite_from(char* name, int size)
{
    ps2::HostAllocScope host;
    int from = -1;
    std::string n;
    if (!online::invite_pending(&from, &n)) {
        return -1;
    }
    std::snprintf(name, size, "%s", n.c_str());
    return from;
}

extern "C" void imoq_story_progress(int grp, unsigned long long mask)
{
    online::story_progress(grp, mask);
}

extern "C" int imoq_party_lead_story(unsigned long long* mask)
{
    uint64_t m = 0;
    int g = online::lead_story(&m);
    *mask = m;
    return g;
}

extern "C" int imoq_party_invite_story(unsigned long long* mask)
{
    uint64_t m = 0;
    int g = online::invite_story(&m);
    *mask = m;
    return g;
}

extern "C" void imoq_party_answer(int yes)
{
    online::answer_invite(yes != 0);
}

// Leaving and removing through the game's party menu (port/game/net_party.cpp).
extern "C" int imoq_party_members(int* out, int max) // the others in our party
{
    online::Party p = online::party();
    int self = online::self_id(), n = 0;
    for (int id : p.members) {
        if (id != self && n < max) {
            out[n++] = id;
        }
    }
    return n;
}

extern "C" int imoq_party_leading(void)
{
    online::Party p = online::party();
    return p.in && p.leading ? 1 : 0;
}

extern "C" int imoq_party_leader(void)
{
    online::Party p = online::party();
    return p.in ? p.leader : -1;
}

extern "C" int imoq_field_owner(void)
{
    return online::field_owner();
}

extern "C" int imoq_hub_flags(void)
{
    return online::hub_flags();
}

extern "C" void imoq_heading(int area, int zone, int floor, int block, int server, int event)
{
    online::heading(area, zone, floor, block, server, event != 0);
}

extern "C" void imoq_story_state(const void* data, int size)
{
    online::story_state(data, size);
}

extern "C" int imoq_story_state_take(int story, void* out, int size, unsigned* serial)
{
    return online::story_state_take(story, out, size, serial);
}

extern "C" int imoq_story_leading(void)
{
    return online::story_leading() ? 1 : 0;
}

extern "C" void imoq_operate_send(int num, int type, int code, const float* pos)
{
    online::operate_send(num, type, code, pos);
}

extern "C" int imoq_operate_take(int* num, int* type, int* code, float* pos)
{
    return online::operate_take(num, type, code, pos) ? 1 : 0;
}

extern "C" void imoq_debug_places(void)
{
    std::lock_guard<std::mutex> lock(online::g_mutex);
    const online::FieldPlace& s = online::g_self_place;
    ps2_log("[online] places: Kite %d/%d/%d/%d/%d story %d; owner %d", s.on, s.area, s.zone, s.floor, s.block, s.story, online::owner_locked());
    for (auto& [peer, p] : online::g_servers) {
        ps2_log("[online]   server %d: %d/%d/%d/%d/%d story %d", peer, p.on, p.area, p.zone, p.floor, p.block, p.story);
    }
}

extern "C" void imoq_server_leave(void)
{
    std::lock_guard<std::mutex> lock(online::g_mutex);
    if (!online::g_leave_ms) {
        ps2_log("[server] the game left The World: this server ends once its players have gone on (a hub starts another)");
        online::g_leave_ms = online::now_ms();
    }
}

extern "C" unsigned imoq_clock_ms(void)
{
    return online::now_ms();
}

extern "C" int imoq_place_served(void)
{
    return online::place_served() ? 1 : 0;
}

extern "C" int imoq_place_unserved(int area, int zone, int floor, int block)
{
    return online::place_unserved(area, zone, floor, block) ? 1 : 0;
}

extern "C" int imoq_field_owning(void)
{
    int owner = imoq_field_owner();
    return owner >= 0 && owner == online::self_id() ? 1 : 0;
}

extern "C" int imoq_field_players(int* out, int max)
{
    std::vector<int> v = online::field_players();
    int n = 0;
    for (int id : v) {
        if (id != online::self_id() && n < max) {
            out[n++] = id;
        }
    }
    return n;
}

extern "C" int imoq_field_has(int peer)
{
    std::vector<int> v = online::field_players();
    return std::find(v.begin(), v.end(), peer) != v.end() ? 1 : 0;
}

extern "C" void imoq_serve_place(int on, int area, int zone, int floor, int block, int story, const int* players, int n)
{
    online::serve_place(on != 0, area, zone, floor, block, story, players, n);
}

extern "C" int imoq_server_role(void)
{
    return online::server_role();
}

extern "C" int imoq_assigned(int* area, int* zone, int* floor, int* block, int* server, int* story)
{
    return online::assigned(area, zone, floor, block, server, story) ? 1 : 0;
}

extern "C" void imoq_hp_send(int peer, int hp, int maxhp)
{
    online::send_hp(peer, hp, maxhp);
}

extern "C" int imoq_hp_delta_take(int* peer, int* amount, int* kind)
{
    return online::take_hp_delta(peer, amount, kind) ? 1 : 0;
}

extern "C" void imoq_hp_delta_send(int amount, int kind)
{
    online::send_hp_delta(amount, kind);
}

extern "C" int imoq_hp_server(int* hp, int* maxhp)
{
    return online::server_hp(hp, maxhp);
}

extern "C" void imoq_cond_up_send(int claims, const void* note, int size)
{
    online::send_cond_up(claims, note, (size_t)size);
}

extern "C" int imoq_cond_up_take(int* peer, int* claims, void* note, int size)
{
    return online::take_cond_up(peer, claims, note, (size_t)size) ? 1 : 0;
}

extern "C" void imoq_cond_send(int peer, const void* note, int size)
{
    online::send_cond(peer, note, (size_t)size);
}

extern "C" int imoq_cond_server(void* note, int size)
{
    return online::server_cond(note, (size_t)size);
}

extern "C" void imoq_party_remove(int peer)
{
    online::remove_member(peer);
}

extern "C" void imoq_party_leave(void)
{
    online::leave_party();
}

extern "C" void imoq_player_name(int peer, char* name, int size)
{
    ps2::HostAllocScope host;
    std::snprintf(name, size, "%s", online::player_name(peer).c_str());
}
