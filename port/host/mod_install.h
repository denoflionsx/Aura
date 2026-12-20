// A mod's new version put in place of its old (docs/ui-mods-api.md, "Versions and updates"). What
// was downloaded is checked and laid ready in mods/.updates/NAME; the next start, before any mod is
// read, moves the old copy to mods/.old and the new one into its place. Nothing of the player's is
// deleted: their settings for a mod are elsewhere, and the old copy stays.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace host {

// What a mod's files are, whatever they're kept in: the SHA-256 tools/ui_mods.py works out. Empty when
// they're more than max_bytes, or one doesn't read.
std::string mod_digest(const std::filesystem::path& folder, uint64_t max_bytes);

// mods/.updates/NAME: where NAME's update is downloaded to and laid ready.
std::filesystem::path mod_update_folder(const std::filesystem::path& mods, const std::string& name);

// The downloaded archive made ready to replace mods/NAME (from version `from`). Its mod.json must say
// version `to`. Empty when it worked, else why not, in English.
std::string mod_stage(const std::filesystem::path& mods, const std::string& name, const std::filesystem::path& archive, const std::string& from, const std::string& to);

// The version laid ready for NAME, or empty.
std::string mod_staged(const std::filesystem::path& mods, const std::string& name);

// ---- The Mods window's Add and Remove ----

// A file the player chose (a path, or an address of Android's picker) copied to `out`. Empty when it
// worked, else why not.
std::string mod_fetch(const std::string& source, const std::filesystem::path& out);

// What a copied archive is. `file`: what the player's file was called.
struct ModArchive {
    std::string error;    // why it can't be added, in English; empty: it can
    std::string name;     // what to call it in mods/, without .zip
    std::string version;  // its mod.json's, or empty
    std::string replaces; // the mod in mods/ that it's a copy of, or empty
    std::string replaces_version;
};
ModArchive mod_look(const std::filesystem::path& mods, const std::filesystem::path& archive, const std::string& file);
// Into mods/ (the next start loads it), or ready to replace the copy there at the next start. The
// archive is moved. Empty when it worked.
std::string mod_add(const std::filesystem::path& mods, const std::filesystem::path& archive, const ModArchive& what);

// The next start takes mods/NAME out: to mods/.old, or deleted on Android, where a player can't reach
// that folder. False: it can't be written down. mod_keep: not after all.
bool mod_remove(const std::filesystem::path& mods, const std::string& name);
void mod_keep(const std::filesystem::path& mods, const std::string& name);
enum class ModPending { kNone, kNewCopy, kRemoved };
ModPending mod_pending(const std::filesystem::path& mods, const std::string& name);

// At the start, before the mods are read: what's laid ready goes into place.
void mod_apply_staged(const std::filesystem::path& mods);

int mod_install_selftest();

} // namespace host
