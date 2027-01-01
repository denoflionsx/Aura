// The party's story is the leader's (docs/online.md: story).
//
// Every game runs its own events (evmng.cpp: eventSub, each frame, every script group), against its
// own save. In a field or dungeon a party is the leader's: the leader's game plays the story there,
// and each member's plays the same events after it, from its own copy of the scripts, so everyone
// sees the scenes and every save takes the same flags, member addresses, keywords and items (an
// event marks itself done in the save as it ends: Execute).
//
// The leader sends an event when it plays in full: one that opens at a phase of a scene's load (0 to
// 4: it runs once per load) as it starts; another when its scene starts (MenuBan) or its realtime
// cutscene does (a stream: ccEventStream), or as it ends if it set its done flag (a one-off without
// a scene). Events that set nothing and show nothing are each game's own state, run every frame
// while their conditions hold (which gates are open, what Kite can examine: they follow each game's
// own party), and never travel. Where the leader is goes first (a door into a new block: members
// follow it, net_presence.cpp).
//
// A member following its leader there runs none of its own script groups and plays the leader's
// events in order instead, from where the leader played them, keeping each event's phase of the
// scene's load as the leader's did (a stream at phase 0 frees the field's files before anything draws
// from them). The leader tells each phase it reaches, and a member's load waits at each step (the
// event thread moves it on: evmng.cpp) until the leader's has gone past it, so a phase's events play
// at that phase on both. Questions answer themselves with the leader's answer. In towns every
// player keeps their own story. What a member misses (not in the party then, or there too late) it
// takes flags only (catch_up).
//
// The mmo server (its kServerStory, milestone 7d) runs every player's story, the desktop and towns
// too: there every game follows the server's steps wherever it is, as a member follows its leader
// (story_mode), and tells it what the conditions read that only it sees (evmng.cpp:
// PC_StoryFactsSend), the steps it has played (PC_StoryTaken) and the story changes it makes
// outside events (PC_StoryInput).
//
// --story-to G (debugging): once in a town, the main story before script group G is done, flags
// only, as the game does for a later volume (evmng.cpp: ccStartEvent).
//
// Joining a party (net_party.cpp): the invitation carries the leader's progress (PC_StoryProgress:
// the volume and the main story). The same as this save's: the story is shared for good, as above.
// Not: the member borrows the leader's story while in the party (below: A borrowed story), unless
// it is behind in the same volume and chooses to catch up for good first (PC_StoryCatchUpTo: the
// groups before the leader's done as --story-to does them, and the events of the leader's current
// group the leader has, flags only, without their scenes). Another volume's is borrowed too.
#include "randomizer.h"
#include "portability.h"
#include "source/mother.h"
#include "source/ccSaveData.h"
#include "source/world_man.h"
#include "source/event.h"
#include "source/message.h"
#include "source/menu.h"
#include "source/gamectrl.h"
#include "source/entctrl.h"
#include "source/party.h"
#include "stdlib.h"
#include "stddef.h"
#include "string.h"
#include "stdio.h"
#include "pc_loc.h"
#include "../net/presence.h"

extern "C" void ps2_log(const char* fmt, ...);
void ccEventFlagSet(int grp); // evmng.cpp
void PC_StoryCatchingUp(int on); // ... its steps taken to keep up with a party
int PC_EventGroupExists(int grp); // evmng.cpp: whether a script group has a script
void PC_NetLeadFloors();     // net_presence.cpp
void PC_NetLootBeforeStory(); // net_enemies.cpp: items the server gave, into the bag now
void PC_NetStoryPump();     // net_actions.cpp: the party's story notes, read now
int PC_NetMemberIs(ccChar* c); // net_members.cpp
int PC_NetMemberKite(ccChar* c); // ... with Kite's own body
int PC_CastOf(int id);
void PC_KeepSoon();                                                      // net_saves.cpp: our save to the server soon
bool PC_StoryStateNote(int peer, int kind, const void* data, int size); // below: a borrowed story's notes
int PC_StoryServerRuns();                                                // ... whether the server runs the story
static void borrow_frame();                                              // ... and its frame
void PC_StoryFactsSend(int now);                                         // evmng.cpp: the facts, to the server running the story

namespace {

const int kStory = 8;        // an event the leader played: StoryNote (party notes, net_actions.cpp)
const int kStoryAnswer = 9;  // the leader's answer to a question: AnswerNote
const int kStoryPhase = 10;  // the leader's scene load has reached a phase: PhaseNote
const int kStoryAsk = 11;    // a member asks the leader for the events it played (it may have missed some)
const int kStoryLog = 12;    // ... the leader's answer: (group, event) pairs, as many as fit
const int kStoryNotice = 13; // a line for the party's chat windows (a solo area's message)
const int kStoryWait = 18;   // the mmo server's story waits for the party to reach a boss's stage (one short: how many are on their way)
const int kStoryStep = 17;   // the party's leader did a lesson step (the tutorial's: evmng.cpp): StepNote (14 is kOcarina's)

struct StoryNote {
    short grp, ev;
    short area, field, dungeon;
    short part; // a dungeon's room (floor * 256 + block), or a field's block (0 outside: its special area's door, world_man.cpp)
};

struct AnswerNote {
    short grp, msg, select;
};

struct PhaseNote {
    short area, field, dungeon, part;
    short phase;
};

// The leader's scene load, as last told (a member's side), and how long this member's has held.
PhaseNote g_lead = { -9, -9, -9, -9, -9 };
int g_held;
PhaseNote g_told = { -9, -9, -9, -9, -9 }; // its last note as it came (g_lead changes with this member's waits)
unsigned g_lead_loads;                     // its loads so far: another place, or a phase before the last one told
bool g_lead_reloads;                       // this member has started a reload of the place before the leader (PC_StoryHold)

// The places the leader's load has gone all the way through while this member was elsewhere: it may
// be done there, or gone on, before this member's own load starts (a leader's game that loads
// faster), and says so once. A place this member leaves is off it: next time the leader's next load.
const int kPassed = 8;
PhaseNote g_passed[kPassed];
int g_passed_n;

int passed_find(int area, int field, int dungeon, int part)
{
    for (int i = 0; i < g_passed_n; i++) {
        const PhaseNote& n = g_passed[i];
        if (n.area == area && n.field == field && n.dungeon == dungeon && n.part == part) {
            return i;
        }
    }
    return -1;
}

void passed_drop(int i)
{
    if (i >= 0) {
        g_passed_n--;
        memmove(g_passed + i, g_passed + i + 1, (g_passed_n - i) * sizeof g_passed[0]);
    }
}

void passed_add(const PhaseNote& n)
{
    passed_drop(passed_find(n.area, n.field, n.dungeon, n.part));
    if (g_passed_n == kPassed) {
        passed_drop(0);
    }
    g_passed[g_passed_n++] = n;
}

void lead_note(const PhaseNote& n)
{
    bool same = n.area == g_lead.area && n.field == g_lead.field && n.dungeon == g_lead.dungeon && n.part == g_lead.part;
    if (!same && g_lead.area >= 0 && g_lead.phase <= 4) {
        passed_add(g_lead); // (it left in the middle of that load: the rest of it isn't coming)
    }
    if (n.phase < g_told.phase || n.area != g_told.area || n.field != g_told.field || n.dungeon != g_told.dungeon || n.part != g_told.part) {
        g_lead_loads++;
    }
    g_told = g_lead = n;
    g_lead_reloads = false;
    if (n.phase > 4) {
        passed_add(n);
    }
    else {
        passed_drop(passed_find(n.area, n.field, n.dungeon, n.part)); // (a new load there isn't through yet)
    }
}

// The leader's side: the event playing in full now, and whether it has gone to the party.
int g_cur_grp = -1, g_cur_ev = -1;
bool g_sent;
bool g_cur_in_field; // it began in a field or dungeon (a chapter's last event ends in a town)

// A member's side: the leader's events still to play here, and answers to their questions.
const int kQueue = 16;
StoryNote g_queue[kQueue];
int g_queued;
const int kAnswers = 8;
AnswerNote g_answers[kAnswers];
int g_answered;
bool g_replaying;
// Where this member is (area, field, dungeon, part), and whether its scene there has started. A
// move (a door, stairs) changes Kite's place at once, while the old scene is still ending; the
// new one starts loading at phase 0 (evmng.cpp: enablePhase). Nothing plays in between.
int g_at[4] = { -9, -9, -9, -9 };
bool g_arrived;
unsigned g_party_wait_at; // the last kStoryWait (the load holds while they come: PC_StoryHold)

bool in_field()
{
    return game && worldman && (game->area == 1 || game->area == 2);
}

short part() // a dungeon's room (floor and block: each is a scene), or a field's block (0 outside)
{
    return (short)(game->area == 2 ? game->GetFloor() * 256 + (game->GetBlock() & 0xFF) : (game->GetBlock() > 0 ? game->GetBlock() : 0));
}

// Milestone 6c: with a hub running event areas, the story there is the instance's. A player's
// game follows it (the leader's too): the instance's peer, -2 while none runs the place yet, -1
// the party's way. On the instance, its events are the leader's.
// The mmo server's story mode (milestone 7d): the server's peer, -1 none.
int story_mode()
{
    return game && saveData ? imoq_story_host() : -1;
}

int instance_source()
{
    int h = story_mode();
    if (h >= 0) {
        return h;
    }
    return in_field() && game->GetField() != 0 ? imoq_story_server() : -1;
}

// Whose events this game follows here: the instance's, the party leader's (a member), -1 its own.
int source()
{
    int s = instance_source();
    if (s != -1) {
        return s;
    }
    return imoq_online_active() && imoq_party_in() && !imoq_party_leading() ? imoq_party_leader() : -1;
}

// Whether this game's events go to the others: the party's leader (no instance's story here), or
// the instance running it.
bool leads_story()
{
    return imoq_online_active() && imoq_party_in() && imoq_party_leading() && instance_source() == -1;
}

bool leading_in_field()
{
    return leads_story() && in_field();
}

// A story's note to those following this game: the party.
void story_send(int kind, const void* data, int size)
{
    imoq_member_send(kind, data, size);
}

StoryNote g_cur_at; // where the event playing in full began

StoryNote where_now(int grp, int ev)
{
    StoryNote n = { (short)grp, (short)ev, (short)game->area, (short)game->GetField(), (short)(game->area == 2 ? game->GetDungeon() : -1), part() };
    return n;
}

void send(int grp, int ev)
{
    PC_NetLeadFloors(); // where the leader is, first (a door's new block, as a scene starts there)
    StoryNote n = g_cur_at.grp == grp && g_cur_at.ev == ev ? g_cur_at : where_now(grp, ev); // where it began
    story_send(kStory, &n, sizeof n);
    g_sent = true;
    ps2_log("[story] the party plays event %d.%d after the leader", grp, ev);
}

bool here(const StoryNote& n)
{
    return game->area == n.area && game->GetField() == n.field && (n.area != 2 || game->GetDungeon() == n.dungeon) && part() == n.part;
}

// Catch-up: the leader's events this game missed (it wasn't in the party then, or got there after
// the moment an event needed), taken flags only (evmng.cpp: eventCatchUp) once it is free, so its
// save keeps up with the party's story; events it already has (their done flag) are skipped. The
// leader keeps the events it played to their end this session (g_log), sent to a member on asking:
// as it joins the party.
const int kLog = 512;
short g_log[kLog][2];
int g_logged;
short g_catch[kLog][2];
int g_caught;

void catch_up(int grp, int ev)
{
    for (int i = 0; i < g_caught; i++) {
        if (g_catch[i][0] == grp && g_catch[i][1] == ev) {
            return;
        }
    }
    if (g_caught < kLog) {
        g_catch[g_caught][0] = (short)grp;
        g_catch[g_caught][1] = (short)ev;
        g_caught++;
    }
}

void forget()
{
    for (int i = 0; i < g_queued; i++) { // what was still to play goes flags only
        catch_up(g_queue[i].grp, g_queue[i].ev);
    }
    g_queued = 0;
    g_answered = 0;
}

} // namespace

