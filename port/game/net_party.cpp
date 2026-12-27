// Native party invitations (docs/online.md, milestone 4): other players join the game's own
// party menu flow instead of the overlay's.
//
// Inviting: the Member Address list (menu.cpp: PartyInMenu, menu 68) lists the other players in
// Kite's town after the cast, as ids 100 + their peer id. ccGetCharParam (common.cpp) gives such
// an id a character record built from what the player sends (name, class, level, HP and SP), so
// the list's name, face, panel and the game's "Add ... to your party." all work as for the cast.
// Choosing one sends the invitation and waits for the answer with the game's own messages.
//
// Being invited: once Kite is free in town, the party menu (menu 9) opens by itself with the
// question (gamectrl.cpp asks PC_InviteMenuRequest; menu.cpp: PartyMenu asks PC_InviteQuestion).
#include "portability.h"
#include "source/mother.h"
#include "source/common.h"
#include "source/party.h"
#include "source/ccSaveData.h"
#include "source/menu.h"
#include "string.h"
#include "stdio.h"
#include "pc_loc.h"
#include "../net/presence.h"

extern "C" void ps2_log(const char* fmt, ...);
int PC_NetTradeQuestion(char* str); // port/game/net_trade.cpp: another player's offer, asked here too
int PC_NetRollPending();               // port/game/net_enemies.cpp: a loot roll to ask (--loot-native)
void PC_NetRollQuestion(char* str);
int PC_NetTradeAsk();
int PC_NetTradeAnswer(int yes);
int PC_NetTradeOutcome(char* str);
int PC_NetRollAsk(); // port/game/net_enemies.cpp: a loot roll to choose in
int PC_StoryProgress(unsigned long long* mask); // port/game/net_story.cpp
int PC_StoryBehind(int a, unsigned long long amask, int b, unsigned long long bmask);
void PC_StoryCatchUpTo(int grp, unsigned long long mask);
int PC_StoryVolume(int progress);
int PC_StoryServerRuns();
void PC_StoryBorrow(const char* lender); // ... joined: play the leader's story while in the party
int PC_DialogAsk(); // port/game/net_dialogue.cpp: a server's script NPC's line or question, asked here first
int PC_DialogQuestion(char* str);
int PC_DialogPage(char* text, int size, char* name, int name_size);
extern bool g_pc_party_asked, g_pc_party_dialogue; // port/game/ui_state.cpp: for UI mods' menu.current
int PC_DialogRows(char* rows);
int PC_DialogAnswer(int choice);
int PC_DialogClosed();

// A menu row (16 columns, as the game's menus lay them out) added to ROWS: WORD, translated, cut at a
// whole character before the 16th column and padded with spaces (net_trade.cpp, net_dialogue.cpp too).
void PC_NetMenuRow(char* rows, const char* word)
{
    char* out = rows + strlen(rows);
    const unsigned char* p = (const unsigned char*)word;
    int n = 0;
    while (*p) {
        int size = ((*p >= 0x81 && *p <= 0x9F) || (*p >= 0xE0 && *p <= 0xFC)) && p[1] ? 2 : 1;
        if (n + size > 15) {
            break;
        }
        for (int k = 0; k < size; k++) {
            out[n++] = (char)*p++;
        }
    }
    for (; n < 16; n++) {
        out[n] = ' ';
    }
    out[16] = 0;
}

