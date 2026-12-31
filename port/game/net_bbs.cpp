// Players' board posts (docs/online.md, milestone 6), on the desktop's own board.
//
// Posts written in the overlay (F8) go to everyone in the session, and a newcomer is caught up;
// each game keeps them in imoq_bbs.txt (port/net/online.cpp). The board (bbs.cpp:
// ccThBBSCtrl::_CreateReadTable) lists the players' threads after the game's: the posts with the
// same thread title, oldest first, as entries of the board table's kind (a title, the author, the
// text in lines of up to 38 characters, the newest date the game's posts show). Nothing of theirs
// goes in the save: their new and read marks are kept in imoq_bbs.txt, and their thread numbers
// (from kFirstThread, far past any board's in the save, which holds 128 threads) live only while
// the board is open, so later games of the series sharing the save keep all its board marks.
//
// First among them, online or not: the online changelog (port/ps2/changelog.h), one post a
// section, new again after each update (its marks: imoq_changelog.txt).
#include "portability.h"
#include "source/bbsmsg.h"
#include "source/ccSaveData.h"
#include "string.h"
#include "stdio.h"
#include "stdlib.h"
#include "pc_loc.h"
#include "pc_language.h"
#include "pc_board.h"
#include "../net/presence.h"
#include "../ps2/changelog.h"

extern "C" void ps2_log(const char* fmt, ...);

namespace {

const int kFirstThread = 0x40000000; // the game's threads come first (bbs.cpp numbers ours the same)
const int kThreads = 64;      // players' threads shown (the board lists 128)
const int kPostsPerThread = 64;
const int kPosts = 256;       // the newest shown
const int kLines = kPcBoardLines;

const PC_LocText kChangelogThread = TRGN("bbs.imoq_online_changelog", "Aura changelog");

struct Post {
    bool news;                // the changelog's (index: its post), else a player's
    int index;                // in imoq_bbs.txt's order (its read mark)
    char title[32], author[32];
    char text[1024 + kLines + 1]; // (the body, each line ended)
};
Post g_post[kPosts];
ccBBSMsgList g_msg[kThreads][kPostsPerThread];
ccBBSThreadList g_thread[kThreads];
char g_thread_title[kThreads][32];
int g_post_of[kThreads][kPostsPerThread]; // index into g_post
int g_thread_n;
bool g_read[kPosts];

// body (lines split at '\n') as the board table's text: NUL-terminated lines; the line count.
int lay_out(const char* body, char* out)
{
    int start[kLines], length[kLines];
    const int lines = PC_TextLines(body, kPcBoardWidth, start, length, kLines);
    char* o = out;
    for (int i = 0; i < lines; i++) {
        for (int k = 0; k < length[i]; k++) {
            *o++ = body[start[i] + k] == '#' ? '-' : body[start[i] + k]; // # starts the game's colour codes
        }
        *o++ = 0;
    }
    if (!lines) {
        *o = 0;
    }
    return lines ? lines : 1;
}

// The newest date the game's posts show (bbs.cpp draws a post's date from a picture strip).
int newest_date()
{
    static int date = -1;
    if (date < 0) {
        date = 0;
        for (int t = 0; t < 63; t++) {
            for (int m = 0; m < bbsThreadTbl[t].msgNum; m++) {
                date = bbsThreadTbl[t].msgList[m].dateindex > date ? bbsThreadTbl[t].msgList[m].dateindex : date;
            }
        }
    }
    return date;
}

// The players' threads from the posts, as the board's tables; the changelog's first.
void build()
{
    g_thread_n = 0;
    int news = imoq_changelog_count();
    int total = imoq_online_active() ? imoq_bbs_count() : 0;
    int first = total > kPosts - news ? total - (kPosts - news) : 0;
    static char thread[64], body[1024];
    for (int i = -news, n = 0; i < total && n < kPosts; i++, n++) {
        if (i >= 0 && i < first) {
            i = first;
        }
        Post& p = g_post[n];
        int read = 0;
        p.news = i < 0;
        if (p.news) {
            p.index = i + news;
            if (!imoq_changelog_get(p.index, p.title, sizeof p.title, body, sizeof body, &read)) {
                break;
            }
            snprintf(thread, sizeof thread, "%s", PC_LocGameText(kChangelogThread));
            snprintf(p.author, sizeof p.author, "Aura");
        }
        else if (!imoq_bbs_get(i, thread, sizeof thread, p.title, sizeof p.title, p.author, sizeof p.author, body, sizeof body, &read)) {
            break;
        }
        else {
            p.index = i;
        }
        g_read[n] = read != 0;
        int t = 0;
        while (t < g_thread_n && strcmp(g_thread_title[t], thread) != 0) {
            t++;
        }
        if (t == g_thread_n) {
            if (g_thread_n >= kThreads) {
                continue;
            }
            snprintf(g_thread_title[t], sizeof g_thread_title[t], "%s", thread);
            g_thread[t].title = g_thread_title[t];
            g_thread[t].msgList = g_msg[t];
            g_thread[t].msgNum = 0;
            g_thread_n++;
        }
        if (g_thread[t].msgNum >= kPostsPerThread) {
            continue;
        }
        int k = g_thread[t].msgNum++;
        ccBBSMsgList& m = g_msg[t][k];
        m.dateindex = newest_date();
        m.title = p.title;
        m.transname = p.author;
        m.maxLines = lay_out(body, p.text);
        m.message = p.text;
        g_post_of[t][k] = n;
    }
}

} // namespace