// evmng.cpp (eventSub): an event plays in full here. once: it opens at one phase of the scene's
// load (0 to 4), so it runs once per load: it goes to the party at once (the member holds that phase
// for it, PC_StoryHold), whatever it shows.
void PC_StoryEventStart(int grp, int ev, int once)
{
    static int log_events = -1; // IMOQ_LOG_EVENTS=1: every event that plays in full, logged
    if (log_events < 0) {
        const char* e = getenv("IMOQ_LOG_EVENTS");
        log_events = e && *e && *e != '0' ? 1 : 0;
    }
    if (log_events) {
        // An event that starts again and again (a scene's background event: some saves have one
        // restarting several times a second) is logged once; its repeats are counted and said in
        // one line when another event plays.
        static int last_grp = -1, last_ev = -1, repeats = 0;
        if (grp == last_grp && ev == last_ev) {
            repeats++;
        }
        else {
            if (repeats) {
                ps2_log("[story] event %d.%d played %d more time%s", last_grp, last_ev, repeats, repeats == 1 ? "" : "s");
            }
            ps2_log("[story] event %d.%d plays", grp, ev);
            last_grp = grp;
            last_ev = ev;
            repeats = 0;
        }
    }
    g_cur_grp = grp;
    g_cur_ev = ev;
    g_sent = false;
    g_cur_in_field = in_field();
    if (game) {
        g_cur_at = where_now(grp, ev);
    }
    if (once && leading_in_field()) {
        send(grp, ev);
    }
}

// ... and has ended; done: it set its flag (a one-off).
void PC_StoryEventEnd(int grp, int ev, int done)
{
    if (done && !g_sent && grp == g_cur_grp && ev == g_cur_ev && g_cur_in_field && leads_story()) { // (where it began: it may have ended by leaving)
        send(grp, ev);
    }
    if (done && grp == g_cur_grp && ev == g_cur_ev && g_cur_in_field && g_logged < kLog) {
        g_log[g_logged][0] = (short)grp; // for a member who wasn't there (kStoryAsk)
        g_log[g_logged][1] = (short)ev;
        g_logged++;
    }
    g_cur_grp = g_cur_ev = -1;
}

// evmng.cpp (MenuBan, and a stream's start): a scene starts; the party plays it too, starting now.
void PC_StoryScene()
{
    if (g_replaying || g_sent) {
        return;
    }
    if (g_cur_grp >= 0 && leading_in_field()) {
        send(g_cur_grp, g_cur_ev);
    }
}

// A scene of the leader's holds Kite here (evmng.cpp: MenuBan), until it lets him go (MenuClr). That
// may be a later step, after a scene change: G11.25 ends in the cathedral with him held, and G11.27
// lets him go in Mac Anu (the mmo server sends a borrower that one too: Owner::carried).
static bool g_lead_holds;

void PC_StorySceneHolds(int on)
{
    g_lead_holds = on && g_replaying && imoq_party_in() && !imoq_party_leading();
}

// The event thread, each frame between events: a member still held where the leader's steps don't
// come (a town, or out of the party) is let go. Two seconds on: this save's own story may have the step.
static void lead_scene_over()
{
    static int frames;
    bool member = imoq_party_in() && !imoq_party_leading();
    bool over = g_lead_holds && !g_queued && game && !game->request[0] && eventMng->GetEnablePhase() > 4 && (game->area == 0 || !member);
    if (!over) {
        frames = 0;
    }
    else if (++frames >= 60) {
        frames = 0;
        ps2_log("[story] the leader's scene goes on without us: Kite is let go");
        eventMng->MenuClr();
    }
}

// evmng.cpp (the event thread, each frame): 1 when this game follows its leader's story here, not
// its own.
int PC_StoryFollowing()
{
    static bool asked;
    if (instance_source() != -1) {
        PC_NetStoryPump(); // an instance's story: its notes
    }
    if (imoq_online_active() && imoq_party_in() && !imoq_party_leading()) {
        PC_NetStoryPump(); // the game control thread may not run now (a scene loading)
        if (!asked) { // joined a party: what the leader has played that this game may have missed
            asked = true;
            char none = 0;
            imoq_member_send(kStoryAsk, &none, 1);
        }
    }
    else {
        asked = false;
    }
    // A server's story: the leader's move (a door, the stairs) goes to the members before a scene plays
    // where it leads. The frame's own (net_presence.cpp) waits for the scene to end, and the members'
    // 15 s for the leader's place were over by then (G11.22's streams in the cathedral, 2026-12-22).
    if (story_mode() >= 0 && imoq_party_in() && imoq_party_leading() && in_field()) {
        PC_NetLeadFloors();
    }
    if (leading_in_field()) { // the leader: each phase of its scene's load, as it reaches it
        static PhaseNote last = { -9, -9, -9, -9, -9 };
        PhaseNote n = { (short)game->area, (short)game->GetField(), (short)(game->area == 2 ? game->GetDungeon() : -1), part(),
            (short)eventMng->GetEnablePhase() };
        if (memcmp(&n, &last, sizeof n) != 0) {
            last = n;
            PC_NetLeadFloors(); // where, first
            story_send(kStoryPhase, &n, sizeof n);
            if (getenv("IMOQ_LOG_PHASES")) {
                ps2_log("[story] phase %d sent (area %d field %d dungeon %d part %d)", n.phase, n.area, n.field, n.dungeon, n.part);
            }
        }
    }
    if (source() == -1) {
        forget();
        g_at[0] = -9;
        g_lead = { -9, -9, -9, -9, -9 };
        g_passed_n = 0;
        return 0;
    }
    static bool was_in_field;
    if (was_in_field && !in_field() && story_mode() < 0) { // (a leader without the server says nothing of towns:
        g_lead = { -9, -9, -9, -9, -9 };                   // the next field is a new visit, the same one too)
        g_passed_n = 0;
    }
    was_in_field = in_field();
    if (!in_field() && story_mode() < 0) {
        return 0; // the leader's events wait (PC_StoryNext) while this game is on its way
    }
    if (story_mode() >= 0) {
        PC_StoryFactsSend(0); // (evmng.cpp) what the conditions read here, to the server
    }
    int at[4] = { game->area, game->GetField(), game->area == 2 ? game->GetDungeon() : -1, part() };
    int phase = eventMng->GetEnablePhase();
    if (g_at[0] == -9) {
        g_arrived = true; // following from here: the scene is this one
    }
    else if (memcmp(at, g_at, sizeof at) != 0) {
        passed_drop(passed_find(g_at[0], g_at[1], g_at[2], g_at[3]));
        g_arrived = phase <= 1; // moved: seen as the new scene loads, or still in the old one
        if (!g_arrived && g_queued) {
            ps2_log("[story] moved (phase %d): the leader's events wait for the scene here to start", phase);
        }
    }
    else if (!g_arrived && phase <= 1) {
        g_arrived = true;
        if (g_queued) {
            ps2_log("[story] the scene here has started (phase %d)", phase);
        }
    }
    memcpy(g_at, at, sizeof at);
    void PC_StoryTaken(int played);
    // The server's story: its steps are for where this game said it was. One for a place it has
    // left since (sent as it went from the desktop to The World) can't play any more: flags only,
    // and the server told, or its runner waits on it for ever.
    int PC_PartyMovingTo(int area, int field); // net_presence.cpp
    void PC_PartyToRoom(int room);             // ... the same
    int PC_StoryStepScene(int grp, int ev);    // evmng.cpp: the step shows a scene
    int PC_StoryReplaying();                   // (below)
    // A member following the leader trails it by its gate, stairs or event point (net_presence.cpp:
    // follow_gate, follow_floor): a step for the place the leader has just gone is held a while for
    // this game to get there, and plays at its phase of the scene's start, rather than taken as
    // missed (before, the scenes played on the leader only: the member had flags).
    static unsigned held_since;
    static int held_grp = -1, held_ev = -1;
    bool following = imoq_party_in() && !imoq_party_leading();
    bool away = g_queued && following && !here(g_queue[0]);
    if (!away) {
        held_grp = -1;
    }
    else if (held_grp != g_queue[0].grp || held_ev != g_queue[0].ev) {
        held_grp = g_queue[0].grp;
        held_ev = g_queue[0].ev;
        held_since = imoq_clock_ms();
        ps2_log("[story] the leader's event %d.%d is for area %d field %d: waiting for this game to get there", held_grp, held_ev, g_queue[0].area, g_queue[0].field);
    }
    // On the leader's floor but in another room of it, with a scene among the steps waiting there: it is
    // brought to that room (net_presence.cpp: follow_room), and has its 15 s from then.
    static int called_grp = -1, called_ev = -1;
    if (away && story_mode() >= 0 && game->area == 2 && !PC_StoryReplaying()) {
        for (int i = 0; i < g_queued; i++) {
            const StoryNote& n = g_queue[i];
            if (n.area != 2 || n.field != game->GetField() || n.dungeon != game->GetDungeon() || n.part >> 8 != part() >> 8 || n.part == part()) {
                break; // (a later place's: not yet)
            }
            if ((n.grp != called_grp || n.ev != called_ev) && PC_StoryStepScene(n.grp, n.ev)) {
                called_grp = n.grp;
                called_ev = n.ev;
                held_since = imoq_clock_ms();
                PC_PartyToRoom(n.part & 0xFF);
                break;
            }
        }
    }
    bool wait = away && imoq_clock_ms() - held_since < 15000;
    for (int i = 1; i < g_queued && wait && !PC_StoryReplaying(); i++) {
        wait = !here(g_queue[i]); // (this game is where the leader went next: it won't be back there)
    }
    while (story_mode() >= 0 && g_queued && !here(g_queue[0]) && !PC_PartyMovingTo(g_queue[0].area, g_queue[0].field) && !wait) {
        ps2_log("[story] the server's event %d.%d is for where this game was (area %d field %d): flags only",
            g_queue[0].grp, g_queue[0].ev, g_queue[0].area, g_queue[0].field);
        PC_StoryTaken(0);
    }
    return 1;
}

