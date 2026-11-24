// The keyboard and mouse for the game's own screens (port/ps2/text_input.cpp, port/ps2/pointer.cpp,
// the hit boxes in game/src/system/libcc3d.cpp). C++98: game code includes it.
#ifndef PC_INPUT_H
#define PC_INPUT_H

// Typing: a screen that takes text asks each frame (imoq_text_want), and takes the typed characters
// one at a time (imoq_text_take: 0 when there are none; 8 is Backspace).
extern "C" void imoq_text_want(void);
extern "C" int imoq_text_take(void);

// The mouse over the picture, in fractions of it (0..1 across, 0..1 down).
// PC_PointerMoved: 1 (and where) when the mouse moved over the picture since the last call; a screen
// moves its cursor to what's under it then, and leaves the cursor to the pad otherwise.
// PC_PointerClicked: 1 (and where) when the left button was clicked over the picture since the last
// call.
extern "C" int PC_PointerMoved(float* x, float* y);
extern "C" int PC_PointerClicked(float* x, float* y);

// Where something is drawn: the models drawn between Begin and End, their bounding boxes projected,
// in the same fractions (box: left, top, right, bottom). End returns 0 when nothing was drawn.
extern "C" void PC_HitBoxBegin(void);
extern "C" int PC_HitBoxEnd(float* box);

static inline int PC_InBox(const float* box, float x, float y)
{
    return x >= box[0] && x <= box[2] && y >= box[1] && y <= box[3];
}

#endif
