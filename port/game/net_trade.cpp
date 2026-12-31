// Trades between players (docs/online.md, milestone 6), through the game's own windows.
//
// The Party menu's Trade row (menu.cpp: PartyMenu, PC_NetTradeChoices) picks another player in
// the party and asks their game for its list (PC_NetTradeOpen):
// the first 16 items in their bag a trade can hold (not key items, category 15). Once it comes,
// the game's own Trade menus open on them (menu.cpp: TradeMenu, TradeSubMenu read the list from
// PC_NetTradeList instead of the cast member's), with their prices and deal marks. "Trade?" Yes
// sends the offer instead of swapping, and the menu waits.
//
// The other player is held in a waiting window from the request on (the party menu opens by
// itself: PartyMenu), and their list is sent then; the offer comes as the game's own question
// there, as an invitation does (net_party.cpp: PC_InviteQuestion asks here first). Closing the
// trade without an offer closes their window. Yes: their game checks it still has the
// item and room for the offer, and makes its half (gives the item, takes the offer); then the
// offering game makes its own. No, or no room: the offer is declined and nothing moves.
// The one asked can turn the trade down from the waiting window (cancel): the other's menus
// close, or their offer, if one goes, is declined.
#include "portability.h"
#include "source/mother.h"
#include "source/party.h"
#include "source/common.h"
#include "source/gamectrl.h"
#include "source/ccSaveData.h"
#include "source/sdmng.h"
#include "string.h"
#include "stdio.h"
#include "pc_loc.h"
#include "../net/presence.h"

extern "C" void ps2_log(const char* fmt, ...);
extern "C" int imoq_ui_trade_request_take(void); // port/ps2/ui_state.cpp (request 65)
void PC_KeepNow(); // port/game/net_saves.cpp: a server's character sent as it is now
int PC_NetMemberPeerOf(ccChar* c); // port/game/net_members.cpp
int PC_NetMemberSlot(int i);
void PC_NetMenuRow(char* rows, const char* word); // net_party.cpp: a 16-column menu row