// ... the next of the leader's events to play, once this game is where the leader played it (it
// stays first until PC_StoryTaken: the event may wait for its phase of the scene's start).
int PC_StoryNext(int* grp, int* ev)
{
    // Not while a scene change waits: Kite's place has changed, but the old scene still runs and
    // would go from under the event (its menus with it).
    if (!g_queued || !here(g_queue[0]) || !g_arrived) {
        return 0;
    }
    if (game->request[0]) {
        static int held_grp = -1, held_ev = -1;
        if (held_grp != g_queue[0].grp || held_ev != g_queue[0].ev) {
            held_grp = g_queue[0].grp;
            held_ev = g_queue[0].ev;
            ps2_log("[story] the leader's event %d.%d waits: a scene change is pending (phase %d)", held_grp, held_ev, eventMng->GetEnablePhase());
        }
        return 0;
    }
    *grp = g_queue[0].grp;
    *ev = g_queue[0].ev;
    if (story_mode() >= 0) {
        PC_NetLootBeforeStory();
    }
    static int tried_grp = -1, tried_ev = -1, tried_phase = -9;
    int phase = eventMng->GetEnablePhase();
    if (*grp != tried_grp || *ev != tried_ev || phase != tried_phase) {
        tried_grp = *grp;
        tried_ev = *ev;
        tried_phase = phase;
        ps2_log("[story] the leader's event %d.%d, at phase %d here", *grp, *ev, phase);
    }
    return 1;
}

// ... it has played (or this save had it already), or can't any more (a phase of the scene's start
// it needed has passed).
void PC_StoryTaken(int played)
{
    if (!g_queued) {
        return;
    }
    ps2_log(played ? "[story] played the leader's event %d.%d" : "[story] the leader's event %d.%d can't play here (its moment has passed): flags only",
        g_queue[0].grp, g_queue[0].ev);
    if (!played) {
        catch_up(g_queue[0].grp, g_queue[0].ev);
    }
    if (story_mode() >= 0) { // the server's runner waits on it: the facts after it first
        PC_StoryFactsSend(1);
        imoq_story_done_send(g_queue[0].grp, g_queue[0].ev, played);
        PC_KeepSoon(); // (what the step gave counts as our save has it)
    }
    g_queued--;
    memmove(g_queue, g_queue + 1, g_queued * sizeof g_queue[0]);
}

// evmng.cpp (the event thread, following, after the leader's events for this phase): 1 to hold this
// scene's load where it is (it goes on from phases 0, 2 and 4: the event thread's switch) until the
// leader's has gone past it here, so the leader's events at a phase play here at that phase. Not
// for ever: the leader may be slow to arrive or gone on (seconds of nothing from it).
bool PC_NetServerWaitOver(); // net_presence.cpp: the waits for a place's instance spent

int PC_StorySceneStarts(); // evmng.cpp
int PC_SceneOwnReload(); // body.cpp

// debug_tools.cpp (IMOQ_TEST_KEEP_UP): the room of this dungeon floor the leader is in, or -1.
int PC_StoryLeadRoom()
{
    return imoq_party_in() && !imoq_party_leading() && game->area == 2 && g_lead.area == 2 && g_lead.field == game->GetField() && g_lead.dungeon == game->GetDungeon()
            && g_lead.part >> 8 == part() >> 8
        ? g_lead.part & 0xFF : -1;
}

static unsigned g_hold_ms; // when PC_StoryHold last held the load

// gamectrl.cpp's test hook: whether a scene's load is being held for the server's story (it held in
// the last 100 ms). The player can move meanwhile, but the load isn't done: the step coming may
// start a scene (mmo-server gap 3: G13's alley marker, walked to before the Mia and Elk scene came).
int PC_StoryHolding()
{
    return g_hold_ms && imoq_clock_ms() - g_hold_ms < 100;
}

