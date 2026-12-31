// Players' posts on the desktop's board, for bbs.cpp: the lists of them (port/game/net_bbs.cpp). The
// page they're written on: pc_write.h.
#pragma once

const int kPcBoardLines = 24; // lines a post holds
const int kPcBoardWidth = 38; // characters on one
const int kPcMailLines = 39;  // ... and a mail
const int kPcMailWidth = 32;

// Where each line of a text starts and how long it is, wrapped at `width` characters as the board
// (and the mailbox) shows them; how many. At most `most` are given; `more` (if asked for) says
// whether some text is left.
int PC_TextLines(const char* text, int width, int* start, int* length, int most, bool* more = nullptr);

// Whether a players' thread takes replies (not the changelog).
bool PC_BoardTakesReplies(int thread);
// The newest post of the players' thread with this title (its number and the post's), if it's listed.
bool PC_BoardNewest(const char* title, int* thread, int* post);