namespace {

const int kList = 16;     // a trade list's size (menu.cpp: TradeMenu)
const int kWait = 60 * 60; // frames an offer waits for its answer

// Trading with another player: their party member here, and their list once it has come.
ccChar* g_target;
int g_peer = -1;
bool g_list_ready;   // to open the menu (PC_TradeMenuRequest)
bool g_trading;      // the menus are on this trade (until the next one starts)
ccItemList g_list[kList];
imoq_trade_item g_offer[4]; // what we asked for ([0]) and gave
int g_offer_n;
int g_result;        // the offer's answer: 0 waiting, 1 done, 2 declined, 3 couldn't, 4 turned down
bool g_refused;      // they turned the trade down from their waiting window
bool g_late;         // our offer's wait ran out: an answer already on its way still counts
bool g_offered;      // an offer went (PC_NetTradeClosed: else the other is told the trade closed)
int g_wait;
// The answer to our asking, for UI mods' on("trade_request") (request 65): owed from the asking until
// their list comes, they turn it down or leave the party.
bool g_answer_owed;

// Being traded with: held in a waiting window (the party menu, PC_NetTradeLocked) from the
// other's request until their offer is answered or they close the trade, so the list they see
// stays ours (no walking off to the bank or a shop meanwhile).
const int kLockWait = 60 * 180;
bool g_lock_pending; // asked for our list: the window opens when Kite is free (PC_NetTradeAsk)
bool g_locked;       // the window is up and our list sent
bool g_cancelled;    // they closed the trade without an offer
int g_lock_from = -1;
int g_lock_wait;
int g_refused_from = -1; // whose trade we turned down: an offer of theirs still on its way is declined

// An offer for us, to ask about (PC_NetTradeQuestion), and its answer's line.
bool g_asked;        // the party menu was opened for it
bool g_pending;
bool g_withdrawn;    // they gave up on it since (the question may be up: its answer says so)
int g_from = -1;
imoq_trade_item g_want;
imoq_trade_item g_give[3];
int g_give_n;
char g_outcome[128];
bool g_have_outcome;

void player_name(int peer, char* out, int size)
{
    imoq_player_name(peer, out, size);
    if (!out[0]) {
        snprintf(out, size, TRG("trade.player", "Player %d"), peer);
    }
}

void item_text(char* out, int size, const imoq_trade_item& it)
{
    const char* name = ccGetItemName(it.category, it.id);
    if (it.num > 1) {
        snprintf(out, size, "%s x%d", name ? name : "?", it.num);
    }
    else {
        snprintf(out, size, "%s", name ? name : "?");
    }
}

// Our list, for another player who asked: the first items a trade can hold.
void send_list(int peer)
{
    imoq_trade_item items[kList];
    int n = 0;
    ccItemList* il = saveData->GetItemList(0);
    for (int i = 0; i < 40 && n < kList; i++) {
        if (il[i].category >= 0 && il[i].category != 15 && il[i].id >= 0 && il[i].num > 0) {
            items[n].category = il[i].category;
            items[n].id = il[i].id;
            items[n].num = il[i].num;
            n++;
        }
    }
    PC_KeepNow(); // (the server makes a trade on the characters it keeps: theirs is as the list says)
    imoq_trade_send(peer, 2, items, n, 0);
}

bool in_party(int peer)
{
    int m[4];
    int n = imoq_party_members(m, 4);
    for (int i = 0; i < n; i++) {
        if (m[i] == peer) {
            return true;
        }
    }
    return false;
}

// Our offer taken: our half of the trade.
void make_ours()
{
    for (int i = 1; i <= g_offer_n; i++) {
        saveData->DelItem(0, g_offer[i].category, g_offer[i].id, g_offer[i].num);
    }
    saveData->AddItem(0, g_offer[0].category, g_offer[0].id, g_offer[0].num);
    PC_KeepNow();
}

// Our answer to the offer: yes makes our half of the trade if we still can.
int answer(bool yes)
{
    if (!yes) {
        return 2;
    }
    if (!in_party(g_from)) {
        return 3; // they've gone: their half couldn't be made, and ours isn't either
    }
    if (saveData->GetItemNum(0, g_want.category, g_want.id) < g_want.num) {
        return 3; // no longer ours to give
    }
    bool frees = saveData->GetItemNum(0, g_want.category, g_want.id) == g_want.num; // its slot empties
    int slots = saveData->GetItemSlot(0) >= 0 ? 1 : 0;
    for (int i = 0; i < g_give_n; i++) {
        int have = saveData->GetItemNum(0, g_give[i].category, g_give[i].id);
        if (have + g_give[i].num > 99) {
            return 3;
        }
        if (have <= 0 && !slots && !frees) {
            return 3; // no room
        }
    }
    saveData->DelItem(0, g_want.category, g_want.id, g_want.num);
    for (int i = 0; i < g_give_n; i++) {
        saveData->AddItem(0, g_give[i].category, g_give[i].id, g_give[i].num);
    }
    return 1;
}

} // namespace

void PC_NetTradeOpen(ccChar* c);

namespace {
ccChar* g_choice[2]; // the Party menu's Trade row: the players in the party, in its places
}

// menu.cpp (PartyMenu, Trade): the players to trade with; rows: their names, 16 columns each
// (the menu's rows), then Cancel.
int PC_NetTradeChoices(char* rows)
{
    int n = 0;
    rows[0] = 0;
    for (int i = 1; i < 3; i++) {
        ccChar* c = ccPartyManager.memberChar[i];
        if (!c || !PC_NetMemberSlot(i) || PC_NetMemberPeerOf(c) < 0) {
            continue;
        }
        char name[32];
        player_name(PC_NetMemberPeerOf(c), name, sizeof name);
        name[15] = 0;
        sprintf(rows + strlen(rows), "%-16s", name);
        g_choice[n++] = c;
    }
    PC_NetMenuRow(rows, TRG("trade.cancel", "Cancel"));
    return n;
}

