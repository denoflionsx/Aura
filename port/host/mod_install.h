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

// At the start, before the mods are read: what's laid ready goes into place.
void mod_apply_staged(const std::filesystem::path& mods);

int mod_install_selftest();

} // namespace host
