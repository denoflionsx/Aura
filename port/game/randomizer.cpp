// The randomizer API's game side (docs/randomizer-api.md; mmo/server/src/randomizer.rs serves it):
// while an outside program follows this player, their game reports what the server's story doesn't
// know (counters, kills, Kite, where they are), and keeps the binding of the save to a seed in it.
//
// The binding is a section of the save's extension (savext.h: `randomizer`), as words: how many of
// the seed's gifts the save has, the nine counters as they were when it was bound, then the world,
// the seed and the slot, each its bytes' count and the bytes, four a word. What a later build put
// after them stays: sections, each a word (its kind << 16 | its words) and the words. Kind 1 is the
// rules the program set (Rules below), which hold while it's away and offline too; kind 2 the entries
// it put in shops and trade lists, and 3 those the player took (Stock below). The menus ask
// them where they read the save's servers, members, areas and key items (PC_Rule...): the save's own
// record of those stays as the story made it.
#include "portability.h"
#include "source/mother.h"
#include "source/ccSaveData.h"
#include "source/common.h"
#include "source/savext.h"
#include "source/sdmng.h"
#include "source/world_man.h"
#include "source/event.h"
#include "source/gamectrl.h"
#include "source/player.h"
#include "source/entctrl.h"
#include "source/menu.h"
#include "source/party.h"
#include "source/shoplist.h"
#include "string.h"
#include "pc_loc.h"
#include "pc_language.h"
#include "pc_desktop.h"
#include "../net/presence.h"
#include "randomizer.h"

#include <algorithm>
#include <array>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

extern "C" void ps2_log(const char* fmt, ...);
extern "C" unsigned imoq_clock_ms();
int PC_SaveShown();      // net_saves.cpp: the number of the save the server was shown, 0 none in play
bool PC_InTheWorld();    // ... Kite is logged in
bool PC_ShowSave();      // ... shows the server the save before the login: true while it waits for its word
int PC_StoryBorrowing(); // net_story.cpp
void PC_WithOwnStory(void (*give)(int id, int n), int id, int n, int key); // ... into this save's own story
bool PC_AutosaveWriting();   // autosave.cpp
int PC_NetTradeOffering();   // net_trade.cpp
void PC_NetItemLine(int category, int id, int n); // net_presence.cpp: "Received NAME xN."
extern "C" int PC_NetItemValid(int category, int id); // net_valid.cpp
void PC_KeepSoon();          // net_saves.cpp
void PC_UiEquipShow(int ca, int ln, int id); // menu.cpp: a character's gear shown as the equipment menu does

