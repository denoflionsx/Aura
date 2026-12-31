// Writing on the desktop's own screens: a post on the board (bbs.cpp, its Players tab: New thread, or
// Reply in a thread) and a mail in the mailbox (mailer.cpp, its Players tab: New mail, or Reply under
// a player's mail). The text is wrapped as its reader will see it. Typed with a keyboard, or with
// the host's screen keyboard (imoq_text_keyboard) by a player on a controller or a phone; the pad and
// the mouse move between the fields and buttons too.
//
// A mail's recipient is picked from the players this game knows of; typing narrows the list.
// What's left unsent stays until the game closes, a draft a thread (or a mail answered).
#include "portability.h"
#include "source/ccSaveData.h"
#include "source/sndlib.h"
#include "source/toppage.h"
#include "system/font.h"
#include "system/sprite.h"
#include "system/system.h"
#include "string.h"
#include "stdio.h"
#include "pc_board.h"
#include "pc_write.h"
#include "pc_input.h"
#include "pc_language.h"
#include "pc_loc.h"
#include "../net/presence.h"

struct PcDraft {
    bool used;
    int kind;
    char key[72];    // the thread, or the mail answered; "" a new one
    char to[40];     // a mail's
    char title[31];
    char body[601];
};

namespace {

PcDraft sDrafts[8];
int sNextDraft;

// Where the parts are: on the board's 512 x 448 picture, or in the mailbox's frame (mailer.cpp:
// kanjiLayer), whose bar holds who a mail is to and its title as when one is read. The upper two
// fifths hold what's needed while a phone's keyboard, or ours, covers the rest.
struct Layout {
    int headX, headY; // (y 0: not shown)
    int toX, toRight;
    int titleX, titleY, titleRight;
    int hintX, hintY;
    int buttonX, buttonY;
    int bodyX, bodyY, bodyRight;
    int rows, lineHeight;
};
const Layout kLayouts[2][2] = {
    { { 80, 65, 0, 0, 80, 97, 462, 80, 141, 80, 178, 48, 217, 462, 10, 18 },
      { 80, 0, 0, 0, 80, 64, 462, 80, 0, 80, 162, 48, 86, 462, 4, 18 } },
    { { 0, 0, 22, 132, 141, 24, 304, 8, 3, 8, 270, 8, 52, 300, 12, 17 },
      { 0, 0, 22, 132, 141, 24, 304, 8, 3, 8, 107, 8, 52, 300, 3, 17 } },
};
enum { ToBox, TitleBox, BodyBox, SendBox, CancelBox, BoxCount };
PcHitItems<BoxCount> sHits;
int sTitleX; // (after its label)

const Layout& Where(int kind)
{
    return kLayouts[kind][imoq_text_covered() != 0];
}

// Who a mail can go to, by name (PC_IsFixedTick now and then: they come and go).
const int kPeople = 256;
char sPeople[kPeople][40];
int sPeopleCount;
int sShown[kPeople]; // those the typed letters leave

const PC_LocText kNewThread = TRGN("bbs.new_thread", "New thread");
const PC_LocText kTitle = TRGN("bbs.write_title", "Title:");
const PC_LocText kPost = TRGN("bbs.write_post", "Post");
const PC_LocText kCancel = TRGN("options.cancel", "Cancel");
const PC_LocText kHint[2] = { TRGN("bbs.write_hint", "Tab: next   Ctrl+Enter: post   Esc: back"),
    TRGN("mail.write_hint", "Ctrl+Enter: send   Esc: back") };
const PC_LocText kPadHint = TRGN("bbs.write_pad_hint", "L1 / R1: next field");
const PC_LocText kTo = TRGN("mail.to", "To");
const PC_LocText kMailTitle = TRGN("mail.title", "Title");
const PC_LocText kSend = TRGN("mail.send", "Send");
const PC_LocText kNobody = TRGN("mail.nobody", "No other players yet.");
const PC_LocText kNoMatch = TRGN("mail.no_match", "No player by that name.");
const PC_LocText kAway = TRGN("mail.away", "{0} can't be reached.");
const PC_LocText kMailMissing = TRGN("mail.missing", "Player, title or message missing.");
const PC_LocText kMissing = TRGN("bbs.write_missing", "Write a title and a message first.");
const PC_LocText kOffline = TRGN("bbs.write_offline", "You're not connected.");
const PC_LocText kEmpty = TRGN("bbs.write_empty", "Write your message here.");

PcDraft* Draft(int kind, const char* key, const char* to, const char* title)
{
    for (auto& draft : sDrafts) {
        if (draft.used && draft.kind == kind && !strcmp(draft.key, key)) {
            return &draft;
        }
    }
    PcDraft* draft = nullptr;
    for (auto& d : sDrafts) {
        if (!d.used) {
            draft = &d;
            break;
        }
    }
    if (!draft) {
        draft = &sDrafts[sNextDraft++ % 8]; // (the oldest makes room)
    }
    *draft = {};
    draft->used = true;
    draft->kind = kind;
    snprintf(draft->key, sizeof draft->key, "%s", key);
    if (kind == PcWriter::Mail) {
        snprintf(draft->to, sizeof draft->to, "%s", to);
    }
    if (title[0]) {
        const std::string re = strncmp(title, "Re: ", 4) ? std::string("Re: ") + title : title;
        snprintf(draft->title, sizeof draft->title, "%s", PC_ShownText(re, kind == PcWriter::Mail ? 24 : 30, false).c_str());
    }
    return draft;
}

int Back(const char* text, int at)
{
    while (at > 0 && (text[--at] & 0xC0) == 0x80) {
    }
    return at;
}

int Next(const char* text, int at)
{
    if (text[at]) {
        at++;
        while ((text[at] & 0xC0) == 0x80) {
            at++;
        }
    }
    return at;
}

int Width(const char* text, int length)
{
    char part[608];
    snprintf(part, sizeof part, "%.*s", length, text);
    return ccKanjiStrWidth(part, 0);
}

bool Blank(const char* text)
{
    return !text[strspn(text, " \n")];
}

std::string Trimmed(const char* text)
{
    std::string out = text;
    out.erase(0, out.find_first_not_of(" \n"));
    out.erase(out.find_last_not_of(" \n") + 1);
    return out;
}

char Lower(char c)
{
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

// Whether `part` is in `name`, capitals or not.
bool Has(const char* name, const char* part)
{
    for (; *name; name++) {
        int n = 0;
        while (part[n] && Lower(name[n]) == Lower(part[n])) {
            n++;
        }
        if (!part[n]) {
            return true;
        }
    }
    return !part[0];
}

} // namespace

int PcWriter::Rows() const
{
    return Where(mKind).rows;
}

int PcWriter::BodyMax() const
{
    return mKind == Mail ? 400 : 600; // (online.h: kMailBodyMax, kBbsBodyMax)
}

int PcWriter::TitleMax() const
{
    return mKind == Mail ? 24 : 30;
}

void PcWriter::Open(Kind kind, ccLayer* text, ccLayer* fill, const char* to, const char* title)
{
    Close();
    mKind = kind;
    for (auto& t : mText) {
        t = new ccKanji(2, 16);
        t->SetDrawLayer(text);
    }
    for (int i = 0; i < 2; i++) {
        mFill[i] = new ccSprite;
        mFill[i]->SetPrim(4, 4); // (one plain colour)
        mFill[i]->SetDrawLayer(i ? text : fill);
    }
    snprintf(mTo, sizeof mTo, "%s", to);
    char key[72];
    snprintf(key, sizeof key, kind == Mail && to[0] ? "%s %s" : "%s", to, title);
    mDraft = Draft(kind, key, to, kind == Mail ? title : to);
    mResult = Writing;
    mTried = mAway = mTyping = false;
    mFirst = mFrames = mPicked = mPickFirst = mShown = 0;
    Lay();
    mFocus = kind == Mail && !mDraft->to[0] ? To : mDraft->title[0] ? Body : Title;
    mCursor = mFocus == Body ? static_cast<int>(strlen(mDraft->body)) : 0;
    People();
    Move(mFocus, true);
    while (imoq_text_take()) { // (nothing typed before the page opened)
    }
    imoq_text_want_page();
}

void PcWriter::Close()
{
    for (auto& t : mText) {
        delete t;
        t = nullptr;
    }
    for (auto& f : mFill) {
        delete f;
        f = nullptr;
    }
    if (mDraft) {
        imoq_text_keyboard(0);
    }
    mDraft = nullptr;
}

// The text's lines, and an empty last one to go on writing on.
void PcWriter::Lay()
{
    const char* body = mDraft->body;
    const int length = static_cast<int>(strlen(body));
    mLines = PC_TextLines(body, mKind == Mail ? kPcMailWidth : kPcBoardWidth, mStart, mLength, mKind == Mail ? kPcMailLines : kPcBoardLines);
    if (!length || body[length - 1] == '\n') {
        mStart[mLines] = length;
        mLength[mLines++] = 0;
    }
}

int PcWriter::Line() const
{
    int line = 0;
    while (line + 1 < mLines && mStart[line + 1] <= mCursor) {
        line++;
    }
    return line;
}

// The letter boundary nearest to x (pixels from the line's start).
int PcWriter::At(const char* text, int length, int x) const
{
    int at = 0;
    while (at < length) {
        const int next = Next(text, at);
        if (next > length || (Width(text, at) + Width(text, next)) / 2 > x) {
            break;
        }
        at = next;
    }
    return at;
}

void PcWriter::Move(int focus, bool type)
{
    if (type && focus <= Body && (focus != To || imoq_text_pad() == 2)) { // (a pad picks a name from the list)
        imoq_text_keyboard(1);
    }
    if (mFocus == focus) {
        return;
    }
    mFocus = focus;
    imoq_text_moved();
    if (focus == Title || focus == Body) {
        mCursor = static_cast<int>(strlen(focus == Title ? mDraft->title : mDraft->body));
    }
    else if (focus == To) {
        mTyping = false;
        People();
        mPicked = 0;
        for (int i = 0; i < mShown; i++) {
            if (!strcmp(sPeople[sShown[i]], mDraft->to)) {
                mPicked = i;
            }
        }
    }
    mFrames = 0;
    ccSeOn(6);
}

// The next field, or the one before (the board has no recipient).
void PcWriter::Step(int step)
{
    if (mFocus == To) {
        Pick();
    }
    int focus = mFocus;
    do {
        focus = (focus + step + FocusCount) % FocusCount;
    } while (focus == To && mKind != Mail);
    Move(focus, true);
}

// The list of players, narrowed by what's typed; the one picked stays picked.
void PcWriter::People()
{
    if (mKind != Mail) {
        return;
    }
    char picked[40] = "";
    if (mPicked < mShown && mFocus == To) {
        snprintf(picked, sizeof picked, "%s", sPeople[sShown[mPicked]]);
    }
    sPeopleCount = imoq_mail_people(sPeople, kPeople);
    mShown = mPicked = 0;
    for (int i = 0; i < sPeopleCount; i++) {
        if (!mTyping || Has(sPeople[i], mDraft->to)) {
            if (!strcmp(sPeople[i], picked)) {
                mPicked = mShown;
            }
            sShown[mShown++] = i;
        }
    }
}

void PcWriter::Pick()
{
    if (mPicked < mShown) {
        snprintf(mDraft->to, sizeof mDraft->to, "%s", sPeople[sShown[mPicked]]);
    }
    mTyping = mAway = false;
}

bool PcWriter::Ready() const
{
    return !Blank(mDraft->title) && !Blank(mDraft->body) && (mKind != Mail || !Blank(mDraft->to));
}

void PcWriter::Deliver()
{
    if (mFocus == To) {
        Pick();
    }
    if (!Ready() || !imoq_board_online()) {
        mTried = true;
        ccSeOn(7);
        return;
    }
    const std::string title = Trimmed(mDraft->title), body = Trimmed(mDraft->body);
    if (mKind == Mail) {
        if (!imoq_mail_send(mDraft->to, title.c_str(), body.c_str())) {
            mAway = true;
            ccSeOn(7);
            return;
        }
    }
    else {
        if (!mTo[0]) {
            snprintf(mTo, sizeof mTo, "%s", title.c_str());
        }
        imoq_bbs_post(mTo, title.c_str(), body.c_str());
    }
    *mDraft = {};
    mResult = Sent;
    ccSeOn(4);
}

void PcWriter::Insert(int letter)
{
    const bool body = mFocus == Body;
    if (letter == '#') {
        letter = '-'; // (# starts the game's colour codes: the board shows it so)
    }
    if (mFocus > Body || (letter != '\n' && !PC_FontShows(letter))) {
        return;
    }
    if (letter == '\n' && !body) {
        letter = ' ';
    }
    char add[4];
    int n = 0;
    if (letter < 0x80) {
        add[n++] = static_cast<char>(letter);
    }
    else {
        const int more = letter < 0x800 ? 1 : letter < 0x10000 ? 2 : 3;
        add[n++] = static_cast<char>((0xFF00 >> (more + 1) & 0xFF) | letter >> 6 * more);
        for (int k = more - 1; k >= 0; k--) {
            add[n++] = static_cast<char>(0x80 | (letter >> 6 * k & 0x3F));
        }
    }
    if (mFocus == To) { // (the name typed so far)
        if (!mTyping) {
            mDraft->to[0] = 0;
            mTyping = true;
        }
        const int length = static_cast<int>(strlen(mDraft->to));
        if (length + n < static_cast<int>(sizeof mDraft->to)) {
            memcpy(mDraft->to + length, add, n);
            mDraft->to[length + n] = 0;
        }
        People();
        return;
    }
    char* text = body ? mDraft->body : mDraft->title;
    const int length = static_cast<int>(strlen(text));
    if (length + n > (body ? BodyMax() : TitleMax())) {
        return;
    }
    memmove(text + mCursor + n, text + mCursor, length - mCursor + 1);
    memcpy(text + mCursor, add, n);
    if (body) {
        // (a post or a mail holds so many lines: no more than fit)
        int start[kMaxLines], lengths[kMaxLines];
        bool more = false;
        const int most = mKind == Mail ? kPcMailLines : kPcBoardLines;
        const int lines = PC_TextLines(text, mKind == Mail ? kPcMailWidth : kPcBoardWidth, start, lengths, most, &more);
        if (more || (lines == most && text[length + n - 1] == '\n')) {
            memmove(text + mCursor, text + mCursor + n, length - mCursor + 1);
            return;
        }
    }
    mCursor += n;
}

// The order down the page: the title, the buttons, the text; in a mail the buttons are last.
void PcWriter::Vertical(int step)
{
    if (mFocus == To) {
        if (mShown) {
            mPicked = (mPicked + step + mShown) % mShown;
            ccSeOn(6);
        }
        return;
    }
    if (mFocus == Body) {
        const int line = Line(), to = line + step;
        if (to >= 0 && to < mLines) {
            const int x = Width(mDraft->body + mStart[line], mCursor - mStart[line]);
            mCursor = mStart[to] + At(mDraft->body + mStart[to], mLength[to], x);
            return;
        }
        if (mKind == Mail) {
            Move(step > 0 ? Send : Title);
        }
        else if (step < 0) {
            Move(Send);
        }
        return;
    }
    if (mKind == Mail) {
        Move(mFocus == Title ? (step > 0 ? Body : To) : step > 0 ? mFocus : Body);
    }
    else {
        Move(mFocus == Title ? (step > 0 ? Send : Title) : step > 0 ? Body : Title);
    }
}

void PcWriter::Key(int key)
{
    char* text = mFocus == Title ? mDraft->title : mFocus == Body ? mDraft->body : nullptr;
    const int line = mFocus == Body ? Line() : 0;
    mFrames = 0;
    if (key <= PC_KEY_LEFT && key >= PC_KEY_END) {
        imoq_text_moved();
    }
    switch (key) {
    case 27:
        mResult = Left;
        ccSeOn(7);
        break;
    case PC_KEY_SEND:
        Deliver();
        break;
    case 9:
        Step(1);
        break;
    case 11:
        Step(-1);
        break;
    case PC_KEY_DONE: // (a screen keyboard's Done)
        if (mFocus == Body) {
            imoq_text_keyboard(0);
            Move(Send);
            break;
        }
        [[fallthrough]];
    case 13:
        if (mFocus == To) {
            Pick();
            Move(mDraft->title[0] ? Body : Title, true);
        }
        else if (mFocus == Title) {
            Move(Body, true);
        }
        else if (mFocus == Body) {
            Insert('\n');
        }
        else if (mFocus == Send) {
            Deliver();
        }
        else {
            Key(27);
        }
        break;
    case 8:
    case PC_KEY_DELETE:
        if (mFocus == To) {
            mDraft->to[mTyping ? Back(mDraft->to, static_cast<int>(strlen(mDraft->to))) : 0] = 0;
            mTyping = true;
            People();
        }
        else if (text) {
            const int from = key == 8 ? Back(text, mCursor) : mCursor, to = key == 8 ? mCursor : Next(text, mCursor);
            memmove(text + from, text + to, strlen(text + to) + 1);
            mCursor = from;
        }
        break;
    case PC_KEY_LEFT:
    case PC_KEY_RIGHT:
        if (text) {
            mCursor = key == PC_KEY_LEFT ? Back(text, mCursor) : Next(text, mCursor);
        }
        else if (mFocus != To) {
            Move(mFocus == Send ? Cancel : Send);
        }
        break;
    case PC_KEY_UP:
    case PC_KEY_DOWN:
        Vertical(key == PC_KEY_UP ? -1 : 1);
        break;
    case PC_KEY_HOME:
        mCursor = mFocus == Body ? mStart[line] : 0;
        break;
    case PC_KEY_END:
        if (text) {
            mCursor = mFocus == Body ? mStart[line] + mLength[line] : static_cast<int>(strlen(text));
        }
        break;
    default:
        if (key == '\n' || key >= 32) {
            Insert(key);
        }
    }
    if (mResult == Writing) {
        Lay();
    }
}

void PcWriter::Pointer()
{
    float x, y;
    if (!PC_PointerClicked(&x, &y)) {
        return;
    }
    const int box = sHits.At(x, y);
    if (box < 0) {
        return;
    }
    const Layout& at = Where(mKind);
    const float* b = sHits.box[box];
    // Where in the box, in its own units
    const auto across = [&](int left, int right) { return static_cast<int>((x - b[0]) / (b[2] - b[0]) * (right - left)) - 4; };
    const int row = static_cast<int>((y - b[1]) / (b[3] - b[1]) * at.rows);
    if (box == SendBox) {
        Deliver();
    }
    else if (box == CancelBox) {
        Key(27);
    }
    else if (box == ToBox) {
        Move(To, true);
    }
    else if (box == TitleBox) {
        if (mFocus == To) {
            Pick();
        }
        Move(Title, true);
        mCursor = At(mDraft->title, static_cast<int>(strlen(mDraft->title)), across(sTitleX - 4, at.titleRight + 4));
    }
    else if (mFocus == To) { // (the list of players is there)
        if (mPickFirst + row < mShown) {
            mPicked = mPickFirst + row;
            Key(13);
        }
    }
    else {
        Move(Body, true);
        const int line = mFirst + row < mLines ? mFirst + row : mLines - 1;
        mCursor = mStart[line] + At(mDraft->body + mStart[line], mLength[line], across(at.bodyX - 4, at.bodyRight + 4));
    }
    imoq_text_moved();
    mFrames = 0;
}

PcWriter::Result PcWriter::Update(bool input)
{
    if (!input) {
        return Writing; // (a menu is over the board)
    }
    imoq_text_want_page();
    mFrames += PC_IsFixedTick();
    if (mFocus == To && PC_IsFixedTick() && mFrames % 60 == 59) {
        People();
    }
    int key;
    while (mResult == Writing && (key = imoq_text_take()) != 0) {
        Key(key);
    }
    if (mResult == Writing) {
        Pointer();
    }
    if (mResult == Writing) {
        const auto& pad = ccSys->pad[0];
        if (pad.push & saveData->assignPADcancel) {
            Key(27);
        }
        else if (pad.push & saveData->assignPADok) {
            if (mFocus != Title && mFocus != Body) {
                Key(13);
            }
            else if (imoq_text_pad()) {
                imoq_text_keyboard(1);
            }
            else {
                Move(mFocus == Title ? Body : Send);
            }
        }
        else if (pad.push & (0x0004 | 0x0008)) { // (L1, R1)
            Step(pad.push & 0x0008 ? 1 : -1);
        }
        else if (ccIsKeyRepeat(0x1000, 6)) {
            Key(PC_KEY_UP);
        }
        else if (ccIsKeyRepeat(0x4000, 6)) {
            Key(PC_KEY_DOWN);
        }
        else if (pad.repeat & (0x8000 | 0x2000)) {
            Key(pad.repeat & 0x8000 ? PC_KEY_LEFT : PC_KEY_RIGHT);
        }
    }
    const int rows = Rows();
    if (mResult == Writing && mFocus == Body) {
        const int line = Line();
        mFirst = line < mFirst ? line : line >= mFirst + rows ? line - rows + 1 : mFirst;
    }
    if (mFirst > mLines - rows) {
        mFirst = mLines > rows ? mLines - rows : 0;
    }
    mPickFirst = mPicked < mPickFirst ? mPicked : mPicked >= mPickFirst + rows ? mPicked - rows + 1 : mPickFirst;
    if (mPickFirst > mShown - rows) {
        mPickFirst = mShown > rows ? mShown - rows : 0;
    }
    return mResult;
}

void PcWriter::Text(int index, const char* text, int x, int y, int color, int length)
{
    char part[256];
    if (length >= 0) {
        snprintf(part, sizeof part, "%.*s", length, text);
        text = part;
    }
    if (!text[0]) {
        return;
    }
    mText[index]->SetColor(color);
    mText[index]->SetDrawPos(x, y);
    mText[index]->Disp(text, -1, 1.0f, 1.0f);
}

void PcWriter::Cursor(int x, int y)
{
    if (mFrames % 60 >= 36) {
        return;
    }
    mFill[1]->SetColor(static_cast<ulong>(0x10E010));
    mFill[1]->SetAlpha(0x80);
    mFill[1]->SetDrawPos(x, y);
    mFill[1]->SetDrawSize(2, 16);
    mFill[1]->MakePacket(0, 1);
    mFill[1]->SendPacket();
}

void PcWriter::Draw()
{
    if (!mDraft) {
        return;
    }
    enum { HeadText, LabelText, TitleText, NoteText, SendText, CancelText, CountText, ToText, RowText };
    const Layout& at = Where(mKind);
    const bool mail = mKind == Mail;
    const char* label = PC_LocGameText(kTitle);
    sTitleX = at.titleX + (mail ? 0 : ccKanjiStrWidth(label, 0) + 12);
    const auto box = [this](int hit, int x, int y, int right, int bottom) {
        mFill[0]->SetDrawPos(x, y);
        mFill[0]->SetDrawSize(right - x, bottom - y);
        sHits.Begin();
        mFill[0]->MakePacket(0, 1);
        sHits.End(hit);
    };
    mFill[0]->SetColor(static_cast<ulong>(0x0A0E10));
    mFill[0]->SetAlpha(0x80);
    if (mail) {
        box(ToBox, at.toX - 4, at.titleY - 2, at.toRight + 4, at.titleY + 18);
    }
    box(TitleBox, sTitleX - 4, at.titleY - 2, at.titleRight + 4, at.titleY + 18);
    box(BodyBox, at.bodyX - 4, at.bodyY - 2, at.bodyRight + 4, at.bodyY - 2 + at.rows * at.lineHeight);
    mFill[0]->SendPacket();

    const bool online = imoq_board_online() != 0;
    if (at.headY) {
        Text(HeadText, mTo[0] ? mTo : PC_LocGameText(kNewThread), at.headX, at.headY, 7);
    }
    if (mail) {
        const bool named = mDraft->to[0] != 0;
        Text(ToText, named ? mDraft->to : PC_LocGameText(kTo), at.toX, at.titleY, !named ? 16 : mFocus == To ? 4 : 7);
        if (!mDraft->title[0] && mFocus != Title) {
            Text(LabelText, PC_LocGameText(kMailTitle), sTitleX, at.titleY, 16);
        }
    }
    else {
        Text(LabelText, label, at.titleX, at.titleY, mFocus == Title ? 4 : 7);
    }
    Text(TitleText, mDraft->title, sTitleX, at.titleY, 7);

    const bool missing = mTried && !Ready();
    std::string note = PC_LocGameText(imoq_text_pad() == 1 ? kPadHint : kHint[mKind]);
    if (!online) {
        note = PC_LocGameText(kOffline);
    }
    else if (mAway) {
        note = PC_LocFormat(PC_LocGameText(kAway), { mDraft->to });
    }
    else if (missing) {
        note = PC_LocGameText(mail ? kMailMissing : kMissing);
    }
    else if (imoq_text_pad() == 2 || (imoq_text_pad() == 1 && imoq_text_covered())) { // (touch: the fields are tapped; L1 and R1 are the keyboard's)
        note.clear();
    }
    if (at.hintY) {
        Text(NoteText, note.c_str(), at.hintX, at.hintY, !online || mAway || missing ? 6 : 16);
    }

    const char* send = PC_LocGameText(mail ? kSend : kPost);
    const char* cancel = PC_LocGameText(kCancel);
    const int cancelX = at.buttonX + ccKanjiStrWidth(send, 0) + 32;
    sHits.Begin();
    Text(SendText, send, at.buttonX, at.buttonY, mFocus == Send ? 4 : Ready() && online ? 7 : 0);
    sHits.End(SendBox);
    sHits.Begin();
    Text(CancelText, cancel, cancelX, at.buttonY, mFocus == Cancel ? 4 : 7);
    sHits.End(CancelBox);
    char count[24];
    snprintf(count, sizeof count, "%d/%d", static_cast<int>(strlen(mDraft->body)), BodyMax());
    Text(CountText, count, at.bodyRight - ccKanjiStrWidth(count, 0), at.buttonY, 16);

    if (mFocus == To) {
        for (int row = 0; row < at.rows && mPickFirst + row < mShown; row++) {
            const int i = mPickFirst + row;
            Text(RowText + row, sPeople[sShown[i]], at.bodyX, at.bodyY + row * at.lineHeight, i == mPicked ? 4 : 7);
        }
        if (!mShown) {
            Text(RowText, PC_LocGameText(sPeopleCount ? kNoMatch : kNobody), at.bodyX, at.bodyY, 16);
        }
        Cursor(at.toX + (mTyping ? ccKanjiStrWidth(mDraft->to, 0) : 0), at.titleY);
        return;
    }
    for (int row = 0; row < at.rows && mFirst + row < mLines; row++) {
        const int line = mFirst + row;
        Text(RowText + row, mDraft->body + mStart[line], at.bodyX, at.bodyY + row * at.lineHeight, 7, mLength[line]);
    }
    if (!mDraft->body[0] && mFocus != Body) {
        Text(RowText, PC_LocGameText(kEmpty), at.bodyX, at.bodyY, 16);
    }
    if (mFocus == Title) {
        Cursor(sTitleX + Width(mDraft->title, mCursor), at.titleY);
    }
    else if (mFocus == Body) {
        const int line = Line();
        Cursor(at.bodyX + Width(mDraft->body + mStart[line], mCursor - mStart[line]), at.bodyY + (line - mFirst) * at.lineHeight);
    }
}