int PC_StoryHold()
{
    // A new scene at the place the leader last said (the top page, then the desktop): its phases
    // from that one are the last load's, so this load waits for the leader's own.
    // (Not a member following the leader's own load: the leader's game is often the faster, and has
    // said all it will before this load starts. Forgetting it held each such load three times 15 s,
    // on a black screen: a party of 3 leaving a dungeon by a Sprite Ocarina, 2026-12-21.)
    static int scenes = -1;
    static PhaseNote loaded = { -9, -9, -9, -9, -9 }; // the place of this game's last load, and
    static unsigned loaded_with;                       // ... the leader's load it went with
    bool follows = imoq_party_in() && !imoq_party_leading() && (story_mode() >= 0 || instance_source() == -1);
    if (PC_StorySceneStarts() != scenes) {
        scenes = PC_StorySceneStarts();
        if (!follows) {
            g_lead = { -9, -9, -9, -9, -9 };
        }
        // A member's reload of the place it was in (after a boss: G108.23) may start before the leader's:
        // the leader's phase is still its last load's, past this one's. It waits for the leader's new
        // load, or the scenes at the phases it went past are missed (G108.25's stream, 2026-12-22).
        PhaseNote here = { (short)game->area, (short)game->GetField(), (short)(game->area == 2 ? game->GetDungeon() : -1), part(), 0 };
        // (Not its own reload, for a new body or class: the leader's game makes none to wait for.)
        g_lead_reloads = false;
        if (follows && !PC_SceneOwnReload() && memcmp(&here, &loaded, sizeof here) == 0 && g_lead_loads == loaded_with && g_lead.phase > 4
            && g_lead.area == here.area && g_lead.field == here.field && g_lead.dungeon == here.dungeon && g_lead.part == here.part) {
            ps2_log("[story] the place loads again here before the leader's: waiting for its load");
            g_lead.phase = -1;
            g_lead_reloads = true;
            passed_drop(passed_find(here.area, here.field, here.dungeon, here.part));
        }
        loaded = here;
        loaded_with = g_lead_loads;
    }
    int phase = eventMng->GetEnablePhase();
    if (!g_arrived || (phase != 0 && phase != 2 && phase != 4)) {
        g_held = 0;
        return 0;
    }
    // The server's story waits for the party at a boss's stage (its notes come every 2 s while it
    // does): this load waits with it, so the boss's scene and fight start for everyone together.
    // (Not a member: it waits for the leader's phases anyway, and must arrive for the wait to end.)
    if (g_party_wait_at && imoq_clock_ms() - g_party_wait_at < 5000 && !(imoq_party_in() && !imoq_party_leading())) {
        g_held = 0; // (the wait for the leader's phases starts over after it)
        PC_NetLeadFloors(); // (the frame's own doesn't run while the load waits: the members are told to come)
        return 1;
    }
    g_party_wait_at = 0;
    bool same = g_lead.area == game->area && g_lead.field == game->GetField() && g_lead.dungeon == (game->area == 2 ? game->GetDungeon() : -1)
        && g_lead.part == part();
    if (same && !g_lead_reloads) {
        loaded_with = g_lead_loads;
    }
    bool instance = instance_source() != -1; // an instance's story: it runs every room the party is in
    // (the mmo server's story runs where its owner, the party's leader, is: a dungeon place the
    // leader isn't in has no passes coming, and a member following the leader's floors arrives
    // after the leader has gone on. Before, each floor held twice for 15 s, and a member fell so
    // far behind that the leader's boss was over before it reached the stage.)
    bool server_story = story_mode() >= 0;
    // (the story's owner on the mmo server holds a room's load too: the server runs where the
    // owner is and answers each load, and a step at phase 0 of a room, G29.14's characters, must
    // run before the load goes past it. Gap 3; before, only a member's rooms weren't held)
    bool member = imoq_party_in() && !imoq_party_leading();
    if ((same && g_lead.phase > phase) || (!same && game->area == 2 && (!instance || (server_story && member)))) {
        g_held = 0; // past it; or a dungeon's room the leader isn't in (members walk its rooms freely)
        return 0;
    }
    if (follows && !same && passed_find(game->area, game->GetField(), game->area == 2 ? game->GetDungeon() : -1, part()) >= 0) {
        if (phase == 0) {
            ps2_log("[story] the leader has been through this place's load and gone on: not waiting");
        }
        g_held = 0;
        return 0;
    }
    // An instance that hasn't come for this place in the time all the waits for it share
    // (net_presence.cpp): not waited for again here.
    if (instance && !same && story_mode() < 0 && PC_NetServerWaitOver()) {
        if (g_held) {
            ps2_log("[story] no instance came for this place: going on");
        }
        g_held = 0;
        return 0;
    }
    // The leader here and behind (its scenes take time), or not here yet (an instance: on its way):
    // the network's time (ms), not the game's.
    unsigned limit = g_lead_reloads ? 15000 : same ? 60000 : instance ? 15000 : 5000;
    static unsigned since;
    if (getenv("IMOQ_LOG_SCENES") && g_held % 120 == 0) {
        imoq_debug_places();
    }
    if (g_held == 0) {
        since = imoq_clock_ms();
        ps2_log("[story] holding phase %d for the leader (%s)", phase, same ? "here, behind" : "not here yet");
    }
    ++g_held;
    if (imoq_clock_ms() - since > limit) {
        ps2_log("[story] the leader hasn't come past phase %d here: going on", phase);
        g_held = 0;
        if (follows) { // (once a load, not at each of its phases)
            g_lead = { (short)game->area, (short)game->GetField(), (short)(game->area == 2 ? game->GetDungeon() : -1), part(), 99 };
        }
        g_lead.phase = 99; // until it says otherwise
        return 0;
    }
    g_hold_ms = imoq_clock_ms();
    return 1;
}

int PC_StoryReplaying()
{
    return g_replaying ? 1 : 0;
}

void PC_StoryReplay(int on)
{
    g_replaying = on != 0;
    if (!on) {
        g_answered = 0; // the event's questions are over
    }
}

// evmng.cpp (a question, in the field): the leader's answer goes to the party.
void PC_StoryAnswered(int grp, int msg, int select)
{
    AnswerNote n = { (short)grp, (short)msg, (short)select };
    if (!g_replaying && leading_in_field()) {
        imoq_member_send(kStoryAnswer, &n, sizeof n);
    }
    else if (g_replaying && imoq_story_leading()) { // the party's leader, in an instance's story: its answer is the story's
        ps2_log("[story] answered %d: to the instance", select);
        imoq_story_note(kStoryAnswer, &n, sizeof n);
    }
}

// The tutorial's lessons (group 3, the first field): steps the player does with the pad, the event
// waiting for them (evmng.cpp: 0x25-0x27 the camera, 0x96 a menu lesson, 0x99 the fight). Where a
// server runs the story, the party leader's game tells it each step they've done (kStoryStep: the
// event and the step's number in it, counted alike on both).
namespace {
struct StepNote {
    short grp, ev, tag, n;
};
int g_step_grp = -1, g_step_ev = -1, g_step_n; // the event whose steps are counted, and how many so far
StepNote g_step_at[8];                          // the steps by number (step & 7)
} // namespace

int PC_StoryStep(int grp, int ev, int tag)
{
    if (grp != g_step_grp || ev != g_step_ev) {
        g_step_grp = grp;
        g_step_ev = ev;
        g_step_n = 0;
    }
    int step = g_step_n++;
    StepNote& n = g_step_at[step & 7];
    n.grp = (short)grp;
    n.ev = (short)ev;
    n.tag = (short)tag;
    n.n = (short)step;
    return step;
}

void PC_StoryStepDone(int step)
{
    if (g_replaying && imoq_story_leading()) { // the party's leader, in an instance's story
        StepNote n = g_step_at[step & 7];
        ps2_log("[story] did lesson step %d (0x%x) of event %d.%d: to the instance", n.n, n.tag, n.grp, n.ev);
        imoq_story_note(kStoryStep, &n, sizeof n);
    }
}

// Whether the story wants Kite on the target list: an event takes the party off it while it holds
// the scene (evmng.cpp: MenuBan) and gives it back (MenuClr), and puts Kite back on or off in
// between (0x42: the tutorial does, so its circle opens as he walks to it). The mmo
// server's enemies and portals go by it (PC_StoryFactsSend).
namespace {
int g_kite_listed = 1;
}

void PC_StoryKiteListed(int on)
{
    bool changed = (on != 0) != (g_kite_listed != 0);
    g_kite_listed = on != 0;
    // The server running our story: told now, not once the event has played. Its enemies and
    // portals leave Kite alone by this, and an event holds its thread for its whole length (the
    // tutorial's lesson: the server never heard, and the Goblin came and hit him as Orca talked).
    if (changed && story_mode() >= 0) {
        PC_StoryFactsSend(1);
    }
}

// ... a new scene enters him again (evmng.cpp: ccStartThEvent): told with the scene's first facts
// (what they read isn't there yet).
void PC_StoryKiteReset()
{
    g_kite_listed = 1;
}

int PC_StoryPlayersTargetable()
{
    return g_kite_listed;
}

// ... a question waits for its answer on a member playing the leader's event: the leader's, as if
// chosen here (message.cpp: Check closes the box with select + 1, as confirming does).
void PC_StoryAnswerWait(ccMessage* box, int grp, int msg)
{
    if (!g_replaying || box->waitCloseCnt) {
        return;
    }
    for (int i = 0; i < g_answered; i++) {
        if (g_answers[i].grp == grp && g_answers[i].msg == msg) {
            box->select = (short)(g_answers[i].select - 1);
            box->cursol = 4;
            box->waitCloseCnt = 2;
            ps2_log("[story] the leader answered %d", g_answers[i].select);
            g_answered--;
            g_answers[i] = g_answers[g_answered];
            return;
        }
    }
}

void PC_StoryTaken(int played);
int PC_StoryReplaying();

