// Mail from other players (docs/online.md, milestone 6), in the desktop's own mailbox.
//
// Mail written in the overlay (F6) reaches the other player's game, which keeps it in
// imoq_mail.txt (port/net/online.cpp). The mailbox (mailer.cpp: MailList_control::AddMailList)
// lists it after the game's own as entries of the same kind as the mail table's: the title, the
// sender, the sender's photo (their body's: the mail table's photo numbers are the cast's ids),
// and the text as the table writes it (an empty first line, then lines of up to 32 characters).
// Such mail can't be replied to. Nothing of it goes in the save: its read mark is kept in
// imoq_mail.txt, and its mail numbers (from kFirst, far past any the save's mail list holds) live
// only while the mailbox is open, so later games of the series sharing the save keep all its mail.
#include "portability.h"
#include "source/mailtbl.h"
#include "string.h"
#include "stdio.h"
#include "../net/presence.h"

namespace {

const int kFirst = 0x40000000; // the mail number of the first player mail
const int kMax = 32;     // the newest shown
const int kWidth = 32;   // characters a mailbox line holds
const int kLines = 40;

struct PlayerMail {
    ccMailData data;
    char title[32];
    char from[32];
    char text[kLines * (kWidth + 1) + 1];
};
PlayerMail g_mail[kMax];

// body (lines split at '\n') as the mail table's text: lines separated by '\0', the first empty,
// long lines wrapped at a space where there is one. Returns the line count.
int lay_out(const char* body, char* out)
{
    int lines = 1;
    char* o = out;
    *o++ = 0; // the empty first line
    const char* p = body;
    while (*p && lines < kLines) {
        const char* end = strchr(p, '\n');
        int len = end ? (int)(end - p) : (int)strlen(p);
        while (len >= 0 && lines < kLines) {
            int take = len;
            if (take > kWidth) {
                take = kWidth;
                for (int k = kWidth; k > kWidth / 2; k--) {
                    if (p[k] == ' ') {
                        take = k;
                        break;
                    }
                }
            }
            for (int k = 0; k < take; k++) {
                *o++ = p[k] == '#' ? '-' : p[k]; // # starts the game's colour codes
            }
            *o++ = 0;
            lines++;
            p += take;
            len -= take;
            if (len > 0 && *p == ' ') {
                p++;
                len--;
            }
            if (len <= 0) {
                break;
            }
        }
        if (!end) {
            break;
        }
        p = end + 1;
    }
    return lines;
}

} // namespace

// mailer.cpp (AddMailList): the k-th player mail to list (the newest last), or 0 after the last.
ccMailData* PC_PlayerMail(int k)
{
    int total = imoq_online_active() ? imoq_mail_count() : 0;
    int first = total > kMax ? total - kMax : 0;
    int index = first + k;
    if (k >= kMax || index >= total) {
        return 0;
    }
    PlayerMail& m = g_mail[k];
    static char body[512];
    int face = 0, read = 0;
    if (!imoq_mail_get(index, m.title, sizeof m.title, m.from, sizeof m.from, body, sizeof body, &face, &read)) {
        return 0;
    }
    memset(&m.data, 0, sizeof m.data);
    m.data.NO = kFirst + index;
    m.data.reFlg = 0;            // no replies
    m.data.mailFlg = read ? 1 : 0;
    m.data.title = m.title;
    m.data.from = m.from;
    m.data.fromNO = face >= 0 && face < 18 ? face : 18; // the cast member's photo, else Anonymous's
    m.data.line = lay_out(body, m.text);
    m.data.sentence = m.text;
    return &m.data;
}

// mailer.cpp (PreviewMail): a player mail (its number from kFirst) has been read.
int PC_PlayerMailRead(int no)
{
    if (no < kFirst) {
        return 0;
    }
    imoq_mail_read(no - kFirst);
    return 1;
}
