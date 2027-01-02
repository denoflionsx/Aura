// The game's online session: see online.h.
#include "net/lobby.h"
#include "net/online.h"
#include "net/looks.h"
#include "net/presence.h"
#include "host/own_server.h"
#include "include/pc_language.h"
#include "include/pc_loc.h"

#include "ps2/memory.h"
#include "ps2/ps2_log.h"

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
#include <set>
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
// by the retired C++ server only).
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
const uint8_t kServerHub = 1, kServerAnyArea = 2, kServerKeeps = 4, kServerStory = 8, kServerSlots = 16, kServerFresh = 32, kServerShow = 64;
// kServerFresh: a new character there must be a New Game's, not one brought from a save (the server
// judges it: --fresh-characters); the character screen says so (Slots::fresh).
// kServerStory (the mmo-server branch, milestone 7d): the server runs every player's story, the
// desktop and towns too. Each game runs none of its own script groups and plays the server's steps
// (its party notes, kMember: net_story.cpp's follow path), and tells it what the story's conditions
// read that only it sees (kStoryFacts), the steps it has played (kStoryDone), its actions
// (kOperate), its answers (kMember kStoryAnswer) and story changes outside events (kStoryInput).
// Server-side saves (docs/server-scripting.md): a server that keeps players' characters says so in
// kServer (kServerKeeps, then its id: 16 bytes, made once and kept in its data folder). kAccount (a
// player to it): their key for that server (16 bytes, made once per server id and kept beside the
// game, server-keys.txt). kCharacter (the server to them): what (1: kCharNew, none yet: they send
// theirs; kCharKept, a part of the one it keeps: part (1), parts (1), bytes; kCharSaved, their save
// was kept; kCharRefused, the reason's text). kCharacterUp (a player to it): what (1: kUpFirst,
// their character the first time; kUpSave, a save; kUpAuto, one their game sends by itself as what
// they have changes: net_saves.cpp), part (1), parts (1), bytes. Saves are the game's
// file layout, in parts of kCharPart: Infection's (PC_SAVE_FILE_SIZE, as servers kept them before
// the four volumes), or the four volumes' slot (PC_SAVE_SLOT_FILE_SIZE) and its extension after it.
const uint8_t kCharNew = 0, kCharKept = 1, kCharSaved = 2, kCharRefused = 3, kUpFirst = 0, kUpSave = 1, kUpAuto = 2, kUpShow = 3;
const size_t kCharPart = 1000, kCharFile = 0x8530, kCharFileMax = 0x8530 + 0x854 + 0x8000; // (ccSaveData.h, savext.h)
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
// The party's field owner (Party::owner, sent in kParty) sends the enemies, drops, circles and
// loot results, and takes the hits on its enemies and the loot requests and choices. Today it is
// always the leader, or an mmo server.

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
    int staff = 0;       // an mmo server's staff (kStaff)
    uint32_t player = 0; // the lasting player id (an mmo server's account), 0 unknown (a player host)
    bool has_info = false;
    InfoMsg info {};
    std::deque<Sample> samples; // oldest first
    uint32_t newest_ms = 0;
    float gap_ms = 50.0f; // the usual time between its states (an mmo server sends far players' less often)
    std::chrono::steady_clock::time_point newest_arrival;
};
std::map<uint8_t, Remote> g_remotes;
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
    uint8_t body;  // port/game/body.cpp kBodies, or a shopkeeper (presence.h IMOQ_NPC_SHOP_BODY)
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
struct NpcIn {
    NpcMsg m;
    int from;
    std::chrono::steady_clock::time_point at;
};
std::map<int, NpcIn> g_npcs_in; // a player: the servers' NPCs, by (server, id)
// Dialogue (milestone 3): kTalk (a player used the action button on a script NPC: its id),
// kDialog (the server: a line or a question for that player: ask id, 0 for a line; the NPC's id;
// its name; the text; the choices), kDialogAnswer (the player: ask id, choice from 1, 0 backed out).
// kRandomizer (mmo/server/src/proto.rs has the messages): the randomizer API's, between the server
// and port/game/randomizer.cpp.
constexpr uint8_t kRandomizer = 64;
struct RandomizerAsk {
    int number = 0;
    std::string names[4]; // the program, the world, the seed, the slot
    int abilities = 0;    // what the save starts with
    std::vector<uint8_t> skip; // the story steps it starts past, as they came
    std::vector<uint8_t> members; // what its members start with, likewise (12 bytes each)
};
std::vector<uint8_t> g_randomizer_members; // the next question's: its number, how many, each member
std::vector<uint8_t> g_randomizer_rules; // the last that came, until randomizer.cpp takes them
std::vector<uint8_t> g_randomizer_stock; // likewise, the save it's for before it; whole once g_randomizer_stock_all bytes long
size_t g_randomizer_stock_all = 0;
std::deque<std::vector<uint8_t>> g_randomizer_gifts; // as they came (randomizer.cpp reads them)
int g_randomizer_on = 0;    // a program follows this player: a new number each time, 0 none
int g_randomizer_count = 0;
int g_randomizer_session = 1; // counts the sessions, for a question left open past its own
std::deque<RandomizerAsk> g_randomizer_asks;
std::deque<std::pair<int, int>> g_own_answers; // this game's own questions answered: tag, choice
std::deque<Dialog> g_dialogs;                               // a player: lines and questions to show
// Items and shops (milestone 4): kInventory (a player's game: what it carries, a (category u8,
// id u16, count u8) for each it has, when that changes), kGiveItem and kTakeItem (the server:
// category, id, count), kShop (the server: the NPC's id, the kind (0 items, 1 equipment, 2 magic)
// and up to 24 (category, id)).
struct ItemOrder {
    int server, category, id, count; // count < 0: take
};
std::deque<ItemOrder> g_item_orders;  // a player: items the server gives or takes
struct ClassOrder {
    int server, cls, ticket;
    std::vector<std::array<int, 3>> cost;
};
std::deque<ClassOrder> g_class_orders; // a player: the class changes the server's scripts ask for
std::deque<Exchange> g_exchanges;      // ... and exchanges
// n of (category u8, id u16, count u8) at q
std::vector<std::array<int, 3>> read_items(const uint8_t* q, size_t n)
{
    std::vector<std::array<int, 3>> v;
    for (size_t i = 0; i < n; i++, q += 4) {
        v.push_back({ q[0], q[1] | q[2] << 8, q[3] });
    }
    return v;
}
struct ShopOrder {
    int server = -1;
    uint16_t npc = 0;
    int kind = 0;
    std::vector<int> items; // (category << 16 | id)
};
std::deque<ShopOrder> g_shop_orders; // a player: shops a server opens

// Server-side saves.
bool g_char_keeps = false;                // the server keeps characters (kServerKeeps)
std::array<uint8_t, 16> g_char_server {}; // ... its id
int g_char_state = 0;                     // 0 none, 1 waiting for it, 2 new (send ours), 3 kept (g_char_file)
int g_char_serial = 0;                    // counts them: another session's, or slot's, is another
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
std::map<int, FieldPlace> g_servers;               // every dedicated server (kServer) and where it runs a field (kServe)
std::map<int, int> g_server_came; // ... which server to come into view each is: a field opened again has the last one's number
int g_servers_came;
std::vector<uint8_t> g_cond_server;                // guest: the server's word on Kite's conditions
uint32_t g_cond_ms;                                // ... when it came
bool g_sp_have = false;                            // guest: the server's word on Kite's SP came (kSp)
int g_sp_server = 0, g_sp_server_max = 0;
uint32_t g_sp_ms;
bool g_hp_have = false;                            // guest: the server's word on Kite's HP came
int g_hp_server = 0, g_hp_server_max = 0;          // ... what it says
uint32_t g_hp_ms;                                  // ... when it came
FieldPlace g_self_place;                           // guest: where Kite is (publish_state)
FieldPlace g_no_instance;                          // a player: the place the hub said no instance can run (kNoInstance)
uint32_t g_no_instance_ms = 0;                     //  ... when it said so
int g_hub_flags = -1;                              // guest: the hub's kServer flags, -1 no hub
std::deque<ChatLine> g_chat;                       // the log
uint64_t g_chat_seq = 0;                           // lines added to it ever (chat_seq)
void log_line(const std::string& name, const std::string& text, bool self, bool tell = false, const std::string& to = "", const char* channel = "all", int staff = 0);
constexpr uint8_t kTell = 41;      // a private line: the type byte, then the text (to one peer; after the server branch's types)
// From an mmo server (docs/wire-protocol.md section 7.7): a chat line from someone out of
// view in the same place [kSaid, player u32, name str8, text str8]; a tell by lasting player id
// [kTellTo, player u32, text str8] to the server, [kTellTo, player u32, name str8, text str8] from
// it (player 0 and "not here": undelivered)
constexpr uint8_t kSaid = 50;
constexpr uint8_t kTellTo = 51;
constexpr uint8_t kMailTo = 53; // mail by lasting player id, to the server (it delivers or keeps it)
constexpr uint8_t kNamed = 54;  // [kNamed, name str8] from an mmo server: the name it shows us by
// Town channels: from the server [kChannels, town i8, channel u8, count u8, players u16 x count,
// total u16, cap u16, why u8] (why: 0 periodic or done, 1 the one asked for was full, 2 kept with
// the party, 3 kept as the wish: not in a town); to it [kChannels, channel u8]
constexpr uint8_t kChannels = 52;
// Character slots (kServerSlots): the server answers kAccount with the account's characters [kSlots,
// count u8, note str8, then each: 0 empty, or 1 (2: a name our menus can't type), name str8, level
// u8, class u8, volume u8, days u16, latest u8]; a choice [kSlotDo, what u8, slot u8, text]; a code
// to link another device [kLinkCode, minutes u8, text]. kCharacter follows once one is chosen.
constexpr uint8_t kSlots = 55;
constexpr uint8_t kSlotDo = 56;
constexpr uint8_t kLinkCode = 57;
constexpr uint8_t kSlotPick = 0, kSlotDelete = 1, kSlotCode = 2, kSlotLink = 3, kSlotList = 4;
bool g_slots_on = false;  // the server has them (kServerSlots)
bool g_slots_fresh = false; // ... and starts new characters fresh (kServerFresh)
bool g_slots_in = false;  // ... and has sent ours
online::Slots g_slots;    // (state is worked out in slots())
int g_slot_want = 0;      // to be chosen as soon as they're in (joined again to change character)
online::Channels g_channels;
online::Channels g_channel_listing; // another town's, asked for at the gate (why 4)
int g_channel_asked = -1; // the channel we last asked for (for its answer's note), -1 none
// Players known by lasting id though out of view (from kSaid and kTellTo, and players who left the
// view): their names, by that id. A tell or mail to them goes by id (kTellTo, kMailTo). Names are
// unique on a server; one player may still have two ids here (a stand-in from before their account
// came, and the account's), and the account's is taken first.
std::map<uint32_t, std::string> g_known_players;
constexpr uint32_t kStandInPlayer = 0x80000000u; // ids from here up: a stand-in, until the account's
void remember_player(uint32_t id, const std::string& name)
{
    if (id != 0 && !name.empty()) {
        g_known_players[id] = name;
    }
}
// The lasting id of a known player by name (case aside), 0 none; shown: the name as known.
uint32_t known_player_id(const std::string& name, std::string* shown)
{
    auto lower = [](std::string v) {
        for (char& c : v) {
            c = (char)std::tolower((unsigned char)c);
        }
        return v;
    };
    uint32_t best = 0;
    for (const auto& [id, n] : g_known_players) {
        if (lower(n) == lower(name) && (best == 0 || (best >= kStandInPlayer && id < kStandInPlayer))) {
            best = id;
            if (shown) {
                *shown = n;
            }
        }
    }
    return best;
}
std::string g_last_sent_to; // the last kTellTo or kMailTo's name, for its failure
// Staff of an mmo server (docs/mmo-admins.md): [kStaff, role u8] from the server for the player it's
// about (from itself: our own), and [kMove, area i8, town i8, zone i32, floor i8, block i8, dungeon
// u8, server i8, pos f32 x 3, keep u8], where Kite is to go (port/game/net_move.cpp). Only an mmo
// server's count: it lets no player send one.
constexpr uint8_t kStaff = 58;
constexpr uint8_t kMove = 59;
// From an mmo server: whom our player blocked. [kBlocked, n u8, n of (name str8, k u8, k of (their
// characters' names) str8)].
constexpr uint8_t kBlocked = 65;
std::vector<std::string> g_blocked;      // the names they were blocked by
std::set<std::string> g_blocked_names;   // every name of theirs, in lower case
std::string lower_case(std::string s)
{
    for (char& c : s) {
        c = (char)std::tolower((unsigned char)c);
    }
    return s;
}
bool is_blocked(const std::string& name)
{
    return !g_blocked_names.empty() && g_blocked_names.count(lower_case(name)) != 0;
}
constexpr uint8_t kPartyChat = 42; // a line to the party: as kTell, to each member (the host relays it as any message to one peer)
// kFieldKinds (the mmo-server branch, docs/mmo-server.md): a player to the server owning its field,
// on starting to follow it: the enemy kinds this field loaded (only those can be shown here), so the
// server knows what it may put in the field. zone i32, floor i8, block i8, the field's width and
// height f32 (it wraps at its edges: player.cpp W2MPos), n u8, then n of (kind i16, animations u16:
// bit a = the kind has animation a, 0-10).
constexpr uint8_t kFieldKinds = 43;
// kSp, kSpDelta (the mmo-server branch, milestone 5a): as kHp and kHpDelta for SP. kSp, the server
// to a player there: [44, sp i16, maxsp i16]. kSpDelta, a player to the server: a change their
// game made, [45, amount i16, kind u8 (IMOQ_SP_*), skill i16].
constexpr uint8_t kSp = 44;
constexpr uint8_t kSpDelta = 45;
// kAi (an mmo server's field): a player's AI party members, to the server, which has its enemies
// choose them too: [60, n, n of 68 bytes] (net_enemies.cpp: send_ai lays them out;
// mmo/server/src/proto.rs parse_ai reads them).
constexpr uint8_t kAi = 60;
// kClass (an mmo server's scripts, player:set_class): [61, class u8, ticket u16], change to that
// class; the player's game answers once it has or can't (body.cpp: PC_BodyFrame): [61, ticket u16,
// result u8 (IMOQ_CLASS_*), how many more bag slots it needs u8]. With a cost, the order goes on:
// [..., n u8, n of (category u8, id u16, count u8)], taken with the change.
constexpr uint8_t kClass = 61;
// kExchange (player:exchange): [63, ticket u16, taken u8, given u8, (category u8, id u16, count u8)
// each], all of it or nothing (net_presence.cpp: server_exchanges); the answer [63, ticket u16,
// result u8 (IMOQ_EXCHANGE_*), how many more bag slots it needs u8]. (62: the Archipelago branch's.)
constexpr uint8_t kExchange = 63;
// kStoryFacts, kStoryDone, kStoryInput (the mmo-server branch, milestone 7d), a player to the
// server running its story: [46, section, ...] (evmng.cpp: PC_StoryFactsSend lays the sections
// out; mmo/server/src/proto.rs reads them), [47, group i16, step i16, played u8], [48, kind u8 (0
// a BBS post, 1 a mail, 2 a news item), a i16, b i16, value i8].
constexpr uint8_t kStoryFacts = 46;
constexpr uint8_t kStoryDone = 47;
constexpr uint8_t kStoryInput = 48;
// kStoryOn (the server to a player): [49, on u8]: it runs their story from now (once it has their
// character: a new one's first save), or no longer.
constexpr uint8_t kStoryOn = 49;
int g_story_host = -1; // guest: the server running our story (kServerStory, kStoryOn), -1 none
bool g_story_server = false; // ... a server that can (kServerStory)
int g_show = 0; // a server that runs our story from a save that stays ours (kServerShow): 1 to be shown it, 2 shown, 3 it answered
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
std::vector<InviteAnswer> g_trade_answers;         // the trades' (request 65), the same way
std::vector<InviteAnswer> g_invite_answers;        // the same as they come, for UI mods (64 at most: none may read them)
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
int g_self_staff = 0;   // our own role there (kStaff)
bool g_move_pending = false;
imoq_move g_move {};
std::string g_server_name; // the name an mmo server shows us by (kNamed: "Kite#2" when "Kite" was taken), "" none
// The name we go by: the server's, else the save's, else fallback.
std::string shown_self(const std::string& fallback)
{
    return !g_server_name.empty() ? g_server_name : g_self_name.empty() ? fallback : g_self_name;
}

