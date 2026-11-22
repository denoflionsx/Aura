// The port's movie player (movie.cpp): what the host needs from it.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ps2::movie {

// Movies are played by the port's player (the movie library loads); else the game's own plays them,
// streaming the disc as the drive did.
bool native_player();

// While a movie plays: its picture now (RGBA, w x h), which the host presents in place of the
// game's; false otherwise.
bool frame(std::vector<uint32_t>* pixels, int* w, int* h);
// The playing movie's display aspect (width over height), 0 for the game's own shape.
double aspect();
// --extract-movies DIR: the disc's movies as DIR/PSS/<NAME>.mkv. 0 on success.
int extract(const std::string& dir);

} // namespace ps2::movie
