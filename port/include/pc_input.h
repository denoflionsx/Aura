// The keyboard and mouse for the game's own screens (port/ps2/text_input.cpp, port/ps2/pointer.cpp,
// the hit boxes in game/src/system/libcc3d.cpp). C++98: game code includes it.
#ifndef PC_INPUT_H
#define PC_INPUT_H

#include "pc_frames.h"

// Typing: a screen that takes text asks each frame (imoq_text_want), and takes the typed characters
// one at a time (imoq_text_take: 0 when there are none; 8 is Backspace).
extern "C" void imoq_text_want(void);
extern "C" int imoq_text_take(void);
// A page of text (write_page.cpp): asked for instead of imoq_text_want, it also takes
// spaces, letters past ASCII (code points) and these keys; 13 is Return, 10 a pasted line end.
extern "C" void imoq_text_want_page(void);
enum { PC_KEY_LEFT = -10, PC_KEY_RIGHT, PC_KEY_UP, PC_KEY_DOWN, PC_KEY_HOME, PC_KEY_END, PC_KEY_DELETE, PC_KEY_SEND, PC_KEY_DONE }; // (SEND: Ctrl+Return, DONE: a screen keyboard's)
// The page asks for a screen keyboard (1) or puts it away (0); the host shows one only to a player on
// a controller or a phone (imoq_text_pad: 1 a controller, 2 a touch screen, 0 a keyboard or mouse).
extern "C" void imoq_text_keyboard(int show);
extern "C" int imoq_text_pad(void);
// The cursor went elsewhere: a phone's keyboard starts anew there, or it would go on correcting the
// word it typed before.
extern "C" void imoq_text_moved(void);
// 1 while a screen keyboard (a phone's, or ours) covers the lower half of the picture.
extern "C" int imoq_text_covered(void);

// The mouse over the picture, in fractions of it (0..1 across, 0..1 down). Read once a frame by a
// screen; reading doesn't take the event (every thread reading in that frame sees it).
// PC_PointerMoved: 1 (and where) when the mouse moved over the picture just now (this frame or the
// last); a screen moves its cursor to what's under it then, and leaves the cursor to the pad
// otherwise.
// PC_PointerClicked: 1 (and where) in the frame after the left button was clicked over the picture.
extern "C" int PC_PointerMoved(float* x, float* y);
extern "C" int PC_PointerClicked(float* x, float* y);
// PC_PointerBack: 1 in the frame after the right button was clicked (a screen's Cancel).
extern "C" int PC_PointerBack(void);
// PC_WheelStep: 1 (taking it) when a notch of the wheel in `dir` (-1 up, 1 down) is waiting: a
// screen's up/down repeat takes it as a step, so lists and text scroll with the wheel.
extern "C" int PC_WheelStep(int dir);
// PC_PointerDrag: 1 while the left button is held (pressed over the picture), with how far the mouse
// has moved since the last call (fractions of the picture), taken.
extern "C" int PC_PointerDrag(float* dx, float* dy);

// Presses pad 1's buttons (`bits` as the game's ccPad has them: saveData->assignPADok...) for the
// next two frames: a click's OK, the right button's Cancel.
extern "C" void PC_PadPress(unsigned int bits);
extern "C" int PC_PadPressing(void); // ... that press isn't over (a new one would run into it)

// Where something is drawn: the models and sprites (text too) drawn between Begin and End, their bounding boxes projected,
// in the same fractions (box: left, top, right, bottom). End returns 0 when nothing was drawn.
extern "C" void PC_HitBoxBegin(void);
extern "C" int PC_HitBoxEnd(float* box);
extern "C" void PC_HitNoteScreen(float x0, float y0, float x1, float y1); // (sprite.cpp: a sprite drawn)

static inline int PC_InBox(const float* box, float x, float y)
{
    return x >= box[0] && x <= box[2] && y >= box[1] && y <= box[3];
}

// A screen's items with the mouse: Begin before drawing item n, End(n) after (an item drawn in
// several parts in one frame takes them all); At gives the item at a point among those drawn in the
// last two frames, or -1.

template <int N>
struct PcHitItems {
    float box[N][4];
    int when[N]; // the frame it was drawn in, plus 1 (0: never)

    void Begin() { PC_HitBoxBegin(); }
    void End(int n)
    {
        float b[4];
        if (!PC_HitBoxEnd(b) || n < 0 || n >= N) {
            return;
        }
        float* a = box[n];
        if (when[n] != gSwapCount.load() + 1) {
            a[0] = b[0], a[1] = b[1], a[2] = b[2], a[3] = b[3];
            when[n] = gSwapCount.load() + 1;
            return;
        }
        a[0] = b[0] < a[0] ? b[0] : a[0];
        a[1] = b[1] < a[1] ? b[1] : a[1];
        a[2] = b[2] > a[2] ? b[2] : a[2];
        a[3] = b[3] > a[3] ? b[3] : a[3];
    }
    int Shown(int n) const { return n >= 0 && n < N && when[n] && gSwapCount.load() + 1 - when[n] <= 2; }
    int Any() const
    {
        for (int n = 0; n < N; n++) {
            if (Shown(n)) {
                return 1;
            }
        }
        return 0;
    }
    int At(float x, float y) const
    {
        for (int n = 0; n < N; n++) {
            if (Shown(n) && PC_InBox(box[n], x, y)) {
                return n;
            }
        }
        return -1;
    }
};

// A list's rows with the mouse (rows: those drawn, by their place on screen, 0 the top one shown):
// the row under the pointer as it moves, or the one clicked. Returns 0 (nothing), 1 (the pointer
// is over *row) or 2 (*row was clicked; the caller presses OK, or does what OK does).
template <int N>
int PC_ListPointer(const PcHitItems<N>& rows, int* row)
{
    float x, y;
    int r = 0;
    if (PC_PointerMoved(&x, &y)) {
        int n = rows.At(x, y);
        if (n >= 0) {
            *row = n;
            r = 1;
        }
    }
    if (PC_PointerClicked(&x, &y)) {
        int n = rows.At(x, y);
        if (n >= 0) {
            *row = n;
            r = 2;
        }
    }
    return r;
}

// The right button as the Cancel button (`cancel`: saveData->assignPADcancel), for a screen that
// leaves on Cancel.
static inline void PC_BackToCancel(unsigned int cancel)
{
    if (PC_PointerBack()) {
        PC_PadPress(cancel);
    }
}

#endif
