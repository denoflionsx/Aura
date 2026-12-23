// The randomizer API's game side (docs/randomizer-api.md; mmo/server/src/randomizer.rs serves it):
// while an outside program follows this player, their game reports what the server's story doesn't
// know (counters, kills, Kite, where they are), and keeps the binding of the save to a seed in it.
//
// The binding is a section of the save's extension (savext.h: `randomizer`), as words: how many of
// the seed's gifts the save has, the nine counters as they were when it was bound, then the world,
// the seed and the slot, each its bytes' count and the bytes, four a word. What a later build put
// after them stays.
#include "portability.h"
#include "source/mother.h"
#include "source/ccSaveData.h"
#include "source/common.h"
#include "source/savext.h"
#include "string.h"
#include "pc_loc.h"
#include "../net/presence.h"

#include <algorithm>
#include <string>
#include <vector>

extern "C" void ps2_log(const char* fmt, ...);
extern "C" unsigned imoq_clock_ms();
int PC_SaveShown();      // net_saves.cpp: the number of the save the server was shown, 0 none in play
bool PC_InTheWorld();    // ... Kite is logged in
int PC_StoryBorrowing(); // net_story.cpp

namespace {

const int kCounters = 9;
const unsigned kNameMost = 64; // (randomizer.rs: NAME_MOST)

struct Binding {
    unsigned applied = 0;
    unsigned bases[kCounters] = {};
    std::string names[3]; // world, seed, slot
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
    return true;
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
            m.put(bound ? std::max(0, now[i] - static_cast<int>(b.bases[i])) : now[i], 4);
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

// The question put to the player.
struct {
    int number = 0; // 0 none
    int save = 0;   // the save it was asked of
    int session = 0; // ... in which session (the window outlives it)
    std::string names[3];
} g_ask;

void answer(int number, int what)
{
    Message m(1);
    m.put(number, 2);
    m.put(what, 1);
    m.send();
}

void questions()
{
    int number = 0;
    char program[kNameMost + 1], names[3][kNameMost + 1];
    // (in a town: elsewhere enemies go on around the window)
    if (PC_InTheWorld() && game && game->area == 0 && imoq_randomizer_ask(&number, program, names[0], names[1], names[2], sizeof program)) {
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
            const std::string text = PC_LocFormat(TRG("randomizer.ask", "Play this save with {0}? This is for good."), { shown });
            imoq_question(TRG("randomizer.name", "Randomizer"), text.c_str(), TRG("randomizer.yes", "Yes"), TRG("randomizer.no", "No"), number);
            ps2_log("[randomizer] %s asks to play this save", program);
        }
    }
    int tag = 0, choice = 0;
    if (!imoq_question_answer(&tag, &choice) || !g_ask.number || tag != g_ask.number) {
        return;
    }
    if (g_ask.session != imoq_randomizer_session()) {
        g_ask.number = 0;
        return;
    }
    const bool yes = choice == 1 && PC_SaveShown() == g_ask.save;
    if (yes) {
        Binding b;
        int now[kCounters];
        counters(now);
        std::copy(now, now + kCounters, b.bases);
        std::copy(g_ask.names, g_ask.names + 3, b.names);
        write(b);
        ps2_log("[randomizer] this save is bound: %s, seed %s, slot %s", b.names[0].c_str(), b.names[1].c_str(), b.names[2].c_str());
        report(); // (the server has the binding before the answer)
    }
    answer(g_ask.number, yes ? 1 : 0);
    g_ask.number = 0;
}

} // namespace

// Each frame in a session (net_presence.cpp).
void PC_RandomizerFrame()
{
    static int on;
    static unsigned looked;
    const int now_on = imoq_randomizer_on();
    if (now_on != on) { // (another program, or another session: all of it again)
        on = now_on;
        g_sent.clear();
        g_sent_kills.clear();
        looked = 0;
    }
    if (!saveData) {
        return;
    }
    questions(); // (also without the program: the player may answer after it went)
    if (!on) {
        return;
    }
    const unsigned now = imoq_clock_ms();
    if (looked && now - looked < 200) {
        return;
    }
    looked = now ? now : 1;
    report();
}