namespace {

const int kCounters = 9;
const unsigned kNameMost = 64; // (randomizer.rs: NAME_MOST)

struct Binding {
    unsigned applied = 0;
    unsigned bases[kCounters] = {};
    std::string names[3]; // world, seed, slot
    size_t end = 0;       // the words it takes
};

// areas, portals, fields_cleared, dungeons_cleared, chests, breakables, symbols, statues, data_drains
void counters(int* out)
{
    const int now[kCounters] = { saveData->areaCount, saveData->circleCount, saveData->circleCompleteFieldCount, saveData->circleCompleteDungeonCount,
        saveData->itemBoxCount, saveData->itemObjCount, saveData->symbolCount, saveData->itemIdolCount, saveData->drainCount };
    std::copy(now, now + kCounters, out);
}

// The save's binding; false when it has none.
bool read(Binding* b)
{
    const std::vector<u32>& w = saveExt.randomizer;
    if (w.size() < 1 + kCounters) {
        return false;
    }
    b->applied = w[0];
    std::copy(w.begin() + 1, w.begin() + 1 + kCounters, b->bases);
    size_t at = 1 + kCounters;
    for (std::string& name : b->names) {
        const unsigned n = at < w.size() ? w[at++] : 0;
        if (!n || n > kNameMost || at + (n + 3) / 4 > w.size()) {
            return false;
        }
        for (unsigned i = 0; i < n; i++) {
            name += static_cast<char>(w[at + i / 4] >> (i % 4 * 8));
        }
        at += (n + 3) / 4;
    }
    b->end = at;
    return true;
}

// ---- The rules ----

struct Rules {
    enum { Servers = 1, Members = 2, Areas = 4, Books = 8, Class = 16, ReadMail = 32 }; // (which there are)
    unsigned has = 0;
    unsigned servers = 0; // bits, as townMoveFlag
    unsigned members = 0; // ... as partyMemberFlag
    unsigned books = 0;   // ... I to VIII
    int cls = 0;
    unsigned paused = 0;               // counters that don't count now, bits
    unsigned held[kCounters] = {};     // ... and what each of those stands at
    std::vector<int> areas;            // the areas that aren't hidden
    std::vector<std::pair<int, int>> keep; // key items and the counts they're kept at
};
const unsigned kRulesSection = 1;
const int kBookFirst = 273; // (key items: menu.cpp's kRyuBookFirst)

// Where the save has a section: its first word, 0 none.
size_t section_at(const std::vector<u32>& w, size_t at, unsigned kind)
{
    for (; at < w.size(); at += 1 + (w[at] & 0xFFFF)) {
        if (w[at] >> 16 == kind) {
            return at;
        }
    }
    return 0;
}

// A section in place of the last of its kind.
void set_section(std::vector<u32>& w, size_t from, unsigned kind, const std::vector<u32>& s)
{
    if (const size_t at = section_at(w, from, kind)) {
        w.erase(w.begin() + at, w.begin() + std::min(w.size(), at + 1 + (w[at] & 0xFFFF)));
    }
    w.push_back(kind << 16 | static_cast<u32>(s.size()));
    w.insert(w.end(), s.begin(), s.end());
}

// The rules of the save in play: read again when its words change.
const Rules& rules()
{
    static std::vector<u32> of;
    static Rules r;
    const std::vector<u32>& w = saveExt.randomizer;
    if (w == of) {
        return r;
    }
    of = w;
    r = Rules();
    Binding b;
    const size_t at = read(&b) ? section_at(w, b.end, kRulesSection) : 0;
    const size_t end = at ? at + 1 + (w[at] & 0xFFFF) : 0;
    if (!at || end > w.size()) {
        return r;
    }
    size_t i = at + 1;
    auto next = [&] { return i < end ? w[i++] : 0; };
    r.has = next();
    const unsigned small = next();
    r.servers = small & 0xFF;
    r.books = small >> 8 & 0xFF;
    r.cls = small >> 16 & 0xFF;
    r.members = next();
    r.paused = next();
    for (unsigned& h : r.held) {
        h = next();
    }
    const unsigned areas = next();
    for (unsigned k = 0; k < areas && i < end; k++) {
        r.areas.push_back(static_cast<int>(next()));
    }
    const unsigned keep = next();
    for (unsigned k = 0; k < keep && i < end; k++) {
        const unsigned v = next();
        r.keep.emplace_back(v & 0xFFFF, v >> 16);
    }
    return r;
}

// What a counter stands at for the program: since the binding, without what came while it was paused.
int counted(const Binding& b, const Rules& r, const int* now, int i)
{
    return r.paused >> i & 1 ? static_cast<int>(r.held[i]) : std::max(0, now[i] - static_cast<int>(b.bases[i]));
}

// New rules into the save, in place of the last ones.
void set_rules(Rules r)
{
    Binding b;
    if (!read(&b)) {
        return;
    }
    const Rules was = rules();
    int now[kCounters];
    counters(now);
    std::vector<u32> w = saveExt.randomizer;
    for (int i = 0; i < kCounters; i++) {
        r.held[i] = counted(b, was, now, i);
        if (was.paused >> i & 1) {
            w[1 + i] = now[i] - r.held[i]; // (it goes on from where it stood)
        }
    }
    std::vector<u32> s = { r.has, r.servers | r.books << 8 | static_cast<unsigned>(r.cls) << 16, r.members, r.paused };
    s.insert(s.end(), r.held, r.held + kCounters);
    s.push_back(static_cast<u32>(r.areas.size()));
    s.insert(s.end(), r.areas.begin(), r.areas.end());
    s.push_back(static_cast<u32>(r.keep.size()));
    for (const auto& [id, count] : r.keep) {
        s.push_back(static_cast<u32>(id | count << 16));
    }
    set_section(w, b.end, kRulesSection, s);
    saveExt.randomizer = std::move(w);
}

// ---- The stock: the program's entries in shops and trade lists ----

struct Entry {
    enum { Shop, Member, Npc }; // (randomizer.rs: Entry::place)
    int where = 0, place = 0;   // a shop (its server x 3 + its kind), a member's id, an NPC's trade list
    std::string id, name, text; // (text: its lines, each ended by a NUL)
    int worth = 0;
    bool taken = false;
};
const unsigned kStockSection = 2; // the bytes' count, then the bytes as the server made them (stock_bytes)
const unsigned kTakenSection = 3; // likewise: a byte each for traded and the id's length, the id
const int kStockMost = 8192;

using Bytes = std::vector<unsigned char>;

Bytes section_bytes(const std::vector<u32>& w, size_t from, unsigned kind)
{
    const size_t at = section_at(w, from, kind), words = at ? w[at] & 0xFFFF : 0;
    if (!words || at + 1 + words > w.size() || w[at + 1] > (words - 1) * 4) {
        return {};
    }
    Bytes b(w[at + 1]);
    for (size_t i = 0; i < b.size(); i++) {
        b[i] = static_cast<unsigned char>(w[at + 2 + i / 4] >> (i % 4 * 8));
    }
    return b;
}

void set_section_bytes(std::vector<u32>& w, size_t from, unsigned kind, const Bytes& b)
{
    std::vector<u32> s(1 + (b.size() + 3) / 4, 0);
    s[0] = static_cast<u32>(b.size());
    for (size_t i = 0; i < b.size(); i++) {
        s[1 + i / 4] |= static_cast<u32>(b[i]) << (i % 4 * 8);
    }
    set_section(w, from, kind, s);
}

// A text as an item's help has it: up to three lines of 40 letters.
std::string in_lines(const std::string& text)
{
    std::string out;
    size_t at = 0;
    for (int line = 0; line < 3; line++) {
        size_t n = std::min<size_t>(40, text.size() - at), next = at + n;
        if (next < text.size()) {
            const size_t gap = text.rfind(' ', next);
            if (gap != std::string::npos && gap > at) {
                n = gap - at;
                next = gap + 1;
            }
        }
        out.append(text, at, n);
        out += '\0';
        at = next;
    }
    return out;
}

std::vector<Entry> read_stock(const Bytes& b)
{
    size_t at = 0;
    auto next = [&](int bytes) {
        unsigned v = 0;
        for (int i = 0; i < bytes; i++, at++) {
            v |= at < b.size() ? static_cast<unsigned>(b[at]) << (i * 8) : 0;
        }
        return v;
    };
    std::vector<std::string> texts;
    for (unsigned n = next(2); n > 0 && at < b.size(); n--) {
        const size_t len = next(1);
        if (at + len > b.size()) {
            return {};
        }
        texts.emplace_back(b.begin() + at, b.begin() + at + len);
        at += len;
    }
    std::vector<Entry> out;
    while (at + 12 <= b.size()) {
        Entry e;
        e.where = static_cast<int>(next(1));
        e.place = static_cast<int>(next(1));
        const unsigned id = next(2), name = next(2), text = next(2);
        e.worth = static_cast<int>(next(4));
        if (id >= texts.size() || name >= texts.size() || text >= texts.size()) {
            return {};
        }
        e.id = texts[id];
        e.name = texts[name];
        e.text = in_lines(texts[text]);
        out.push_back(std::move(e));
    }
    return out;
}

std::mutex g_shown_mutex;
std::vector<Entry> g_shown; // the stock, for other threads (PC_StockInfo)
Bytes g_stock_of, g_taken_of; // the save's bytes g_stock is read from
std::vector<Entry> g_stock;

// The stock of the save in play: read again when its bytes change, which they do while no menu that
// shows it is open (take_stock). Taking an entry only marks it: the menus still show its name.
std::vector<Entry>& stock()
{
    const std::vector<u32>& w = saveExt.randomizer;
    static std::vector<u32> of;
    if (w == of) {
        return g_stock;
    }
    of = w;
    Binding b;
    const bool bound = read(&b);
    Bytes s = bound ? section_bytes(w, b.end, kStockSection) : Bytes(), taken = bound ? section_bytes(w, b.end, kTakenSection) : Bytes();
    if (s == g_stock_of && taken == g_taken_of) {
        return g_stock;
    }
    g_stock = read_stock(s);
    for (size_t at = 0; at + 2 <= taken.size() && at + 2 + taken[at + 1] <= taken.size(); at += 2 + taken[at + 1]) {
        for (Entry& e : g_stock) {
            e.taken = e.taken
                || ((e.where != Entry::Shop) == (taken[at] != 0) && e.id == std::string(taken.begin() + at + 2, taken.begin() + at + 2 + taken[at + 1]));
        }
    }
    g_stock_of = std::move(s);
    g_taken_of = std::move(taken);
    const std::lock_guard<std::mutex> lock(g_shown_mutex);
    g_shown = g_stock;
    return g_stock;
}

const Entry* stocked(int id)
{
    const std::vector<Entry>& s = stock();
    return id >= 0 && id < static_cast<int>(s.size()) ? &s[id] : nullptr;
}

void write(const Binding& b)
{
    std::vector<u32> w = { b.applied };
    w.insert(w.end(), b.bases, b.bases + kCounters);
    for (const std::string& name : b.names) {
        w.push_back(static_cast<u32>(name.size()));
        const size_t at = w.size();
        w.resize(at + (name.size() + 3) / 4, 0);
        for (size_t i = 0; i < name.size(); i++) {
            w[at + i / 4] |= static_cast<u32>(static_cast<unsigned char>(name[i])) << (i % 4 * 8);
        }
    }
    saveExt.randomizer = std::move(w);
}

struct Message {
    std::vector<unsigned char> b;
    Message(int kind)
    {
        b = { 64, static_cast<unsigned char>(kind) }; // kRandomizer
    }
    void put(long long v, int bytes)
    {
        for (int i = 0; i < bytes; i++) {
            b.push_back(static_cast<unsigned char>(v >> (i * 8)));
        }
    }
    void text(const std::string& s)
    {
        const size_t n = std::min<size_t>(s.size(), 255);
        put(static_cast<long long>(n), 1);
        b.insert(b.end(), s.begin(), s.begin() + n);
    }
    void send() const
    {
        imoq_randomizer_send(b.data(), static_cast<int>(b.size()));
    }
};

std::vector<unsigned char> g_sent;       // the report last sent
std::vector<unsigned char> g_sent_kills; // ... and the kills
std::vector<unsigned char> g_sent_taken; // ... and the stock's entries taken
bool g_told_taken;                       // (none is told too)

// The report, and the kills, when they changed. The kills first: a report of another save comes
// with them there.
void report()
{
    const int save = PC_SaveShown();
    if (save) {
        const int all = static_cast<int>(sizeof(saveData->enemyKillCount) + saveExt.enemies.size());
        std::vector<unsigned char> kills(all);
        for (int i = 0; i < all; i++) {
            kills[i] = static_cast<unsigned char>(std::clamp(ccEnemyKills(i), 0, 255));
        }
        const int kPart = 800; // (a message's most is 1024)
        for (int first = 0; first < all && kills != g_sent_kills; first += kPart) {
            Message m(2);
            m.put(first, 2);
            m.put(all, 2);
            m.b.insert(m.b.end(), kills.begin() + first, kills.begin() + std::min(all, first + kPart));
            m.send();
        }
        g_sent_kills = kills;
        Binding b;
        const Bytes taken = read(&b) ? section_bytes(saveExt.randomizer, b.end, kTakenSection) : Bytes();
        if (!g_told_taken || taken != g_sent_taken) {
            std::vector<size_t> at; // where each one starts, and the end
            for (size_t i = 0; i + 2 <= taken.size() && i + 2 + taken[i + 1] <= taken.size(); i += 2 + taken[i + 1]) {
                at.push_back(i);
            }
            const size_t all = at.size();
            at.push_back(all ? at.back() + 2 + taken[at.back() + 1] : 0);
            size_t first = 0;
            do {
                size_t end = first;
                while (end < all && at[end + 1] - at[first] <= 900) {
                    end++;
                }
                Message m(5);
                m.put(static_cast<long long>(first), 2);
                m.put(static_cast<long long>(all), 2);
                m.b.insert(m.b.end(), taken.begin() + at[first], taken.begin() + at[end]);
                m.send();
                first = end;
            } while (first < all);
            g_sent_taken = taken;
            g_told_taken = true;
        }
    }
    Message m(0);
    m.put(save, 4);
    if (save) {
        const ccSpcParam& kite = saveData->spcParam[0];
        const int area = game ? game->area : -1;
        const bool world = PC_InTheWorld() && area >= 0 && area <= 2;
        Binding b;
        const bool bound = read(&b);
        int now[kCounters];
        counters(now);
        m.put(world ? 2 + area : PC_InTheWorld() ? 0 : 1, 1);
        m.put(world ? game->GetServer() : -1, 1);
        m.put(kite.base.level, 2);
        m.put(kite.job, 1);
        m.put(kite.base.gold, 4);
        m.put(PC_StoryBorrowing() ? -1 : saveData->erosion, 2);
        m.put(b.applied, 4);
        for (int i = 0; i < kCounters; i++) {
            m.put(bound ? counted(b, rules(), now, i) : now[i], 4);
        }
        const char* name = saveData->plName;
        m.text(PC_LocGameToUi(std::string(name, strnlen(name, sizeof saveData->plName))));
        for (const std::string& n : b.names) {
            m.text(bound ? n : std::string());
        }
    }
    else {
        m.b.resize(2 + 55 + 4, 0); // (none in play: its numbers all 0, its names empty)
    }
    if (m.b != g_sent) {
        g_sent = m.b;
        m.send();
    }
}

// ---- What the program gives ----

struct Gift {
    enum Kind { Nothing, Item, KeyItem, Area, Infection, Gp, DataDrain }; // (randomizer.rs: Gives)
    unsigned number = 0;
    int kind = 0, category = 0, id = 0, count = 0;
    bool bag = false;
    unsigned colour = 0;
    std::string text;
};
std::vector<Gift> g_gifts;     // to take, by number, of the save g_gifts_of
int g_gifts_of;
unsigned g_waiting = ~0u;      // the gift the program was told waits for room

unsigned word(const unsigned char* p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | static_cast<unsigned>(p[3]) << 24;
}

// The gifts sent, into the list (proto.rs: randomizer_gift).
void take_gifts(int save)
{
    unsigned char m[1024];
    if (g_gifts_of != save) {
        g_gifts_of = save;
        g_gifts.clear();
        g_waiting = ~0u;
    }
    for (int n; (n = imoq_randomizer_gift(m, sizeof m)) > 0;) {
        if (n < 25 || static_cast<int>(word(m + 2)) != save || 25 + (m[23] | m[24] << 8) > n) {
            continue; // (another save's)
        }
        Gift g;
        g.number = word(m + 6);
        g.kind = m[10];
        g.bag = m[11] != 0;
        g.category = m[12];
        g.id = m[13] | m[14] << 8;
        g.count = static_cast<int>(word(m + 15));
        g.colour = word(m + 19);
        g.text.assign(reinterpret_cast<char*>(m + 25), m[23] | m[24] << 8);
        auto at = std::lower_bound(g_gifts.begin(), g_gifts.end(), g.number, [](const Gift& a, unsigned b) { return a.number < b; });
        if (at != g_gifts.end() && at->number == g.number) {
            *at = g; // (given again by a program that came back)
        }
        else {
            g_gifts.insert(at, g);
        }
        if (g_waiting == g.number) {
            g_waiting = ~0u;
        }
    }
}

// Whether a list has room for all of it: 99 of an item at most (inventory.h).
bool fits(std::span<const ccItemList> list, const Gift& g)
{
    bool room = false;
    for (const ccItemList& it : list) {
        if (it.id == g.id && it.category == g.category) {
            return it.num + g.count <= 99;
        }
        room = room || it.id < 0;
    }
    return room;
}

void give(const Gift& g)
{
    switch (g.kind) {
    case Gift::Item:
        if (g.bag) {
            saveData->AddItem(0, g.category, g.id, g.count);
        }
        else {
            saveData->AddPlItem(g.category, g.id, g.count);
        }
        break;
    case Gift::KeyItem:
        PC_WithOwnStory([](int id, int n) { saveData->AddItem(0, 15, id, n); }, g.id, g.count, 1);
        break;
    case Gift::Area: // (as evmng.cpp's 0x59)
        PC_WithOwnStory([](int code, int) {
            EVENTAREA_INFO* info = worldman->GetEventAreaInfo(code);
            WORDPARAM* words[3];
            for (int i = 0; i < 3; i++) {
                words[i] = worldman->GetWordParamFromEvCode(code, i);
            }
            if (!info || !words[0] || !words[1] || !words[2]) {
                ps2_log("[randomizer] no area %d", code);
                return;
            }
            saveData->SetGateList(info->server, code);
            for (WORDPARAM* w : words) {
                SetWordFlag(saveData, w->ID);
            }
        }, g.id, 0, 0);
        break;
    case Gift::Infection:
        PC_WithOwnStory([](int, int by) { saveData->erosion = static_cast<short>(std::clamp(saveData->erosion + by, 0, 100)); }, 0, g.count, 0);
        break;
    case Gift::Gp: {
        auto& gold = saveData->spcParam[0].base.gold;
        gold = std::clamp(gold + g.count, 0, 9999999);
        break;
    }
    case Gift::DataDrain:
        saveData->AddSkill(0, 2);
        break;
    default:
        break;
    }
    if (!g.text.empty()) {
        imoq_randomizer_note(g.text.c_str(), g.colour);
    }
    else if (g.kind == Gift::Item || g.kind == Gift::KeyItem) {
        PC_NetItemLine(g.category, g.id, g.count);
    }
}

void report();

// Nothing going on that a change to the save could get in the way of: no menu, no scene, no autosave
// being written (it has packed some of the save already), no offered trade (it counts on the bag).
bool calm()
{
    return PC_InTheWorld() && game && game->area >= 0 && game->area <= 2 && ccGetCharParam(0) && ccMenu && ccMenu->CheckMenuType() == -1 && eventMng
        && !eventMng->puppetShow && !PC_AutosaveWriting() && !PC_NetTradeOffering();
}

// The gifts next in number, at a calm moment, each counted in the save as it's given.
void gifts()
{
    const int save = PC_SaveShown();
    take_gifts(save);
    if (g_gifts.empty() || !save || !worldman || !calm()) {
        return;
    }
    Binding b;
    if (!read(&b)) {
        return;
    }
    size_t done = 0;
    int given = 0;
    for (; done < g_gifts.size() && given < 4; done++) { // (a few a frame)
        const Gift& g = g_gifts[done];
        if (g.number < b.applied) {
            continue; // (the save has it)
        }
        if (g.number > b.applied) {
            break;
        }
        const bool item = g.kind == Gift::Item;
        if (item && PC_NetItemValid(g.category, g.id) && !(g.bag ? fits({ saveData->GetItemList(0), 40 }, g) : fits(saveData->GetPlItemList(), g))) {
            if (g_waiting != g.number) {
                g_waiting = g.number;
                Message m(3);
                m.put(save, 4);
                m.put(g.number, 4);
                m.put(g.bag ? 2 : 1, 1);
                m.send();
                const std::string what = g.text.empty() ? std::string(ccGetItemName(g.category, g.id) ? ccGetItemName(g.category, g.id) : "?") : g.text;
                imoq_randomizer_note(PC_LocFormat(g.bag ? TR("randomizer.bag_full", "No room in your bag: {0}") : TR("randomizer.storage_full", "No room in your storage: {0}"), { what }).c_str(), 0);
            }
            break;
        }
        saveExt.randomizer[0] = ++b.applied; // (read() saw it there)
        given++;
        if ((item || g.kind == Gift::KeyItem) && !PC_NetItemValid(g.category, g.id)) {
            ps2_log("[randomizer] gift %u: no item %d:%d here", g.number, g.category, g.id);
            continue;
        }
        give(g);
        ps2_log("[randomizer] gift %u: kind %d, %d:%d x%d", g.number, g.kind, g.category, g.id, g.count);
    }
    g_gifts.erase(g_gifts.begin(), g_gifts.begin() + done);
    if (given) {
        report(); // (before what Kite carries is next told: the server credits them by it)
        PC_KeepSoon();
    }
}

// The rules sent (proto.rs: randomizer_rules), into the save they're for.
void take_rules()
{
    unsigned char m[1024];
    const int save = PC_SaveShown();
    if (!save || PC_AutosaveWriting()) {
        return;
    }
    const int n = imoq_randomizer_rules(m, sizeof m);
    if (n < 19 || static_cast<int>(word(m + 2)) != save) {
        return; // (another save's: the server sends them again for this one)
    }
    Rules r;
    r.has = m[6];
    r.servers = m[7];
    r.books = m[8];
    r.cls = m[9];
    r.members = word(m + 10);
    r.paused = m[14] | m[15] << 8;
    int at = 18;
    for (int k = m[16] | m[17] << 8; k > 0 && at + 2 <= n; k--, at += 2) {
        r.areas.push_back(m[at] | m[at + 1] << 8);
    }
    for (int k = at < n ? m[at++] : 0; k > 0 && at + 3 <= n; k--, at += 3) {
        r.keep.emplace_back(m[at] | m[at + 1] << 8, m[at + 2]);
    }
    set_rules(r);
    ps2_log("[randomizer] rules: %x, servers %x, members %x, books %x, class %d, paused %x, %d areas, %d kept", r.has, r.servers, r.members, r.books, r.cls,
        r.paused, static_cast<int>(r.areas.size()), static_cast<int>(r.keep.size()));
}

// The stock sent (proto.rs: randomizer_stock), into the save it's for.
void take_stock()
{
    static unsigned char m[4 + kStockMost];
    const int save = PC_SaveShown();
    if (!save || PC_AutosaveWriting() || (ccMenu && ccMenu->CheckMenuType() != -1)) {
        return;
    }
    const int n = imoq_randomizer_stock(m, sizeof m);
    Binding b;
    if (n < 6 || static_cast<int>(word(m)) != save || !read(&b)) {
        return; // (another save's: the server sends it again for this one)
    }
    std::vector<u32> w = saveExt.randomizer;
    set_section_bytes(w, b.end, kStockSection, Bytes(m + 4, m + n));
    saveExt.randomizer = std::move(w);
    const std::vector<Entry>& s = stock();
    ps2_log("[randomizer] stock: %d entries, %d taken already", static_cast<int>(s.size()),
        static_cast<int>(std::count_if(s.begin(), s.end(), [](const Entry& e) { return e.taken; })));
}

// What the rules do by themselves, looked at now and then: mail read, key items topped up.
void keep_rules()
{
    static unsigned looked;
    static std::vector<int> unread; // the mail unread at the last look
    const unsigned now = imoq_clock_ms();
    if (now - looked < 3000) {
        return;
    }
    looked = now;
    const Rules& r = rules();
    // (a server other than one that runs our story from this save keeps the character itself; and the
    // leader's story has the leader's mail and key items)
    if ((!(r.has & Rules::ReadMail) && r.keep.empty()) || !calm() || PC_StoryBorrowing() || (imoq_online_active() && !PC_SaveShown())) {
        unread.clear();
        return;
    }
    if (r.has & Rules::ReadMail) {
        // One seen at two looks: the server has it in its copy of the story by then, to read there too.
        std::vector<int> still;
        for (int no = 0, mail; (mail = saveData->GetMailOrder(no)) >= 0; no++) {
            const int status = saveData->GetMailStatus(mail);
            if (status != 1 && status != 2) {
                continue;
            }
            if (std::find(unread.begin(), unread.end(), mail) != unread.end()) {
                saveData->SetMailStatus(mail, 4);
                ps2_log("[randomizer] mail %d read by the rules", mail);
            }
            else {
                still.push_back(mail);
            }
        }
        unread = std::move(still);
    }
    for (const auto& [id, count] : r.keep) {
        const std::span<char> keys = saveData->KeyItems();
        if (id >= static_cast<int>(keys.size()) || keys[id] >= count || !PC_NetItemValid(15, id)) {
            continue;
        }
        const int more = count - keys[id];
        Message m(4);
        m.put(PC_SaveShown(), 4);
        m.put(id, 2);
        m.put(more, 1);
        m.send(); // (before what Kite carries is next told)
        saveData->AddItem(0, 15, id, more);
        ps2_log("[randomizer] key item %d topped up to %d by the rules", id, count);
    }
}

// The question put to the player.
struct {
    int number = 0; // 0 none
    int save = 0;   // the save it was asked of
    int session = 0; // ... in which session (the window outlives it)
    int abilities = 0;
    std::vector<unsigned char> skip; // story steps done from the start: a group (u16), how many (u8), each one's bit
    std::vector<unsigned char> members; // what members start with: an id, a level (0 none), five i16 of gear (-1 none)
    std::string names[3];
} g_ask;
std::vector<int> g_dressed; // members changed, whose characters in the party don't show it yet

void answer(int number, int what)
{
    Message m(1);
    m.put(number, 2);
    m.put(what, 1);
    m.send();
}

// The steps to skip, marked done in this save's own story; the server marks them in its copy.
void skip_steps(int, int)
{
    const std::vector<unsigned char>& s = g_ask.skip;
    for (size_t at = 0; at + 3 <= s.size();) {
        const int grp = s[at] | s[at + 1] << 8;
        const size_t n = s[at + 2];
        at += 3;
        for (size_t i = 0; i < n && at < s.size(); i++, at++) {
            ccSetEventBit(grp, s[at], true);
        }
    }
}

// The members' levels and gear: a level's stats are what the game's own growth gives (or takes back),
// and what they wore is gone.
void set_members()
{
    const std::vector<unsigned char>& s = g_ask.members;
    for (size_t at = 0; at + 12 <= s.size(); at += 12) {
        const int id = s[at], level = s[at + 1];
        if (id < 1 || id > 17 || level > imoq::kMaxLevel) {
            continue;
        }
        ccSpcParam* p = saveData->GetSpcParam(id);
        if (level) {
            ccSetLevelParam(p, level);
            p->base.exp = 0;
        }
        for (int k = 0; k < 5; k++) {
            const int wear = static_cast<short>(s[at + 2 + k * 2] | s[at + 3 + k * 2] << 8);
            const int category = k < 4 ? 6 + k : ccGetJobWeaponCategory(p->job);
            if (wear >= 0 && PC_NetItemValid(category, wear)) {
                saveData->ChangeEquipment(id, category, wear);
            }
        }
        g_dressed.push_back(id);
        ps2_log(
            "[randomizer] member %d: level %d, HP %d, SP %d, attack %d, wears %d %d %d %d, weapon %d", id, p->base.level, p->maxHP, p->maxSP, p->elm.battleAbility.pAtk,
            p->equipment.head, p->equipment.body, p->equipment.arm, p->equipment.leg, p->equipment.weapon
        );
    }
}

// The question as the player logs in (PC_RandomizerLogin): 0 none, 1 the save goes to the server, 2 the page is open.
int g_login;
bool g_without; // the player chose to play without a program: not asked again this run

// The player's answer to the question asked.
void answered(bool yes)
{
    yes = yes && PC_SaveShown() == g_ask.save;
    if (yes) {
        Binding b;
        int now[kCounters];
        counters(now);
        std::copy(now, now + kCounters, b.bases);
        std::copy(g_ask.names, g_ask.names + 3, b.names);
        write(b);
        if (g_ask.abilities & 1) {
            saveData->AddSkill(0, 2); // (the Data Drain, as G11's bracelet gives it: evmng.cpp 0x7e)
        }
        if (!g_ask.skip.empty()) {
            PC_WithOwnStory(skip_steps, 0, 0, 0);
        }
        set_members();
        ps2_log("[randomizer] this save is bound: %s, seed %s, slot %s", b.names[0].c_str(), b.names[1].c_str(), b.names[2].c_str());
        report(); // (the server has the binding before the answer)
    }
    answer(g_ask.number, yes ? 1 : 0);
    g_ask.number = 0;
}

void questions()
{
    int number = 0, abilities = 0, nskip = 0, nmembers = 0;
    unsigned char skip[1024], members[17 * 12];
    char program[kNameMost + 1], names[3][kNameMost + 1];
    // (in a town: elsewhere enemies go on around the window)
    if ((g_login == 2 || (PC_InTheWorld() && game && game->area == 0)) && imoq_randomizer_ask(&number, program, names[0], names[1], names[2], sizeof program, &abilities, skip, sizeof skip, &nskip, members, sizeof members, &nmembers)) {
        Binding b;
        const int save = PC_SaveShown();
        if (g_ask.number) {
            answer(number, 2);
        }
        else if (!save || read(&b)) {
            answer(number, 0); // (none to bind, or bound since)
        }
        else {
            g_ask.number = number;
            g_ask.save = save;
            g_ask.abilities = abilities;
            g_ask.skip.assign(skip, skip + nskip);
            g_ask.members.assign(members, members + nmembers);
            g_ask.session = imoq_randomizer_session();
            std::copy(names, names + 3, g_ask.names);
            std::string shown = program;
            if (shown.size() > 32) { // (the window has three rows; whole UTF-8 letters)
                size_t n = 32;
                while (n && (static_cast<unsigned char>(shown[n]) & 0xC0) == 0x80) {
                    n--;
                }
                shown.resize(n);
            }
            if (g_login) {
                imoq_dt_world_program(shown.c_str());
            }
            else {
                const std::string text = PC_LocFormat(TRG("randomizer.ask", "Play this save with {0}? This is for good."), { shown });
                imoq_question(TRG("randomizer.name", "Randomizer"), text.c_str(), TRG("randomizer.yes", "Yes"), TRG("randomizer.no", "No"), number);
            }
            ps2_log("[randomizer] %s asks to play this save", program);
        }
    }
    if (g_login) {
        if (g_ask.number && (!imoq_randomizer_on() || g_ask.session != imoq_randomizer_session())) {
            g_ask.number = 0; // (the program went: wait for it again)
            imoq_dt_world_program("");
        }
        return;
    }
    int tag = 0, choice = 0;
    if (!imoq_question_answer(&tag, &choice) || !g_ask.number || tag != g_ask.number) {
        return;
    }
    if (g_ask.session != imoq_randomizer_session()) {
        g_ask.number = 0;
        return;
    }
    answered(choice == 1);
}

} // namespace

