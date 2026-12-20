// A dedicated server's script NPCs' dialogue (docs/server-scripting.md, milestone 3), in the
// game's own windows: the party menu's question (menu.cpp: PartyMenu, as party invitations and
// trade offers are asked; net_party.cpp passes each step here first).
//
// A line or a question from the server ("Name: text") is wrapped to the window's width and shown
// three lines a page: a page with more after it has a Next row, the last the question's choices
// (or OK). Each page is a question of its own: the party menu opens for it once Kite is free, its
// answer closes it, and the next opens. The last page's answer goes to the server (a question's
// choice, from 1; 0 backed out).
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
char g_choices[3 * 16];
int g_nchoices;

// The first waiting dialogue, wrapped into g_lines; false when none.
bool current()
{
    char name[32], text[640];
    int ask = 0;
    if (!imoq_online_active() || !imoq_dialog_front(name, sizeof name, text, sizeof text, g_choices, &g_nchoices, &ask)) {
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

} // namespace

// net_party.cpp (PC_InviteMenuRequest): the party menu (9) for a page waiting, once a page.
int PC_DialogAsk()
{
    if (!current()) {
        g_page = 0;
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
    char q[192] = {}, t[640], rows[3 * 16];
    int n = 0, ask = 0;
    if (!PC_DialogQuestion(q) || !imoq_dialog_front(name, name_size, t, sizeof t, rows, &n, &ask)) {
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

// ... (PC_InviteRows): its rows (16 columns each): Next, the choices, or OK.
int PC_DialogRows(char* rows)
{
    if (!current()) {
        return 0;
    }
    int n = 1;
    if (g_page + 1 < pages() || !g_nchoices) {
        rows[0] = 0;
        PC_NetMenuRow(rows, g_page + 1 < pages() ? TRG("dialogue.next", "Next") : TRG("dialogue.ok", "OK"));
    }
    else {
        rows[0] = 0;
        n = g_nchoices < 3 ? g_nchoices : 3;
        for (int i = 0; i < n; i++) {
            char row[17];
            snprintf(row, sizeof row, "%-16s", g_choices + i * 16);
            strcat(rows, row);
        }
    }
    return n;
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
    imoq_dialog_answer(g_nchoices && g_page + 1 >= pages() ? choice : 0);
    g_page = 0;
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
