// The game's log beside the executable, when it isn't run from a terminal (crash.cpp).
#pragma once

// The log's last line: the game closed as it should. A log without it ended in a crash or was killed.
void log_file_closed(const char* how);
// Lets go of the file, for the next start to keep it (the game starting itself again).
void log_file_release();
