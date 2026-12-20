// The game's log beside the executable, when it isn't run from a terminal (crash.cpp).
#pragma once

#ifdef IMOQ_ANDROID_APP
// An app has no folder until it runs: main() opens the log.
void log_file_open_in(const char* folder);
#endif
// The log's last line: the game closed as it should. A log without it ended in a crash or was killed.
void log_file_closed(const char* how);
// Lets go of the file, for the next start to keep it (the game starting itself again).
void log_file_release();