void send_to(int peer, const std::vector<uint8_t>& m)
{
    if (g_session) {
        g_session->send((uint8_t)peer, kPresenceChannel, m.data(), m.size(), true);
    }
}

void party_log(const std::string& text);
bool party_full_locked();
int g_party_own; // the game's own members in our party (set_party_own)

// ---- Server-side saves: the server's store and the players' keys ----

} // namespace
} // namespace online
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

std::string clean_text(const std::string& in); // (below)

void slots_reset()
{
    g_slots_on = g_slots_in = g_slots_fresh = false;
    g_slots = online::Slots();
    g_slot_want = 0;
}

void slot_pick_locked(int slot)
{
    g_slots.picked = slot;
    g_char_state = 1;
    g_char_serial++;
    send_to(g_server_peer, { kSlotDo, kSlotPick, (uint8_t)slot });
    ps2_log("[characters] slot %d chosen", slot);
}

// kSlots: the account's characters (a list that doesn't read whole is dropped).
void slots_in(const std::vector<uint8_t>& d)
{
    size_t at = 1;
    bool ok = true;
    auto u8 = [&]() -> int {
        if (at >= d.size()) {
            ok = false;
            return 0;
        }
        return d[at++];
    };
    auto str8 = [&] {
        size_t n = (size_t)u8();
        if (at + n > d.size()) {
            ok = false;
            return std::string();
        }
        std::string s(d.begin() + at, d.begin() + at + n);
        at += n;
        return clean_text(s);
    };
    std::vector<online::Slot> v((size_t)std::min(u8(), 8));
    std::string note = str8();
    for (online::Slot& s : v) {
        int kind = u8();
        if (!kind) {
            continue;
        }
        s.used = true;
        s.typable = kind == 1;
        s.name = str8();
        s.level = u8();
        s.job = u8();
        s.volume = u8();
        s.days = u8();
        s.days |= u8() << 8;
        s.latest = u8() != 0;
    }
    if (!ok) {
        return;
    }
    g_slots.slots = v;
    g_slots.note = note;
    g_slots_in = true;
    if (g_slot_want && g_slot_want <= (int)v.size() && !g_slots.picked) {
        slot_pick_locked(g_slot_want);
    }
    else if (!g_slots.picked) {
        // --slot N: theirs at once, not on the way into The World, so the server hears what is read
        // at the desktop before that (mail, the board)
        const char* own = std::getenv("IMOQ_SLOT");
        int slot = own ? std::atoi(own) : 0;
        if (slot >= 1 && slot <= (int)v.size()) {
            slot_pick_locked(slot);
        }
    }
    g_slot_want = 0;
}

// The field's owner: a dedicated server running the field Kite is in (kServe), else the party's
// (Party::owner, else its leader); -1: none (alone, or no field). On the server, itself while it
// runs a field.
int owner_locked()
{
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
    const std::vector<int>& v = g_party.members;
    return std::find(v.begin(), v.end(), peer) != v.end();
}