namespace {

const int kNetBase = 100; // ids of other players in the game's member lists: 100 + peer id
const int kMax = IMOQ_MAX_REMOTES;

// The town Kite is in: other players there can be invited (a Chaos Gate is taken from a town).
bool same_town(const imoq_remote& r)
{
    return game && game->area == 0 && r.has_info && r.has_state && r.state.area == 0 && r.state.town == game->town;
}

// The other players that can be invited now, in a stable order (peer ids ascending).
int candidates(imoq_remote* out)
{
    if (!imoq_online_active() || !imoq_party_can_invite() || ccPartyManager.num >= 3) {
        return 0; // the game's party is full too (its NPCs count)
    }
    imoq_remote r[kMax];
    int n = imoq_presence_remotes(r, kMax), k = 0;
    for (int i = 0; i < n; i++) {
        if (same_town(r[i]) && !imoq_party_has(r[i].peer)) {
            out[k++] = r[i];
        }
    }
    return k;
}

bool find(int id, imoq_remote* out)
{
    imoq_remote r[kMax];
    int n = imoq_presence_remotes(r, kMax);
    for (int i = 0; i < n; i++) {
        if (r[i].peer == id - kNetBase) {
            *out = r[i];
            return true;
        }
    }
    return false;
}

ccSpcParam g_param[kMax];
char g_name[kMax][32];
char g_inviter[32];
bool g_asked; // the party menu was opened for the waiting invitation
bool g_invite_asked; // the question up is an invitation's (not a dialogue's or a trade's)
char g_outcome[192]; // the line to show once a question has closed (the menus' own are per frame)
// How the invitation's leader's story stands to this save's (docs/online.md: A borrowed story):
// the same (the story is shared for good), behind it in the same volume (catch up for good, or
// borrow), otherwise in the same volume (borrow), or in another volume (borrow: the volume too).
enum { kStoryAgree, kStoryBehind, kStoryDiffer, kStoryOtherVolume };
int g_story;
bool g_behind;
int g_lead_story;
unsigned long long g_lead_mask;

} // namespace

// menu.cpp (PartyInMenu): how many other players the Member Address list shows after the cast,
// and the id of the k-th.
int PC_NetInviteCount()
{
    imoq_remote r[kMax];
    return candidates(r);
}

int PC_NetInviteId(int k)
{
    imoq_remote r[kMax];
    int n = candidates(r);
    // A row no player fills any more (the list shrank under the menu, say someone joined): an
    // id no player has, which shows as "?" with Kite's face rather than reading out of range.
    return k >= 0 && k < n ? kNetBase + r[k].peer : kNetBase + 0xFF;
}

// common.cpp (ccGetCharParam), for ids from kNetBase: a character record for another player.
ccSpcParam* PC_NetCharParam(int id)
{
    int slot = (id - kNetBase) & (kMax - 1);
    ccSpcParam& p = g_param[slot];
    memset(&p, 0, sizeof p);
    imoq_remote r;
    if (find(id, &r)) {
        snprintf(g_name[slot], sizeof g_name[slot], "%s", r.name);
        p.base.level = (short)(r.level > 0 ? r.level : 1);
        p.maxHP = (short)r.maxhp;
        p.maxSP = (short)r.maxsp;
        p.job = (short)(r.job >= 0 && r.job <= 5 ? r.job : 0);
    }
    else {
        snprintf(g_name[slot], sizeof g_name[slot], "?");
    }
    p.base.name = g_name[slot];
    p.base.ccsname = (char*)"";
    p.equipment.weapon = -1;
    return &p;
}

// body.cpp (PC_FaceId): the body (its face row) of another player's id.
int PC_NetPartyBody(int id)
{
    imoq_remote r;
    return find(id, &r) && r.body >= 0 && r.body < 18 ? r.body : 0;
}

// body.cpp: the number of the portrait their game shares for that body, or 0.
extern "C" int imoq_look_portrait(int peer, int body, const char* name); // port/net/looks.cpp
int PC_NetPortrait(int id)
{
    imoq_remote r;
    return find(id, &r) ? imoq_look_portrait(r.peer, r.body, r.name) : 0;
}

// menu.cpp (PartyInMenu): send the invitation; then its answer, 0 while waiting, 1 joined,
// 2 declined.
void PC_NetInvite(int id)
{
    imoq_party_invite(id - kNetBase);
}

int PC_NetInviteResult(int id)
{
    int r = imoq_party_invite_result(id - kNetBase);
    return r < 0 ? 2 : r;
}