// net_actions.cpp: a story note from the party (only the leader's count, but a member's asking).
void PC_NetStoryNote(int peer, int kind, const void* data, int size)
{
    if (PC_StoryStateNote(peer, kind, data, size)) {
        return;
    }
    if (kind == kStoryAsk) {
        if (imoq_party_leading()) { // all it played: the party takes what it lacks (their done flags)
            ps2_log("[story] a member asks for the story so far: %d event(s)", g_logged);
            for (int i = 0; i < g_logged; i += 60) {
                int n = g_logged - i < 60 ? g_logged - i : 60;
                imoq_member_send(kStoryLog, g_log[i], n * 4);
            }
        }
        return;
    }
    if (peer != source() || source() < 0) {
        return;
    }
    if (kind == kStoryNotice && size > 0 && size <= 80 && ((const char*)data)[size - 1] == 0) {
        imoq_party_notice((const char*)data);
        return;
    }
    if (kind == kStoryLog && size % 4 == 0) {
        const short* pairs = (const short*)data;
        for (int i = 0; i < size / 4; i++) {
            if (pairs[i * 2] >= 0 && pairs[i * 2] < 450 && pairs[i * 2 + 1] >= 0 && pairs[i * 2 + 1] < 62
                && saveData && !(saveData->eventFlag[pairs[i * 2]] & ((slong)1 << pairs[i * 2 + 1]))) {
                catch_up(pairs[i * 2], pairs[i * 2 + 1]);
            }
        }
        return;
    }
    if (kind == kStory && size == (int)sizeof(StoryNote)) {
        StoryNote n;
        memcpy(&n, data, sizeof n);
        if (g_queued && (g_queue[g_queued - 1].area != n.area || g_queue[g_queued - 1].field != n.field
                            || g_queue[g_queued - 1].dungeon != n.dungeon || g_queue[g_queued - 1].part != n.part)) {
            // (the first of them may be playing here now, its scene a moment behind the leader's: it stays
            // first, for PC_StoryTaken when it ends. Taken here, that crossed off the next one, unseen.)
            const StoryNote playing = g_queue[0];
            const int keep = PC_StoryReplaying();
            if (keep) {
                g_queued--;
                memmove(g_queue, g_queue + 1, g_queued * sizeof g_queue[0]);
            }
            // A server's story: those of the place this game is still in play here before it goes on (its
            // scene before them took longer than the leader's: G11.25, 2026-12-22).
            StoryNote stay[kQueue];
            int stays = 0;
            if (story_mode() >= 0 && g_arrived && !game->request[0]) {
                int left = 0;
                for (int i = 0; i < g_queued; i++) {
                    if (here(g_queue[i])) {
                        stay[stays++] = g_queue[i];
                    }
                    else {
                        g_queue[left++] = g_queue[i];
                    }
                }
                g_queued = left;
                if (stays) {
                    ps2_log("[story] the leader has moved on: %d event(s) of this place still play here", stays);
                }
            }
            if (g_queued) {
                ps2_log("[story] the leader has moved on: %d event(s) of where they were taken flags only", g_queued);
            }
            while (g_queued) { // the leader is elsewhere now: what they played where this game never got
                PC_StoryTaken(0); // (and a server running our story told: it goes into ours there too)
            }
            if (keep) {
                g_queue[g_queued++] = playing;
            }
            for (int i = 0; i < stays; i++) {
                g_queue[g_queued++] = stay[i];
            }
        }
        if (g_queued < kQueue) {
            g_queue[g_queued++] = n;
        }
    }
    else if (kind == kStoryWait && size == (int)sizeof(short)) {
        short n;
        memcpy(&n, data, sizeof n);
        if (!g_party_wait_at || imoq_clock_ms() - g_party_wait_at > 5000) {
            ps2_log("[story] the story waits for %d of the party to reach the boss's stage", n);
            char line[96];
            snprintf(line, sizeof line, TR("story.waiting_for_of_your_party_to", "Waiting for %d of your party to arrive..."), n);
            imoq_party_notice(line);
        }
        // (never 0, "no wait", and never later than now: "| 1" put an even ms 1 ahead, which as an age
        // is huge, and the wait was dropped; a member missed G312.11's streams, 2026-12-22)
        g_party_wait_at = imoq_clock_ms();
        if (!g_party_wait_at) {
            g_party_wait_at = ~0u;
        }
    }
    else if (kind == kStoryPhase && size == (int)sizeof(PhaseNote)) {
        PhaseNote n;
        memcpy(&n, data, sizeof n);
        lead_note(n);
        if (getenv("IMOQ_LOG_PHASES")) {
            ps2_log("[story] leader's phase %d (area %d field %d dungeon %d part %d); here area %d field %d part %d", g_lead.phase, g_lead.area, g_lead.field,
                g_lead.dungeon, g_lead.part, game ? game->area : -9, game ? game->GetField() : -9, game ? part() : -9);
        }
    }
    else if (kind == kStoryAnswer && size == (int)sizeof(AnswerNote)) {
        if (g_answered == kAnswers) {
            g_answered--;
            memmove(g_answers, g_answers + 1, g_answered * sizeof g_answers[0]);
        }
        memcpy(&g_answers[g_answered++], data, sizeof(AnswerNote));
    }
}

// Solo areas: the story closes some to a party (ML0110's "come alone", the Gob brothers', MG0520's
// Elk "only with you"), blocking their keywords at the gate while the party is too big (evmng.cpp:
// an area code blocked by an event whose conditions are the party's size). Players count as
// members, so a party of players is turned away there; the game says so in Kite's words, and the
// party is told it's a solo area: leave the party and go in alone (or with that member only).
namespace {
const int kSolo = 32;
int g_solo[kSolo][2]; // area code, the one member who may come (-1: none)
int g_solos;

const char* const kCastName[18] = { "Kite", "Mia", "Orca", "Marlo", "Sanjuro", "Nuke Usagimaru", "Balmung", "Moonstone", "Piros",
    "Wiseman", "Elk", "Natsume", "Rachel", "Gardenia", "Terajima Ryoko", "BlackRose", "Mistral", "Helba" };

void notice(const char* text) // here, and in the party's chat windows
{
    imoq_party_notice(text);
    imoq_member_send(kStoryNotice, text, (int)strlen(text) + 1);
}
} // namespace

// evmng.cpp (an area code blocked, lv 2): area code is closed to a party of this size.
void PC_StorySoloArea(int code, int member)
{
    for (int i = 0; i < g_solos; i++) {
        if (g_solo[i][0] == code) {
            g_solo[i][1] = member;
            return;
        }
    }
    if (g_solos < kSolo) {
        g_solo[g_solos][0] = code;
        g_solo[g_solos][1] = member;
        g_solos++;
        ps2_log("[story] area %d is a solo area (%s)", code, member < 0 ? "alone" : "with one member");
    }
}

// menu.cpp (the Chaos Gate), keywords w0 w1 w2 turned away (ccEvent::CheckAreaCode): if they are a
// solo area's and the party has other players, why.
void PC_GateRefused(int w0, int w1, int w2)
{
    if (!imoq_online_active() || !imoq_party_in() || !game || !worldman) {
        return;
    }
    for (int i = 0; i < g_solos; i++) {
        int code = g_solo[i][0];
        EVENTAREA_INFO* info = worldman->GetEventAreaInfo(code);
        WORDPARAM* a = worldman->GetWordParamFromEvCode(code, 0);
        WORDPARAM* b = worldman->GetWordParamFromEvCode(code, 1);
        WORDPARAM* c = worldman->GetWordParamFromEvCode(code, 2);
        if (!info || !a || !b || !c || a->ID != w0 || b->ID != w1 || c->ID != w2) {
            continue;
        }
        char line[80];
        snprintf(line, sizeof line, TR("story.solo_area", "Solo area: %s %s %s."), info->wordA, info->wordB, info->wordC);
        notice(line);
        int m = g_solo[i][1];
        if (m < 0) {
            notice(TR("story.leave_the_party_each_player_goes", "Leave the party: each player goes in alone."));
        }
        else {
            snprintf(line, sizeof line, TR("story.only_kite_and_may_go_leave", "Only Kite and %s may go: leave the party."), m < 18 ? kCastName[m] : TR("story.one_member", "one member"));
            notice(line);
            snprintf(line, sizeof line, TR("story.a_player_in_s_body_may", "(A player in %s's body may stay with you.)"), m < 18 ? kCastName[m] : TR("story.that_member", "that member"));
            notice(line);
        }
        return;
    }
}

// evmng.cpp (the event thread, each frame): the next event to catch up on (flags only), once this
// game is free: no scene playing, no scene change waiting, none of the leader's events playing.
int PC_StoryCatchUpNext(int* grp, int* ev)
{
    if (!g_caught || !saveData || !game || !eventMng || eventMng->puppetShow || game->request[0] || g_replaying) {
        return 0;
    }
    while (g_caught) {
        int g = g_catch[0][0], e = g_catch[0][1];
        g_caught--;
        memmove(g_catch, g_catch + 1, g_caught * sizeof g_catch[0]);
        if (!(saveData->eventFlag[g] & ((slong)1 << e))) {
            ps2_log("[story] catching up on the leader's event %d.%d (flags only)", g, e);
            *grp = g;
            *ev = e;
            return 1;
        }
    }
    return 0;
}

namespace {
const slong kGroupEnd = (slong)1 << 63, kGroupDone = (slong)1 << 62;
int g_catch_to = -1; // PC_StoryCatchUpTo, for the event thread
unsigned long long g_catch_mask;

// The main story's script groups in this volume: Vol. 1's 1 to 49, a later volume's 100 to 149,
// 200 to 249 or 300 to 349 (its sidequests follow, from 50 on).
int main_first()
{
    return volumeNum <= 1 ? 1 : (volumeNum - 1) * 100;
}
int main_end()
{
    return (volumeNum <= 1 ? 0 : (volumeNum - 1) * 100) + 50;
}

// The main story's groups before to done, flags only (ccEventFlagSet: every event at level 1, which
// sets the group's end, bit 63), and that end taken as the game takes it when the event thread
// starts (ccStartThEvent: bit 62, what the next group waits for), so group to can start at once.
int jump_to(int to)
{
    int n = 0;
    for (int grp = main_first(); grp < to && grp < main_end(); grp++) {
        if (!PC_EventGroupExists(grp)) {
            continue;
        }
        if (!(saveData->eventFlag[grp] & (kGroupEnd | kGroupDone))) {
            ccEventFlagSet(grp);
            n++;
        }
        if (saveData->eventFlag[grp] & kGroupEnd) {
            saveData->eventFlag[grp] |= kGroupDone;
        }
    }
    return n;
}
} // namespace

// The main story's progress: the volume times 1000 plus the group after the last of its main
// script groups done (main_end: all; main_first: none), and which of that group's events are
// (eventFlag's bits 0 to 61). Two saves agree when both are the same.
int PC_StoryProgress(unsigned long long* mask)
{
    *mask = 0;
    if (!saveData) {
        return -1;
    }
    int next = main_first();
    for (int grp = main_first(); grp < main_end(); grp++) {
        if (saveData->eventFlag[grp] & (kGroupEnd | kGroupDone)) {
            next = grp + 1;
        }
    }
    if (next < main_end()) {
        *mask = (unsigned long long)saveData->eventFlag[next] & (((unsigned long long)1 << 62) - 1);
    }
    return volumeNum * 1000 + next;
}

// ... its volume
int PC_StoryVolume(int progress)
{
    return progress / 1000;
}

