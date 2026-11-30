// The options file (imoq.ini, or --config's: IMOQ_CONFIG_PATH), edited in place: each key an
// option's name without its dashes (port/main.cpp load_config). Lines other than the key's, and
// comments, stay as they are, as the launcher kept them.
#pragma once

#include <string>

namespace host::config {

// The key's value as the file has it now ("" when it isn't there), and as it had it when the game
// started (what the running game was started with, for options read only at startup).
std::string get(const std::string& key);
std::string at_start(const std::string& key);
// Sets it (an empty value takes the key out: the game's default), and saves the file.
bool set(const std::string& key, const std::string& value);

// Where the game's files are, as this run uses them (port/main.cpp sets them): "folder" (the
// game's), "base" (base.zip), "iso" (the disc image), "mods", "saves".
void set_path(const std::string& name, const std::string& path);
std::string path(const std::string& name);
// Opens a folder in the system's file manager (the windowed host gives the way: SDL_OpenURL).
void set_opener(bool (*open)(const std::string& path));
bool open_folder(const std::string& path);
// The game data is to be built again: a marker beside base.zip, acted on at the next start (the
// running game reads base.zip, so it can't go now).
std::string rebuild_marker();

// A restart was asked for (the desktop's Restart now): the host quits, then the game starts again
// with the same command line (port/main.cpp).
void request_restart();
bool restart_requested();
// Quit was asked for (the overlay's Game > Quit, issue #12): the host quits as when the window
// is closed.
void request_quit();
bool quit_requested();

} // namespace host::config