// The field's owner: to every player sharing it but itself (the server's players, or the party).
void send_owned(const std::vector<uint8_t>& m, bool reliable = true)
{
    int self = g_session ? (int)g_session->self() : -1;
    for (int id : g_party.members) {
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

void coloured_note(const std::string& text, unsigned colour)
{
    party_log(text);
    if (!g_chat.empty()) {
        g_chat.back().colour = colour;
    }
}

// An mmo server writes a player the receiver doesn't have in view as 0xFE in the fields that name
// players (docs/wire-protocol.md 7.6): -2 as an i8, and kept as -2 here.
const int kOutOfView = -2;

int peer_field(uint8_t v)
{
    return v == 0xFE ? kOutOfView : v;
}

std::string name_of(int peer)
{
    if (peer == kOutOfView) {
        return TR("online.someone", "Someone");
    }
    auto it = g_remotes.find((uint8_t)peer);
    return it != g_remotes.end() ? it->second.name : PC_LocFormat(TR("online.player", "player {0}"), { std::to_string(peer) });
}

void note_invite_answer(int peer, bool accepted, const char* reason)
{
    if (g_invite_answers.size() >= 64) {
        g_invite_answers.erase(g_invite_answers.begin());
    }
    g_invite_answers.push_back({ peer, name_of(peer), accepted, reason });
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
        disband(TR("online.the_partys_leader_left_the_party", "The party's leader left; the party is over."));
        return;
    }
    auto& v = g_party.members;
    auto it = std::find(v.begin(), v.end(), peer);
    if (it == v.end()) {
        return;
    }
    v.erase(it);
    party_log(PC_LocFormat(TR("online.left_the_party", "{0} left the party."), { name_of(peer) }));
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

void log_line(const std::string& name, const std::string& text, bool self, bool tell, const std::string& to, const char* channel, int staff)
{
    ChatLine l;
    l.staff = staff;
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
    return shown_self(TR("online.you", "You"));
}

std::string loot_player_name(int peer)
{
    // Players may share a name (the same save on two copies): this player's own line says so.
    return g_session && peer == (int)g_session->self() ? PC_LocFormat(TR("online.name_you", "{0} (you)"), { self_name() }) : name_of(peer);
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
    if (LootOffer* old = offer_of(id)) {
        if (!old->decided) {
            return; // (the same offer again)
        }
        // another roll's result still shown under this number: each server instance numbers its
        // rolls from 1 (a field's, then a dungeon's), so this is a new roll
        g_offers.erase(g_offers.begin() + (old - g_offers.data()));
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
    static const PC_LocText kChoice[4] = { PC_LOC_AS_IS("-"), TRN("online.need", "need"), TRN("online.greed", "greed"), TRN("online.pass", "pass") };
    std::string text = ev.winner >= 0 || ev.winner == kOutOfView ? PC_LocFormat(TR("online.wins", "{0} wins"), { loot_player_name(ev.winner) }) : std::string(TR("online.nobody_wanted_it", "Nobody wanted it"));
    for (int i = 0; i < ev.n; i++) {
        int c = ev.choices[i] >= 0 && ev.choices[i] <= 3 ? ev.choices[i] : 0;
        text += "\n  " + loot_player_name(ev.players[i]) + ": " + PC_LocUiText(kChoice[c]);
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
            players[i] = peer_field(d[5 + 2 * i]);
            choices[i] = d[6 + 2 * i];
        }
        show_picks(id, players, choices, n);
    }
    else if (kind == 6 && !owning_locked() && peer == owner_locked() && d.size() >= 20) { // opened or used already (mmo-server 6d)
        LootEvent ev;
        ev.kind = 6;
        ev.item = item; // 0 a box, 1 the statue
        std::memcpy(ev.pos, d.data() + 8, 12);
        g_loot_events.push_back(ev);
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
            ev.players[i] = peer_field(d[at]);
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

// Board catch-up when we join: our posts go to the host only. (An mmo server keeps the board and
// sends it at login.)
void bbs_catch_up(int peer)
{
    if (g_session && !g_session->server_run() && peer == net::kHost) {
        send_bbs_all(peer);
    }
}

void on_message(const net::Event& e)
{
    if (e.channel != kPresenceChannel || e.data.empty()) {
        return;
    }
    if (e.data[0] == kChannels && e.peer == net::kHost && g_session && g_session->server_run()) {
        const std::vector<uint8_t>& d = e.data;
        if (d.size() < 4 || d.size() < 4u + 2u * d[3] + 5u) {
            return;
        }
        online::Channels c;
        c.known = true;
        c.town = (int8_t)d[1];
        c.channel = d[2];
        size_t at = 4;
        for (int i = 0; i < d[3]; i++, at += 2) {
            c.players.push_back(d[at] | d[at + 1] << 8);
        }
        c.total = d[at] | d[at + 1] << 8;
        c.cap = d[at + 2] | d[at + 3] << 8;
        int why = d[at + 4];
        if (why == 4) { // (a listing of the town the gate's page asked about, not ours)
            g_channel_listing = c;
            return;
        }
        auto here = [&](const online::Channels& x) {
            return x.channel >= 1 && x.channel <= (int)x.players.size()
                ? PC_LocFormat(TR("online.channel_of_here", "channel {0} of {1} ({2} here)"), { std::to_string(x.channel), std::to_string(x.players.size()), std::to_string(x.players[x.channel - 1]) })
                : PC_LocFormat(TR("online.channel_of", "channel {0} of {1}"), { std::to_string(x.channel), std::to_string(x.players.size()) });
        };
        std::string line;
        if (why == 1) {
            std::string full = g_channel_asked > 0 ? PC_LocFormat(TR("online.channel_is_full", "Channel {0} is full"), { std::to_string(g_channel_asked) }) : std::string(TR("online.that_channel_is_full", "That channel is full"));
            line = c.channel ? PC_LocFormat(TR("online.youre_in", "{0}: you're in {1}."), { full, here(c) }) : full + ".";
        }
        else if (why == 2) {
            line = c.channel ? PC_LocFormat(TR("online.your_party_stays_together_youre_in", "Your party stays together: you're in {0} with them."), { here(c) }) : std::string(TR("online.your_party_stays_together", "Your party stays together."));
        }
        else if (why == 3) {
            line = g_channel_asked == 0 ? std::string(TR("online.youll_go_to_any_channel_with", "You'll go to any channel with room in the next town."))
                                        : PC_LocFormat(TR("online.youll_go_to_channel_in_the", "You'll go to channel {0} in the next town, if it has room."), { std::to_string(std::max(g_channel_asked, 1)) });
        }
        else if (c.channel && (c.town != g_channels.town || c.channel != g_channels.channel)) {
            line = PC_LocFormat(TR("online.town", "Town: {0}."), { here(c) });
        }
        if (!line.empty()) {
            ps2_log("[online] channels: %s", line.c_str());
            log_line("*", line, false);
        }
        if (why != 0 || c.channel != g_channels.channel) {
            g_channel_asked = -1;
        }
        g_channels = c;
        return;
    }
    if (e.data[0] == kNamed && e.peer == net::kHost && g_session && g_session->server_run()) {
        if (e.data.size() >= 2 && e.data.size() >= 2u + e.data[1]) {
            g_server_name = clean(std::string(e.data.begin() + 2, e.data.begin() + 2 + e.data[1])).substr(0, 24);
            ps2_log("[online] the server shows us as %s", g_server_name.c_str());
        }
        return;
    }
    if (e.data[0] == kStaff || e.data[0] == kMove) {
        if (!g_session || !g_session->server_run()) {
            return;
        }
        if (e.data[0] == kStaff && e.data.size() == 2) {
            int role = e.data[1] <= 3 ? e.data[1] : 0;
            (e.peer == net::kHost ? g_self_staff : g_remotes[e.peer].staff) = role;
            ps2_log("[online] %s: staff role %d", e.peer == net::kHost ? "we" : g_remotes[e.peer].name.c_str(), role);
        }
        else if (e.data[0] == kMove && e.peer == net::kHost && e.data.size() == 24) {
            const uint8_t* d = e.data.data();
            imoq_move m {};
            m.area = (int8_t)d[1];
            m.town = (int8_t)d[2];
            int32_t zone;
            std::memcpy(&zone, d + 3, 4);
            m.zone = zone;
            m.floor = (int8_t)d[7];
            m.block = (int8_t)d[8];
            m.dungeon = d[9];
            m.server = (int8_t)d[10];
            std::memcpy(m.pos, d + 11, sizeof m.pos);
            m.keep_party = d[23] != 0;
            bool sane = m.area >= 0 && m.area <= 2 && (m.area != 0 || (m.town >= 0 && m.town < 5)) && (m.area == 0 || zone >= 0) && m.dungeon < 2
                && std::isfinite(m.pos[0]) && std::isfinite(m.pos[1]) && std::isfinite(m.pos[2]);
            if (sane) {
                g_move = m;
                g_move_pending = true;
            }
        }
        return;
    }
    if (e.data[0] == kBlocked) {
        if (e.peer != net::kHost || !g_session || !g_session->server_run()) {
            return;
        }
        size_t at = 1;
        auto byte = [&]() -> size_t { return at < e.data.size() ? e.data[at++] : 0; };
        auto name = [&]() {
            size_t n = std::min(byte(), e.data.size() - std::min(at, e.data.size()));
            std::string s(e.data.begin() + std::min(at, e.data.size()), e.data.begin() + std::min(at, e.data.size()) + n);
            at += n;
            return clean(s);
        };
        g_blocked.clear();
        g_blocked_names.clear();
        for (size_t n = byte(); n > 0; n--) {
            std::string s = name();
            if (!s.empty()) {
                g_blocked.push_back(s);
                g_blocked_names.insert(lower_case(s));
            }
            for (size_t k = byte(); k > 0; k--) {
                g_blocked_names.insert(lower_case(name()));
            }
        }
        g_blocked_names.erase("");
        ps2_log("[online] blocked players: %d", (int)g_blocked.size());
        return;
    }
    if ((e.data[0] == kSaid || e.data[0] == kTellTo) && e.peer == net::kHost && g_session && g_session->server_run()) {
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
        remember_player(player, name);
        int staff = at < e.data.size() && e.data[at] <= 3 ? e.data[at] : 0; // (after the text: a staff member's role)
        if (e.data[0] == kSaid) {
            ps2_log("[chat] %s (out of view): %s", name.c_str(), text.c_str());
            log_line(name, text, false, false, "", "all", staff);
        }
        else if (player == 0) { // (undelivered: "not here", or "no such player" for mail)
            ps2_log("[chat] not delivered to %s: %s", g_last_sent_to.c_str(), text.c_str());
            std::string who = g_last_sent_to.empty() ? std::string(TR("online.that_player", "That player")) : g_last_sent_to;
            log_line("*", text == "not here" ? PC_LocFormat(TR("online.isnt_online", "{0} isn't online."), { who }) : text == "no such player" ? PC_LocFormat(TR("online.no_longer_exists", "{0} no longer exists."), { who }) : text, false);
        }
        else {
            ps2_log("[chat] %s (tell): %s", name.c_str(), text.c_str());
            log_line(name, text, false, true, "", "tell", staff);
        }
        return;
    }
    Remote& r = g_remotes[e.peer];
    // A private line: the log only, no bubble. Type 41 is also the hub's kNoInstance (below): a
    // dedicated server sends no tells, so from one it's that. (The mmo server has no hub: its private
    // lines are words to the player, why it sends them away among them.)
    if (e.data[0] == kTell && (int)e.peer == g_server_peer && (g_slots_on || g_story_server || (g_session && g_session->server_run()))) {
        std::string text = clean(std::string(e.data.begin() + 1, e.data.end()));
        if (!text.empty()) {
            ps2_log("[online] the server: %s", text.c_str());
            party_log(text);
        }
        return;
    }
    if (e.data[0] == kTell && !is_server_locked(e.peer)) {
        std::string text = clean(std::string(e.data.begin() + 1, e.data.end()));
        if (!text.empty()) {
            ps2_log("[chat] %s (tell): %s", r.name.c_str(), text.c_str());
            log_line(r.name, text, false, true, "", "tell", r.staff);
        }
        return;
    }
    if (e.data[0] == kPartyChat) { // (a party line: only from a member of our party; its bubble too)
        bool member = g_party.in && std::find(g_party.members.begin(), g_party.members.end(), (int)e.peer) != g_party.members.end();
        std::string text = clean(std::string(e.data.begin() + 1, e.data.end()));
        if (member && !text.empty()) {
            ps2_log("[chat] %s (party): %s", r.name.c_str(), text.c_str());
            log_line(r.name, text, false, false, "", "party", r.staff);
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
            log_line(r.name, text, false, false, "", "all", r.staff);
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
    case kSp: // the server (mmo-server): Kite's SP as it keeps it
        if (e.peer == owner_locked() && is_server_locked(e.peer) && e.data.size() == 5) {
            int16_t v[2];
            std::memcpy(v, e.data.data() + 1, 4);
            g_sp_server = v[0];
            g_sp_server_max = v[1];
            g_sp_have = true;
            g_sp_ms = now_ms();
        }
        return;
    case kCond: // the server: Kite's conditions as it keeps them
        if (e.peer == owner_locked() && is_server_locked(e.peer) && e.data.size() >= 1 && e.data.size() <= 1 + 256) {
            g_cond_server.assign(e.data.begin() + 1, e.data.end());
            g_cond_ms = now_ms();
        }
        return;
    case kCondUp:
    case kHpDelta:
    case kHeading:
    case kStoryState:
    case kOperate:
    case kAssign:
    case kInventory:
    case kAccount:
    case kCharacterUp:
    case kTalk:
    case kDialogAnswer:
        return; // (a game sends these to a server; none comes to one)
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
    case kGiveItem:
    case kTakeItem:
        if (is_server_locked(e.peer) && e.data.size() == 5 && g_item_orders.size() < 64) {
            int count = e.data[4];
            g_item_orders.push_back({ e.peer, e.data[1], e.data[2] | e.data[3] << 8, e.data[0] == kGiveItem ? count : -count });
        }
        return;
    case kClass:
        if (is_server_locked(e.peer) && e.data.size() >= 4 && e.data[1] <= 5 && g_class_orders.size() < 4) {
            size_t n = e.data.size() > 4 ? e.data[4] : 0;
            if (n > IMOQ_EXCHANGE_ITEMS || (n ? e.data.size() != 5 + n * 4 : e.data.size() != 4)) {
                return;
            }
            g_class_orders.push_back({ e.peer, e.data[1], e.data[2] | e.data[3] << 8, read_items(e.data.data() + 5, n) });
        }
        return;
    case kExchange:
        if (is_server_locked(e.peer) && e.data.size() >= 5 && g_exchanges.size() < 16) {
            size_t t = e.data[3], g = e.data[4];
            if (t > IMOQ_EXCHANGE_ITEMS || g > IMOQ_EXCHANGE_ITEMS || e.data.size() != 5 + (t + g) * 4) {
                return;
            }
            Exchange x;
            x.server = e.peer;
            x.ticket = e.data[1] | e.data[2] << 8;
            x.take = read_items(e.data.data() + 5, t);
            x.give = read_items(e.data.data() + 5 + t * 4, g);
            g_exchanges.push_back(x);
        }
        return;
    case kShop:
        if (is_server_locked(e.peer) && e.data.size() >= 5 && e.data.size() == 5 + (size_t)e.data[4] * 3 && e.data[4] <= 24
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
    case kCharacter:
        if (is_server_locked(e.peer) && e.peer == g_server_peer && e.data.size() >= 2) {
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
                if (g_slots_on && !g_slots_in) { // (no list: the server couldn't read our account)
                    g_slots_in = true;
                    g_slots.note = clean_text(std::string(e.data.begin() + 2, e.data.end()));
                }
                g_char_sent.clear();
                if (g_char_replies.size() < 8) {
                    g_char_replies.emplace_back(2, clean_text(std::string(e.data.begin() + 2, e.data.begin() + std::min<size_t>(e.data.size(), 2 + 150))));
                }
                break;
            }
        }
        return;
    case kSlots:
        if (g_slots_on && (int)e.peer == g_server_peer) {
            slots_in(e.data);
        }
        return;
    case kLinkCode:
        if (g_slots_on && (int)e.peer == g_server_peer && e.data.size() > 2 && e.data.size() <= 22) {
            g_slots.code_minutes = e.data[1];
            g_slots.code = clean_text(std::string(e.data.begin() + 2, e.data.end()));
        }
        return;
    case kDialog:
        // ask u16, npc u16, name (24), text length u16, text, choice count u8, (length u8, text)...,
        // and with any greyed: their bits, u24
        if (is_server_locked(e.peer) && e.data.size() >= 1 + 2 + 2 + 24 + 2 + 1 && g_dialogs.size() < 16) {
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
            size_t n = std::min<size_t>(d[at++], IMOQ_DIALOG_CHOICES);
            for (size_t i = 0; i < n && at < d.size(); i++) {
                size_t l = d[at++];
                if (at + l > d.size()) {
                    return;
                }
                g.choices.push_back(clean_text(std::string(reinterpret_cast<const char*>(&d[at]), l)).substr(0, 15));
                at += l;
            }
            if (at + 3 <= d.size()) {
                g.greyed = d[at] | d[at + 1] << 8 | d[at + 2] << 16;
            }
            g.name = clean_text(g.name);
            g_dialogs.push_back(g);
        }
        return;
    case kRandomizer:
        if ((int)e.peer != g_server_peer || e.data.size() < 3) {
            return;
        }
        if (e.data[1] == 0) {
            g_randomizer_on = e.data[2] ? ++g_randomizer_count : 0;
        }
        else if (e.data[1] == 1 && e.data.size() >= 4 && g_randomizer_asks.size() < 4) {
            RandomizerAsk a;
            a.number = e.data[2] | e.data[3] << 8;
            size_t at = 4;
            for (std::string& name : a.names) {
                const size_t n = at < e.data.size() ? e.data[at++] : 0;
                if (!n || n > 64 || at + n > e.data.size()) {
                    return;
                }
                name.assign(e.data.begin() + at, e.data.begin() + at + n);
                at += n;
            }
            a.abilities = at < e.data.size() ? e.data[at++] : 0;
            a.skip.assign(e.data.begin() + std::min(at, e.data.size()), e.data.end());
            const std::vector<uint8_t>& m = g_randomizer_members;
            if (m.size() > 3 && (m[0] | m[1] << 8) == a.number && m.size() == 3 + m[2] * 12u) {
                a.members.assign(m.begin() + 3, m.end());
            }
            g_randomizer_members.clear();
            a.names[0] = clean_text(a.names[0]); // (shown; the others are kept as they came)
            g_randomizer_asks.push_back(a);
        }
        else if (e.data[1] == 2 && g_randomizer_gifts.size() < 256) {
            g_randomizer_gifts.push_back(e.data);
        }
        else if (e.data[1] == 4) {
            g_randomizer_rules = e.data;
        }
        else if (e.data[1] == 6) {
            g_randomizer_members.assign(e.data.begin() + 2, e.data.end());
        }
        else if (e.data[1] == 5 && e.data.size() >= 10) { // (in parts)
            const size_t from = e.data[6] | e.data[7] << 8;
            if (!from) {
                g_randomizer_stock.assign(e.data.begin() + 2, e.data.begin() + 6);
                g_randomizer_stock_all = 4 + (e.data[8] | e.data[9] << 8);
            }
            if (g_randomizer_stock.size() == 4 + from) {
                g_randomizer_stock.insert(g_randomizer_stock.end(), e.data.begin() + 10, e.data.end());
            }
        }
        else if (e.data[1] == 3 && e.data.size() >= 8) {
            const unsigned colour = e.data[2] | e.data[3] << 8 | e.data[4] << 16 | (unsigned)e.data[5] << 24;
            const size_t n = e.data[6] | e.data[7] << 8;
            if (8 + n <= e.data.size()) {
                coloured_note(std::string(e.data.begin() + 8, e.data.begin() + 8 + n), colour);
            }
        }
        return;
    case kNpc:
        if (is_server_locked(e.peer) && e.data.size() == sizeof(NpcMsg)) {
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
    case kStoryOn:
        if (e.data.size() == 2 && g_story_server && (int)e.peer == g_server_peer) {
            int was = g_story_host;
            g_story_host = e.data[1] ? e.peer : -1;
            g_show = g_show == 2 ? 3 : g_show;
            if (was != g_story_host) {
                ps2_log(g_story_host >= 0 ? "[online] the server runs our story now: this game follows it" : "[online] the server no longer runs our story");
            }
        }
        return;
    case kServer:
        if (!is_server_locked(e.peer)) {
            ps2_log("[online] %s is a dedicated server", r.name.c_str());
            g_servers[e.peer] = FieldPlace();
            g_server_came[e.peer] = ++g_servers_came;
        }
        if (g_server_peer < 0 || e.peer < g_server_peer) {
            g_server_peer = e.peer; // the hub (the host) before its instances
        }
        if (e.data.size() >= 2 && (e.data[1] & kServerHub)) {
            g_hub_flags = e.data[1];
        }
        if (e.data.size() >= 2 && (e.data[1] & kServerStory) && e.peer == g_server_peer) {
            g_story_server = true;
        }
        if (e.data.size() >= 2 && (e.data[1] & kServerShow) && e.peer == g_server_peer && !g_show) {
            g_show = 1; // (it runs our story from our own save: shown as Kite logs in, net_saves.cpp)
        }
        if (e.data.size() >= 18 && (e.data[1] & kServerKeeps) && e.peer == g_server_peer && !g_char_keeps) {
            // It keeps characters: our key for it, and it sends the one it keeps (or asks for ours).
            g_char_keeps = true;
            std::memcpy(g_char_server.data(), &e.data[2], 16);
            g_char_state = 1;
            g_slots_on = (e.data[1] & kServerSlots) != 0;
            g_slots_fresh = (e.data[1] & kServerFresh) != 0;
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
            party_log(PC_LocFormat(TR("online.invites_you_to_their_party", "{0} invites you to their party."), { r.name })); // asked in the party menu (net_party.cpp)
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
            party_log(PC_LocFormat(TR("online.declined", "{0} declined."), { r.name }));
            g_invite_result[e.peer] = 2;
            note_invite_answer(e.peer, false, "declined");
            return;
        }
        if (!g_party.in) { // the first one to join makes us a party
            g_party.in = true;
            g_party.leading = true;
            g_party.leader = g_session->self();
            g_party.members = { g_party.leader };
        }
        if (!g_party.leading || party_full_locked()) {
            send_to(e.peer, { kLeave });
            g_invite_result[e.peer] = 2;
            note_invite_answer(e.peer, false, "party full");
            return;
        }
        g_invite_result[e.peer] = 1;
        note_invite_answer(e.peer, true, "");
        g_party.members.push_back(e.peer);
        party_log(PC_LocFormat(TR("online.joined_the_party", "{0} joined the party."), { r.name }));
        broadcast_party();
        return;
    }
    case kParty: {
        if (e.data.size() < 3 || e.data.size() < 3u + e.data[2]) {
            return;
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
            party_log(PC_LocFormat(TR("online.you_joined_s_party", "You joined {0}'s party."), { r.name }));
        }
        return;
    }
    case kLeave:
        if (g_party.in && !g_party.leading && e.peer == g_party.leader) {
            disband(TR("online.you_are_no_longer_in_the", "You are no longer in the party."));
        }
        else {
            drop_member(e.peer);
        }
        return;
    case kGate:
        if (g_party.in && !g_party.leading && e.peer == g_party.leader && e.data.size() == 1 + 4 * 4) {
            std::memcpy(g_gate, e.data.data() + 1, sizeof g_gate);
            g_gate_pending = true;
            party_log(PC_LocFormat(TR("online.is_gating_out_following", "{0} is gating out: following."), { r.name }));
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
                || (is_server_locked(e.peer) && g_self_place.on && g_servers[e.peer] == g_self_place)
                || (g_story_host >= 0 && (int)e.peer == g_story_host))) {
            if (g_member_notes.size() < 256) {
                g_member_notes.push_back(MemberNote { e.peer, e.data[1], std::vector<uint8_t>(e.data.begin() + 2, e.data.end()) });
            }
        }
        else if (is_server_locked(e.peer)) { // a story's note not for this place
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
            p.thread = PC_ShownText(field(1), kBbsThreadMax, false);
            p.title = PC_ShownText(field(1), kBbsTitleMax, false);
            p.author = clean(field(1));
            p.body = PC_ShownText(field(2), kBbsBodyMax, true);
            load_bbs();
            bool known = p.id.empty() || p.thread.empty();
            for (const BbsPost& q : g_bbs) {
                known = known || q.id == p.id;
            }
            if (!known) {
                g_bbs.push_back(p);
                g_bbs_dirty = true;
                ps2_log("[bbs] %s posted in %s: %s", p.author.c_str(), p.thread.c_str(), p.title.c_str());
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
            m.title = PC_ShownText(field(1), kMailTitleMax, false);
            m.from = clean(field(1));
            m.body = PC_ShownText(field(2), kMailBodyMax, true);
            load_mail();
            g_mail.push_back(m);
            save_mail();
            ps2_log("[mail] from %s: %s", m.from.c_str(), m.title.c_str());
            log_line(m.from, PC_LocFormat(TR("online.sent_you_mail", "sent you mail: {0}"), { m.title }), false);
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
        if (!r.samples.empty() && m.time_ms > r.samples.back().time_ms) {
            float gap = (float)std::min<uint32_t>(m.time_ms - r.samples.back().time_ms, 1000);
            r.gap_ms += (gap - r.gap_ms) * 0.2f;
        }
        r.samples.push_back(s);
        while (r.samples.size() > 16) {
            r.samples.pop_front();
        }
        r.newest_ms = m.time_ms;
        r.newest_arrival = std::chrono::steady_clock::now();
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
    // (twice the usual gap between its states, so one late or lost state doesn't stop it)
    const int64_t delay = std::clamp<int64_t>((int64_t)(r.gap_ms * 2.0f), kDelayMs, 400);
    int64_t target = (int64_t)r.newest_ms - delay + std::chrono::duration_cast<std::chrono::milliseconds>(since).count();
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
    if (!mode || !*mode || !g_session) {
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
    if (std::strcmp(mode, "lead") != 0 || (g_party.in && !g_party.leading) || party_full_locked()) {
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

// This game's story, to a server that runs its event area.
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
            // menu's question), for a test of answering it. IMOQ_TEST_PARTY=lead: this guest
            // invites as the host would (both guests of a dedicated server: mmo-server 6b).
            // IMOQ_TEST_PARTY=lead2: and a second player too (a party of three).
            // IMOQ_TEST_PARTY=join: accepts, never invites, even as the host (a host waiting in
            // town for a runner's leader to join it and invite it).
            // IMOQ_TEST_PARTY=leadfield, field: both gate alone, then the first invites in the field.
            static const char* test_party_env = std::getenv("IMOQ_TEST_PARTY");
            static const bool test_party = test_party_env != nullptr;
            static const bool test_accept = test_party && std::strcmp(test_party_env, "invite") != 0;
            static const bool test_lead = test_party && std::strncmp(test_party_env, "lead", 4) == 0;
            static const size_t test_invites = test_party && std::strcmp(test_party_env, "lead2") == 0 ? 2 : 1;
            static const bool test_field = test_party && std::strcmp(test_party_env, "leadfield") == 0;
            static const bool test_join = test_party && std::strcmp(test_party_env, "join") == 0;
            if (test_party && g_session) {
                static std::vector<int> invited;
                if (g_invite_from >= 0 && test_accept) {
                    send_to(g_invite_from, { kAnswer, 1 });
                    g_lead_story = g_invite_story;
                    g_lead_story_mask = g_invite_story_mask;
                    g_invite_from = -1;
                }
                else if (invited.size() < test_invites && (g_config.own_server || test_lead) && !test_join && (!g_party.in || !invited.empty()) && g_have_info) {
                    // the first player whose record has come (not a server: they send none)
                    for (auto& [peer, r] : g_remotes) {
                        if (test_field && (!g_self_place.on || r.samples.empty() || r.samples.back().state.area == 0)) {
                            continue;
                        }
                        if (r.has_info && !is_server_locked(peer) && std::find(invited.begin(), invited.end(), (int)peer) == invited.end()) {
                            invite_locked(peer);
                            invited.push_back(peer);
                            break;
                        }
                    }
                }
            }
            net::Event e;
            while (g_session && g_session->poll(&e)) {
                switch (e.type) {
                case net::Event::Joined:
                    ps2_log("[online] %s %s (player %d%s)", e.text.c_str(), e.in_view ? "came into view" : "joined", e.peer,
                        e.player ? (", id " + std::to_string(e.player)).c_str() : "");
                    g_remotes[e.peer].name = e.text;
                    g_remotes[e.peer].player = e.player;
                    if (e.peer == 0) {
                        g_host_joined_ms = std::max<uint32_t>(1, now_ms());
                    }
                    bbs_catch_up(e.peer); // and catch up with the board
                    looks::on_joined(g_session, e.peer); // and learn which looks we share
                    if (g_have_info) { // newcomers learn our look
                        g_session->send(e.peer, kPresenceChannel, &g_info, sizeof g_info, true);
                    }
                    break;
                case net::Event::Left:
                    ps2_log("[online] player %d left%s%s", e.peer, e.text.empty() ? "" : ": ", e.text.c_str());
                    if (e.in_view && g_remotes.count(e.peer)) {
                        // (still in the session: a tell can still reach them by lasting id)
                        remember_player(g_remotes[e.peer].player, g_remotes[e.peer].name);
                    }
                    drop_member(e.peer);
                    if (auto it = std::find(g_invited.begin(), g_invited.end(), (int)e.peer); it != g_invited.end()) {
                        g_invited.erase(it); // (asked, and gone before answering)
                        g_invite_result[e.peer] = 2;
                        note_invite_answer(e.peer, false, "left");
                    }
                    looks::on_left(e.peer);
                    if (g_invite_from == e.peer) {
                        g_invite_from = -1;
                    }
                    g_remotes.erase(e.peer);
                    g_servers.erase(e.peer);
                    for (auto it = g_npcs_in.begin(); it != g_npcs_in.end();) {
                        it = it->second.from == e.peer ? g_npcs_in.erase(it) : std::next(it);
                    }
                    if (g_server_peer == e.peer) {
                        if (g_char_keeps) { // (the server that keeps our character: gone)
                            g_char_keeps = false;
                            g_char_state = 0;
                            slots_reset();
                        }
                        g_server_peer = g_servers.empty() ? -1 : g_servers.begin()->first;
                    }
                    break;
                case net::Event::Failed:
                    ps2_log("[online] session ended: %s", e.text.c_str());
                    g_failed = e.text;
                    party_log(PC_LocFormat(TR("online.the_online_session_ended", "The online session ended: {0}."), { PC_LocGameToUi(e.text) })); // (else only the F4 window says so)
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
        }
        if (periodic) {
            ps2::HostAllocScope host;
            std::lock_guard<std::mutex> lock(g_mutex);
            auto_party();
            if (g_bbs_dirty) { // (once per batch, not per post)
                g_bbs_dirty = false;
                save_bbs();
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

static void end_session();

bool start(const net::Config& config_in)
{
    end_session();
    if (!config_in.own_server) {
        host::own_server_stop();
    }
    ps2::HostAllocScope host;
    const net::Config& config = config_in;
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
    if (!config.lobby_session) {
        if (config.address.find("://") != std::string::npos) { // (a browser's ws:// URL holds its own port)
            ps2_log("[online] joining %s as %s", config.address.c_str(), config.name.c_str());
        }
        else {
            ps2_log("[online] joining %s:%u as %s", config.address.c_str(), config.port, config.name.c_str());
        }
    }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_session = s;
        g_config = config;
        g_failed.clear();
    }
    g_quit = false;
    g_pump = std::thread(pump);
    return true;
}

void stop()
{
    end_session();
    host::own_server_stop(); // (after the goodbye: the others hear it from the server)
}

static void end_session()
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
    g_blocked.clear();
    g_blocked_names.clear();
    g_server_name.clear();
    g_self_staff = 0;
    g_move_pending = false;
    g_channels = online::Channels();
    g_channel_listing = online::Channels();
    g_channel_asked = -1;
    g_server_peer = -1;
    g_story_host = -1;
    g_story_server = false;
    g_show = 0;
    g_randomizer_on = 0;
    g_randomizer_session++;
    g_randomizer_asks.clear();
    g_randomizer_gifts.clear();
    g_randomizer_members.clear();
    g_randomizer_rules.clear();
    g_randomizer_stock.clear();
    g_servers.clear();
    g_char_keeps = false;
    slots_reset();
    g_char_state = 0;
    g_char_serial++;
    g_char_in.clear();
    g_char_sent.clear();
    g_host_joined_ms = 0;
    g_hub_flags = -1;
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
    g_hp_have = false;
    g_sp_have = false;
    g_cond_server.clear();
    g_trade_events.clear();
    g_loot_events.clear();
    g_offers.clear();
}

Shown shown()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    Shown s;
    s.on = g_session && g_session->connected();
    if (s.on) {
        s.server = g_config.listed_server;
        s.session = s.server.empty() ? 0 : g_config.lobby_session;
        s.party = g_party.in && g_party.members.size() > 1 ? (int)g_party.members.size() : 0;
    }
    return s;
}

// The public lobby: the one the game uses unless told otherwise. Another may be someone's own, its
// servers' names not for everyone.
std::string public_lobby_address()
{
    ps2::HostAllocScope host;
    std::string known = net::kPublicLobby;
#if IMOQ_TEST_SWITCHES
    // IMOQ_TEST_PUBLIC_LOBBY=ADDR: takes that one for it (the Discord status's tests).
    if (const char* test = std::getenv("IMOQ_TEST_PUBLIC_LOBBY"); test && *test) {
        known = test;
    }
#endif
    return known;
}

static bool public_lobby(const std::string& lobby)
{
    const std::string known = public_lobby_address();
    return lobby == known || lobby == known + ":" + std::to_string(net::kLobbyPort);
}

Status status()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    Status st;
    st.active = g_session != nullptr || !g_failed.empty();
    st.own_server = g_config.own_server;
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
        st.quiet_ms = g_session->quiet_ms();
        st.timeout_ms = g_session->timeout_ms();
        st.mods = g_session->mods();
    }
    return st;
}

void mods_get()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_session) {
        g_session->mods_get();
    }
}

std::vector<uint8_t> mods_take()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_session ? g_session->mods_take() : std::vector<uint8_t>();
}

void mods_refuse(const std::string& why)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_session) {
        g_session->mods_refuse(why);
    }
}

net::Config session_config()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_config;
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
    if (g.own) {
        g_own_answers.emplace_back(g.own, choice == 1 ? 1 : 0);
        return;
    }
    if (g.ask && g_session) {
        uint8_t m[4] = { kDialogAnswer, (uint8_t)g.ask, (uint8_t)(g.ask >> 8), (uint8_t)std::clamp(choice, 0, (int)g.choices.size()) };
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

bool take_class_order(int* server, int* cls, int* ticket, std::vector<std::array<int, 3>>* cost)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_class_orders.empty()) {
        return false;
    }
    ClassOrder o = g_class_orders.front();
    g_class_orders.pop_front();
    *server = o.server;
    *cls = o.cls;
    *ticket = o.ticket;
    *cost = o.cost;
    return true;
}

bool take_exchange(Exchange* out)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_exchanges.empty()) {
        return false;
    }
    *out = g_exchanges.front();
    g_exchanges.pop_front();
    return true;
}