// Whether a's progress (PC_StoryProgress) is behind b's.
int PC_StoryBehind(int a, unsigned long long amask, int b, unsigned long long bmask)
{
    return a < b || (a == b && (bmask & ~amask) != 0);
}

// net_party.cpp, joining a party further on: catch up to its leader's progress (flags only), on
// the event thread once in a town.
void PC_StoryCatchUpTo(int grp, unsigned long long mask)
{
    g_catch_to = grp;
    g_catch_mask = mask;
}

// debug_tools.cpp (PC_StoryJump, from the event thread each frame): our progress for invitations;
// then, once in a town, a catch-up to a leader's.
void PC_NetStoryJump()
{
    lead_scene_over();
    borrow_frame();
    if (saveData && imoq_online_active()) {
        unsigned long long mask;
        int grp = PC_StoryProgress(&mask);
        imoq_story_progress(grp, mask);
    }
    if (!saveData || !game || !worldman || game->area != 0) {
        return;
    }
    if (g_catch_to > 0 && g_catch_to / 1000 != volumeNum) {
        ps2_log("[story] no catching up to a leader in another volume");
        g_catch_to = -1;
    }
    if (g_catch_to > 0) {
        int to = g_catch_to % 1000 < main_end() ? g_catch_to % 1000 : main_end();
        g_catch_to = -1;
        PC_StoryCatchingUp(1);
        int n = jump_to(to), events = 0;
        PC_StoryCatchingUp(0);
        if (to < main_end()) { // the leader's current group: the events it has (in order, as they played)
            for (int ev = 0; ev < 62; ev++) {
                if ((g_catch_mask >> ev & 1) && !(saveData->eventFlag[to] & ((slong)1 << ev))) {
                    catch_up(to, ev);
                    events++;
                }
            }
        }
        ps2_log("[story] caught up to the leader's story: %d script group(s) done, %d event(s) of group %d to take (flags only)", n, events, to);
    }
}

// A borrowed story (docs/online.md: A borrowed story). A member whose story doesn't agree with the
// leader's (another point in the main story) plays the leader's for as long as it is in the party:
// its own story is stashed, the leader's copied in, and its own comes back in a town once the party
// is over. A save written meanwhile (by hand or the autosave: sdmng.cpp, WriteSlot) holds the
// stashed story, so nothing borrowed ever reaches the memory card. Virus cores, Grunty food and Ryu
// Books the member finds (or spends) meanwhile are its own: they go to its own story's counts.
//
// The story is what the events read and write: the event flags and status counters (the save
// extension's too), keywords, key items, mail, web news and BBS states, the desktop's unlocks, the
// gate lists, who has joined the party and their addresses, the towns open, closed areas, the
// erosion and the volume. Everything else is the
// player's own (levels, items, money, equipment, growth, play time).
#include "source/savext.h"
#include "source/spcchar.h"
#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

namespace {

const int kStoryStateAsk = 15; // a member borrowing asks the leader for its story
const int kStoryState = 16;    // ... a piece of it: StatePiece, then the bytes
const int kStoryVolume = 19;   // the leader tells its members its story's volume (a short), now and then
const int kInputNextVolume = 4; // kStoryInput: on to the next volume after a clear (the volumes cleared)
int g_next_volume;             // ... to tell the server, once the ending's step is done there (0: nothing)
int g_lead_volume;             // ... as this member last heard it (0: not yet)

struct Region {
    size_t at, size;
};
#define STORY_REGION(f) { offsetof(ccSaveData, f), sizeof(((ccSaveData*)0)->f) }
const Region kRegions[] = {
    STORY_REGION(impItemList),
    // partyMemberFlag (who has joined), the addresses (partyMemberCall, its store), partyMemberExp,
    // partyMemberSave, townMoveFlag (the towns open): one run, each set by events (evmng.cpp)
    { offsetof(ccSaveData, partyMemberFlag), offsetof(ccSaveData, townMoveFlag) + sizeof(((ccSaveData*)0)->townMoveFlag) - offsetof(ccSaveData, partyMemberFlag) },
    STORY_REGION(dtWallpaperList),
    STORY_REGION(dtBgmList),
    STORY_REGION(dtStrList),
    // mailList, mailOrderList, webnewsList, bbsList, eventEntry, the gate lists, wordList,
    // eventFlag, eventStatus, areaBan, protectArea: one run in the save
    { offsetof(ccSaveData, mailList), offsetof(ccSaveData, protectArea) + sizeof(((ccSaveData*)0)->protectArea) - offsetof(ccSaveData, mailList) },
    STORY_REGION(erosion),
    STORY_REGION(clearFlag), // (the volume: ccGetVolumeFromSave, mother.cpp)
};
#undef STORY_REGION

using Bytes = std::vector<unsigned char>;

void put(Bytes& b, const void* p, size_t n)
{
    b.insert(b.end(), (const unsigned char*)p, (const unsigned char*)p + n);
}
template <class T> void put_v(Bytes& b, T v)
{
    put(b, &v, sizeof v);
}

struct Reader {
    const Bytes& b;
    size_t at = 0;
    bool ok = true;
    void get(void* p, size_t n)
    {
        if (!ok || at + n > b.size()) {
            ok = false;
            memset(p, 0, n);
            return;
        }
        memcpy(p, b.data() + at, n);
        at += n;
    }
    template <class T> T v()
    {
        T x;
        get(&x, sizeof x);
        return x;
    }
};

const unsigned kMagic = 0x31425453; // "STB1"

// This game's story now, serialized.
Bytes capture()
{
    Bytes b;
    ccSyncExtensionToSave(); // (the key items' runtime list into the save)
    put_v(b, kMagic);
    for (const Region& r : kRegions) {
        put(b, (const unsigned char*)saveData + r.at, r.size);
    }
    const ccSaveExtension& x = saveExt;
    put_v(b, (int)x.keywordBits.size());
    for (unsigned w : x.keywordBits) {
        put_v(b, w);
    }
    put_v(b, (int)x.eventSteps.size());
    for (const auto& s : x.eventSteps) {
        put_v(b, s.grp);
        put_v(b, (int)s.bits.size());
        for (unsigned w : s.bits) {
            put_v(b, w);
        }
    }
    put_v(b, (int)x.eventWords.size());
    for (const auto& w : x.eventWords) {
        put_v(b, w.grp);
        put_v(b, w.word);
    }
    put_v(b, (int)x.keyItems.size());
    for (signed char k : x.keyItems) {
        put_v(b, k);
    }
    int tables = 0;
    for (const auto& t : x.tableValues) {
        tables += t.table != (int)SaveTable::Trade;
    }
    put_v(b, tables);
    for (const auto& t : x.tableValues) {
        if (t.table != (int)SaveTable::Trade) { // (trade counts are the player's)
            put_v(b, t.table);
            put_v(b, t.id);
            put_v(b, t.sub);
            put_v(b, t.value);
        }
    }
    put_v(b, (int)x.eventStatus.size());
    for (signed char s : x.eventStatus) {
        put_v(b, s);
    }
    return b;
}

// ... and a story taken in (one capture made); false, and nothing changed, if it doesn't read.
// The volume follows the story's (play: not for the moment a save is written).
bool take_story(const Bytes& story, bool play = true)
{
    Reader r{ story };
    if (r.v<unsigned>() != kMagic) {
        return false;
    }
    size_t fixed = 0;
    for (const Region& g : kRegions) {
        fixed += g.size;
    }
    if (story.size() < 4 + fixed) {
        return false;
    }
    // Read it all first, then change the save
    std::vector<Bytes> parts;
    for (const Region& g : kRegions) {
        Bytes p(g.size);
        r.get(p.data(), g.size);
        parts.push_back(std::move(p));
    }
    ccSaveExtension x;
    for (int n = r.v<int>(); r.ok && n > 0 && n < 1 << 20; n--) {
        x.keywordBits.push_back(r.v<unsigned>());
    }
    for (int n = r.v<int>(); r.ok && n > 0 && n < 1 << 20; n--) {
        ccSaveExtension::EventSteps s;
        s.grp = r.v<int>();
        for (int m = r.v<int>(); r.ok && m > 0 && m < 1 << 20; m--) {
            s.bits.push_back(r.v<unsigned>());
        }
        x.eventSteps.push_back(s);
    }
    for (int n = r.v<int>(); r.ok && n > 0 && n < 1 << 20; n--) {
        ccSaveExtension::EventWord w;
        w.grp = r.v<int>();
        w.word = r.v<slong>();
        x.eventWords.push_back(w);
    }
    for (int n = r.v<int>(); r.ok && n > 0 && n < 1 << 20; n--) {
        x.keyItems.push_back(r.v<signed char>());
    }
    for (int n = r.v<int>(); r.ok && n > 0 && n < 1 << 20; n--) {
        ccSaveExtension::TableValue t;
        t.table = r.v<int>();
        t.id = r.v<int>();
        t.sub = r.v<int>();
        t.value = r.v<int>();
        x.tableValues.push_back(t);
    }
    for (int n = r.v<int>(); r.ok && n > 0 && n < 1 << 20; n--) {
        x.eventStatus.push_back(r.v<signed char>());
    }
    if (!r.ok || r.at != story.size()) {
        return false;
    }
    ccSyncExtensionToSave(); // (what isn't story, as it is now, into the save first)
    for (size_t i = 0; i < std::size(kRegions); i++) {
        memcpy((unsigned char*)saveData + kRegions[i].at, parts[i].data(), kRegions[i].size);
    }
    saveExt.keywordBits = x.keywordBits;
    saveExt.eventSteps = x.eventSteps;
    saveExt.eventWords = x.eventWords;
    saveExt.keyItems = x.keyItems;
    for (const auto& t : saveExt.tableValues) {
        if (t.table == (int)SaveTable::Trade) {
            x.tableValues.push_back(t);
        }
    }
    saveExt.tableValues = x.tableValues;
    saveExt.eventStatus = x.eventStatus;
    ccSyncExtensionFromSave(); // (the runtime lists from the save again: key items, storage)
    if (play) {
        volumeNum = ccGetVolumeFromSave(saveData);
    }
    return true;
}

// After a story was taken in or given back in a town: another volume, or a town the story hasn't
// opened (townMoveFlag), loads the town again (the first one open, if this one isn't), so what it
// shows is the story's.
void settle_town(int was_volume)
{
    if (!game || !worldman || game->area != 0) {
        return;
    }
    int town = game->town;
    const int towns = PC_RuleTowns(saveData->townMoveFlag); // (a randomizer's servers count as open)
    bool open = town >= 0 && town < 16 && ((towns | saveData->townMoveFlag) & (1 << town));
    if (volumeNum == was_volume && open) {
        return;
    }
    if (!open) {
        town = 0;
        for (int t = 0; t < 16; t++) {
            if (towns & (1 << t)) {
                town = t;
                break;
            }
        }
    }
    ps2_log("[story] Vol. %d now (was %d): into town %d again", volumeNum, was_volume, town);
    ccSpcManager.DeleteNoPartyMember();
    game->ChangeArea(0, town);
}

// A member's side
bool g_borrow_want;  // joined to borrow: ask for the leader's story once in the party
int g_borrow_asked;  // frames since asking (asked again after a while)
Bytes g_incoming;    // the leader's story as its pieces come
std::vector<bool> g_pieces;
Bytes g_lent;        // ... complete, to take in at the next safe moment
bool g_borrowing;    // the leader's story is in this game now
Bytes g_stash;       // this game's own story meanwhile
const int kInputBorrow = 3; // kStoryInput: the leader's story is in this game (1), or ours is back (0)
std::vector<char> g_lent_keys; // the leader's key items as they were taken in

// Key items anyone finds or spends while playing (virus cores, Grunty food, a Data Drain's Ryu
// Books), not a story's: those found while borrowing are this player's own.
bool found_key_item(int id)
{
    return (id >= 0 && id <= 11) || (id >= 26 && id <= 41) || (id >= 273 && id <= 280);
}

// How many of each this player found (spent: less than 0) since borrowing the story.
std::vector<int> keys_since()
{
    std::span<char> now = saveData->KeyItems();
    std::vector<int> d(now.size());
    for (size_t i = 0; i < d.size() && i < g_lent_keys.size(); i++) {
        d[i] = found_key_item((int)i) ? now[i] - g_lent_keys[i] : 0;
    }
    return d;
}

void add_keys(const std::vector<int>& d)
{
    std::span<char> now = saveData->KeyItems();
    for (size_t i = 0; i < d.size() && i < now.size(); i++) {
        now[i] = (char)std::clamp(now[i] + d[i], 0, 99);
    }
}
char g_lender[32];

#pragma pack(push, 1)
struct StatePiece {
    int total; // the story's bytes
    short index, count;
};
#pragma pack(pop)
const int kPieceBytes = 240 - (int)sizeof(StatePiece);

void give_back(const char* why, bool in_town = true)
{
    if (!g_borrowing) {
        return;
    }
    int was_volume = volumeNum;
    std::vector<int> found = keys_since();
    bool ok = take_story(g_stash);
    ps2_log("[story] %s: this save's own story is back%s", why, ok ? "" : " (it didn't read: kept the leader's)");
    if (ok) {
        add_keys(found);
        for (size_t i = 0; i < found.size(); i++) {
            if (found[i]) {
                ps2_log("[story] key item %d: %+d meanwhile, %d now", (int)i, found[i], saveData->KeyItems()[i]);
            }
        }
        g_borrowing = false;
        g_stash.clear();
        imoq_party_notice(TR("story.your_own_story_is_back", "Your own story is back."));
        if (in_town) {
            settle_town(was_volume);
        }
    }
}
} // namespace