// Each buffer swap (port/ps2/libgraph.cpp, through the hook), so in scenes and loads too: the reports.
void game_randomizer_poll()
{
    static int on;
    static unsigned looked;
    const int now_on = imoq_randomizer_on();
    if (now_on != on) { // (another program, or another session: all of it again)
        on = now_on;
        g_sent.clear();
        g_sent_kills.clear();
        g_told_taken = false;
        g_gifts.clear();
        g_waiting = ~0u;
        looked = 0;
    }
    if (!on || !saveData) {
        return;
    }
    const unsigned now = imoq_clock_ms();
    if (looked && now - looked < 200) {
        return;
    }
    looked = now ? now : 1;
    report();
}

// Each frame of play in a session (net_presence.cpp).
void PC_RandomizerFrame()
{
    if (!saveData) {
        return;
    }
    questions(); // (also without the program: the player may answer after it went)
    if (imoq_randomizer_on()) {
        take_rules();
        take_stock();
        gifts();
    }
}

// Whether the player is asked before the login: hosting with the API on, a save bound to nothing. A
// new game's story starts as Kite logs in, and start.skip is about its first steps.
int PC_RandomizerFirst()
{
    Binding b;
    return !g_without && saveData && !read(&b) && imoq_randomizer_hosted();
}

// The desktop, each frame from The World chosen until the player is through (desktopMode.cpp):
// 1 to wait, 2 its page is to be open (desktop_world.cpp's), 0 nothing to ask.
int PC_RandomizerLogin()
{
    if (g_login == 0) {
        if (!PC_RandomizerFirst()) {
            return 0;
        }
        g_login = 1;
    }
    if (g_login == 1) {
        if (PC_ShowSave()) {
            return 1;
        }
        if (!PC_SaveShown()) {
            g_login = 0;
            return 0;
        }
        g_login = 2;
        g_ask.number = 0;
        imoq_dt_world_program("");
    }
    return 2;
}