void exchange_answer(int server, int ticket, int result, int need)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_session && is_server_locked(server)) {
        uint8_t m[5] = { kExchange, (uint8_t)ticket, (uint8_t)(ticket >> 8), (uint8_t)result, (uint8_t)std::clamp(need, 0, 255) };
        g_session->send((uint8_t)server, kPresenceChannel, m, sizeof m, true);
    }
}

void class_answer(int server, int ticket, int result, int need)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_session && is_server_locked(server)) {
        uint8_t m[5] = { kClass, (uint8_t)ticket, (uint8_t)(ticket >> 8), (uint8_t)result, (uint8_t)std::clamp(need, 0, 255) };
        g_session->send((uint8_t)server, kPresenceChannel, m, sizeof m, true);
    }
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
        o.body = m.body < 18 || (m.body >= IMOQ_NPC_SHOP_BODY && m.body < IMOQ_NPC_SHOP_BODY + IMOQ_NPC_SHOP_BODIES) ? m.body : 0;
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

void set_defaults(const net::Config& config)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_defaults = config;
}

int character_state()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || !g_failed.empty()) {
        return 0; // (an instance plays no character of its own)
    }
    if (g_slots_on && !g_slots.picked) {
        return 4; // (a character is to be chosen first)
    }
    if (g_char_state == 0 && (g_host_joined_ms == 0 || now_ms() - g_host_joined_ms < 1500)) {
        return 1; // (joining: whether the host keeps characters isn't known yet)
    }
    return g_char_state;
}

