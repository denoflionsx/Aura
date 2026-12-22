// A dedicated server's script NPCs' dialogue (docs/server-scripting.md, milestone 3), in the
// game's own windows: the party menu's question (menu.cpp: PartyMenu, as party invitations and
// trade offers are asked; net_party.cpp passes each step here first).
//
// A line or a question from the server ("Name: text") is wrapped to the window's width and shown
// three lines a page: a page with more after it has a Next row, the last the question's choices
// (or OK). Each page is a question of its own: the party menu opens for it once Kite is free, its
// answer closes it, and the next opens. The last page's answer goes to the server (a question's
// choice, from 1; 0 backed out). More choices than the window's seven rows go in pages of six and a
// More row, which goes round; backing out goes to the page before, and from the first out.
#include "portability.h"
#include "source/mother.h"
#include "string.h"
#include "stdio.h"
#include "pc_loc.h"
#include "../net/presence.h"

void PC_NetMenuRow(char* rows, const char* word); // net_party.cpp: a 16-column menu row

extern "C" void ps2_log(const char* fmt, ...);

namespace {

const int kWidth = 30;   // characters a line (the info window's: three of them fit qstr in menu.cpp)
const int kLines = 3;
const int kMaxLines = 24;

int g_page;          // the page of the first waiting line or question
bool g_asked;        // the party menu was opened for this page
bool g_closed;       // a page was just answered: no outcome line after it
char g_lines[kMaxLines][kWidth + 1];
int g_nlines;
const int kRows = 7;  // rows the window has room for under the lines
char g_choices[IMOQ_DIALOG_CHOICES * 16];
int g_nchoices;
unsigned g_greyed;   // choices that can't be chosen
int g_choice_page;   // the page of choices shown

// The first waiting dialogue, wrapped into g_lines; false when none.
bool current()
{
    char name[32], text[640];
    int ask = 0;
    if (!imoq_online_active() || !imoq_dialog_front(name, sizeof name, text, sizeof text, g_choices, &g_nchoices, &g_greyed, &ask)) {
        return false;
    }
    char all[680];
    snprintf(all, sizeof all, "%s: %s", name, text);
    g_nlines = 0;
    const char* p = all;
    while (*p && g_nlines < kMaxLines) {
        // A line: up to kWidth characters, broken at the last space (or a '\n') within them.
        int len = 0, brk = -1;
        while (p[len] && p[len] != '\n' && len < kWidth) {
            if (p[len] == ' ') {
                brk = len;
            }
            len++;
        }
        int take = len;
        if (p[len] && p[len] != '\n' && brk > 0) {
            take = brk;
        }
        memcpy(g_lines[g_nlines], p, take);
        g_lines[g_nlines][take] = 0;
        g_nlines++;
        p += take;
        while (*p == ' ') {
            p++;
        }
        if (*p == '\n') {
            p++;
        }
    }
    if (!g_nlines) {
        g_lines[0][0] = 0;
        g_nlines = 1;
    }
    return true;
}

int pages()
{
    return (g_nlines + kLines - 1) / kLines;
}

// The choices the page shown has: the first, how many, and whether a More row follows.
int choices_shown(int* first, bool* more)
{
    *more = g_nchoices > kRows;
    if (!*more) {
        *first = 0;
        return g_nchoices;
    }
    int each = kRows - 1;
    if (g_choice_page * each >= g_nchoices) {
        g_choice_page = 0;
    }
    *first = g_choice_page * each;
    int n = g_nchoices - *first;
    return n < each ? n : each;
}

bool choosing()
{
    return g_nchoices && g_page + 1 >= pages();
}

} // namespace

// net_party.cpp (PC_InviteMenuRequest): the party menu (9) for a page waiting, once a page.
int PC_DialogAsk()
{
    if (!current()) {
        g_page = 0;
        g_choice_page = 0;
        g_asked = false;
        return 0;
    }
    if (g_asked || !game) {
        return 0;
    }
    g_asked = true;
    return 9;
}

// ... (PC_InviteQuestion): the page's lines, split by '\n'.
int PC_DialogQuestion(char* str)
{
    if (!current()) {
        return 0;
    }
    if (g_page >= pages()) {
        g_page = pages() - 1;
    }
    str[0] = 0;
    for (int i = g_page * kLines; i < g_nlines && i < (g_page + 1) * kLines; i++) {
        if (str[0]) {
            strcat(str, "\n");
        }
        strcat(str, g_lines[i]);
    }
    return 1;
}

// UI mods: the page without the "Name: " its first line starts with, and the name apart.
int PC_DialogPage(char* text, int size, char* name, int name_size)
{
    char q[192] = {}, t[640], rows[IMOQ_DIALOG_CHOICES * 16];
    int n = 0, ask = 0;
    unsigned greyed = 0;
    if (!PC_DialogQuestion(q) || !imoq_dialog_front(name, name_size, t, sizeof t, rows, &n, &greyed, &ask)) {
        return 0;
    }
    size_t len = strlen(name);
    const char* p = q;
    if (g_page == 0 && strncmp(q, name, len) == 0 && q[len] == ':') {
        p += len + 1;
        while (*p == ' ' || *p == '\n') {
            p++;
        }
    }
    snprintf(text, size, "%s", p);
    return 1;
}

// ... (PC_InviteRows): its rows (16 columns each, eight at most): Next, the choices, or OK.
int PC_DialogRows(char* rows)
{
    if (!current()) {
        return 0;
    }
    int n = 1;
    rows[0] = 0;
    if (!choosing()) {
        PC_NetMenuRow(rows, g_page + 1 < pages() ? TRG("dialogue.next", "Next") : TRG("dialogue.ok", "OK"));
    }
    else {
        int first;
        bool more;
        n = choices_shown(&first, &more);
        for (int i = 0; i < n; i++) {
            char row[17];
            snprintf(row, sizeof row, "%-16s", g_choices + (first + i) * 16);
            strcat(rows, row);
        }
        if (more) {
            PC_NetMenuRow(rows, TRG("dialogue.more", "More..."));
            n++;
        }
    }
    return n;
}

// menu.cpp (PartyMenu): the rows shown grey, which can't be chosen (a bit each).
unsigned PC_DialogGreyed()
{
    if (!current() || !choosing()) {
        return 0;
    }
    int first;
    bool more;
    int n = choices_shown(&first, &more);
    return g_greyed >> first & ((1u << n) - 1);
}

// ... (PC_InviteAnswer): the row chosen (from 1; 0 backed out). A page with more after it goes
// on to the next (backing out ends it); the last sends its answer.
int PC_DialogAnswer(int choice)
{
    if (!current()) {
        return 0;
    }
    g_asked = false; // (the next page, or the next dialogue, opens the menu again)
    g_closed = true;
    if (choice && g_page + 1 < pages()) {
        g_page++;
        return 1;
    }
    if (choosing()) {
        int first;
        bool more;
        int n = choices_shown(&first, &more);
        if (more && choice > n) {
            g_choice_page++; // (past the last: choices_shown starts over)
            return 1;
        }
        if (!choice && g_choice_page > 0) {
            g_choice_page--;
            return 1;
        }
        choice = choice ? first + choice : 0;
    }
    else {
        choice = 0;
    }
    imoq_dialog_answer(choice);
    g_page = 0;
    g_choice_page = 0;
    return 1;
}

// ... (PC_InviteOutcome): a page answered has no line after it (the menu closes at once).
int PC_DialogClosed()
{
    if (!g_closed) {
        return 0;
    }
    g_closed = false;
    return 1;
}