// The page, each frame it's open (dtmenu.cpp: the desktop's own loop sleeps meanwhile).
void PC_RandomizerPage()
{
    if (g_login == 2 && !imoq_dt_world_result()) { // (not once answered: it's closing)
        questions();
    }
}

// The page closed: 1 on to The World, 0 back to the desktop.
int PC_RandomizerLoginEnd()
{
    const int choice = imoq_dt_world_program_choice();
    if (g_ask.number) {
        answered(choice == 1);
    }
    g_login = 0;
    g_without = g_without || choice == 0;
    return choice >= 0;
}

// Each frame of play, in a session or not (net_presence.cpp).
void PC_RandomizerKeep()
{
    if (saveData && !saveExt.randomizer.empty()) {
        keep_rules();
    }
}

// The game's menu thread, each pass (menu.cpp): a member changed while in the party shows it, as after
// the equipment menu.
void PC_RandomizerMembers()
{
    if (g_dressed.empty() || !game || !saveData) {
        return;
    }
    if (!PC_InTheWorld()) { // (bound at the desktop: they come as they are now)
        g_dressed.clear();
        return;
    }
    if (!calm()) {
        return;
    }
    const std::vector<int> ids = std::exchange(g_dressed, {});
    for (int id : ids) {
        const int ln = ccPartyManager.CheckMemberID(id) == -1 ? -1 : ccSpcManager.CheckSpc(id);
        ccChar* c = ln < 0 ? nullptr : ccSpcManager.GetCharPtr(ln);
        if (!c) {
            continue;
        }
        const ccSpcParam* p = saveData->GetSpcParam(id);
        c->CalcReal(1);
        c->HP = std::min(c->HP, c->maxHP);
        c->SP = std::min(c->SP, c->maxSP);
        const int worn[5] = { p->equipment.head, p->equipment.body, p->equipment.arm, p->equipment.leg, p->equipment.weapon };
        for (int k = 0; k < 5; k++) {
            PC_UiEquipShow(k < 4 ? 6 + k : ccGetJobWeaponCategory(p->job), ln, worn[k]);
        }
    }
}