int character_serial()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_char_serial;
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

bool character_send(bool first, bool quiet, const std::vector<uint8_t>& file)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || !g_char_keeps || g_server_peer < 0 || !char_size_ok(file.size())) {
        return false;
    }
    g_char_sent = file;
    send_parts(g_server_peer, kCharacterUp, first ? kUpFirst : quiet ? kUpAuto : kUpSave, file);
    return true;
}

int character_show_state()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_session && g_failed.empty() ? g_show : 0;
}

bool character_show(bool changed, const std::vector<uint8_t>& file)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || !g_show || g_server_peer < 0 || !char_size_ok(file.size())) {
        return false;
    }
    if (!changed) {
        g_show = 2;
    }
    send_parts(g_server_peer, kCharacterUp, changed ? kUpAuto : kUpShow, file);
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

Slots slots()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    Slots s = g_slots;
    if (!g_session || !g_failed.empty()) {
        return Slots();
    }
    s.fresh = g_slots_fresh;
    s.state = g_slots_on ? (g_slots.picked ? 3 : g_slots_in ? 2 : 1)
        : g_server_peer < 0 && (g_host_joined_ms == 0 || now_ms() - g_host_joined_ms < 1500) ? 1 : 0;
    return s;
}

bool slot_pick(int slot)
{
    net::Config again;
    {
        ps2::HostAllocScope host;
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!g_session || !g_slots_in || slot < 1 || slot > (int)g_slots.slots.size()) {
            return false;
        }
        if (!g_slots.picked) {
            slot_pick_locked(slot);
            return true;
        }
        if (g_slots.picked == slot) {
            return true;
        }
        again = g_config;
    }
    // (a character is a session's: another one joins again, and is chosen as the list comes)
    if (!start(again)) {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_slot_want = slot;
    return true;
}

bool slot_auto()
{
    Slots s = slots();
    if (s.state != 2 || s.slots.empty()) {
        return false;
    }
    const char* v = std::getenv("IMOQ_SLOT"); // (--slot)
    int slot = v ? std::atoi(v) : 0;
    if (slot < 1 || slot > (int)s.slots.size()) {
        slot = 0;
        for (size_t i = 0; i < s.slots.size(); i++) {
            if (s.slots[i].latest) {
                slot = (int)i + 1;
            }
        }
        for (size_t i = 0; i < s.slots.size() && !slot; i++) {
            if (!s.slots[i].used) {
                slot = (int)i + 1;
            }
        }
    }
    return slot > 0 && slot_pick(slot);
}

static bool slot_do(uint8_t what, int slot, const std::string& text)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || !g_slots_in || (g_slots.picked && what != kSlotList) || g_server_peer < 0) {
        return false;
    }
    g_slots.note.clear();
    std::vector<uint8_t> m = { kSlotDo, what, (uint8_t)slot };
    m.insert(m.end(), text.begin(), text.begin() + std::min<size_t>(text.size(), 60));
    send_to(g_server_peer, m);
    return true;
}

bool slot_delete(int slot, const std::string& name)
{
    return slot_do(kSlotDelete, slot, name);
}

bool slot_list()
{
    return slot_do(kSlotList, 0, std::string());
}

bool slot_code()
{
    return slot_do(kSlotCode, 0, std::string());
}

bool slot_link(const std::string& code)
{
    return slot_do(kSlotLink, 0, code);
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

static std::atomic<bool> g_can_host { true };

bool can_host()
{
    return g_can_host;
}

bool host_session()
{
    // A server of our own runs the session, and this game is its first guest (docs/online.md).
    if (!g_can_host) {
        ps2_log("[host] not from a field or dungeon: hosting starts from a town");
        return false;
    }
    net::Config c = defaults();
    c.lobby_session = 0;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!g_self_name.empty()) {
            c.name = g_self_name;
        }
    }
    end_session();
    std::string why;
    if (!host::own_server_start(c.port, c.name, c.lobby, &why)) {
        ps2_log("[host] couldn't host: %s", why.c_str());
        return false;
    }
    c.own_server = true;
    c.address = "127.0.0.1";
    c.join_timeout_ms = 60000; // (its first start reads the game's data: a few seconds, more on a slow disk)
    return start(c);
}

static bool join_session(const net::LobbySession& s, net::Config c)
{
    c.listed_server = s.server && public_lobby(c.lobby) ? s.name : std::string();
#ifdef __EMSCRIPTEN__
    // The browser has no UDP to be introduced through the lobby: it joins the session's WebSocket.
    if (s.ws.empty()) {
        ps2_log("[online] %s's session takes no browser players", s.name.c_str());
        return false;
    }
    c.lobby_session = 0;
    c.address = s.ws;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!g_self_name.empty()) {
            c.name = g_self_name;
        }
    }
    ps2_log("[online] joining %s's session at %s", s.name.c_str(), s.ws.c_str());
    return start(c);
#endif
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

bool join_lobby_session(const net::LobbySession& s)
{
    return join_session(s, defaults());
}

bool join_public_session(const net::LobbySession& s)
{
    net::Config c = defaults();
    c.lobby = public_lobby_address();
    return join_session(s, c);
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
    InfoMsg m {};
    m.type = kInfo;
    m.body = (uint8_t)body;
    std::memcpy(m.look, look, sizeof m.look);
    m.job = (int8_t)job;
    m.weapon = (int16_t)weapon;
    m.level = (int16_t)level;
    m.maxhp = (int16_t)maxhp;
    m.maxsp = (int16_t)maxsp;
    if (const char* t = std::getenv("IMOQ_TEST_P4_NAME"); t && *t) {
        name = t; // (a test aid: two copies of one save, told apart)
    }
    std::snprintf(m.name, sizeof m.name, "%s", name ? clean(name).c_str() : "");
    if (elm) {
        std::memcpy(m.elm, elm, sizeof m.elm);
    }
    if (equip) {
        std::memcpy(m.equip, equip, sizeof m.equip);
    }
    g_self_name = m.name;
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
    if (!g_session) {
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
    if (g_session && g_session->server_run() && text[0] == '/') {
        // A command for the server (its staff's: docs/mmo-admins.md, "Staff"): to it alone, with no
        // bubble. The server decides who may; its answer comes as its private lines.
        std::vector<uint8_t> m = { kChat };
        m.insert(m.end(), text.begin(), text.end());
        g_session->send(net::kHost, kPresenceChannel, m.data(), m.size(), true);
        ps2_log("[chat] to the server: %s", text.c_str());
        log_line("*", text, true);
        return;
    }
    if (g_session) {
        std::vector<uint8_t> m;
        m.push_back(kChat);
        m.insert(m.end(), text.begin(), text.end());
        g_session->send(net::kBroadcast, kPresenceChannel, m.data(), m.size(), true);
    }
    log_line(shown_self(g_config.name), text, true, false, "", "all", g_self_staff);
    if (bubble) {
        g_bubbles.emplace_back(-1, text);
        while (g_bubbles.size() > 16) {
            g_bubbles.pop_front();
        }
    }
}

const char* say_party(const std::string& raw, bool bubble)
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
    log_line(shown_self(g_config.name), text, true, false, "", "party", g_self_staff);
    if (!bubble) {
        return nullptr;
    }
    g_bubbles.emplace_back(-1, text); // (over our own Kite: the members see it on theirs)
    while (g_bubbles.size() > 16) {
        g_bubbles.pop_front();
    }
    return nullptr;
}

