// The game's online session: see online.h.
#include "net/online.h"
#include "net/looks.h"

#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#include <atomic>
#include <chrono>
#include <ctime>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <algorithm>
#include <array>
#include <random>
#include <map>
#include <mutex>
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
enum : uint8_t { kInfo = 1, kState = 2, kChat = 3, kInvite = 4, kAnswer = 5, kParty = 6, kLeave = 7, kGate = 8, kFloor = 9, kEnemies = 10, kCircle = 11, kAffect = 12, kDrop = 13, kLoot = 14, kField = 15, kTrade = 16, kMail = 17, kBbs = 18, kMember = 19 };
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
};
std::map<uint8_t, Remote> g_remotes;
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

// The party's field owner: Party::owner, else its leader (-1: no party).
int owner_locked()
{
    return !g_party.in ? -1 : g_party.owner >= 0 ? g_party.owner : g_party.leader;
}

bool owning_locked()
{
    return g_party.in && g_session && owner_locked() == (int)g_session->self();
}

// The field's owner: to every player of the party but itself.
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
    if (e.data[0] == kTell) { // (a private line: the log only, no bubble)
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
        if (g_party.in && !owning_locked() && e.peer == owner_locked() && e.data.size() >= sizeof(EnemyMsgHead)) {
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
    case kMember: // kind, then what a party member's Kite did or has (net_actions.cpp)
        if (g_party.in && e.data.size() >= 2 && e.data.size() <= 2 + 256
            && std::find(g_party.members.begin(), g_party.members.end(), (int)e.peer) != g_party.members.end()) {
            if (g_member_notes.size() < 256) {
                g_member_notes.push_back(MemberNote { e.peer, e.data[1], std::vector<uint8_t>(e.data.begin() + 2, e.data.end()) });
            }
        }
        return;
    case kAffect: // a hit: the field's owner to a player (on its Kite), or a player's to the owner (on an enemy)
        if (g_party.in && e.data.size() == 1 + 2 + 4 * 2
            && (e.peer == owner_locked() || std::find(g_party.members.begin(), g_party.members.end(), (int)e.peer) != g_party.members.end())) {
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
        if (g_party.in && e.data.size() >= 4) {
            loot_message(e.peer, e.data);
        }
        return;
    case kDrop:
        if (g_party.in && !owning_locked() && e.peer == owner_locked() && e.data.size() > 1 && g_drops.size() < 64) {
            g_drops.emplace_back(e.data.begin() + 1, e.data.end());
        }
        return;
    case kCircle:
        if (g_party.in && !owning_locked() && e.peer == owner_locked() && e.data.size() == 1 + 3 * 4) {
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
        std::memcpy(s.state.pos, m.pos, sizeof m.pos);
        std::memcpy(s.state.dir, m.dir, sizeof m.dir);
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
    if (std::strcmp(mode, "lead") != 0 || (g_party.in && !g_party.leading) || (int)g_party.members.size() >= kPartyMax) {
        return;
    }
    for (auto& [id, r] : g_remotes) {
        bool asked = std::find(g_invited.begin(), g_invited.end(), (int)id) != g_invited.end() || g_invite_result.count(id);
        bool member = std::find(g_party.members.begin(), g_party.members.end(), (int)id) != g_party.members.end();
        if (r.has_info && !asked && !member) {
            ps2_log("[party] IMOQ_AUTO_PARTY: inviting %s", r.name.c_str());
            invite_locked(id);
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
            net::Event e;
            while (g_session && g_session->poll(&e)) {
                switch (e.type) {
                case net::Event::Joined:
                    ps2_log("[online] %s %s (player %d%s)", e.text.c_str(), e.in_view ? "came into view" : "joined", e.peer,
                        e.player ? (", id " + std::to_string(e.player)).c_str() : "");
                    g_remotes[e.peer].name = e.text;
                    g_remotes[e.peer].player = e.player;
                    bbs_catch_up(e.peer); // and catch up with the board
                    looks::on_joined(g_session, e.peer); // and learn which looks we share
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
                    g_remotes.erase(e.peer);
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
        }
        if (periodic) {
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

bool start(const net::Config& config_in)
{
    stop();
    ps2::HostAllocScope host;
    net::Config config = config_in;
    const char* key = std::getenv("IMOQ_INSTANCE_KEY"); // (a hub's instance: its hub's key, in its environment)
    if (!config.host && config.instance_key.empty() && key && *key) {
        config.instance_key = key;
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
    if (config.host) {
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
        if (config.host && !g_self_name.empty()) { // hosted from the Online window: a save is loaded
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

void set_defaults(const net::Config& config)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_defaults = config;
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
    if (!g_session) {
        return;
    }
    StateMsg m {};
    m.type = kState;
    m.act = (uint8_t)s.act;
    m.area = (int8_t)s.area;
    m.town = (int8_t)s.town;
    m.zone = s.zone;
    m.floor = (int8_t)s.floor;
    m.block = (int8_t)s.block;
    m.hp = (int16_t)s.hp;
    m.sp = (int16_t)s.sp;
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
    if (!g_session || !owning_locked() || g_party.members.size() < 2) {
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
    if (!g_party.in) {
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

// What Kite (or, leading, the party's other characters) did or has, to the rest of the party;
// reliable, or unreliable for the latest state.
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
    if (!g_party.in || owning_locked()) {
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
    if (!offer || offer->chosen || offer->decided || !g_party.in || !g_session) {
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
    for (int k = 0; k < 3; k++) {
        a.pos[k] = s->pos[k];
        a.dir[k] = s->dir[k];
    }
    online::publish_state(a);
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
    online::Party p = online::party();
    return !p.in ? -1 : p.owner >= 0 ? p.owner : p.leader;
}

extern "C" int imoq_field_owning(void)
{
    int owner = imoq_field_owner();
    return owner >= 0 && owner == online::self_id() ? 1 : 0;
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
