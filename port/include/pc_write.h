// The page a player's board post (bbs.cpp) or mail (mailer.cpp) is written on, on the desktop's own
// screens: port/game/write_page.cpp.
#pragma once

class ccKanji;
class ccLayer;
class ccSprite;

class PcWriter {
public:
    enum Kind { Board, Mail };
    enum Result { Writing, Sent, Left };

    // Starts on a thread ("" a new one), or a mail to `to` ("" to be picked; `title` that of the mail
    // answered), with what was left unsent there. `fill`: a layer under the text's.
    void Open(Kind kind, ccLayer* text, ccLayer* fill, const char* to, const char* title = "");
    void Close();
    Result Update(bool input);
    void Draw();
    bool IsOpen() const { return mDraft != nullptr; }
    const char* Thread() const { return mTo; } // the one posted in
    int First() const { return mFirst; }
    int Lines() const { return mLines; }
    int Rows() const; // of the text shown

private:
    enum Focus { To, Title, Body, Send, Cancel, FocusCount };
    static const int kMaxLines = 40;
    static const int kMaxRows = 12;

    void Key(int key);
    void Insert(int letter);
    void Vertical(int step);
    void Pointer();
    void Lay();
    int Line() const; // the cursor's
    int At(const char* text, int length, int x) const;
    void Move(int focus, bool type = false); // type: a screen keyboard comes up, for a player who has no other
    void Step(int step);
    void People();
    void Pick();
    bool Ready() const;
    void Deliver();
    void Text(int index, const char* text, int x, int y, int color, int length = -1);
    void Cursor(int x, int y);
    int BodyMax() const;
    int TitleMax() const;

    Kind mKind = Board;
    char mTo[40]; // the thread, or who the mail answers
    struct PcDraft* mDraft = nullptr;
    int mFocus;
    int mCursor;
    int mFirst;
    int mLines;
    int mStart[kMaxLines + 1];
    int mLength[kMaxLines + 1];
    int mFrames;
    bool mTried; // Send, with something missing
    bool mAway;  // ... to someone who can't be reached
    bool mTyping; // the name typed so far narrows the list of players
    int mShown;   // the players listed
    int mPicked;
    int mPickFirst;
    Result mResult;
    ccKanji* mText[8 + kMaxRows] = {};
    ccSprite* mFill[2] = {}; // the fields, the cursor
};