// ... choice k: the trade starts (its menus open once their list comes).
void PC_NetTradeWith(int k)
{
    if (k >= 0 && k < 2 && g_choice[k]) {
        PC_NetTradeOpen(g_choice[k]);
    }
}

// Another player's party member: a trade, once their list comes (gamectrl.cpp opens its menus).
void PC_NetTradeOpen(ccChar* c)
{
    int peer = PC_NetMemberPeerOf(c);
    if (peer < 0) {
        return;
    }
    g_target = c;
    g_peer = peer;
    g_list_ready = false;
    g_result = 0;
    g_wait = 0;
    g_late = false;
    g_offered = false;
    g_refused = false;
    g_answer_owed = true;
    imoq_trade_send(peer, 1, 0, 0, 0);
    ps2_log("[trade] asking player %d for their list", peer);
}

namespace {
bool trade_under_way()
{
    return (g_peer >= 0 && g_answer_owed) || g_list_ready || g_trading || g_lock_pending || g_locked || g_pending;
}

ccChar* member_of(int peer)
{
    for (int i = 1; i < 3; i++) {
        ccChar* c = ccPartyManager.memberChar[i];
        if (c && PC_NetMemberSlot(i) && PC_NetMemberPeerOf(c) == peer) {
            return c;
        }
    }
    return 0;
}

void owe_answer(int accepted, const char* reason)
{
    if (g_answer_owed) {
        g_answer_owed = false;
        imoq_trade_request_answer(g_peer, accepted, reason);
    }
}
} // namespace

// ui_state.cpp's snapshot (request 65): whether Kite could ask for a trade now (no trade under way,
// in a town, field or dungeon, not in a fight), and the players in his party whose characters are
// here (peers, n: 2 at most).
int PC_NetTradeCan(short* peers, short* n)
{
    *n = 0;
    if (!game || !saveData) {
        return 0;
    }
    for (int i = 1; i < 3; i++) {
        ccChar* c = ccPartyManager.memberChar[i];
        if (c && PC_NetMemberSlot(i) && PC_NetMemberPeerOf(c) >= 0) {
            peers[(*n)++] = (short)PC_NetMemberPeerOf(c);
        }
    }
    return !trade_under_way() && game->area >= 0 && game->inBattle != 1 && !game->request[0] ? 1 : 0;
}

// gamectrl.cpp: the Trade menu (48) on them when their list has come (Kite free).
int PC_TradeMenuRequest()
{
    if (!g_list_ready) {
        return 0;
    }
    g_list_ready = false;
    if (!g_target || !ccCheckTarget(g_target)) {
        return 0;
    }
    ccChangeCmndTarget(g_target); // the menus' trader (cmndTargetPrev, once gamectrl drops it)
    g_trading = true;
    return 48;
}

// menu.cpp (TradeMenu, TradeSubMenu): the list of c, another player's items, or 0.
ccItemList* PC_NetTradeList(ccChar* c)
{
    return g_trading && c && c == g_target ? g_list : 0;
}

// menu.cpp (TradeSubMenu, "Trade?" yes): the offer (items: category << 16 | id; [0] wanted,
// [1-3] given, -1 none; nums their counts), sent for them to accept.
void PC_NetTradePropose(int* items, int* nums)
{
    g_offer[0].category = (short)(items[0] >> 16);
    g_offer[0].id = (short)(items[0] & 0xFFFF);
    g_offer[0].num = (short)nums[0];
    g_offer_n = 0;
    for (int i = 1; i < 4; i++) {
        if (items[i] >= 0) {
            imoq_trade_item& it = g_offer[1 + g_offer_n++];
            it.category = (short)(items[i] >> 16);
            it.id = (short)(items[i] & 0xFFFF);
            it.num = (short)nums[i];
        }
    }
    g_wait = 0;
    g_offered = true;
    if (g_refused) {
        g_result = 4;
        return;
    }
    g_result = 0;
    PC_KeepNow(); // (before the offer: nothing is sent after it until it's answered)
    imoq_trade_send(g_peer, 3, g_offer, g_offer_n, 0);
    ps2_log("[trade] offered %d item(s) to player %d", g_offer_n, g_peer);
}

