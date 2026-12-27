// The quest log (game.quests, docs/ui-mods-api.md): what each open event of the story waits for, read
// from the event scripts themselves (evtbl.cpp), so there's no list of our own to keep in step.
//
// A script is a list of steps, each with the conditions that open it and what it then does (evmng.cpp:
// ccThEvent, eventSub). The task of an event is its first step not done, among those its end needs,
// that its own story lets run: the conditions left are what the player does (read a mail, go to an
// area, talk to someone). The game's own CheckOpen answers every condition; the lengths of the
// arguments come from CheckOpen, SetCurrentOpen and Execute at level 0, which only skip.
#include "randomizer.h"
#include "portability.h" // decomp headers use its macros in inline code
#include "pc_loc.h"
#include "source/bbsmsg.h"
#include "source/ccSaveData.h"
#include "source/constants.h"
#include "source/enetable.h"
#include "source/entctrl.h"
#include "source/event.h"
#include "source/evtbl.h"
#include "source/gamectrl.h"
#include "source/mailtbl.h"
#include "source/mother.h"
#include "source/savext.h"
#include "source/sdmng.h"
#include "source/world_man.h"

#include "../ps2/memory.h"
#include "../ps2/ui_state.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <cstring>
#include <string>
#include <vector>

extern "C" void ps2_log(const char* fmt, ...);
extern ccEvTbl* eventTbl[10]; // evmng.cpp
void PC_UiCopyName(char* dst, const char* src, int size); // ui_state.cpp: the game's text as UTF-8
int ccGetNpcCount();
int ccGetMailCount(bool parody);
EVENTAREA_INFO* ccGetEventAreaInfo(int num);