// gamectrl.cpp, when the game would let Kite open a menu: the party menu (9) when an
// invitation waits for him in town, once.
static int invite_menu()
{
    if (imoq_online_active() && game) { // a script NPC's dialogue, a trade offer or a loot roll: anywhere
        int m = PC_DialogAsk();
        if (!m) {
            m = PC_NetTradeAsk();
        }
        if (!m) {
            m = PC_NetRollAsk();
        }
        if (m) {
            return m;
        }
    }
    char name[32];
    if (!imoq_online_active() || imoq_party_invite_from(name, sizeof name) < 0) {
        g_asked = false;
        return 0;
    }
    if (g_asked || !game || game->area != 0) {
        return 0;
    }
    g_asked = true;
    return 9;
}

int PC_InviteMenuRequest()
{
    int m = invite_menu();
    if (m) {
        int ask = 0, n = 0;
        char name[32], text[640], rows[IMOQ_DIALOG_CHOICES * 16];
        unsigned greyed = 0;
        g_pc_party_asked = true;
        g_pc_party_dialogue = imoq_dialog_front(name, sizeof name, text, sizeof text, rows, &n, &greyed, &ask) != 0;
    }
    return m;
}

int PC_InviteQuestion(char* str);
extern int (*g_pc_invite_question)(char* text, int size, char* from, int from_size); // port/game/ui_state.cpp

namespace {
// UI mods (request 61): the party menu's question for another player, its words and who asks: 1 a
// party invitation, 2 a trade offer, 3 a loot roll, 4 a server's character, 0 none (menu.current()'s
// pages "invite", "trade_offer", "loot_roll", "dialogue").
int ui_invite_question(char* text, int size, char* from, int from_size)
{
    if (ccMenu && ccMenu->proccess == 80) { // (a loot roll, --loot-native: net_enemies.cpp)
        if (!PC_NetRollPending()) {
            return 0;
        }
        char r[192] = {};
        PC_NetRollQuestion(r);
        snprintf(text, size, "%s", PC_LocGameToUi(r).c_str());
        from[0] = 0;
        return 3;
    }
    if (imoq_online_active() && PC_DialogPage(text, size, from, from_size)) {
        return 4;
    }
    char q[192] = {};
    if (!PC_InviteQuestion(q)) {
        return 0;
    }
    snprintf(text, size, "%s", PC_LocGameToUi(q).c_str());
    char t[192] = {};
    bool trade = PC_NetTradeQuestion(t) != 0;
    snprintf(from, from_size, "%s", trade ? "" : g_inviter);
    return trade ? 2 : 1;
}
struct UiInviteHook {
    UiInviteHook()
    {
        g_pc_invite_question = ui_invite_question;
    }
} g_ui_invite_hook;
} // namespace

// menu.cpp (PartyMenu): whether an invitation waits; if so, its question goes in str (the game's
// dialog line).
int PC_InviteQuestion(char* str)
{
    g_behind = false;
    g_invite_asked = false;
    if (imoq_online_active() && PC_DialogQuestion(str)) {
        return 1;
    }
    if (imoq_online_active() && PC_NetTradeQuestion(str)) {
        return 1;
    }
    if (game && game->area != 0) {
        return 0; // invitations come in town
    }
    if (!imoq_online_active() || imoq_party_invite_from(g_inviter, sizeof g_inviter) < 0) {
        return 0;
    }
    unsigned long long mine;
    int own = PC_StoryProgress(&mine);
    g_lead_story = imoq_party_invite_story(&g_lead_mask);
    if (g_lead_story <= 0 || own <= 0 || (own == g_lead_story && (mine == g_lead_mask || PC_StoryServerRuns()))) { // (a server's story: the same chapter is enough)
        g_story = kStoryAgree;
    }
    else if (PC_StoryVolume(own) != PC_StoryVolume(g_lead_story)) {
        g_story = kStoryOtherVolume;
    }
    else {
        g_story = PC_StoryBehind(own, mine, g_lead_story, g_lead_mask) ? kStoryBehind : kStoryDiffer;
    }
    if (g_story == kStoryBehind && PC_StoryServerRuns()) {
        g_story = kStoryDiffer; // (our story is the server's: no catching up by flags here)
    }
    g_behind = g_story == kStoryBehind;
    g_invite_asked = true;
    // (Three lines at most: menu.cpp, PartyMenu, splits at '\n'; then the rows of PC_InviteRows)
    if (g_story == kStoryBehind) {
        snprintf(str, 192, TRG("party.join_s_party_they_are_further", "Join %s's party?\nThey are further in the story:\ncatch up for good, or borrow it."), g_inviter);
    }
    else if (g_story == kStoryDiffer) {
        snprintf(str, 192, TRG("party.join_s_party_youll_play_their", "Join %s's party?\nYou'll play their story; yours\ncomes back when you leave."), g_inviter);
    }
    else if (g_story == kStoryOtherVolume) {
        snprintf(str, 192, TRG("party.join_s_party_theyre_in_vol", "Join %s's party? They're in Vol. %d:\nyou'll play their story; yours\ncomes back when you leave."), g_inviter, PC_StoryVolume(g_lead_story));
    }
    else {
        snprintf(str, 192, TRG("party.join_s_party", "Join %s's party?"), g_inviter);
    }
    return 1;
}