int PC_RuleTowns(int open)
{
    const Rules& r = rules();
    return r.has & Rules::Servers ? static_cast<int>((open & ~31) | (r.servers & 31)) : open;
}

int PC_RuleMember(int id, int listed)
{
    const Rules& r = rules();
    return r.has & Rules::Members && id > 0 && id < 32 ? static_cast<int>(r.members >> id & 1) : listed;
}

int PC_RuleAreaHidden(int code)
{
    const Rules& r = rules();
    return r.has & Rules::Areas && std::find(r.areas.begin(), r.areas.end(), code) == r.areas.end();
}

int PC_RuleKeyItem(int id, int count)
{
    const Rules& r = rules();
    const int book = id - kBookFirst;
    if (!(r.has & Rules::Books) || book < 0 || book > 7) {
        return count;
    }
    return r.books >> book & 1 ? std::max(count, 1) : 0;
}

int PC_RuleClass()
{
    const Rules& r = rules();
    return r.has & Rules::Class && calm() && game->area == 0 ? r.cls : -1;
}

const char* PC_StockName(int id)
{
    const Entry* e = stocked(id);
    return e ? e->name.c_str() : "?";
}

const char* PC_StockText(int id)
{
    const Entry* e = stocked(id);
    return e ? e->text.c_str() : "\0\0";
}

