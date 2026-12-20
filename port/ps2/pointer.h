// The mouse for the game's own screens (port/include/pc_input.h): the host reports where the mouse
// is over the picture and its left clicks, in fractions of the picture (0..1 across and down); the
// game reads them once a frame (PC_PointerMoved, PC_PointerClicked).
#pragma once

namespace ps2::pointer {

void move(float x, float y);  // the mouse moved to (x, y) over the picture
void click(float x, float y); // the left button went down at (x, y)
void back();                  // the right button went down (a screen's Cancel)
void wheel(int notches);      // the wheel turned: negative up (away from the player), positive down
void release();               // the left button came up (a drag ends)

// Whether one of the game's lists is open: they ask for wheel steps each frame.
bool list_open();

} // namespace ps2::pointer