// ... its rows when they aren't the game's yes and no (rows: 16 columns each): how many, or 0.
int PC_InviteRows(char* rows)
{
    int d = PC_DialogRows(rows);
    if (d) {
        return d;
    }
    if (g_story == kStoryBehind) {
        rows[0] = 0;
        PC_NetMenuRow(rows, TRG("party.catch_up_join", "Catch up, join"));
        PC_NetMenuRow(rows, TRG("party.borrow_join", "Borrow, join"));
        PC_NetMenuRow(rows, TRG("party.decline", "Decline"));
        return 3;
    }
    return 0;
}

// ... and the answer (the row chosen, from 1; 0 backed out: no); the line to show after it is
// kept for PC_InviteOutcome (str: unused). Yes and no: 1 and 2; behind (PC_InviteRows): 1 catch
// up and join, 2 borrow the story and join, 3 decline.
void PC_InviteAnswer(int choice, char* str)
{
    if (PC_DialogAnswer(choice)) {
        return;
    }
    if (PC_NetTradeAnswer(choice == 1)) {
        return;
    }
    g_invite_asked = false;
    bool yes = g_behind ? choice == 1 || choice == 2 : choice == 1;
    imoq_party_answer(yes);
    if (yes && g_behind && choice == 1) {
        PC_StoryCatchUpTo(g_lead_story, g_lead_mask);
        snprintf(g_outcome, sizeof g_outcome, TRG("party.you_caught_up_and_joined_s", "You caught up and joined %s's party."), g_inviter);
    }
    else if (yes && g_story != kStoryAgree) { // borrowed while in the party (net_story.cpp, as it joins)
        snprintf(g_outcome, sizeof g_outcome, TRG("party.you_joined_s_party_in_their", "You joined %s's party, in their story."), g_inviter);
    }
    else if (yes) {
        snprintf(g_outcome, sizeof g_outcome, TRG("party.you_joined_s_party", "You joined %s's party."), g_inviter);
    }
    else {
        snprintf(g_outcome, sizeof g_outcome, TRG("party.you_declined_s_invitation", "You declined %s's invitation."), g_inviter);
    }
}

// menu.cpp (PartyMenu), while the question is up: whether its invitation has gone (accepted some
// other way, such as a test's IMOQ_TEST_PARTY, or withdrawn: the inviter left or its party
// changed). The question then closes with no answer sent, and the line to show is kept for
// PC_InviteOutcome. Before, it stayed up, the game busy under it: a party member never followed
// the leader's gate.
int PC_InviteGone()
{
    char name[32];
    if (!g_invite_asked || imoq_party_invite_from(name, sizeof name) >= 0) {
        return 0;
    }
    g_invite_asked = false;
    if (imoq_party_in()) {
        snprintf(g_outcome, sizeof g_outcome, TRG("party.youre_in_s_party", "You're in %s's party."), g_inviter);
    }
    else {
        snprintf(g_outcome, sizeof g_outcome, TRG("party.s_invitation_is_no_longer_open", "%s's invitation is no longer open."), g_inviter);
    }
    return 1;
}

