// Enhanced artwork (docs/artwork.md): the HD textures and illustrated models made for modern lighting, as
// downloads of their own. A pack is a few zip archives ("parts"), some only for one language's or region's
// game, kept in packs/ beside mods/ and mounted under every mod in the order the list gives. The list
// (tools/artwork_packs.py) says where each part is and its SHA-256; a part is kept only when it matches.
// Nothing is asked for before the player opens the page, and nothing downloaded before they say so.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace host::artwork {

// This version has the page: not a browser's, nor a phone's.
bool available();

// At the start, once the base and its languages are known and before any mod is mounted: what the player
// removed is deleted, the packs that are on are mounted. The count of archives.
int mount(const std::filesystem::path& mods);

struct Pack {
    enum State { kIdle, kWaiting, kDownloading, kChecking, kPaused, kFailed };
    std::string id, title, about;
    State state = kIdle;
    std::string error;         // (kFailed: why, in English)
    uint64_t size = 0;         // what this game uses of it
    uint64_t left = 0;         // ... and of that, what's still to download
    bool installed = false;    // a whole copy is here
    bool on = false;           // ... and wanted
    bool loaded = false;       // this session has it
    bool stale = false;        // the next start changes what's loaded of it
    bool removed = false;      // the next start deletes it
    bool update = false;       // installed, and the list has something newer or another language needs more
    bool too_new = false;      // it needs a newer game
};
struct List {
    enum State { kNone, kAsking, kReady, kFailed };
    State state = kNone;
    std::string error;
    std::vector<Pack> packs; // (the installed ones even without the list)
};
void ask(); // (on a thread of its own)
List list();

void download(const std::string& id); // or go on with it, or fetch its update; one at a time, in turn
void pause(const std::string& id);    // what's here so far is kept
void enable(const std::string& id, bool on);
void remove(const std::string& id, bool yes); // false: not after all (until the next start)
uint64_t free_space(); // on the packs' disk

int selftest();

} // namespace host::artwork