int PC_StockWorth(int id)
{
    const Entry* e = stocked(id);
    return e ? e->worth : 0;
}

int* PC_StockShop(int* own, int slots, int server, int kind)
{
    static std::array<int, ShopListSlots + 1> list; // (the game thread's)
    list.fill(-1);
    const std::vector<Entry>& s = stock();
    auto here = [&](const Entry& e) { return !e.taken && e.where == Entry::Shop && e.place == server * 3 + kind; };
    const int more = static_cast<int>(std::count_if(s.begin(), s.end(), here));
    int n = 0;
    for (; own && n < slots && n < ShopListSlots - more && own[n] >= 0; n++) {
        list[n] = own[n];
    }
    for (int i = 0; i < static_cast<int>(s.size()) && n < ShopListSlots; i++) {
        if (here(s[i])) {
            list[n++] = kStockCategory << 16 | i;
        }
    }
    return list.data();
}

ccItemList* PC_StockTrades(ccItemList* own, int npc, int index)
{
    const int kSlots = 16;
    static ccItemList list[kSlots]; // (the game thread's)
    const std::vector<Entry>& s = stock();
    int at = -1, last = -1;
    for (int i = 0; i < static_cast<int>(s.size()); i++) {
        const Entry& e = s[i];
        if (e.taken || e.where != (npc ? Entry::Npc : Entry::Member) || e.place != index) {
            continue;
        }
        if (at < 0) {
            std::copy(own, own + kSlots, list);
            for (int k = 0; k < kSlots; k++) {
                last = list[k].category >= 0 && list[k].id >= 0 ? k : last;
            }
            at = last + 1;
        }
        // (after their own, then in the gaps between; own is as it was, so the slots stay the save's)
        int k = 0;
        while (k < kSlots && list[(at + k) % kSlots].category >= 0 && list[(at + k) % kSlots].id >= 0) {
            k++;
        }
        if (k == kSlots) {
            break; // (one more once they've traded something away)
        }
        list[(at + k) % kSlots] = { static_cast<short>(i), kStockCategory, 1 };
    }
    return at < 0 ? own : list;
}

