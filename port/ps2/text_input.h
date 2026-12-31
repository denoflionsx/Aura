// Typed text for the game's own text fields (the name entry: game/src/source/NameEntry.cpp):
// the game asks for it each frame it wants it (imoq_text_want, C: game code calls it), the host
// switches SDL's text input on while it's asked for and queues what's typed (push), and the game
// takes it a character at a time (imoq_text_take: printable ASCII, 8 for Backspace, 13 for Return,
// 9 for Tab, 11 for Shift+Tab).
#pragma once

namespace ps2::text {

bool wanted();     // asked for in the last quarter second
bool page();       // ... for a page of text: every letter, and the keys that move in it (pc_input.h)
void push(int c);  // the host: a typed character
void clear();
void set_covered(bool covered); // the host: a screen keyboard (a phone's, or ours) lies over the lower half
void set_pad(int kind);          // the host: what the player holds (pc_input.h: imoq_text_pad)
int take_keyboard();             // the host: 1 the page asks for a screen keyboard, 0 puts it away, -1 neither
bool take_moved();             // the host: the cursor went elsewhere (imoq_text_moved)

} // namespace ps2::text