namespace {

constexpr int kGroups = imoq::kVolumeCount * 2 * imoq::kEventBankSize; // (the mails' banks after them are no quests)

struct Cond {
    short tag, len;
    const short* arg;
};
struct Effect {
    char kind; // E the event's end, F a step done (num), A all before done, S a status (num = value), Q a question asked,
               // W an area's keywords given (num),
               // I a status counted on (num), C a place gone to (num the town, value the field),
               // M a mail sent (num), B a post put up (num its thread, value the post)
    short num, value;
};
struct Place {
    short status = -1, area = -1, town = -1, field = -1, dungeon = -1, point = -1;
};
struct Step {
    std::vector<Cond> conds; // the context's flag and status first, then its own
    std::vector<Effect> effects;
    Place place;
    const short* actions = nullptr;
    bool repeats = false, key = false; // key: the event's end needs it
};
struct Script {
    std::vector<Cond> head;
    std::vector<Step> steps;
    short title_kind = 0, title_a = -1, title_b = -1; // 1 a mail, 2 a board post, 3 an area
    int volume = 1;
    bool ok = false;
};
std::vector<Script> g_scripts;

// How many arguments a condition (0), a context (1) or an action (2) has: read by the game itself
// from zeros, at the level that does nothing.
int arg_count(int what, int tag)
{
    static short known[3][256];
    if (tag <= 0 || tag >= 256) {
        return -1;
    }
    if (!known[what][tag]) {
        signed short buf[64] = {};
        buf[what == 1 ? 1 : 0] = static_cast<short>(tag);
        signed short* p = buf;
        if (what == 0) {
            eventMng->CheckOpen(p, 0, 0, 0);
            p--; // (past the list's 0)
        }
        else if (what == 1) {
            p = eventMng->SetCurrentOpen(buf) - 1; // (without its -2)
        }
        else {
            eventMng->Execute(p, 0, 0, 0);
            p--;
        }
        known[what][tag] = static_cast<short>(p - buf); // (the tag too: never 0)
    }
    return known[what][tag] - 1;
}

bool same(int v, int num, int comp)
{
    return comp == 0 ? v == num : comp == 1 ? v >= num : v <= num;
}

bool gives(const Effect& e, const Cond& c)
{
    switch (c.tag) {
    case 2:
        return e.kind == 'A' || (e.kind == 'F' && e.num == c.arg[0]);
    case 10:
        if (e.kind == 'I') {
            return e.num == c.arg[0];
        }
        return e.kind == 'S' && e.num == c.arg[0] && same(e.value, c.arg[1], c.arg[2]);
    case 11:
        if (e.kind == 'I') {
            return e.num == c.arg[0];
        }
        return e.kind == 'S' && e.num == c.arg[0] && e.value >= c.arg[1] && e.value <= c.arg[2];
    case 16:
        return e.kind == 'Q' && e.num == c.arg[0];
    case 17:
        return e.kind == 'B' && e.num == c.arg[0] && e.value == c.arg[1];
    case 18: case 19: case 20: case 21:
        return e.kind == 'M' && e.num == c.arg[0];
    }
    return false;
}

// Whether only the story takes Kite there: the hidden town, an area without keywords.
bool by_story(const Place& p)
{
    if (p.area < 0) {
        return false;
    }
    if (p.area == 0 || p.field < 0) {
        return p.town >= 5;
    }
    const EVENTAREA_INFO* e = ccGetEventAreaInfo(p.field);
    return !e || !e->wordA || !e->wordB || !e->wordC;
}

bool has_end(const Step& s)
{
    return std::any_of(s.effects.begin(), s.effects.end(), [](const Effect& e) { return e.kind == 'E'; });
}

void title_from(Script& s, int kind, int a, int b)
{
    // (what the player reads first names it: a mail or a post before an area)
    if (!s.title_kind || (s.title_kind == 3 && kind != 3)) {
        s.title_kind = static_cast<short>(kind), s.title_a = static_cast<short>(a), s.title_b = static_cast<short>(b);
    }
}

bool read_conds(const short*& p, std::vector<Cond>& out)
{
    while (*p) {
        const int n = arg_count(0, *p);
        if (n < 0) {
            return false;
        }
        out.push_back({ *p, static_cast<short>(n), p + 1 });
        p += n + 1;
    }
    p++;
    return true;
}

void place_from(Place& at, int tag, const short* a)
{
    switch (tag) {
    case 4:
        at.status = a[0];
        if (a[0] != 5) {
            at.area = at.town = at.field = at.dungeon = at.point = -1;
        }
        break;
    case 6:
        at.area = a[0], at.town = a[1], at.field = a[2], at.dungeon = a[3], at.point = -1;
        break;
    case 7:
        at.area = 0, at.town = a[0], at.field = at.dungeon = at.point = -1;
        break;
    case 8:
        at.area = 1, at.town = a[0], at.field = a[1], at.dungeon = at.point = -1;
        break;
    case 9:
        at.area = 2, at.town = a[0], at.field = a[1], at.dungeon = a[2], at.point = -1;
        break;
    case 5:
        at.point = a[0];
        break;
    }
    if (tag != 4 && at.area >= 0) {
        at.status = 5;
    }
}

bool read_script(int grp, Script& s)
{
    const ccEvTbl& row = eventTbl[grp / imoq::kEventBankSize][grp % imoq::kEventBankSize];
    const short* p = row.tbl;
    if (!p || !read_conds(p, s.head)) {
        return false;
    }
    Place context;
    Cond flag {}, status {};
    while (*p != -1) {
        while (*p == -2) {
            const int tag = p[1], n = arg_count(1, tag);
            if (n < 0) {
                return false;
            }
            const short* a = p + 2;
            place_from(context, tag, a);
            if (tag == 2) {
                flag = { 2, static_cast<short>(n), a };
            }
            else if (tag == 10 || tag == 11) {
                status = { static_cast<short>(tag), static_cast<short>(n), a };
            }
            p += n + 2;
        }
        Step st;
        st.place = context;
        if (flag.tag) {
            st.conds.push_back(flag);
        }
        if (status.tag) {
            st.conds.push_back(status);
        }
        const size_t own = st.conds.size();
        if (!read_conds(p, st.conds)) {
            return false;
        }
        for (size_t i = own; i < st.conds.size(); i++) {
            const Cond& c = st.conds[i];
            place_from(st.place, c.tag, c.arg);
            if (c.tag >= 18 && c.tag <= 21) {
                title_from(s, 1, c.arg[0], 0);
            }
            else if (c.tag == 17) {
                title_from(s, 2, c.arg[0], c.arg[1]);
            }
        }
        if (st.place.field >= 0) {
            title_from(s, 3, st.place.field, 0);
        }
        st.actions = p;
        while (*p) {
            const int op = *p, n = arg_count(2, op);
            if (n < 0) {
                return false;
            }
            const short* a = p + 1;
            switch (op) {
            case 0x01:
                if (a[0] < 0 || a[0] == grp) {
                    st.effects.push_back({ 'E', 0, 0 });
                }
                break;
            case 0x02:
                st.effects.push_back({ a[0] >= 0 ? 'F' : 'A', a[0], 0 });
                break;
            case 0x04:
                st.repeats = true;
                break;
            case 0x06: case 0x08: case 0x09: case 0x25: case 0x26: case 0x27: case 0x89:
                st.effects.push_back({ 'Q', a[0], 0 });
                break;
            case 0x59: case 0x5a:
                st.effects.push_back({ 'W', a[0], 0 });
                break;
            case 0x68: case 0x6a:
                st.effects.push_back({ 'B', a[0], a[1] });
                title_from(s, 2, a[0], a[1]);
                break;
            case 0x6b:
                st.effects.push_back({ 'M', a[0], 0 });
                title_from(s, 1, a[0], 0);
                break;
            case 0x64:
                st.effects.push_back({ 'C', a[1], a[2] });
                break;
            case 0x76: // (into one of the areas without keywords, wherever Kite is)
                st.effects.push_back({ 'C', -1, a[0] });
                break;
            case 0x8b: case 0x8c:
                st.effects.push_back({ 'I', a[0], 0 });
                break;
            case 0x8a:
                st.effects.push_back({ 'S', a[0], a[1] });
                break;
            }
            p += n + 1;
        }
        p++;
        if (!st.repeats) {
            st.effects.push_back({ 'F', static_cast<short>(s.steps.size()), 0 });
        }
        s.steps.push_back(std::move(st));
    }
    // What its end needs, back from the end.
    std::vector<size_t> next;
    for (size_t i = 0; i < s.steps.size(); i++) {
        if (has_end(s.steps[i])) {
            s.steps[i].key = true;
            next.push_back(i);
        }
    }
    const auto need = [&](size_t i) {
        if (!s.steps[i].key) {
            s.steps[i].key = true;
            next.push_back(i);
        }
    };
    while (!next.empty()) {
        const size_t at = next.back();
        next.pop_back();
        const Place& to = s.steps[at].place;
        if (by_story(to)) {
            for (size_t i = 0; i < s.steps.size(); i++) {
                const auto& fx = s.steps[i].effects;
                if (std::any_of(fx.begin(), fx.end(), [&](const Effect& e) { return e.kind == 'C' && (e.num == to.town || e.num < 0) && (to.area == 0 ? e.num >= 0 : e.value == to.field); })) {
                    need(i);
                }
            }
        }
        for (const Cond& c : s.steps[at].conds) {
            for (size_t i = 0; i < s.steps.size(); i++) {
                const auto& fx = s.steps[i].effects;
                if (std::any_of(fx.begin(), fx.end(), [&](const Effect& e) { return gives(e, c); })) {
                    need(i);
                }
            }
        }
    }
    return true;
}

void read_scripts()
{
    // (the reads go through the event thread's own object, between two of its frames)
    const ccEvCurrentOpen open = eventMng->currentOpen;
    const int status = eventMng->status;
    g_scripts.resize(kGroups);
    for (int g = 0; g < kGroups; g++) {
        Script& s = g_scripts[g];
        s.volume = g / (2 * imoq::kEventBankSize) + 1;
        s.ok = read_script(g, s);
        if (!s.ok) {
            s.steps.clear();
        }
    }
    eventMng->currentOpen = open;
    eventMng->status = status;
}

// The game's own answer to one condition.
bool met(int grp, const Cond& c)
{
    // (who and what is there: nothing yet while the area loads, and the game would read its null list)
    if (c.tag >= 28 && c.tag <= 31 && !g_entCtrl) {
        return false;
    }
    signed short buf[16] = {};
    buf[0] = c.tag;
    std::copy_n(c.arg, std::min<int>(c.len, 14), buf + 1);
    signed short* p = buf;
    return eventMng->CheckOpen(p, grp, -1, 2) != 0;
}

bool here(const Place& p)
{
    if (p.status >= 0 && p.status != game->GetStatus()) {
        return false;
    }
    return p.area < 0
        || (p.area == game->GetArea() && (p.town < 0 || p.town == game->GetTown()) && (p.field < 0 || p.field == game->GetField())
            && (p.dungeon < 0 || p.dungeon == game->GetDungeon()));
}

template <size_t N> void copy(char (&dst)[N], const char* src)
{
    PC_UiCopyName(dst, src, N);
}

template <size_t N> void set_text(char (&dst)[N], const std::string& s)
{
    size_t n = std::min(s.size(), N - 1);
    while (n > 0 && n < s.size() && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) {
        n--; // (a whole character)
    }
    std::memcpy(dst, s.data(), n);
    dst[n] = 0;
}

ccMailData* mail_of(int no)
{
    return no >= 0 && no < ccGetMailCount(saveData->parodyFlag != 0) ? &(saveData->parodyFlag ? MailTblp : MailTbl)[no] : nullptr;
}

const char* post_title(int thread, int msg)
{
    if (thread < 0 || thread >= ccGetBbsThreadCount(saveData->parodyFlag != 0)) {
        return nullptr;
    }
    const ccBBSThreadList& t = (saveData->parodyFlag ? bbsThreadTblP : bbsThreadTbl)[thread];
    return msg >= 0 && msg < t.msgNum ? t.msgList[msg].title : t.title;
}

const char* const kTowns[5] = { "Mac Anu", "Dun Loireag", "Carmina Gadelica", "Fort Ouph", "Lia Fail" };
const char* const kServers[5] = { "Delta", "Theta", "Lambda", "Sigma", "Omega" };

// An area's words, when the gate lists it or Kite knows all three (never told before).
bool area_words(int code, imoq_ui_quest_task& t)
{
    EVENTAREA_INFO* e = code >= 0 ? ccGetEventAreaInfo(code) : nullptr;
    if (!e || !e->wordA || !e->wordB || !e->wordC) { // (some of the last areas have no keywords)
        return false;
    }
    bool known = false;
    if (e->server >= 0 && e->server < 5) {
        t.server = static_cast<short>(e->server);
        const auto& listed = saveData->gateOrderList[e->server];
        known = std::find(std::begin(listed), std::end(listed), code) != std::end(listed) && !PC_RuleAreaHidden(code);
    }
    if (!known && worldman) {
        known = true;
        for (const char* w : { e->wordA, e->wordB, e->wordC }) {
            const int id = worldman->GetWordParamID(w);
            known = known && id >= 0 && ccKeywordKnown(id);
        }
    }
    if (known) {
        copy(t.words[0], e->wordA), copy(t.words[1], e->wordB), copy(t.words[2], e->wordC);
    }
    return known;
}

std::string area_name(const imoq_ui_quest_task& t)
{
    return std::string(t.server >= 0 ? kServers[t.server] : "?") + ": " + t.words[0] + " " + t.words[1] + " " + t.words[2];
}

imoq_ui_quest_task task(int kind, bool done)
{
    imoq_ui_quest_task t {};
    t.kind = static_cast<short>(kind);
    t.done = done;
    t.server = t.id = -1;
    return t;
}

void add_place(std::vector<imoq_ui_quest_task>& out, const Place& p, bool there)
{
    if (p.area < 0) {
        if (p.status == 2 || p.status == 3 || p.status == 5) {
            out.push_back(task(p.status == 2 ? IMOQ_TASK_DESKTOP : IMOQ_TASK_LOGIN, there));
            // (3: The World's title page, between the desktop and logging in)
            set_text(out.back().text, p.status == 2 ? TR("quests.desktop", "Go back to the desktop.")
                    : p.status == 5                 ? TR("quests.log_in", "Log in to The World.")
                    : game->GetStatus() == 5        ? TR("quests.log_out", "Log out of The World.")
                                                    : TR("quests.title_page", "Start The World from the desktop."));
        }
        return;
    }
    if (p.area == 0) {
        if (p.town < 0 || p.town >= 5) {
            return;
        }
        imoq_ui_quest_task t = task(IMOQ_TASK_TOWN, there);
        t.server = p.town;
        set_text(t.name, kTowns[p.town]);
        set_text(t.text, PC_LocFormat(TR("quests.town", "Go to {0} on the {1} server."), { kTowns[p.town], kServers[p.town] }));
        out.push_back(t);
        return;
    }
    imoq_ui_quest_task t = task(p.area == 1 ? IMOQ_TASK_FIELD : IMOQ_TASK_DUNGEON, there);
    t.known = area_words(p.field, t) || there;
    if (!t.words[0][0] && by_story(p)) {
        return; // (Kite is there: nowhere to go)
    }
    if (!t.words[0][0]) {
        set_text(t.text, there ? TR("quests.explore", "Look around this area.") : TR("quests.unknown_area", "Find the keywords of the next area."));
    }
    else {
        set_text(t.text, PC_LocFormat(p.area == 1 ? TR("quests.field", "Go to {0}.") : TR("quests.dungeon", "Go into the dungeon of {0}."), { area_name(t) }));
    }
    out.push_back(t);
}

// Who a target is: a cast member, someone in town or an area, a shop.
bool target_name(int type, int code, imoq_ui_quest_task& t)
{
    if (type == 2 && code > 0 && code < imoq::kTotalCharacterCount) {
        t.id = static_cast<short>(code);
        copy(t.name, saveData->GetSpcParam(code)->base.name);
    }
    else if ((type == 3 || type == 4) && code >= 0 && code < ccGetNpcCount()) {
        copy(t.name, npcTbl[code].param.base.name);
    }
    return t.name[0] != 0;
}

struct Look {
    bool closed = false; // its own story doesn't open it (now)
    bool unknown = false; // waits for something we have no words for
    std::vector<imoq_ui_quest_task> tasks;
};

void add_once(std::vector<imoq_ui_quest_task>& out, const imoq_ui_quest_task& t)
{
    if (std::none_of(out.begin(), out.end(), [&](const imoq_ui_quest_task& o) { return o.kind == t.kind && !std::strcmp(o.text, t.text); })) {
        out.push_back(t);
    }
}

bool all_done(const std::vector<imoq_ui_quest_task>& v)
{
    return std::all_of(v.begin(), v.end(), [](const imoq_ui_quest_task& t) { return t.done != 0; });
}

Look look(int grp, const std::vector<Cond>& conds, const Place& place)
{
    Look r;
    const bool there = here(place);
    std::vector<imoq_ui_quest_task> read, rest;
    for (const Cond& c : conds) {
        switch (c.tag) {
        case 1: case 2: case 10: case 11: case 16: case 27: case 37: case 38: case 39: // its own story's
            if (!met(grp, c)) {
                r.closed = true;
                return r;
            }
            break;
        case 24: case 25: case 26: // who mustn't be in the party, or alone must
            if (!met(grp, c)) {
                r.closed = true;
                return r;
            }
            break;
        case 34:
            r.unknown |= !met(grp, c);
            break;
        case 18: case 19: case 20: case 21: {
            imoq_ui_quest_task t = task(IMOQ_TASK_MAIL, met(grp, c));
            const ccMailData* m = mail_of(c.arg[0]);
            if (!m || saveData->GetMailStatus(c.arg[0]) <= 0) { // (not sent yet)
                r.unknown |= !t.done;
                break;
            }
            copy(t.name, m->title);
            copy(t.from, m->from);
            set_text(t.text, PC_LocFormat(c.tag == 18 || t.done ? TR("quests.mail", "Read the mail \"{0}\" from {1}.")
                                                               : TR("quests.reply", "Answer the mail \"{0}\" from {1}."),
                                 { t.name, t.from }));
            add_once(read, t);
            break;
        }
        case 17: {
            imoq_ui_quest_task t = task(IMOQ_TASK_BOARD, met(grp, c));
            if (ccBbsState(saveData, c.arg[0], c.arg[1]) <= 0) { // (not up yet)
                r.unknown |= !t.done;
                break;
            }
            copy(t.name, post_title(c.arg[0], c.arg[1]));
            set_text(t.text, PC_LocFormat(TR("quests.board", "Read \"{0}\" on the board."), { t.name }));
            add_once(read, t);
            break;
        }
        case 22: {
            imoq_ui_quest_task t = task(IMOQ_TASK_NEWS, met(grp, c));
            set_text(t.text, TR("quests.news", "Read the new article in the News."));
            add_once(read, t);
            break;
        }
        case 13: {
            imoq_ui_quest_task t = task(c.arg[0] == 13 ? IMOQ_TASK_GATE : IMOQ_TASK_TALK, false);
            if (c.arg[0] == 13) {
                set_text(t.text, TR("quests.use_gate", "Use the Chaos Gate."));
            }
            else if (target_name(c.arg[0], c.arg[1], t)) {
                set_text(t.text, PC_LocFormat(TR("quests.talk", "Talk to {0}."), { t.name }));
            }
            else {
                r.unknown = true;
                break;
            }
            add_once(rest, t);
            break;
        }
        case 12:
            if (c.arg[1] == 0) {
                imoq_ui_quest_task t = task(IMOQ_TASK_GATE, false);
                t.known = area_words(c.arg[0], t);
                set_text(t.text, t.known ? PC_LocFormat(TR("quests.gate", "Enter {0} at the Chaos Gate."), { area_name(t) })
                                         : std::string(TR("quests.unknown_area", "Find the keywords of the next area.")));
                add_once(rest, t);
            }
            break;
        case 23: {
            imoq_ui_quest_task t = task(IMOQ_TASK_PARTY, met(grp, c));
            if (c.arg[0] < 0) {
                set_text(t.text, TR("quests.party_any", "Invite someone to your party."));
            }
            else if (target_name(2, c.arg[0], t)) {
                set_text(t.text, PC_LocFormat(TR("quests.party", "Invite {0} to your party."), { t.name }));
            }
            else {
                break;
            }
            add_once(rest, t);
            break;
        }
        case 33: { // whose list, category, id, how many, comparison
            const int n = c.arg[3], comp = c.arg[4];
            if (c.arg[0] != 0 || comp == 2 || n == 0) { // (another's, or one Kite mustn't have)
                if (!met(grp, c)) {
                    r.closed = true;
                    return r;
                }
                break;
            }
            imoq_ui_quest_task t = task(IMOQ_TASK_ITEM, met(grp, c));
            t.count = static_cast<short>(n);
            copy(t.name, ccGetItemName(c.arg[1], c.arg[2]));
            set_text(t.text, PC_LocFormat(n > 1 ? TR("quests.items", "Get {1} {0}.") : TR("quests.item", "Get the {0}."), { t.name, std::to_string(n) }));
            add_once(rest, t);
            break;
        }
        case 29: case 30: case 31: { // (what's there is only known there)
            imoq_ui_quest_task t = task(IMOQ_TASK_FIGHT, there && met(grp, c));
            set_text(t.text, TR("quests.fight", "Beat the enemies that appear."));
            add_once(rest, t);
            break;
        }
        }
    }
    if (read.empty() || (!there && all_done(read))) { // (what's to be read says where by itself)
        add_place(r.tasks, place, there);
        if (place.point >= 0 && place.area >= 1) {
            signed short num = place.point;
            imoq_ui_quest_task t = task(IMOQ_TASK_SEARCH, there && met(grp, { 5, 1, &num }));
            set_text(t.text, place.area == 2 ? TR("quests.search_dungeon", "Search the dungeon.") : TR("quests.search_field", "Search the area."));
            r.tasks.push_back(t);
        }
    }
    r.tasks.insert(r.tasks.begin(), read.begin(), read.end());
    r.tasks.insert(r.tasks.end(), rest.begin(), rest.end());
    return r;
}

// The area whose keywords Kite still lacks for these tasks, or -1.
int unknown_area(const Look& l, const std::vector<Cond>& conds, const Place& at)
{
    for (const imoq_ui_quest_task& t : l.tasks) {
        if (!t.done && !t.known) {
            if (t.kind == IMOQ_TASK_FIELD || t.kind == IMOQ_TASK_DUNGEON) {
                return at.field;
            }
            for (const Cond& c : conds) {
                if (t.kind == IMOQ_TASK_GATE && c.tag == 12) {
                    return c.arg[0];
                }
            }
        }
    }
    return -1;
}

// What would give area's keywords: a step of grp's (a mail to read, a post), else of any other event's.
bool keywords_from(int grp, int area, Look& out)
{
    for (int k = -1; k < kGroups; k++) {
        const int g = k < 0 ? grp : k;
        const Script& s = g_scripts[g];
        const bool main = g / imoq::kEventBankSize % 2 == 0;
        if (!s.ok || (main && s.volume != volumeNum) || (ccEventWordValue(g) & (imoq::kEventCompleteBit | imoq::kEventLockedBit))) {
            continue;
        }
        for (size_t i = 0; i < s.steps.size(); i++) {
            const Step& st = s.steps[i];
            if (std::none_of(st.effects.begin(), st.effects.end(), [&](const Effect& e) { return e.kind == 'W' && e.num == area; })
                || ccCheckEventBit(g, ccEventStepBit(static_cast<int>(i)))) {
                continue;
            }
            Look l = look(g, st.conds, st.place);
            const bool read = std::any_of(l.tasks.begin(), l.tasks.end(), [](const imoq_ui_quest_task& t) { return t.kind == IMOQ_TASK_MAIL || t.kind == IMOQ_TASK_BOARD; });
            if (!l.closed && l.unknown) { // (a post not up yet, a mail not sent: what brings it)
                for (size_t j = 0; j < s.steps.size(); j++) {
                    const Step& first = s.steps[j];
                    const bool brings = std::any_of(first.effects.begin(), first.effects.end(), [&](const Effect& e) {
                        return std::any_of(st.conds.begin(), st.conds.end(), [&](const Cond& c) { return c.tag >= 17 && gives(e, c); });
                    });
                    if (brings && !ccCheckEventBit(g, ccEventStepBit(static_cast<int>(j)))) {
                        Look f = look(g, first.conds, first.place);
                        if (!f.closed && !f.unknown && !f.tasks.empty() && unknown_area(f, first.conds, first.place) < 0) {
                            out = std::move(f);
                            return true;
                        }
                    }
                }
            }
            if (!l.closed && !l.unknown && (read || g == grp) && !l.tasks.empty() && unknown_area(l, st.conds, st.place) < 0) {
                out = std::move(l);
                return true;
            }
        }
    }
    return false;
}

std::string title_of(const Script& s)
{
    char out[64] = {};
    if (s.title_kind == 1) {
        if (const ccMailData* m = mail_of(s.title_a)) {
            copy(out, m->title);
        }
    }
    else if (s.title_kind == 2) {
        copy(out, post_title(s.title_a, s.title_b));
    }
    else if (s.title_kind == 3) {
        imoq_ui_quest_task t = task(IMOQ_TASK_FIELD, false);
        if (area_words(s.title_a, t)) {
            return std::string(t.words[0]) + " " + t.words[1] + " " + t.words[2];
        }
    }
    return out;
}

void fill(imoq_ui_quests* q)
{
    *q = {};
    if (g_scripts.empty()) {
        read_scripts();
    }
    q->valid = 1;
    const auto over = [](int g) { return (ccEventWordValue(g) & (imoq::kEventCompleteBit | imoq::kEventLockedBit)) != 0; };
    for (int pass = 0; pass < 2; pass++) { // the story, then the side quests
        for (int g = 0; g < kGroups; g++) {
            const Script& s = g_scripts[g];
            const int side = g / imoq::kEventBankSize % 2;
            if (!s.ok || side != pass) {
                continue;
            }
            const bool ended = std::any_of(s.steps.begin(), s.steps.end(), has_end);
            if (over(g)) {
                if (ended && s.volume <= volumeNum && q->done_count < static_cast<int>(std::size(q->done))) {
                    auto& d = q->done[q->done_count++];
                    d.id = static_cast<short>(g), d.side = static_cast<short>(side), d.volume = static_cast<short>(s.volume);
                    set_text(d.title, title_of(s));
                }
                continue;
            }
            // (the story's only in its own volume, as ccThEvent runs it)
            if (!ended || (!side && s.volume != volumeNum) || q->open_count >= static_cast<int>(std::size(q->open))) {
                continue;
            }
            bool begun = !side;
            for (size_t i = 0; i < s.steps.size() && !begun; i++) { // (a side quest Kite has met)
                begun = ccCheckEventBit(g, ccEventStepBit(static_cast<int>(i)));
            }
            Place start;
            for (const Cond& c : s.head) {
                place_from(start, c.tag, c.arg);
            }
            if (!begun || look(g, s.head, start).closed) {
                continue;
            }
            Look best;
            int rank = 0, area = -1;
            // (the steps its end needs; were none open, whatever else it waits for)
            for (size_t n = 0; n < s.steps.size() * 2 && rank < 4 && (n < s.steps.size() || rank == 0); n++) {
                const size_t i = n % s.steps.size();
                const Step& st = s.steps[i];
                if (st.key != (n < s.steps.size()) || ccCheckEventBit(g, ccEventStepBit(static_cast<int>(i)))) {
                    continue;
                }
                Place at = st.place;
                if (at.status < 0 && at.area < 0) {
                    at = start;
                }
                if (by_story(at) && !here(at)) {
                    continue;
                }
                Look l = look(g, st.conds, at);
                if (l.closed || l.tasks.empty()) {
                    continue;
                }
                const int r = all_done(l.tasks) ? 1 : l.unknown ? 2 : 4;
                if (r > rank) {
                    rank = r;
                    area = unknown_area(l, st.conds, at);
                    best = std::move(l);
                }
            }
            if (area >= 0) {
                keywords_from(g, area, best);
            }
            const std::string title = title_of(s);
            if (side && title.empty()) { // (nothing to call it by yet)
                continue;
            }
            imoq_ui_quest& o = q->open[q->open_count++];
            o.id = static_cast<short>(g), o.side = static_cast<short>(side), o.volume = static_cast<short>(s.volume);
            set_text(o.title, title);
            for (const imoq_ui_quest_task& t : best.tasks) {
                if (o.task_count < IMOQ_UI_QUEST_TASKS) {
                    o.tasks[o.task_count++] = t;
                }
            }
        }
    }
}

void log_quests(const imoq_ui_quests& q)
{
    for (int i = 0; i < q.open_count; i++) {
        const imoq_ui_quest& o = q.open[i];
        ps2_log("[quests] %d %s vol %d \"%s\"%s", o.id, o.side ? "side" : "story", o.volume, o.title, o.task_count ? "" : " (no task)");
        for (int k = 0; k < o.task_count; k++) {
            ps2_log("[quests]   [%c] %s", o.tasks[k].done ? 'x' : ' ', o.tasks[k].text);
        }
    }
    ps2_log("[quests] %d open, %d done", q.open_count, q.done_count);
}

} // namespace