void PC_StockTake(int id)
{
    Binding b;
    const Entry* e = stocked(id);
    if (!e || e->taken || !read(&b) || e->id.size() > 255) {
        return;
    }
    const bool traded = e->where != Entry::Shop;
    Bytes taken = g_taken_of;
    taken.push_back(traded);
    taken.push_back(static_cast<unsigned char>(e->id.size()));
    taken.insert(taken.end(), e->id.begin(), e->id.end());
    g_stock[id].taken = true;
    g_taken_of = taken; // (so stock() doesn't read it all again, under the menu that shows it)
    std::vector<u32> w = saveExt.randomizer;
    set_section_bytes(w, b.end, kTakenSection, taken);
    saveExt.randomizer = std::move(w);
    PC_KeepSoon();
    ps2_log("[randomizer] %s: %s", traded ? "traded for" : "bought", g_stock[id].id.c_str());
}

extern "C" int PC_StockInfo(int id, char* name, int name_size, char* lines, int line_size, int* price)
{
    const std::lock_guard<std::mutex> lock(g_shown_mutex);
    if (id < 0 || id >= static_cast<int>(g_shown.size())) {
        return 0;
    }
    const Entry& e = g_shown[id];
    PC_KanjiText(name, name_size, e.name.c_str());
    const char* line = e.text.c_str();
    for (int l = 0; l < 3; l++, line += strlen(line) + 1) {
        PC_KanjiText(lines + l * line_size, line_size, line);
    }
    *price = e.worth;
    return 1;
}
