// Players' posts on the desktop's board, for bbs.cpp: the lists of them (port/game/net_bbs.cpp) and
// the page a post is written on (port/game/board_write.cpp).
#pragma once

class ccKanji;
class ccLayer;
class ccSprite;

const int kPcBoardLines = 24; // lines a post holds
const int kPcBoardWidth = 38; // characters on one

// Where each line of a post starts and how long it is, wrapped as the board shows them; how many.
// At most `most` are given; `more` (if asked for) says whether some text is left.
int PC_BoardLines(const char* text, int* start, int* length, int most, bool* more = nullptr);

// Whether a players' thread takes replies (not the changelog).
bool PC_BoardTakesReplies(int thread);
// The newest post of the players' thread with this title (its number and the post's), if it's listed.
bool PC_BoardNewest(const char* title, int* thread, int* post);

class PcBoardWriter {
public:
    enum Result { Writing, Posted, Left };

    // Starts on `thread`, or a new one (""), with what was left unposted there.
    void Open(ccLayer* text, ccLayer* fill, const char* thread);
    void Close();
    Result Update(bool input);
    void Draw();
    const char* Thread() const { return mThread; } // the one posted in
    int First() const { return mFirst; }
    int Lines() const { return mLines; }
    static const int kRows = 10; // of the text shown

private:
    enum Focus { Title, Body, Post, Cancel, FocusCount };

    void Key(int key);
    void Insert(int letter);
    void Vertical(int step);
    void Pointer();
    void Lay();
    int Line() const; // the cursor's
    int At(const char* text, int length, int x) const;
    void Move(Focus focus);
    bool Ready() const;
    void Send();
    void Text(int index, const char* text, int x, int y, int color, int length = -1);

    char mThread[32];
    bool mNew;
    struct PcBoardDraft* mDraft = nullptr;
    int mFocus;
    int mCursor;
    int mFirst;
    int mLines;
    int mStart[kPcBoardLines + 1];
    int mLength[kPcBoardLines + 1];
    int mFrames;
    bool mTried; // Post, with something missing
    Result mResult;
    ccKanji* mText[20] = {};
    ccSprite* mFill[2] = {}; // the fields, the cursor
};