// menu.cpp (TradeSubMenu, waiting): 0 waiting (str: the line to show), 1 done (ours made), 2
// not (str: why).
void PC_NetTradeFrame();

int PC_NetTradeResult(char* str)
{
    // A menu sleeps the game control, whose frame (PC_NetFrame) would read the answer: read it here.
    PC_NetTradeFrame();
    char name[32];
    player_name(g_peer, name, sizeof name);
    if (!g_result && (++g_wait > kWait || !in_party(g_peer))) {
        g_result = 2;
        g_late = true;
        imoq_trade_send(g_peer, 6, 0, 0, 0); // (the offer no longer stands)
    }
    switch (g_result) {
    case 0:
        snprintf(str, 192, TRG("trade.waiting_for", "Waiting for %s..."), name);
        return 0;
    case 1:
        make_ours();
        return 1;
    case 3:
        snprintf(str, 192, TRG("trade.couldnt_take_the_trade", "%s couldn't take the trade."), name);
        return 2;
    case 4:
        snprintf(str, 192, TRG("trade.turned_down_the_trade", "%s turned down the trade."), name);
        return 2;
    default:
        snprintf(str, 192, TRG("trade.declined_the_trade", "%s declined the trade."), name);
        return 2;
    }
}

// net_party.cpp (PC_InviteQuestion, PC_InviteMenuRequest, PC_InviteAnswer, PC_InviteOutcome):
// an offer for us is asked as the game's own question; then the line for the answer.
int PC_NetTradeQuestion(char* str)
{
    if (!g_pending) {
        return 0;
    }
    char name[32], want[48], give[3][48];
    player_name(g_from, name, sizeof name);
    item_text(want, sizeof want, g_want);
    for (int i = 0; i < 3; i++) {
        give[i][0] = 0;
        if (i < g_give_n) {
            item_text(give[i], sizeof give[i], g_give[i]);
        }
    }
    // The info window's three lines (menu.cpp: PartyMenu splits at '\n'): who, what they give,
    // and what for.
    snprintf(str, 192, TRG("trade.offers_for_your", "%s offers:\n%s%s%s%s%s\nfor your %s?"), name, give[0], g_give_n > 1 ? ", " : "", give[1], g_give_n > 2 ? ", " : "", give[2],
        want);
    return 1;
}

// net_saves.cpp: an offer of ours waits for its answer.
int PC_NetTradeOffering()
{
    return g_offered && !g_result ? 1 : 0;
}

int PC_NetTradeAsk()
{
    if (!(g_pending || g_lock_pending) || g_asked) {
        return 0;
    }
    g_asked = true;
    return 9;
}

// menu.cpp (PartyMenu): another player is starting a trade: the waiting window opens (1).
int PC_NetTradeLocked()
{
    return g_lock_pending && !g_locked ? 1 : 0;
}

// ... it is up: our list goes to them now; str: the window's lines, split at '\n'.
void PC_NetTradeReady(char* str)
{
    char name[32];
    player_name(g_lock_from, name, sizeof name);
    snprintf(str, 192, TRG("trade.wants_to_trade_wait", "%s wants to trade with you.\nThey're choosing items. Please wait.\nPress Cancel to decline."), name);
    g_locked = true;
    g_lock_wait = 0;
    send_list(g_lock_from);
}

// ... while it waits (the menu sleeps the game control, so the messages are read here): 0 still
// waiting, 1 their offer came (asked next), 2 they closed the trade (str: the line).
int PC_NetTradeWait(char* str)
{
    PC_NetTradeFrame();
    if (g_pending) {
        return 1;
    }
    if (g_cancelled || ++g_lock_wait > kLockWait) {
        char name[32];
        player_name(g_lock_from, name, sizeof name);
        snprintf(str, 192, TRG("trade.cancelled_the_trade", "%s cancelled the trade."), name);
        g_cancelled = false;
        g_locked = false;
        g_lock_pending = false;
        return 2;
    }
    return 0;
}

