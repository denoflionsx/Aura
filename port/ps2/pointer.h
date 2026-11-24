// The mouse for the game's own screens (port/include/pc_input.h): the host reports where the mouse
// is over the picture and its left clicks, in fractions of the picture (0..1 across and down); the
// game reads them once a frame (PC_PointerMoved, PC_PointerClicked).
#pragma once

namespace ps2::pointer {

void move(float x, float y);  // the mouse moved to (x, y) over the picture
void click(float x, float y); // the left button went down at (x, y)
void back();                  // the right button went down (a screen's Cancel)

} // namespace ps2::pointer