// The story as a member borrowing it gets it (capture above), for IMOQ_STORY_DUMP (net_saves.cpp):
// the mmo server's reader is checked against it.
std::vector<unsigned char> PC_NetStoryCapture()
{
    return capture();
}

// net_party.cpp: joined a party whose story this save doesn't share: borrow it (lender: the leader).
void PC_StoryBorrow(const char* lender)
{
    g_borrow_want = true;
    g_borrow_asked = -1;
    g_lent.clear();
    g_incoming.clear();
    g_pieces.clear();
    snprintf(g_lender, sizeof g_lender, "%s", lender ? lender : TR("story.the_leader", "the leader"));
}

// evmng.cpp Start_Next_Volume. Told from borrow_frame, in the next volume's first scene: the server
// counts the clear only when the ending's step is reported done, after this.
void PC_StoryNextVolume(int clears)
{
    g_next_volume = clears;
}

int PC_StoryBorrowing()
{
    return g_borrowing ? 1 : 0;
}

// randomizer.cpp: something of the story's a program gives this save (key: a key item): into its own
// story while the leader's is played, or it would go back with that one. The key items anyone finds
// (found_key_item) are of use now and come along when it ends (keys_since).
void PC_WithOwnStory(void (*give)(int id, int n), int id, int n, int key)
{
    if (!g_borrowing || (key && found_key_item(id))) {
        give(id, n);
        return;
    }
    Bytes lent = capture();
    if (!take_story(g_stash, false)) {
        give(id, n);
        return;
    }
    give(id, n);
    g_stash = capture();
    take_story(lent, false);
    ps2_log("[story] a gift went to this save's own story, put aside meanwhile");
}

// sdmng.cpp (WriteSlot): about to write the save (on: 1) and done (0): while borrowing, the save
// holds this game's own story, not the leader's.
void PC_SaveOwnStory(int on)
{
    static Bytes live;
    static bool swapped;
    if (on && g_borrowing && !swapped) {
        live = capture();
        std::vector<int> found = keys_since();
        swapped = take_story(g_stash, false);
        if (swapped) {
            add_keys(found);
            ps2_log("[story] saving: the save takes this game's own story, not the borrowed one");
        }
    }
    else if (!on && swapped) {
        take_story(live, false);
        live.clear();
        swapped = false;
    }
}

// The party notes (PC_NetStoryNote): the leader sends its story to a member who asks.
bool PC_StoryStateNote(int peer, int kind, const void* data, int size)
{
    if (kind == kStoryStateAsk) {
        if (imoq_party_leading() && saveData) {
            Bytes story = capture();
            int count = ((int)story.size() + kPieceBytes - 1) / kPieceBytes;
            ps2_log("[story] a member borrows this game's story: %d bytes in %d pieces", (int)story.size(), count);
            for (int i = 0; i < count; i++) {
                unsigned char buf[240];
                StatePiece h = { (int)story.size(), (short)i, (short)count };
                int n = (int)story.size() - i * kPieceBytes < kPieceBytes ? (int)story.size() - i * kPieceBytes : kPieceBytes;
                memcpy(buf, &h, sizeof h);
                memcpy(buf + sizeof h, story.data() + i * kPieceBytes, n);
                imoq_member_send(kStoryState, buf, (int)sizeof h + n);
            }
        }
        return true;
    }
    if (kind == kStoryVolume) {
        short v;
        if (size == (int)sizeof v && peer == imoq_party_leader()) {
            memcpy(&v, data, sizeof v);
            g_lead_volume = v >= 1 && v <= 4 ? v : 0;
        }
        return true;
    }
    if (kind != kStoryState) {
        return false;
    }
    if (!g_borrow_want || peer != imoq_party_leader() || size < (int)sizeof(StatePiece)) {
        return true;
    }
    StatePiece h;
    memcpy(&h, data, sizeof h);
    if (h.total <= 0 || h.total > (1 << 20) || h.count != (h.total + kPieceBytes - 1) / kPieceBytes || h.index < 0 || h.index >= h.count) {
        return true;
    }
    if ((int)g_incoming.size() != h.total) {
        g_incoming.assign(h.total, 0);
        g_pieces.assign(h.count, false);
    }
    int n = size - (int)sizeof h;
    if (h.index * kPieceBytes + n > h.total) {
        return true;
    }
    memcpy(g_incoming.data() + h.index * kPieceBytes, (const char*)data + sizeof h, n);
    g_pieces[h.index] = true;
    for (bool have : g_pieces) {
        if (!have) {
            return true;
        }
    }
    g_lent.swap(g_incoming);
    g_incoming.clear();
    g_pieces.clear();
    g_borrow_want = false;
    ps2_log("[story] the leader's story came (%d bytes)", (int)g_lent.size());
    return true;
}