Channels channels()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_channels;
}

bool request_channel(int n)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || !g_session->server_run() || n < 0 || n > 255) {
        return false;
    }
    uint8_t m[2] = { kChannels, (uint8_t)n };
    g_session->send(net::kHost, kPresenceChannel, m, sizeof m, true);
    g_channel_asked = n;
    ps2_log("[online] asked for channel %d", n);
    return true;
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
    std::string self = shown_self(g_config.name);
    int peer = -1;
    std::string shown;
    for (const auto& [id, r] : g_remotes) { // (another player first: one may share our name)
        if (peer < 0 && !r.name.empty() && lower(r.name) == lower(name)) {
            peer = id;
            shown = r.name;
        }
    }
    if (peer < 0 && lower(name) != lower(self) && g_session->server_run()) {
        // An mmo server: someone out of view, by lasting id, if we've heard of them
        std::string known;
        if (uint32_t id = known_player_id(name, &known)) {
            std::string t = text.substr(0, 255);
            std::vector<uint8_t> m = { kTellTo };
            m.insert(m.end(), (const uint8_t*)&id, (const uint8_t*)&id + 4);
            m.push_back((uint8_t)t.size());
            m.insert(m.end(), t.begin(), t.end());
            g_session->send(net::kHost, kPresenceChannel, m.data(), m.size(), true);
            g_last_sent_to = known;
            log_line(self, text, true, true, known, "tell", g_self_staff);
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
    log_line(self, text, true, true, shown, "tell", g_self_staff);
    return nullptr;
}

Party party()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_party;
}

// The field's loaded enemy kinds to its owner, when that is a server (kFieldKinds), with what the
// player's story makes of the field's layout (story: crisis in bit 0, isHacked in bits 4-7). In a
// dungeon (volume >= 0), the volume and which of the field's dungeons, which its layout needs.
bool field_kinds(int zone, int floor, int block, float width, float height, const short* kinds, int n, int story, int volume, int dungeon)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    int to = owner_locked();
    if (to < 0 || !is_server_locked(to) || n < 0 || n > 255) {
        return false;
    }
    std::vector<uint8_t> m(1 + 4 + 1 + 1 + 8 + 1 + 4 * (size_t)n + 1);
    m[0] = kFieldKinds;
    std::memcpy(m.data() + 1, &zone, 4);
    m[5] = (uint8_t)(int8_t)floor;
    m[6] = (uint8_t)(int8_t)block;
    std::memcpy(m.data() + 7, &width, 4);
    std::memcpy(m.data() + 11, &height, 4);
    m[15] = (uint8_t)n;
    std::memcpy(m.data() + 16, kinds, 4 * (size_t)n);
    m[16 + 4 * (size_t)n] = (uint8_t)story;
    if (volume >= 0) {
        m.push_back((uint8_t)volume);
        m.push_back((uint8_t)dungeon);
    }
    send_to(to, m);
    return true;
}

bool owner_is_server()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    int o = owner_locked();
    return o >= 0 && is_server_locked(o);
}

int field_owner()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return owner_locked();
}

int field_owner_came()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_server_came.find(owner_locked());
    return it != g_server_came.end() ? it->second : 0;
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
    if (!g_session) {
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
    if (!g_session || g_hub_flags < 0 || size <= 0 || story_peer_locked() != (int)g_session->self()) {
        return; // (only a party's leader, or a player alone, has a story to send)
    }
    const uint8_t* b = static_cast<const uint8_t*>(data);
    send_story_bytes(net::kHost, story_peer_locked(), std::vector<uint8_t>(b, b + size));
}

bool story_leading()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_session && g_story_host >= 0) {
        return true; // (every game tells the server running the story; it heeds the story's owner's)
    }
    if (!g_session || !g_self_place.on || g_self_place.story != (int)g_session->self()) {
        return false;
    }
    int o = owner_locked();
    return o >= 0 && is_server_locked(o);
}

void operate_send(int num, int type, int code, const float* pos)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    int o = g_story_host >= 0 ? g_story_host : owner_locked();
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
    return g_party.members;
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

void set_party_own(int n)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_party_own = n;
}

bool party_full()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return party_full_locked();
}

namespace {
bool party_full_locked()
{
    return (g_party.in ? (int)g_party.members.size() : 1) + g_party_own >= kPartyMax;
}

void invite_locked(int peer)
{
    if (!g_session || (g_party.in && !g_party.leading)) {
        return;
    }
    if (party_full_locked()) {
        party_log(TR("online.your_party_is_full", "Your party is full: the game's own characters in it count too."));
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
    party_log(PC_LocFormat(TR("online.you_invited", "You invited {0}."), { name_of(peer) }));
}
} // namespace

std::vector<InviteAnswer> take_trade_answers()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    std::vector<InviteAnswer> out;
    out.swap(g_trade_answers);
    return out;
}

std::vector<InviteAnswer> take_invite_answers()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    std::vector<InviteAnswer> out;
    out.swap(g_invite_answers);
    return out;
}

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
        party_log(PC_LocFormat(TR("online.you_declined_s_invitation", "You declined {0}'s invitation."), { name_of(g_invite_from) }));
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
    disband(g_party.leading ? TR("online.you_broke_up_the_party", "You broke up the party.") : TR("online.you_left_the_party", "You left the party."));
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
    party_log(TR("online.gating_out_with_the_party", "Gating out with the party."));
}

const char* staff_tag(int staff)
{
    static const char* const kTags[4] = { "", "[MOD] ", "[GM] ", "[ADMIN] " };
    return kTags[staff >= 0 && staff <= 3 ? staff : 0];
}

bool take_move(imoq_move* m)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_move_pending) {
        return false;
    }
    g_move_pending = false;
    *m = g_move;
    return true;
}

int player_staff(int peer)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_remotes.find((uint8_t)peer);
    return peer >= 0 && peer < 256 && it != g_remotes.end() ? it->second.staff : 0;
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
    if (!g_session || !owning_locked() || (g_party.members.size() < 2)) {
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

// A player in a server's field (mmo-server): a change to Kite's SP the server didn't make, to it.
void send_sp_delta(int amount, int kind, int skill)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    int owner = owner_locked();
    if (!g_session || owner < 0 || !is_server_locked(owner)) {
        return;
    }
    int16_t v = (int16_t)(amount > 32767 ? 32767 : amount < -32768 ? -32768 : amount);
    int16_t sk = (int16_t)skill;
    std::vector<uint8_t> m(1 + 2 + 1 + 2);
    m[0] = kSpDelta;
    std::memcpy(m.data() + 1, &v, 2);
    m[3] = (uint8_t)kind;
    std::memcpy(m.data() + 4, &sk, 2);
    send_to(owner, m);
}

// A player in a mmo server's field: their AI party members (kAi: n of them, laid out).
void send_ai(const void* members, int n, int size)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    int owner = owner_locked();
    if (!g_session || owner < 0 || !is_server_locked(owner) || n < 0 || size < 0 || size > 512) {
        return;
    }
    std::vector<uint8_t> m(2 + (size_t)size);
    m[0] = kAi;
    m[1] = (uint8_t)n;
    if (size) {
        std::memcpy(m.data() + 2, members, (size_t)size);
    }
    send_to(owner, m);
}

// ... Kite's SP as the server keeps it, and how long ago that came (-1: it hasn't).
int server_sp(int* sp, int* maxsp)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    int owner = owner_locked();
    if (!g_sp_have || owner < 0 || !is_server_locked(owner)) {
        return -1;
    }
    *sp = g_sp_server;
    *maxsp = g_sp_server_max;
    return (int)(now_ms() - g_sp_ms);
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
    if (g_story_host >= 0) { // (the server running our story: mmo-server 7d)
        send_to(g_story_host, m);
        return;
    }
    int o = owner_locked();
    if (o >= 0 && is_server_locked(o)) {
        send_to(o, m);
    }
}

// The server running our story (mmo-server 7d): what our game tells it.
int story_host()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_session ? g_story_host : -1;
}

void story_send(const std::vector<uint8_t>& m)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_session && g_story_host >= 0 && m.size() <= net::kMaxMessage) {
        send_to(g_story_host, m);
    }
}

int story_server()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || g_hub_flags < 0 || !(g_hub_flags & kServerAnyArea) || !g_self_place.on || g_self_place.story < 0) {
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
    if (r.players.size() == 1) { // alone there, or with AI members only: nothing to ask, it's theirs
        int one = r.players[0];
        if (one == (int)g_session->self()) {
            LootEvent ev;
            ev.kind = 6;
            ev.item = 4; // (their copy of the box opens)
            std::memcpy(ev.pos, pos, 12);
            g_loot_events.push_back(ev);
        }
        else {
            std::vector<uint8_t> open = { kLoot, 6, 0, 0, 4, 0, 0, 0 };
            open.insert(open.end(), (const uint8_t*)pos, (const uint8_t*)pos + 12);
            send_to(one, open);
        }
        r.choices[one] = 1;
        decide(r);
        return;
    }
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

// A dungeon statue used here (the field's owner, a server, draws its items and rolls for them:
// mmo-server 6d).
void statue_used(const float* pos, const int* items, int n)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (owner_locked() < 0 || owning_locked() || n < 0 || n > 3) {
        return;
    }
    std::vector<uint8_t> m = { kLoot, 7, 0, 0, 0, 0, 0, 0 };
    m.insert(m.end(), (const uint8_t*)pos, (const uint8_t*)pos + 12);
    m.push_back((uint8_t)n);
    for (int i = 0; i < n; i++) {
        int32_t v = items[i];
        m.insert(m.end(), (uint8_t*)&v, (uint8_t*)&v + 4);
    }
    send_to(owner_locked(), m);
}

// A breakable broken here gave item (the field's owner, a server, counts it: mmo-server 6f).
void broke(const float* pos, int item)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (owner_locked() < 0 || owning_locked()) {
        return;
    }
    std::vector<uint8_t> m = { kLoot, 8, 0, 0 };
    int32_t v = item;
    m.insert(m.end(), (uint8_t*)&v, (uint8_t*)&v + 4);
    m.insert(m.end(), (const uint8_t*)pos, (const uint8_t*)pos + 12);
    send_to(owner_locked(), m);
}

// Grunty food picked up here (kLoot 10), and a Spring of Myst's gift for an item thrown in
// (kLoot 11): items an mmo server's bag check needs a source for.
static void loot_item_note(uint8_t kind, const float* pos, int item, const int* extra)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (owner_locked() < 0 || owning_locked()) {
        return;
    }
    std::vector<uint8_t> m = { kLoot, kind, 0, 0 };
    int32_t v = item;
    m.insert(m.end(), (uint8_t*)&v, (uint8_t*)&v + 4);
    m.insert(m.end(), (const uint8_t*)pos, (const uint8_t*)pos + 12);
    if (extra) {
        int32_t x = *extra;
        m.insert(m.end(), (uint8_t*)&x, (uint8_t*)&x + 4);
    }
    send_to(owner_locked(), m);
}

// A Zeit Statue used here, frames after leaving town, and the prizes its menu gave (mmo-server 6f).
void time_idol(const float* pos, int frames, const int* items, int n)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (owner_locked() < 0 || owning_locked() || n < 0 || n > 5) {
        return;
    }
    std::vector<uint8_t> m = { kLoot, 9, 0, 0 };
    int32_t f = frames;
    m.insert(m.end(), (uint8_t*)&f, (uint8_t*)&f + 4);
    m.insert(m.end(), (const uint8_t*)pos, (const uint8_t*)pos + 12);
    m.push_back((uint8_t)n);
    for (int i = 0; i < n; i++) {
        int32_t v = items[i];
        m.insert(m.end(), (uint8_t*)&v, (uint8_t*)&v + 4);
    }
    send_to(owner_locked(), m);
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
        // A result is shown for a while; an offer whose result never came (the leader left, or we
        // left the field it was in) goes soon after its time.
        if ((o.decided && age > std::chrono::seconds(8)) || (!o.decided && age > std::chrono::seconds(kLootSeconds + 3))) {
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

std::vector<std::string> known_players()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    std::vector<std::string> out;
    if (!g_session || !g_session->server_run()) {
        return out;
    }
    for (const auto& [player, name] : g_known_players) {
        bool seen = false; // (in view, or listed already under its other id)
        for (const auto& [id, r] : g_remotes) {
            seen = seen || (r.player != 0 && r.player == player) || r.name == name;
        }
        for (const std::string& o : out) {
            seen = seen || o == name;
        }
        if (!seen) {
            out.push_back(name);
        }
    }
    return out;
}

