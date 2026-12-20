// A small file over https, by the system's curl (Windows 10 and later have it), or Android's own
// HTTPS. No connection of the game's own: nothing here runs unless something asks for a file.
#pragma once

#include <cstddef>
#include <filesystem>
#include <string>

namespace host {

// url into file `out` (its folder is made), at most max_bytes and max_seconds. Blocks: call it on a
// thread of its own. https only, redirects too. Empty when it worked, else why not, in English.
std::string https_get(const std::string& url, const std::filesystem::path& out, size_t max_bytes, int max_seconds);

} // namespace host
