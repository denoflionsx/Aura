// Disc access backed by the user's ISO image.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ps2 {

// Opens the disc image. Returns false (and logs) if it is missing or not ISO 9660.
bool cdvd_open(const std::string& iso_path);

// Reads 2048-byte sectors. Returns false past the end of the image.
bool cdvd_read_sectors(uint32_t lsn, uint32_t count, void* dst);

// A directory's entries (its names without the ISO version), the root for "\\".
struct CdvdEntry {
    std::string name;
    uint32_t lsn, size;
    bool dir;
};
std::vector<CdvdEntry> cdvd_list(const char* dir);
// The overlay's extended copy of disc file `rel` ("STREAM/STR1.BIN"): its own sectors (disc_lsn,
// disc_size bytes), then `tail` from the next whole sector. cdvd_find finds it in place of the disc's.
// An extended file's appended part as pieces: bytes in memory, or a range of a file on disk read as
// the game reads it (a mod's voice lines, its cached cutscenes: not loaded at start and held for the
// session). Offsets run on from the end of the last piece.
struct CdvdTail {
    struct Part {
        std::shared_ptr<const std::vector<uint8_t>> bytes; // (or)
        std::filesystem::path file;
        uint64_t offset = 0, size = 0;
    };
    std::vector<Part> parts;
    std::vector<uint64_t> starts; // each part's offset in the tail
    uint64_t total = 0;
    uint64_t size() const { return total; }
    void add_bytes(std::vector<uint8_t> b);
    void add_file(const std::filesystem::path& file, uint64_t offset, uint64_t size);
    void pad(uint8_t fill); // to the next whole sector
};
bool cdvd_overlay_extend(const std::string& rel, uint32_t disc_lsn, uint32_t disc_size, std::shared_ptr<const CdvdTail> tail);
// The disc image's sectors.
uint32_t cdvd_sector_count();
// Looks up "\\DIR\\FILE.EXT;1" style paths (case-insensitive, version optional).
bool cdvd_find(const char* path, uint32_t* lsn, uint32_t* size);

// The asset overlay (milestone 6): a folder whose files are read in place of the disc's, by path
// from the disc's root ("STREAM/STR1.BIN"), or an archive entry's ("DATA/town/<name>": DATA.BIN's
// sections as folders, PC_DataOverride). cdvd_find finds them first; cdvd_overlay gives an
// overlay file's sectors (past the disc's end, read from the file), false if there's none.
bool cdvd_overlay_open(const std::string& dir);
bool cdvd_overlay(const char* rel, uint32_t* lsn, uint32_t* size);
// A zip archive's files read as the disc's by path, over what's mounted before it (the base archive
// first, then mods' archives). With one mounted the disc image isn't needed.
// `artwork`: the official enhanced artwork (port/host/artwork.h), above the base and never the player's own mod.
// `leave_out`: files of it that aren't used, by path in lower case.
bool cdvd_mount_archive(const std::filesystem::path& path, bool artwork = false, const std::function<bool(const std::string&)>& leave_out = {});
// Whether the file the game reads at `rel` is the enhanced artwork's.
bool cdvd_from_artwork(const std::string& rel);
// Where the file at `path` comes from (a layer's file or archive entry, or "disc") and its size:
// what indexes made from it are keyed on.
std::string cdvd_source(const char* path);
// A disc image is open (the unpacked tree's iso/ layout needs one; cdvd_list lists the mounted
// archives without one).
bool cdvd_iso_open();
// The disc image or an archive is mounted.
bool cdvd_mounted();
// The disc image closed (after the base archive was built from it).
void cdvd_close_iso();
// The unpacked tree's edited members packed now (in parallel; Blender edits imported), so the game
// doesn't wait on them as it reads. The count packed.
int cdvd_overlay_prepare();
// The overlay's folder ("" without one).
// The folder layers (mods, the asset overlay), the topmost first.
std::vector<std::filesystem::path> cdvd_overlay_dirs();
// A mod folder over what's mounted so far: its files by path and every unpacked-tree member in it
// replace the layers below's.
bool cdvd_add_mod_folder(const std::filesystem::path& dir);

// The disc's boot executable, from SYSTEM.CNF's BOOT2 line ("SLUS_202.67"); empty if none.
std::string cdvd_boot_file();

// Shared looks (port/net/looks.cpp; docs/online.md: mods). cdvd_mark_base, called before the mods
// mount, marks what's mounted so far as the base; cdvd_read_base reads a file ("DATA/spc/X.CCS",
// "VOICE/SPC05.BIN") as the base has it, below every mod (false when the base has none, or is an
// unpacked tree); cdvd_read_file as the game sees it. Session files are another player's, made by
// this game from its own base: kept in memory above every layer by path until dropped.
void cdvd_mark_base();
bool cdvd_read_base(const std::string& rel, std::vector<uint8_t>* out);
bool cdvd_read_file(const std::string& rel, std::vector<uint8_t>* out);
void cdvd_session_put(const std::string& rel, std::shared_ptr<std::vector<uint8_t>> bytes);
void cdvd_session_drop(const std::string& rel);
bool cdvd_has(const std::string& rel); // a layer (or a session file) has it
// The paths (lower case) under `prefix` ("textures/") in the layers above the base: the mods' and
// the asset overlay's files (texture packs, port/ps2/tex_replace.cpp).
std::vector<std::string> cdvd_mod_paths(const std::string& prefix);

} // namespace ps2