bool send_mail_known(const std::string& name, const std::string& title, const std::string& body)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    std::string known;
    uint32_t id = known_player_id(name, &known);
    if (!g_session || !g_session->server_run() || id == 0) {
        return false;
    }
    // [kMailTo, player u32, face u8, title str8, body_len u16, body] (docs/wire-protocol.md 7.7)
    std::string t = PC_ShownText(title, kMailTitleMax, false);
    std::string b = PC_ShownText(body, kMailBodyMax, true);
    std::vector<uint8_t> m = { kMailTo };
    m.insert(m.end(), (const uint8_t*)&id, (const uint8_t*)&id + 4);
    m.push_back((uint8_t)(g_have_info ? g_info.body : 0));
    m.push_back((uint8_t)t.size());
    m.insert(m.end(), t.begin(), t.end());
    m.push_back((uint8_t)(b.size() & 0xFF));
    m.push_back((uint8_t)(b.size() >> 8));
    m.insert(m.end(), b.begin(), b.end());
    g_session->send(net::kHost, kPresenceChannel, m.data(), m.size(), true);
    g_last_sent_to = known;
    ps2_log("[mail] sent through the server to %s (id %u): %s", known.c_str(), id, t.c_str());
    return true;
}

// Test aid (IMOQ_TEST_P4): lines and mail sent at set frames of the game, so the server-run
// session's chat, tells and mail can be tried unattended. "FRAME:say:TEXT",
// "FRAME:tell:NAME:TEXT", "FRAME:mail:NAME:TITLE:BODY", "FRAME:channel:N", separated by ';'. The log says what
// each did ("[p4test]").
extern "C" void imoq_test_p4_frame(int frame)
{
    static const char* spec = std::getenv("IMOQ_TEST_P4");
    if (!spec || !*spec) {
        return;
    }
    std::string all = spec;
    size_t at = 0;
    while (at <= all.size()) {
        size_t end = all.find(';', at);
        std::string item = all.substr(at, end == std::string::npos ? std::string::npos : end - at);
        at = end == std::string::npos ? all.size() + 1 : end + 1;
        std::vector<std::string> f;
        for (size_t p = 0;;) {
            size_t c = item.find(':', p);
            if (f.size() >= 4 || c == std::string::npos) {
                f.push_back(item.substr(p));
                break;
            }
            f.push_back(item.substr(p, c - p));
            p = c + 1;
        }
        if (f.size() < 3 || std::atoi(f[0].c_str()) != frame) {
            continue;
        }
        if (f[1] == "say") {
            say(f[2], true);
            ps2_log("[p4test] said: %s", f[2].c_str());
        }
        else if (f[1] == "tell" && f.size() >= 4) {
            const char* why = tell(f[2], f[3]);
            ps2_log("[p4test] tell to %s: %s", f[2].c_str(), why ? why : "sent");
        }
        else if (f[1] == "channel") { // FRAME:channel:N (0 any, or one past the last: a new one)
            bool ok = request_channel(std::atoi(f[2].c_str()));
            ps2_log("[p4test] channel %s: %s", f[2].c_str(), ok ? "asked" : "not server-run");
        }
        else if (f[1] == "mail" && f.size() >= 5) {
            bool ok = send_mail_known(f[2], f[3], f[4]);
            ps2_log("[p4test] mail to %s: %s", f[2].c_str(), ok ? "sent" : "not sent (not known, or not server-run)");
        }
    }
}

bool send_mail(int peer, const std::string& title, const std::string& body)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_session || g_remotes.find((uint8_t)peer) == g_remotes.end()) {
        return false;
    }
    std::string t = PC_ShownText(title, kMailTitleMax, false), from = shown_self("Player");
    std::string b = PC_ShownText(body, kMailBodyMax, true);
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
    p.author = shown_self("Player");
    p.id = p.author + "@" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    p.thread = PC_ShownText(thread, kBbsThreadMax, false);
    p.title = PC_ShownText(title, kBbsTitleMax, false);
    p.body = PC_ShownText(body, kBbsBodyMax, true);
    p.read = true; // our own
    g_bbs.push_back(p);
    save_bbs();
    if (g_session) {
        std::vector<uint8_t> m = bbs_message(p);
        // (an mmo server keeps the board and gives the post to everyone in the session)
        g_session->send(g_session->server_run() ? net::kHost : net::kBroadcast, kPresenceChannel, m.data(), m.size(), true);
    }
    ps2_log("[bbs] posted in %s: %s", p.thread.c_str(), p.title.c_str());
}

namespace {
std::string g_board_thread;
bool g_board_mail;
int g_board_state = 0; // 0 nothing, 1 asked, 2 taken by the overlay, 3 the board's page may open
} // namespace

bool board_asked(std::string* thread, bool* mail)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_board_state != 1) {
        return false;
    }
    g_board_state = 2;
    *thread = g_board_thread;
    *mail = g_board_mail;
    return true;
}

void board_answer()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_board_state == 2) {
        g_board_state = 3;
    }
}

std::vector<BbsPost> bbs_posts()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    load_bbs();
    std::vector<BbsPost> out;
    for (const BbsPost& p : g_bbs) {
        if (!is_blocked(p.author)) {
            out.push_back(p);
        }
    }
    return out;
}

void mark_bbs_read(int index)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    load_bbs();
    for (BbsPost& p : g_bbs) { // (index: among those bbs_posts gives)
        if (is_blocked(p.author) || index-- != 0) {
            continue;
        }
        if (!p.read) {
            p.read = true;
            save_bbs();
        }
        return;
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
    std::vector<ChatLine> out;
    for (const ChatLine& l : g_chat) {
        if (l.self || !is_blocked(l.name)) {
            out.push_back(l);
        }
    }
    return out;
}

bool moderated()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_session && g_session->server_run();
}

bool block(const std::string& name)
{
    if (!moderated() || name.empty()) {
        return false;
    }
    say("/block \"" + name + "\"", false);
    return true;
}

bool unblock(const std::string& name)
{
    if (!moderated() || name.empty()) {
        return false;
    }
    say("/unblock \"" + name + "\"", false);
    return true;
}

size_t report_room(const std::string& name)
{
    const size_t head = std::strlen("/report \"\" ") + name.size();
    return head < kChatMax ? kChatMax - head : 0;
}

bool report(const std::string& name, const std::string& why)
{
    if (!moderated() || name.empty() || why.empty()) {
        return false;
    }
    say("/report \"" + name + "\" " + why.substr(0, report_room(name)), false);
    return true;
}

bool blocked_name(const std::string& name)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    return is_blocked(name);
}

std::vector<std::string> blocked()
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_blocked;
}

// Raised when the terms change in what they ask of players: they're shown once more.
constexpr int kTerms = 1;
const char* const kTermsFile = "imoq_terms.txt";
std::atomic<int> g_terms { -1 }; // the accepted terms, -1 not read yet

bool terms_accepted()
{
    if (g_terms < 0) {
        int v = 0;
        if (std::FILE* f = std::fopen(kTermsFile, "r")) {
            if (std::fscanf(f, "%d", &v) != 1) {
                v = 0;
            }
            std::fclose(f);
        }
        g_terms = std::max(v, 0);
    }
    return g_terms >= kTerms;
}

void accept_terms()
{
    g_terms = kTerms;
    if (std::FILE* f = std::fopen(kTermsFile, "w")) {
        std::fprintf(f, "%d\n", kTerms);
        std::fclose(f);
    }
    else {
        ps2_log("[online] can't write %s: the terms are asked again next time", kTermsFile);
    }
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
        p.staff = r.staff;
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

extern "C" int imoq_channels_ask(int town)
{
    using namespace online;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (const char* t = std::getenv("IMOQ_TEST_GATE_CHANNELS"); t && *t) {
        // Test aid: "CAP:P1,P2,..." a listing for any town without a server, for the gate's page
        g_channel_listing = online::Channels();
        g_channel_listing.known = true;
        g_channel_listing.town = town;
        g_channel_listing.cap = std::atoi(t);
        for (const char* p = std::strchr(t, ':'); p && *p; p = std::strchr(p, ',')) {
            g_channel_listing.players.push_back(std::atoi(++p));
        }
        return 1;
    }
    if (!g_session || !g_session->server_run() || !g_channels.known || town < 0 || town > 127) {
        return 0;
    }
    g_channel_listing = online::Channels();
    uint8_t m[3] = { kChannels, 0xFF, (uint8_t)town }; // [kChannels, 0xFF, town]: that town's channels
    g_session->send(net::kHost, kPresenceChannel, m, sizeof m, true);
    return 1;
}

extern "C" int imoq_channels_listing(int town, int* players, int max, int* cap)
{
    using namespace online;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_channel_listing.known || g_channel_listing.town != town) {
        return -1;
    }
    int n = std::min<int>((int)g_channel_listing.players.size(), max);
    for (int i = 0; i < n; i++) {
        players[i] = g_channel_listing.players[i];
    }
    *cap = g_channel_listing.cap;
    return (int)g_channel_listing.players.size();
}

extern "C" void imoq_channel_wish(int town, int n)
{
    using namespace online;
    std::lock_guard<std::mutex> lock(g_mutex);
    ps2_log("[online] gate channel pick: %d for town %d", n, town);
    if (!g_session || !g_session->server_run() || n < 0 || n > 255 || town < 0 || town > 127) {
        return;
    }
    uint8_t m[3] = { kChannels, (uint8_t)n, (uint8_t)town }; // [kChannels, channel, town]: the wish for that town
    g_session->send(net::kHost, kPresenceChannel, m, sizeof m, true);
    g_channel_asked = n;
}

extern "C" int imoq_online_active(void)
{
    return online::active() ? 1 : 0;
}