// ... cancel on the waiting window: the trade is turned down (str: the line).
void PC_NetTradeRefuse(char* str)
{
    char name[32];
    player_name(g_lock_from, name, sizeof name);
    snprintf(str, 192, TRG("trade.you_turned_down_s_trade", "You turned down %s's trade."), name);
    imoq_trade_send(g_lock_from, 7, 0, 0, 0);
    ps2_log("[trade] turned down player %d's trade", g_lock_from);
    g_refused_from = g_lock_from;
    g_locked = false;
    g_lock_pending = false;
    g_cancelled = false;
}

// menu.cpp (TradeMenu, choosing): 1 when the other player turned the trade down (str: the line),
// and the menus close.
int PC_NetTradeRefused(char* str)
{
    PC_NetTradeFrame(); // a menu sleeps the game control
    if (!g_refused || !g_trading || g_offered) {
        return 0;
    }
    char name[32];
    player_name(g_peer, name, sizeof name);
    snprintf(str, 192, TRG("trade.turned_down_the_trade", "%s turned down the trade."), name);
    g_offered = true; // nothing more to tell them when the menus close
    return 1;
}

// menu.cpp (TradeMenu, TradeSubMenu closing): the trade ends; told to the other player if no
// offer went (their waiting window closes).
void PC_NetTradeClosed()
{
    if (g_trading && g_peer >= 0 && !g_offered) {
        imoq_trade_send(g_peer, 6, 0, 0, 0);
    }
    g_trading = false;
}

int PC_NetTradeAnswer(int yes)
{
    if (!g_pending) {
        return 0;
    }
    g_pending = false;
    g_locked = false;
    g_lock_pending = false;
    if (g_withdrawn) {
        g_withdrawn = false;
        char who[32];
        player_name(g_from, who, sizeof who);
        snprintf(g_outcome, sizeof g_outcome, TRG("trade.s_offer_no_longer_stands", "%s's offer no longer stands."), who);
        g_have_outcome = true;
        return 1;
    }
    int r = answer(yes != 0);
    imoq_trade_send(g_from, 4, 0, 0, r);
    if (r == 1) {
        PC_KeepNow();
    }
    char name[32], want[48];
    player_name(g_from, name, sizeof name);
    item_text(want, sizeof want, g_want);
    if (r == 1) {
        snprintf(g_outcome, sizeof g_outcome, TRG("trade.you_traded_your_with", "You traded your %s with %s."), want, name);
    }
    else if (r == 3) {
        snprintf(g_outcome, sizeof g_outcome, TRG("trade.you_couldnt_take_s_offer", "You couldn't take %s's offer."), name);
    }
    else {
        snprintf(g_outcome, sizeof g_outcome, TRG("trade.you_declined_s_offer", "You declined %s's offer."), name);
    }
    g_have_outcome = true;
    ps2_log("[trade] %s", g_outcome);
    return 1;
}

int PC_NetTradeOutcome(char* str)
{
    if (!g_have_outcome) {
        return 0;
    }
    g_have_outcome = false;
    strcpy(str, g_outcome);
    return 1;
}

extern "C" int PC_NetItemValid(int category, int id); // net_valid.cpp

namespace {
// An item another game listed or offered: one this game has (net_valid.cpp), in a count it can hold.
bool valid(const imoq_trade_item& it)
{
    return PC_NetItemValid(it.category, it.id) && it.num >= 1 && it.num <= 99;
}
} // namespace