// menu.cpp (PartyMenu), once the question has closed: the line to show.
void PC_InviteOutcome(char* str)
{
    if (PC_DialogClosed()) {
        str[0] = 0; // (menu.cpp closes the menu at once: the next page opens it again)
        return;
    }
    if (PC_NetTradeOutcome(str)) {
        return;
    }
    strcpy(str, g_outcome);
}

// menu.cpp (PartyInMenu): the line for an answer (1 joined, 2 declined).
void PC_NetInviteText(int id, int result, char* str)
{
    const char* name = PC_NetCharParam(id)->base.name;
    if (result == 1) {
        snprintf(str, 192, TRG("party.joined_your_party", "%s joined your party."), name);
    }
    else {
        snprintf(str, 192, TRG("party.declined_your_invitation", "%s declined your invitation."), name);
    }
}

// Leaving and removing (menu.cpp: PartyOutMenu "Remove", PartyDisbandMenu "Disband"). The leader
// removes other players as the cast's members are, listed after them; a member uses Disband to
// leave the leader's party; the leader's Disband breaks the party up too.

// The other players the leader can remove, and the k-th's name.
int PC_NetRemovableCount()
{
    int m[4];
    return imoq_online_active() && imoq_party_leading() ? imoq_party_members(m, 4) : 0;
}

void PC_NetRemovableName(int k, char* str)
{
    int m[4];
    int n = imoq_party_members(m, 4);
    if (k >= 0 && k < n) {
        imoq_player_name(m[k], str, 32);
    }
    else {
        strcpy(str, "?");
    }
}

// Removes the k-th; str: the line to show.
void PC_NetRemove(int k, char* str)
{
    int m[4];
    int n = imoq_party_members(m, 4);
    char name[32];
    PC_NetRemovableName(k, name);
    if (k >= 0 && k < n) {
        imoq_party_remove(m[k]);
    }
    snprintf(str, 192, TRG("party.left_the_party", "%s left the party."), name);
}

// Whether Kite is in a party with other players.
int PC_NetInParty()
{
    int m[4];
    return imoq_online_active() && imoq_party_members(m, 4) > 0;
}

// Disband's question for a member: "Leave ...'s party?" (1); the leader keeps the game's (0).
int PC_NetLeaveQuestion(char* str)
{
    if (!PC_NetInParty() || imoq_party_leading()) {
        return 0;
    }
    char name[32];
    imoq_player_name(imoq_party_leader(), name, sizeof name);
    snprintf(str, 192, TRG("party.leave_s_party", "Leave %s's party?"), name);
    return 1;
}

// Leaves the party (the leader: breaks it up); str: the line to show.
void PC_NetLeave(char* str)
{
    if (imoq_party_leading()) {
        snprintf(str, 192, "%s", TRG("party.you_broke_up_the_party", "You broke up the party."));
    }
    else {
        char name[32];
        imoq_player_name(imoq_party_leader(), name, sizeof name);
        snprintf(str, 192, TRG("party.you_left_s_party", "You left %s's party."), name);
    }
    strcpy(g_outcome, str); // the menu shows it a frame or more later (PC_InviteOutcome)
    imoq_party_leave();
}

// menu.cpp (CanInvite): whether online play keeps cast member id out of Kite's party: in a party,
// only its leader invites the cast (the leader's game runs them; net_members.cpp copies them to
// the others). Players' bodies don't matter: their members are in the party under aliases.
int PC_NetNpcBlocked(int id)
{
    (void)id;
    return imoq_online_active() && imoq_party_in() && !imoq_party_leading() ? 1 : 0;
}
