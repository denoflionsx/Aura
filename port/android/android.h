// What Android needs of the game (docs/android.md).
#pragma once

#include <cstddef>
#include <string>

namespace host {

// First in main(): the app's folder on the shared storage becomes the game's (base.zip, imoq.ini,
// memcard/, mods/ and imoq.log are there), and arguments env:NAME=VALUE the environment's.
void android_start(int* argc, char** argv);
// That folder, with a slash at its end.
const std::string& android_folder();
// Opens a web page in the phone's browser. From any thread: the game's menus run on stacks of their own,
// where a call into Java ends the app, so the main thread makes it (failed runs there too).
void android_open_url(const std::string& url, void (*failed)());
// Google Play's version of the app (tools/build_android.py: assets/store.txt): Play updates it.
bool android_from_store();
// Starts the app again, for a restart asked for in the game; this process ends after it.
void android_restart();

// The text cursor went elsewhere: the on-screen keyboard forgets what it typed before.
void android_new_text();

// https_get's work (host/https_get.h), by Android's own HTTPS: the address is checked already.
std::string android_download(const std::string& url, const std::string& out, size_t max_bytes, int max_seconds);

} // namespace host
