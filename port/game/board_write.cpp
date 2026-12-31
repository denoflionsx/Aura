// Writing a post on the desktop's own board (bbs.cpp, its Players tab: New thread, or Reply in a
// thread): the title in the page's upper half, the text in its lower one, wrapped as the board will
// show it. Typed with the keyboard (pc_input.h: imoq_text_want_page); the pad and the mouse move
// between the fields and buttons too. A player on a controller or a phone gets the overlay's window
// instead (F8), which has a screen keyboard (overlay_online.cpp: board_request_update).
//
// What's left unposted stays until the game closes, a draft a thread.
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
#include "pc_input.h"
#include "pc_language.h"
#include "pc_loc.h"
#include "../net/presence.h"

struct PcBoardDraft {
    bool used;
    char thread[32]; // "" a new one
    char title[31];
    char body[601];
};

namespace {

PcBoardDraft sDrafts[8];
int sNextDraft;

// On the board's 512 x 448 picture.
const int kLeft = 80, kRight = 462;
const int kTitleY = 97, kHintY = 141, kButtonY = 178;
const int kBodyX = 48, kBodyY = 217, kLineHeight = 18;
enum { TitleBox, BodyBox, PostBox, CancelBox, BoxCount };
PcHitItems<BoxCount> sHits;
int sTitleX = kLeft; // (after its label)

const PC_LocText kNewThread = TRGN("bbs.new_thread", "New thread");
const PC_LocText kTitle = TRGN("bbs.write_title", "Title:");
const PC_LocText kPost = TRGN("bbs.write_post", "Post");
const PC_LocText kCancel = TRGN("options.cancel", "Cancel");
const PC_LocText kHint = TRGN("bbs.write_hint", "Tab: next   Ctrl+Enter: post   Esc: back");
const PC_LocText kMissing = TRGN("bbs.write_missing", "Write a title and a message first.");
const PC_LocText kOffline = TRGN("bbs.write_offline", "You're not connected.");
const PC_LocText kEmpty = TRGN("bbs.write_empty", "Write your message here.");

PcBoardDraft* Draft(const char* thread)
{
    for (auto& draft : sDrafts) {
        if (draft.used && !strcmp(draft.thread, thread)) {
            return &draft;
        }
    }
    PcBoardDraft* draft = nullptr;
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
    snprintf(draft->thread, sizeof draft->thread, "%s", thread);
    if (thread[0]) {
        snprintf(draft->title, sizeof draft->title, "%s", PC_ShownText(std::string("Re: ") + thread, sizeof draft->title - 1, false).c_str());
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

} // namespace

void PcBoardWriter::Open(ccLayer* text, ccLayer* fill, const char* thread)
{
    Close();
    for (auto& t : mText) {
        t = new ccKanji(2, 16);
        t->SetDrawLayer(text);
    }
    for (int i = 0; i < 2; i++) {
        mFill[i] = new ccSprite;
        mFill[i]->SetPrim(4, 4); // (one plain colour)
        mFill[i]->SetDrawLayer(i ? text : fill);
    }
    snprintf(mThread, sizeof mThread, "%s", thread);
    mNew = !mThread[0];
    mDraft = Draft(mThread);
    mResult = Writing;
    mTried = false;
    mFirst = mFrames = 0;
    Lay();
    mFocus = mNew && !mDraft->title[0] ? Title : Body;
    mCursor = mFocus == Title ? 0 : static_cast<int>(strlen(mDraft->body));
    while (imoq_text_take()) { // (nothing typed before the page opened)
    }
    imoq_text_want_page();
}

void PcBoardWriter::Close()
{
    for (auto& t : mText) {
        delete t;
        t = nullptr;
    }
    for (auto& f : mFill) {
        delete f;
        f = nullptr;
    }
    mDraft = nullptr;
}

// The text's lines, and an empty last one to go on writing on.
void PcBoardWriter::Lay()
{
    const char* body = mDraft->body;
    const int length = static_cast<int>(strlen(body));
    mLines = PC_BoardLines(body, mStart, mLength, kPcBoardLines);
    if (!length || body[length - 1] == '\n') {
        mStart[mLines] = length;
        mLength[mLines++] = 0;
    }
}

int PcBoardWriter::Line() const
{
    int line = 0;
    while (line + 1 < mLines && mStart[line + 1] <= mCursor) {
        line++;
    }
    return line;
}

// The letter boundary nearest to x (pixels from the line's start).
int PcBoardWriter::At(const char* text, int length, int x) const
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

void PcBoardWriter::Move(Focus focus)
{
    if (mFocus == focus) {
        return;
    }
    mFocus = focus;
    if (focus == Title || focus == Body) {
        mCursor = static_cast<int>(strlen(focus == Title ? mDraft->title : mDraft->body));
    }
    mFrames = 0;
    ccSeOn(6);
}

bool PcBoardWriter::Ready() const
{
    return !Blank(mDraft->title) && !Blank(mDraft->body);
}

void PcBoardWriter::Send()
{
    if (!Ready() || !imoq_board_online()) {
        mTried = true;
        ccSeOn(7);
        return;
    }
    const std::string title = Trimmed(mDraft->title);
    if (mNew) {
        snprintf(mThread, sizeof mThread, "%s", title.c_str());
    }
    imoq_bbs_post(mThread, title.c_str(), Trimmed(mDraft->body).c_str());
    *mDraft = {};
    mResult = Posted;
    ccSeOn(4);
}

void PcBoardWriter::Insert(int letter)
{
    const bool body = mFocus == Body;
    if (letter == '#') {
        letter = '-'; // (# starts the game's colour codes: the board shows it so)
    }
    if ((!body && mFocus != Title) || (letter != '\n' && !PC_FontShows(letter))) {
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
    char* text = body ? mDraft->body : mDraft->title;
    const int length = static_cast<int>(strlen(text));
    if (length + n >= static_cast<int>(body ? sizeof mDraft->body : sizeof mDraft->title)) {
        return;
    }
    memmove(text + mCursor + n, text + mCursor, length - mCursor + 1);
    memcpy(text + mCursor, add, n);
    if (body) {
        // (a post holds so many lines: no more than fit)
        int start[kPcBoardLines], lengths[kPcBoardLines];
        bool more = false;
        const int lines = PC_BoardLines(text, start, lengths, kPcBoardLines, &more);
        if (more || (lines == kPcBoardLines && text[length + n - 1] == '\n')) {
            memmove(text + mCursor, text + mCursor + n, length - mCursor + 1);
            return;
        }
    }
    mCursor += n;
}

void PcBoardWriter::Vertical(int step)
{
    if (mFocus == Body) {
        const int line = Line(), to = line + step;
        if (to >= 0 && to < mLines) {
            const int x = Width(mDraft->body + mStart[line], mCursor - mStart[line]);
            mCursor = mStart[to] + At(mDraft->body + mStart[to], mLength[to], x);
            return;
        }
        if (step > 0) {
            return;
        }
        Move(Post); // (the buttons are above the text)
        return;
    }
    Move(mFocus == Title ? (step > 0 ? Post : Title) : step > 0 ? Body : Title);
}

void PcBoardWriter::Key(int key)
{
    char* text = mFocus == Title ? mDraft->title : mFocus == Body ? mDraft->body : nullptr;
    const int line = mFocus == Body ? Line() : 0;
    mFrames = 0;
    switch (key) {
    case 27:
        mResult = Left;
        ccSeOn(7);
        break;
    case PC_KEY_SEND:
        Send();
        break;
    case 9:
        Move(static_cast<Focus>((mFocus + 1) % FocusCount));
        break;
    case 11:
        Move(static_cast<Focus>((mFocus + FocusCount - 1) % FocusCount));
        break;
    case 13:
        if (mFocus == Title) {
            Move(Body);
        }
        else if (mFocus == Body) {
            Insert('\n');
        }
        else if (mFocus == Post) {
            Send();
        }
        else {
            Key(27);
        }
        break;
    case 8:
    case PC_KEY_DELETE:
        if (text) {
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
        else {
            Move(mFocus == Post ? Cancel : Post);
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

void PcBoardWriter::Pointer()
{
    float x, y;
    if (!PC_PointerClicked(&x, &y)) {
        return;
    }
    const int box = sHits.At(x, y);
    if (box == PostBox) {
        Send();
    }
    else if (box == CancelBox) {
        Key(27);
    }
    else if (box >= 0) {
        const float* b = sHits.box[box];
        Move(box == TitleBox ? Title : Body);
        mFrames = 0;
        if (box == TitleBox) {
            const int px = static_cast<int>((x - b[0]) / (b[2] - b[0]) * (kRight + 4 - (sTitleX - 4))) - 4;
            mCursor = At(mDraft->title, static_cast<int>(strlen(mDraft->title)), px);
            return;
        }
        const int px = static_cast<int>((x - b[0]) / (b[2] - b[0]) * (kRight + 4 - (kBodyX - 4))) - 4;
        const int row = static_cast<int>((y - b[1]) / (b[3] - b[1]) * kRows);
        const int line = mFirst + row < mLines ? mFirst + row : mLines - 1;
        mCursor = mStart[line] + At(mDraft->body + mStart[line], mLength[line], px);
    }
}

PcBoardWriter::Result PcBoardWriter::Update(bool input)
{
    if (!input) {
        return Writing; // (a menu is over the board)
    }
    imoq_text_want_page();
    mFrames += PC_IsFixedTick();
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
            if (mFocus == Body) {
                Move(Post);
            }
            else {
                Key(13);
            }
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
    if (mResult == Writing && mFocus == Body) {
        const int line = Line();
        mFirst = line < mFirst ? line : line >= mFirst + kRows ? line - kRows + 1 : mFirst;
    }
    if (mFirst > mLines - kRows) {
        mFirst = mLines > kRows ? mLines - kRows : 0;
    }
    return mResult;
}

void PcBoardWriter::Text(int index, const char* text, int x, int y, int color, int length)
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

void PcBoardWriter::Draw()
{
    if (!mDraft) {
        return;
    }
    const char* label = PC_LocGameText(kTitle);
    sTitleX = kLeft + ccKanjiStrWidth(label, 0) + 12;
    const auto box = [this](int hit, int x, int y, int right, int bottom) {
        mFill[0]->SetDrawPos(x, y);
        mFill[0]->SetDrawSize(right - x, bottom - y);
        sHits.Begin();
        mFill[0]->MakePacket(0, 1);
        sHits.End(hit);
    };
    mFill[0]->SetColor(static_cast<ulong>(0x0A0E10));
    mFill[0]->SetAlpha(0x80);
    box(TitleBox, sTitleX - 4, kTitleY - 2, kRight + 4, kTitleY + 18);
    box(BodyBox, kBodyX - 4, kBodyY - 2, kRight + 4, kBodyY - 2 + kRows * kLineHeight);
    mFill[0]->SendPacket();

    Text(0, mNew ? PC_LocGameText(kNewThread) : mThread, kLeft, 65, 7);
    Text(1, label, kLeft, kTitleY, mFocus == Title ? 4 : 7);
    Text(2, mDraft->title, sTitleX, kTitleY, 7);
    const bool online = imoq_board_online() != 0;
    const PC_LocText& note = !online ? kOffline : mTried && !Ready() ? kMissing : kHint;
    Text(3, PC_LocGameText(note), kLeft, kHintY, online && !(mTried && !Ready()) ? 16 : 6);
    const char* post = PC_LocGameText(kPost);
    const char* cancel = PC_LocGameText(kCancel);
    const int cancelX = kLeft + ccKanjiStrWidth(post, 0) + 32;
    sHits.Begin();
    Text(4, post, kLeft, kButtonY, mFocus == Post ? 4 : Ready() && online ? 7 : 0);
    sHits.End(PostBox);
    sHits.Begin();
    Text(5, cancel, cancelX, kButtonY, mFocus == Cancel ? 4 : 7);
    sHits.End(CancelBox);
    char count[24];
    snprintf(count, sizeof count, "%d/%d", static_cast<int>(strlen(mDraft->body)), static_cast<int>(sizeof mDraft->body) - 1);
    Text(6, count, kRight - ccKanjiStrWidth(count, 0), kButtonY, 16);

    for (int row = 0; row < kRows && mFirst + row < mLines; row++) {
        const int line = mFirst + row;
        Text(7 + row, mDraft->body + mStart[line], kBodyX, kBodyY + row * kLineHeight, 7, mLength[line]);
    }
    if (!mDraft->body[0] && mFocus != Body) {
        Text(17, PC_LocGameText(kEmpty), kBodyX, kBodyY, 16);
    }

    if ((mFocus == Title || mFocus == Body) && mFrames % 60 < 36) {
        int x = sTitleX, y = kTitleY;
        if (mFocus == Title) {
            x += Width(mDraft->title, mCursor);
        }
        else {
            const int line = Line();
            x = kBodyX + Width(mDraft->body + mStart[line], mCursor - mStart[line]);
            y = kBodyY + (line - mFirst) * kLineHeight;
        }
        mFill[1]->SetColor(static_cast<ulong>(0x10E010));
        mFill[1]->SetAlpha(0x80);
        mFill[1]->SetDrawPos(x, y);
        mFill[1]->SetDrawSize(2, 16);
        mFill[1]->MakePacket(0, 1);
        mFill[1]->SendPacket();
    }
}