// State sends by the clock: counted in frames (every other one), they followed the frame rate,
// 30 a second at 60 fps, 72 at 144 Hz and hundreds uncapped, to every peer.
extern "C" int imoq_net_pace(int kind)
{
    constexpr uint32_t kPeriodMs = 50; // 20 a second (others are drawn kDelayMs behind)
    static uint32_t last[4];
    if (kind < 0 || kind >= 4) {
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

static int triples_out(const std::vector<std::array<int, 3>>& items, int* out)
{
    for (size_t i = 0; i < items.size(); i++) {
        std::copy(items[i].begin(), items[i].end(), out + i * 3);
    }
    return (int)items.size();
}

extern "C" int imoq_class_order(int* server, int* cls, int* ticket, int* cost, int* ncost)
{
    ps2::HostAllocScope host;
    std::vector<std::array<int, 3>> c;
    if (!online::take_class_order(server, cls, ticket, &c)) {
        return 0;
    }
    *ncost = triples_out(c, cost);
    return 1;
}

extern "C" int imoq_exchange_order(int* server, int* ticket, int* take, int* ntake, int* give, int* ngive)
{
    ps2::HostAllocScope host;
    online::Exchange x;
    if (!online::take_exchange(&x)) {
        return 0;
    }
    *server = x.server;
    *ticket = x.ticket;
    *ntake = triples_out(x.take, take);
    *ngive = triples_out(x.give, give);
    return 1;
}

extern "C" void imoq_exchange_answer(int server, int ticket, int result, int need)
{
    online::exchange_answer(server, ticket, result, need);
}

extern "C" void imoq_class_answer(int server, int ticket, int result, int need)
{
    online::class_answer(server, ticket, result, need);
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

extern "C" int imoq_character_serial()
{
    return online::character_serial();
}

// The server's character in play, as a file name: its server and slot (net_saves.cpp keeps UI mods'
// data under it, as the server keeps only the save)
extern "C" int imoq_character_key(char* out, int size)
{
    online::Status st = online::status();
    std::string key = st.address + "_" + std::to_string(st.port) + "_slot" + std::to_string(online::slots().picked);
    for (char& c : key) {
        if (!std::isalnum((unsigned char)c) && c != '.' && c != '-') {
            c = '_';
        }
    }
    if (size <= 0 || st.address.empty()) {
        return 0;
    }
    std::snprintf(out, (size_t)size, "%s", key.c_str());
    return 1;
}

extern "C" int imoq_slot_auto()
{
    ps2::HostAllocScope host;
    return online::slot_auto() ? 1 : 0;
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

extern "C" int imoq_character_send(int kind, const unsigned char* file, int size)
{
    ps2::HostAllocScope host;
    return online::character_send(kind == 1, kind == 2, std::vector<uint8_t>(file, file + size)) ? 1 : 0;
}

extern "C" int imoq_character_show_state(void)
{
    return online::character_show_state();
}

extern "C" int imoq_host_session(void)
{
    return online::host_session();
}

extern "C" void imoq_host_from(int here)
{
    online::g_can_host = here != 0;
}

extern "C" int imoq_character_show(int changed, const unsigned char* file, int size)
{
    ps2::HostAllocScope host;
    return online::character_show(changed != 0, std::vector<uint8_t>(file, file + size)) ? 1 : 0;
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

extern "C" int imoq_dialog_front(char* name, int name_size, char* text, int text_size, char* choices, int* nchoices, unsigned* greyed, int* ask)
{
    ps2::HostAllocScope host;
    online::Dialog d;
    if (!online::dialog_front(&d)) {
        return 0;
    }
    std::snprintf(name, name_size, "%s", d.name.c_str());
    std::snprintf(text, text_size, "%s", d.text.c_str());
    *nchoices = static_cast<int>(d.choices.size());
    for (size_t i = 0; i < d.choices.size() && i < IMOQ_DIALOG_CHOICES; i++) {
        std::snprintf(choices + i * 16, 16, "%s", d.choices[i].c_str());
    }
    *greyed = d.greyed;
    *ask = d.ask;
    return 1;
}

extern "C" void imoq_dialog_answer(int choice)
{
    online::dialog_answer(choice);
}

extern "C" void imoq_question(const char* name, const char* text, const char* yes, const char* no, int tag)
{
    ps2::HostAllocScope host;
    online::Dialog d;
    d.name = name;
    d.text = text;
    d.choices = { yes, no };
    d.own = tag;
    std::lock_guard<std::mutex> lock(online::g_mutex);
    online::g_dialogs.push_back(d);
}

extern "C" int imoq_question_answer(int* tag, int* choice)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(online::g_mutex);
    if (online::g_own_answers.empty()) {
        return 0;
    }
    std::tie(*tag, *choice) = online::g_own_answers.front();
    online::g_own_answers.pop_front();
    return 1;
}

extern "C" int imoq_randomizer_on(void)
{
    std::lock_guard<std::mutex> lock(online::g_mutex);
    return online::g_randomizer_on;
}

extern "C" int imoq_randomizer_hosted(void)
{
    return host::own_server_running() && host::own_server_randomizer();
}

extern "C" int imoq_randomizer_session(void)
{
    std::lock_guard<std::mutex> lock(online::g_mutex);
    return online::g_randomizer_session;
}

extern "C" int imoq_randomizer_ask(int* number, char* program, char* world, char* seed, char* slot, int size, int* abilities, void* skip, int skip_size, int* nskip, void* members, int members_size, int* nmembers)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(online::g_mutex);
    if (online::g_randomizer_asks.empty()) {
        return 0;
    }
    const online::RandomizerAsk a = online::g_randomizer_asks.front();
    online::g_randomizer_asks.pop_front();
    *number = a.number;
    *abilities = a.abilities;
    *nskip = std::min(skip_size, (int)a.skip.size());
    std::copy(a.skip.begin(), a.skip.begin() + *nskip, static_cast<uint8_t*>(skip));
    *nmembers = std::min(members_size, (int)a.members.size());
    std::copy(a.members.begin(), a.members.begin() + *nmembers, static_cast<uint8_t*>(members));
    char* const out[4] = { program, world, seed, slot };
    for (int i = 0; i < 4; i++) {
        std::snprintf(out[i], size, "%s", a.names[i].c_str());
    }
    return 1;
}

extern "C" int imoq_randomizer_gift(void* out, int size)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(online::g_mutex);
    if (online::g_randomizer_gifts.empty()) {
        return 0;
    }
    const std::vector<uint8_t> g = std::move(online::g_randomizer_gifts.front());
    online::g_randomizer_gifts.pop_front();
    const int n = std::min(size, (int)g.size());
    std::memcpy(out, g.data(), n);
    return n;
}

extern "C" int imoq_randomizer_rules(void* out, int size)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(online::g_mutex);
    const std::vector<uint8_t> r = std::move(online::g_randomizer_rules);
    online::g_randomizer_rules.clear();
    const int n = std::min(size, (int)r.size());
    std::copy(r.begin(), r.begin() + n, static_cast<uint8_t*>(out));
    return n;
}

extern "C" int imoq_randomizer_stock(void* out, int size)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(online::g_mutex);
    if (online::g_randomizer_stock.empty() || online::g_randomizer_stock.size() != online::g_randomizer_stock_all) {
        return 0;
    }
    const std::vector<uint8_t> s = std::move(online::g_randomizer_stock);
    online::g_randomizer_stock.clear();
    const int n = std::min(size, (int)s.size());
    std::copy(s.begin(), s.begin() + n, static_cast<uint8_t*>(out));
    return n;
}

extern "C" void imoq_randomizer_note(const char* text, unsigned colour)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(online::g_mutex);
    online::coloured_note(text, colour);
}

extern "C" void imoq_randomizer_send(const void* data, int size)
{
    ps2::HostAllocScope host;
    if (size < 2 || size > (int)net::kMaxMessage) {
        return;
    }
    const uint8_t* b = static_cast<const uint8_t*>(data);
    std::lock_guard<std::mutex> lock(online::g_mutex);
    if (online::g_server_peer >= 0) {
        online::send_to(online::g_server_peer, std::vector<uint8_t>(b, b + size));
    }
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
        o.staff = r[i].staff;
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

extern "C" void imoq_chat_order(const char* text)
{
    const char* why = online::say_party(text ? text : "", false);
    ps2_log("[chat] party order \"%s\": %s%s", text ? text : "", why ? "not sent: " : "to the party", why ? why : "");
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

extern "C" void imoq_trade_request_answer(int peer, int accepted, const char* reason)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(online::g_mutex);
    if (online::g_trade_answers.size() >= 64) {
        online::g_trade_answers.erase(online::g_trade_answers.begin());
    }
    online::g_trade_answers.push_back({ peer, online::name_of(peer), accepted != 0, accepted ? "" : reason });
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

// Who a mail can go to: those in view, and with a server everyone this game has heard of; by name.
extern "C" int imoq_mail_people(char (*names)[40], int most)
{
    ps2::HostAllocScope host;
    std::vector<std::string> all = online::known_players();
    static online::RemotePlayer seen[net::kMaxPeers]; // (the desktop's thread only)
    const int n = online::remote_players(seen, net::kMaxPeers);
    for (int i = 0; i < n; i++) {
        all.push_back(seen[i].name);
    }
    std::sort(all.begin(), all.end());
    all.erase(std::unique(all.begin(), all.end()), all.end());
    int count = 0;
    for (const std::string& name : all) {
        if (count < most && !name.empty() && name.size() < sizeof names[0]) {
            std::snprintf(names[count++], sizeof names[0], "%s", name.c_str());
        }
    }
    return count;
}

extern "C" int imoq_mail_send(const char* to, const char* title, const char* body)
{
    ps2::HostAllocScope host;
    static online::RemotePlayer seen[net::kMaxPeers];
    const int n = online::remote_players(seen, net::kMaxPeers);
    for (int i = 0; i < n; i++) {
        if (!std::strcmp(seen[i].name, to)) {
            return online::send_mail(seen[i].peer, title, body);
        }
    }
    return online::send_mail_known(to, title, body);
}

extern "C" int imoq_mail_face(void)
{
    std::lock_guard<std::mutex> lock(online::g_mutex);
    return online::g_have_info ? online::g_info.body : 0;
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

extern "C" void imoq_bbs_post(const char* thread, const char* title, const char* body)
{
    online::post_bbs(thread, title, body);
}

extern "C" void imoq_board_ask(const char* thread, int mail)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(online::g_mutex);
    online::g_board_thread = thread ? thread : "";
    online::g_board_mail = mail != 0;
    online::g_board_state = thread ? 1 : 0;
}

// A post reaches somebody: the session is still there after its server has gone.
extern "C" int imoq_board_online(void)
{
    std::lock_guard<std::mutex> lock(online::g_mutex);
    return online::g_session && online::g_failed.empty() && online::g_session->connected();
}

extern "C" int imoq_board_answer(void)
{
    std::lock_guard<std::mutex> lock(online::g_mutex);
    if (online::g_board_state != 3) {
        return 0;
    }
    online::g_board_state = 0;
    return 1;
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

extern "C" void imoq_statue_used(const float* pos, const int* items, int n)
{
    online::statue_used(pos, items, n);
}

extern "C" void imoq_broke(const float* pos, int item)
{
    online::broke(pos, item);
}

extern "C" void imoq_food_picked(const float* pos, int item)
{
    online::loot_item_note(10, pos, item, nullptr);
}

extern "C" void imoq_spring_gift(const float* pos, int thrown, int gift)
{
    online::loot_item_note(11, pos, gift, &thrown);
}

extern "C" void imoq_time_idol(const float* pos, int frames, const int* items, int n)
{
    online::time_idol(pos, frames, items, n);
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

extern "C" int imoq_story_server(void)
{
    return online::story_server();
}

extern "C" int imoq_story_host(void)
{
    return online::story_host();
}

extern "C" void imoq_story_facts_send(int section, const void* data, int size)
{
    if (size < 0 || size > (int)net::kMaxMessage - 2) {
        return;
    }
    std::vector<uint8_t> m(2 + size);
    m[0] = online::kStoryFacts;
    m[1] = (uint8_t)section;
    std::memcpy(m.data() + 2, data, size);
    online::story_send(m);
}

extern "C" void imoq_story_done_send(int grp, int ev, int played)
{
    int16_t g = (int16_t)grp, e = (int16_t)ev;
    std::vector<uint8_t> m(6);
    m[0] = online::kStoryDone;
    std::memcpy(m.data() + 1, &g, 2);
    std::memcpy(m.data() + 3, &e, 2);
    m[5] = played ? 1 : 0;
    online::story_send(m);
}

extern "C" void imoq_story_input_send(int kind, int a, int b, int value)
{
    int16_t x = (int16_t)a, y = (int16_t)b;
    std::vector<uint8_t> m(7);
    m[0] = online::kStoryInput;
    m[1] = (uint8_t)kind;
    std::memcpy(m.data() + 2, &x, 2);
    std::memcpy(m.data() + 4, &y, 2);
    m[6] = (uint8_t)(int8_t)value;
    online::story_send(m);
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

extern "C" int imoq_move_take(imoq_move* m)
{
    return online::take_move(m) ? 1 : 0;
}

extern "C" const char* imoq_staff_tag(int peer)
{
    return online::staff_tag(online::player_staff(peer));
}

extern "C" int imoq_party_in(void)
{
    return online::party().in ? 1 : 0;
}

// Native party invitations (port/game/net_party.cpp, menu.cpp).
extern "C" int imoq_party_can_invite(void)
{
    online::Party p = online::party();
    return (!p.in || p.leading) && !online::party_full() ? 1 : 0;
}

extern "C" void imoq_party_own(int n)
{
    online::set_party_own(n);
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

extern "C" int imoq_field_kinds(int zone, int floor, int block, float width, float height, const short* kinds, int n, int story, int volume, int dungeon)
{
    return online::field_kinds(zone, floor, block, width, height, kinds, n, story, volume, dungeon) ? 1 : 0;
}

extern "C" int imoq_owner_is_server(void)
{
    return online::owner_is_server() ? 1 : 0;
}

extern "C" int imoq_field_owner(void)
{
    return online::field_owner();
}

extern "C" int imoq_field_owner_came(void)
{
    return online::field_owner_came();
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

extern "C" int imoq_story_leading(void)
{
    return online::story_leading() ? 1 : 0;
}

extern "C" void imoq_operate_send(int num, int type, int code, const float* pos)
{
    online::operate_send(num, type, code, pos);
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

extern "C" void imoq_hp_delta_send(int amount, int kind)
{
    online::send_hp_delta(amount, kind);
}

extern "C" int imoq_hp_server(int* hp, int* maxhp)
{
    return online::server_hp(hp, maxhp);
}

extern "C" void imoq_sp_delta_send(int amount, int kind, int skill)
{
    online::send_sp_delta(amount, kind, skill);
}

extern "C" int imoq_sp_server(int* sp, int* maxsp)
{
    return online::server_sp(sp, maxsp);
}

extern "C" void imoq_ai_send(const void* members, int n, int size)
{
    online::send_ai(members, n, size);
}

extern "C" void imoq_cond_up_send(int claims, const void* note, int size)
{
    online::send_cond_up(claims, note, (size_t)size);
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