// (a Japanese letter counts as two; a line is broken at a space where there is one)
int PC_TextLines(const char* text, int width, int* start, int* length, int most, bool* more)
{
    int lines = 0;
    const char* p = text;
    while (*p && lines < most) {
        const char* end = strchr(p, '\n');
        int len = end ? (int)(end - p) : (int)strlen(p);
        do {
            const int take = PC_LineBytes(p, len, width);
            start[lines] = (int)(p - text);
            length[lines++] = take;
            p += take;
            len -= take;
            if (len > 0 && *p == ' ') {
                p++;
                len--;
            }
        } while (len > 0 && lines < most);
        if (len > 0 || !end) {
            break;
        }
        p = end + 1;
    }
    if (more) {
        *more = *p != 0;
    }
    return lines;
}

bool PC_BoardTakesReplies(int thread)
{
    const int t = thread - kFirstThread;
    return t >= 0 && t < g_thread_n && g_thread[t].msgNum && !g_post[g_post_of[t][0]].news;
}

bool PC_BoardNewest(const char* title, int* thread, int* post)
{
    for (int t = 0; t < g_thread_n; t++) {
        if (g_thread[t].msgNum && !strcmp(g_thread_title[t], title)) {
            *thread = kFirstThread + t;
            *post = g_thread[t].msgNum - 1;
            return true;
        }
    }
    return false;
}

// bbs.cpp (_CreateReadTable): the k-th players' thread (its number kFirstThread + k), or 0 after
// the last.
ccBBSThreadList* PC_PlayerThread(int k)
{
    if (k == 0) {
        build();
    }
    return k >= 0 && k < g_thread_n ? &g_thread[k] : 0;
}

// bbs.cpp (BbsFlag, SetBbsFlag): a post's mark, as the save keeps the game's (0 not shown,
// 1 new, 3 read).
int PC_BbsFlag(int th, int msg)
{
    if (th < kFirstThread) {
        return saveData->bbsList[th][msg];
    }
    int t = th - kFirstThread;
    if (t >= g_thread_n || msg < 0 || msg >= g_thread[t].msgNum) {
        return 0;
    }
    return g_read[g_post_of[t][msg]] ? 3 : 1;
}

void PC_SetBbsFlag(int th, int msg, int v)
{
    if (th < kFirstThread) {
        saveData->bbsList[th][msg] = (char)v;
        return;
    }
    int t = th - kFirstThread;
    if (t < g_thread_n && msg >= 0 && msg < g_thread[t].msgNum && v == 3) {
        int n = g_post_of[t][msg];
        if (!g_read[n]) {
            g_read[n] = true;
            if (g_post[n].news) {
                imoq_changelog_read(g_post[n].index);
            }
            else {
                imoq_bbs_read(g_post[n].index);
            }
        }
    }
}

// bbs.cpp (CheckNewMessage, the top page's NEW on BOARD): whether a post the board lists, a
// player's or the changelog's, is unread. Only those it lists: a thread holds kPostsPerThread, so
// the changelog's oldest posts past that (71 posts by 2026-12-18) were never shown, never read, and
// the board was NEW for good. The board is closed here (the top page): building its tables is safe.
int PC_BbsNew()
{
    build();
    // IMOQ_TEST_BBS_READ=1: every post the board lists read first, as opening each would; then
    // the top page's BOARD shows no NEW, and the log says so
    static bool read_all = getenv("IMOQ_TEST_BBS_READ") != 0;
    int listed = 0, unread = 0;
    for (int t = 0; t < g_thread_n; t++) {
        for (int k = 0; k < g_thread[t].msgNum; k++) {
            listed++;
            if (read_all) {
                PC_SetBbsFlag(kFirstThread + t, k, 3);
            }
            unread += !g_read[g_post_of[t][k]];
        }
    }
    if (read_all) {
        // (the check before 2026-12-18 looked at every changelog post, listed or not)
        static char title[32], body[8];
        int all = imoq_changelog_count(), unlisted = 0;
        for (int i = 0; i < all; i++) {
            int read = 1;
            unlisted += imoq_changelog_get(i, title, sizeof title, body, sizeof body, &read) && !read;
        }
        ps2_log("[bbs] IMOQ_TEST_BBS_READ: %d posts listed, %d unread: NEW %s (the changelog's %d posts: %d unread, "
                "which the old check showed as NEW)",
            listed, unread, unread ? "on" : "off", all, unlisted);
    }
    return unread != 0;
}