// The event thread, each frame (PC_NetStoryJump): ask for the leader's story, take it in once in a
// town between events, and give it back there once the party is over.
static void borrow_frame()
{
    // A server running our story holds it while this game has the leader's (told again now and then:
    // a server joined again knows nothing of it).
    static bool told;
    static int since;
    if (story_mode() < 0) {
        told = false;
    }
    else if (g_borrowing != told || (g_borrowing && ++since >= 300)) {
        told = g_borrowing;
        since = 0;
        imoq_story_input_send(kInputBorrow, 0, 0, g_borrowing ? 1 : 0);
    }
    if (g_next_volume && saveData && !g_borrowing) {
        if (saveData->clearFlag != g_next_volume || ccSaveBetweenVolumes(saveData)) {
            g_next_volume = 0; // (another save)
        }
        else if (story_mode() >= 0) { // (else once the server runs the story again)
            ps2_log("[story] on to Vol. %d: to the server", volumeNum);
            imoq_story_input_send(kInputNextVolume, 0, 0, g_next_volume);
            g_next_volume = 0;
        }
    }
    bool in_party = imoq_online_active() && imoq_party_in();
    // Just joined as a member: whether this save's story agrees with the leader's (its invitation
    // told its progress). Not: borrowed, unless this game catches up to it for good (the invitation's
    // choice: PC_StoryCatchUpTo), which is only within a volume.
    static bool was_member;
    bool member = in_party && !imoq_party_leading();
    if (member && !was_member && saveData) {
        unsigned long long lead_mask, own_mask;
        int lead = imoq_party_lead_story(&lead_mask);
        int own = PC_StoryProgress(&own_mask);
        ps2_log("[story] joined a party: the leader's story %d (%llx), this save's %d (%llx)", lead, lead_mask, own, own_mask);
        if (lead == own && PC_StoryServerRuns()) {
            // The same chapter: the same point on a server running the stories. It puts what the
            // leader has played of the chapter into ours; this game's copy takes it too.
            if (lead_mask & ~own_mask) {
                PC_StoryCatchUpTo(lead, lead_mask);
            }
            ps2_log("[story] in the leader's chapter: the story is shared");
        }
        else if (lead > 0 && own > 0 && !(lead == own && lead_mask == own_mask)) {
            if (g_catch_to > 0 && lead / 1000 == own / 1000) {
                ps2_log("[story] catching up to the leader's story for good: nothing borrowed");
            }
            else {
                char name[32];
                snprintf(name, sizeof name, "%s", TR("story.the_leader", "the leader"));
                imoq_player_name(imoq_party_leader(), name, sizeof name);
                ps2_log("[story] this save's story (%d) isn't the leader's (%d): borrowing it", own, lead);
                PC_StoryBorrow(name);
            }
        }
    }
    was_member = member;
    if (g_borrow_want && in_party && !imoq_party_leading()) {
        if (g_borrow_asked < 0 || ++g_borrow_asked > 600) { // (asked again after 20 s without it)
            imoq_member_send(kStoryStateAsk, "", 0);
            g_borrow_asked = 0;
        }
    }
    if (!in_party) {
        g_borrow_want = false;
        g_lent.clear();
    }
    // The leader's volume: after a volume's credits each player stays or goes on (evmng.cpp:
    // Go_To_Next_Volume), so a party can part there. Dungeons, shops and events are a volume's.
    static int volume_told, volume_since;
    if (in_party && saveData && imoq_party_leading()) {
        if (volume_told != volumeNum || ++volume_since >= 150) {
            volume_told = volumeNum;
            volume_since = 0;
            short v = (short)volumeNum;
            imoq_member_send(kStoryVolume, &v, sizeof v);
        }
    }
    else {
        volume_told = 0;
    }
    if (!member) {
        g_lead_volume = 0;
    }
    bool town = saveData && game && worldman && game->area == 0;
    if (!town) {
        return;
    }
    if (member && g_lead_volume && g_lead_volume != volumeNum && !g_borrow_want && g_lent.empty()) {
        ps2_log("[story] the leader's story is in Vol. %d, this one's in Vol. %d: borrowing it", g_lead_volume, volumeNum);
        give_back("the leader went on", false);
        char name[32];
        snprintf(name, sizeof name, "%s", TR("story.the_leader", "the leader"));
        imoq_player_name(imoq_party_leader(), name, sizeof name);
        g_lead_volume = 0; // (heard again)
        PC_StoryBorrow(name);
        return;
    }
    if (!g_lent.empty() && in_party && !g_borrowing) {
        Bytes own = capture();
        int was_volume = volumeNum;
        if (take_story(g_lent)) {
            g_stash.swap(own);
            g_borrowing = true;
            std::span<char> keys = saveData->KeyItems();
            g_lent_keys.assign(keys.begin(), keys.end());
            settle_town(was_volume);
            ps2_log("[story] playing %s's story while in the party (this save's own is put aside: %d bytes)", g_lender, (int)g_stash.size());
            char line[96];
            snprintf(line, sizeof line, TR("story.you_play_s_story_now_yours", "You play %s's story now. Yours comes back when you leave the party."), g_lender);
            imoq_party_notice(line);
        }
        else {
            ps2_log("[story] the leader's story didn't read: playing on with this save's own");
        }
        g_lent.clear();
    }
    // IMOQ_TEST_BORROW_LEAVE (testing): 300 frames into borrowing the party is left, and the story
    // must come back
    static const bool test_leave = getenv("IMOQ_TEST_BORROW_LEAVE") != nullptr;
    static int test_ticks;
    if (test_leave && g_borrowing && test_ticks == 149) { // (an item found meanwhile must stay: the first with room)
        for (int i = 0; i < 281; i++) {
            if (found_key_item(i) && saveData->KeyItems()[i] < 99) {
                saveData->AddItem(0, 15, i, 1);
                ps2_log("[story] test: key item %d found (%d now)", i, saveData->KeyItems()[i]);
                break;
            }
        }
    }
    if (test_leave && g_borrowing && in_party && ++test_ticks == 300) {
        ps2_log("[story] test: leaving the party");
        imoq_party_leave();
    }
    if (g_borrowing && !in_party) {
        give_back("the party is over");
    }
}

// Leaving The World (net_presence.cpp, an overlay change): a borrowed story goes back at once.
void PC_StoryLeavingWorld()
{
    g_borrow_want = false;
    g_lent.clear();
    give_back("left The World", false);
}

// ---- A party's story on a dedicated server's instance (docs/server.md, milestone 6) ----
//
// An event area's enemies, objects and events follow the story's flags, which are the party
// leader's save's. The story part of a save: the party (who has joined, who is called) and the
// events (their entries, gates and keywords, flags, statuses, areas barred). A leader's game heading
// into an event area sends it (PC_StoryStateSend); the instance running the party's place puts it
// in its own save before it goes in (PC_StoryStateTake).

// net_presence.cpp (PC_NetSceneHold): heading into an event area, with a hub in the session.
void PC_StoryStateSend()
{
    if (!saveData) {
        return;
    }
    Bytes story = capture();
    imoq_story_state(story.data(), (int)story.size());
}

// ---- The party leader's actions, tried on the instance (milestone 6b) ----
//
// An event opens on what Kite does as well as where he is: an action tried (ccEvent::CheckOperate:
// 9 the action button on a target, 10 to 17 the menus and the map), with what he targeted. In an
// event area a dedicated server's instance runs, the party leader's game sends each to it; the
// instance tries it in its event thread's next frame (between the frame's clearing and its events'
// checks), against its own copy of the target (the same kind and story id, the nearest to where
// the leader saw it).

// evmng.cpp (CheckOperate): Kite tries action num (flag 1: only asks whether it's allowed).
void PC_StoryOperate(int num, int flag)
{
    if (num < 0 || flag || !game || !imoq_story_leading()) {
        return;
    }
    int type = 0, code = -1;
    float pos[3] = { 0.0f, 0.0f, 0.0f };
    if (num == 9 && cmndTarget) {
        ccCharBaseParam* bp = cmndTarget->GetBaseParam();
        type = bp->type;
        code = PC_NetMemberKite(cmndTarget) ? -1 : PC_NetMemberIs(cmndTarget) ? PC_CastOf(bp->id) : bp->id;
        pos[0] = cmndTarget->pos[0];
        pos[1] = cmndTarget->pos[1];
        pos[2] = cmndTarget->pos[2];
    }
    static int last_num = -1, last_code, last_cnt;
    int cnt = game->gameCntTotal;
    if (num == last_num && code == last_code && cnt - last_cnt < 10) { // (asked each frame: once is enough)
        last_cnt = cnt;
        return;
    }
    last_num = num;
    last_code = code;
    last_cnt = cnt;
    ps2_log("[story] action %d (on %d) to the instance running the story", num, code);
    if (story_mode() >= 0) {
        PC_StoryFactsSend(1); // what it's judged by, first (a member who joined within the last 100 ms: G18.5)
    }
    imoq_operate_send(num, type, code, pos);
}

// ---- The mmo server's story: story changes outside events (milestone 7d) ----

// evmng.cpp: whether the server runs this game's story (none of its own groups run, 400-499 too).
int PC_StoryServerRuns()
{
    return story_mode() >= 0 ? 1 : 0;
}

namespace {
int g_story_op; // evmng.cpp's Execute is making a story change of an event (not the player's)
}

void PC_StoryEventOp(int on)
{
    g_story_op = on;
}

// ccSaveData.h: a BBS post's (kind 0), mail's (1) or news item's (2) state set; outside an event's
// story change it's the player's (read, opened), and the server running the story takes it.
void PC_StoryInput(int kind, int a, int b, int value)
{
    if (g_story_op || story_mode() < 0 || PC_StoryBorrowing()) { // (borrowed: the leader's, not ours)
        return;
    }
    static int logged;
    if (logged++ < 50) {
        ps2_log("[story] %s %d.%d set to %d: to the server", kind == 0 ? "BBS post" : kind == 1 ? "mail" : "news", a, b, value);
    }
    imoq_story_input_send(kind, a, b, value);
}
