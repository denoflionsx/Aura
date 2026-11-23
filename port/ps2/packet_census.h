// The packet census (docs/modernization.md, milestone 5 stage 3): what the GS still gets that
// isn't a render record, so the records-only renderer knows what to turn into records first.
// IMOQ_PACKET_CENSUS=1 counts every GIF packet by where it came from (a record's executor, a
// native VU1 program, or the game's own DMA and VIF lists) and by what it is (its tags, the
// registers its A+D writes, its primitive), and logs the kinds at exit, per game frame.
#pragma once

#include <cstddef>
#include <cstdint>

namespace ps2::census {

enum Source : int { RAW = 0, RECORD = 1, PROGRAM = 2 };

bool on();

// Where packets sent on this thread come from until the scope ends (vif.cpp: native calls and
// native programs).
class Scope {
public:
    explicit Scope(Source s);
    ~Scope();
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

private:
    int was_;
};

// gs.cpp's entries: a GIF packet (path 1 to 3), a strip drawn directly, an upload by identity.
void packet(int path, const void* data, size_t qwc);
void path_end(int path);
void strip(size_t vertices);
void upload();
void frame(); // a buffer swap
void report();

} // namespace ps2::census