// net_presence.cpp (PC_NetFrame), each frame: what other players sent.
void PC_NetTradeFrame()
{
    // A UI mod's menu.act("trade_request") (request 65): as the Party menu's Trade, checked again here.
    int asked = imoq_ui_trade_request_take();
    if (asked >= 0) {
        ccChar* c = member_of(asked);
        if (c && !trade_under_way()) {
            PC_NetTradeOpen(c);
        }
        else {
            ps2_log("[trade] a mod's trade with player %d not started (%s)", asked, c ? "busy" : "not here");
        }
    }
    if (g_answer_owed && g_peer >= 0 && !in_party(g_peer)) {
        owe_answer(0, "left");
    }
    imoq_trade_event e;
    while (imoq_trade_take(&e)) {
        switch (e.kind) {
        case 1: // they want our list: once Kite is held for the trade (PC_NetTradeReady)
            if (g_lock_pending || g_locked || g_pending) {
                imoq_trade_send(e.from, 2, 0, 0, 0); // busy with another: an empty list
            }
            else {
                g_lock_pending = true;
                g_asked = false;
                g_cancelled = false;
                g_lock_from = e.from;
                if (e.from == g_refused_from) {
                    g_refused_from = -1; // asking again: a new trade
                }
                ps2_log("[trade] player %d wants to trade", e.from);
            }
            break;
        case 6: // they closed the trade without an offer, or their offer's wait ran out
            if (e.from == g_from && g_pending) {
                g_withdrawn = true;
                ps2_log("[trade] player %d's offer no longer stands", e.from);
            }
            if (e.from == g_lock_from && (g_lock_pending || g_locked)) {
                g_cancelled = true;
            }
            break;
        case 7: // they turned our trade down
            if (e.from == g_peer) {
                owe_answer(0, "declined");
                g_refused = true;
                g_list_ready = false; // its menus don't open, if they haven't yet
                if (g_offered && !g_result) {
                    g_result = 4;
                }
            }
            break;
        case 2: // the list we asked for
            if (e.from == g_peer) {
                for (int i = 0; i < kList; i++) {
                    g_list[i].category = -1;
                    g_list[i].id = -1;
                    g_list[i].num = 0;
                    if (i < e.n && valid(e.items[i])) {
                        g_list[i].category = (char)e.items[i].category;
                        g_list[i].id = e.items[i].id;
                        g_list[i].num = (char)e.items[i].num;
                    }
                }
                g_list_ready = e.n > 0;
                owe_answer(e.n > 0, "busy"); // (an empty list: busy with another trade, or nothing to trade)
                ps2_log("[trade] player %d's list: %d item(s)", e.from, e.n);
            }
            break;
        case 3: // an offer for us
            if (e.from == g_refused_from) {
                imoq_trade_send(e.from, 4, 0, 0, 2); // made before our refusal reached them
            }
            else if (!valid(e.items[0]) || e.n < 1 || e.n > 3 || !valid(e.items[1]) || (e.n > 1 && !valid(e.items[2])) || (e.n > 2 && !valid(e.items[3]))) {
                ps2_log("[trade] player %d offered items this game doesn't have: refused", e.from);
                imoq_trade_send(e.from, 4, 0, 0, 3); // (couldn't)
            }
            else if (!g_pending) {
                g_pending = true;
                g_withdrawn = false;
                g_asked = false;
                g_from = e.from;
                g_want = e.items[0];
                g_give_n = e.n < 3 ? e.n : 3;
                for (int i = 0; i < g_give_n; i++) {
                    g_give[i] = e.items[1 + i];
                }
                ps2_log("[trade] player %d made an offer", e.from);
            }
            else {
                imoq_trade_send(e.from, 4, 0, 0, 2); // already answering one
            }
            break;
        case 4: // the answer to ours
            if (e.from == g_peer && !g_result) {
                g_result = e.result;
            }
            else if (e.from == g_peer && g_late) { // (it crossed our giving up: they made their half)
                g_late = false;
                if (e.result == 1) {
                    make_ours();
                    imoq_party_notice(TR("trade.the_trade_went_through_after_all", "The trade went through after all."));
                }
            }
            break;
        }
    }
}