namespace {

// IMOQ_TEST_QUEST_SAVES=FILE (testing): once a character is loaded, the quests of every save FILE
// lists (a slot's file on each line, its dhextNN beside it), logged; the character is as before.
void test_saves(const char* list)
{
    FILE* f = std::fopen(list, "r");
    if (!f) {
        ps2_log("[quests] no %s", list);
        return;
    }
    ccSyncExtensionToSave();
    std::vector<unsigned char> keep(sizeof *saveData), keep_ex(sizeof *saveDataEx), file(PC_SAVE_SLOT_FILE_SIZE), ext(kSaveExtensionMaxBytes);
    std::memcpy(keep.data(), saveData, keep.size());
    std::memcpy(keep_ex.data(), saveDataEx, keep_ex.size());
    const ccSaveExtension keep_ext = saveExt;
    const int volume = volumeNum;
    char path[512];
    while (std::fgets(path, sizeof path, f)) {
        path[std::strcspn(path, "\r\n")] = 0;
        FILE* s = std::fopen(path, "rb");
        const size_t n = s ? std::fread(file.data(), 1, file.size(), s) : 0;
        if (s) {
            std::fclose(s);
        }
        if (n < PC_SAVE_FILE_SIZE) {
            ps2_log("[quests] SAVE %s: can't be read", path);
            continue;
        }
        PC_SaveDataUnpack(saveData, file.data());
        if (n == PC_SAVE_SLOT_FILE_SIZE) {
            PC_SaveDataExUnpack(saveDataEx, file.data() + PC_SAVE_FILE_SIZE);
        }
        const ccSaveData* was = reinterpret_cast<const ccSaveData*>(keep.data());
        const ccSaveDataEx* was_ex = reinterpret_cast<const ccSaveDataEx*>(keep_ex.data());
        for (int i = 0; i < 18; i++) { // (the names' pointers aren't in the file)
            saveData->spcParam[i].base.name = was->spcParam[i].base.name;
        }
        for (int i = 0; i < 3; i++) {
            saveDataEx->spcParam[i].base.name = was_ex->spcParam[i].base.name;
        }
        saveExt.Clear();
        std::string ep = path;
        if (const size_t at = ep.rfind("dhdata"); at != std::string::npos) {
            ep.replace(at, 6, "dhext");
            if (FILE* e = std::fopen(ep.c_str(), "rb")) {
                const size_t en = std::fread(ext.data(), 1, ext.size(), e);
                std::fclose(e);
                saveExt.Read(ext.data(), en);
            }
        }
        ccSyncExtensionFromSave();
        const char* vol = std::strstr(path, "vol"); // (volN_gGGG, the runner's folders)
        volumeNum = vol && vol[3] >= '1' && vol[3] <= '4' ? vol[3] - '0' : volume;
        for (int pass = 0; pass < 4; pass++) { // (what the events do by themselves, before anyone plays)
            for (int g = 0; g < kGroups; g++) {
                const Script& e = g_scripts[g];
                if (!e.ok || (g / imoq::kEventBankSize % 2 == 0 && e.volume != volumeNum)
                    || (ccEventWordValue(g) & (imoq::kEventCompleteBit | imoq::kEventLockedBit)) || look(g, e.head, {}).closed) {
                    continue;
                }
                for (size_t i = 0; i < e.steps.size(); i++) {
                    const Step& st = e.steps[i];
                    if (st.conds.empty() && st.place.status < 0 && !st.repeats && !ccCheckEventBit(g, ccEventStepBit(static_cast<int>(i)))) {
                        signed short* a = const_cast<signed short*>(st.actions);
                        eventMng->Execute(a, g, static_cast<int>(i), 1);
                        ccSetEventBit(g, ccEventStepBit(static_cast<int>(i)), true);
                    }
                }
            }
        }
        static imoq_ui_quests q;
        fill(&q);
        ps2_log("[quests] SAVE %s volume %d", vol ? vol : path, volumeNum);
        log_quests(q);
    }
    std::fclose(f);
    std::memcpy(static_cast<void*>(saveData), keep.data(), keep.size());
    std::memcpy(static_cast<void*>(saveDataEx), keep_ex.data(), keep_ex.size());
    saveExt = keep_ext;
    ccSyncExtensionFromSave();
    volumeNum = volume;
    ps2_log("[quests] every save done");
}

} // namespace

// ui_state.cpp, at a buffer swap while a UI mod draws.
void PC_QuestsPoll()
{
    static const bool log = getenv("IMOQ_LOG_QUESTS") != nullptr;
    static int wait;
    static imoq_ui_quests q, last;
    if (!log && !imoq_ui_quests_wanted()) {
        wait = 0;
        return;
    }
    if (--wait > 0) {
        return;
    }
    wait = 20;
    ps2::HostAllocScope host; // (the game's thread: these lists aren't the game heap's)
    if (!saveData || !game || !eventMng || !saveData->spcParam[0].base.name || saveData->spcParam[0].base.level <= 0) {
        q = {};
    }
    else {
        fill(&q);
        static const char* list = getenv("IMOQ_TEST_QUEST_SAVES");
        if (list) {
            test_saves(list);
            list = nullptr;
        }
    }
    if (std::memcmp(&q, &last, sizeof q) != 0) {
        last = q;
        imoq_ui_quests_set(&q);
        if (log) {
            log_quests(q);
        }
    }
}
