#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace host::config {

struct Option {
    std::string Key;
    std::string Value;
    std::size_t Line;
};

std::vector<Option> Startup_Options();
std::string get(const std::string& key);
std::string at_start(const std::string& key);
// An empty value restores the default.
bool set(const std::string& key, const std::string& value);

void set_path(const std::string& name, const std::string& path);
std::string path(const std::string& name);
void set_opener(bool (*open)(const std::string& path));
bool open_folder(const std::string& path);
std::string rebuild_marker();
std::string language_discs_marker();
bool Language_Discs_Pending();
bool Set_Language_Discs_Pending(bool pending);
void request_restart();
bool restart_requested();
void request_quit();
bool quit_requested();

} // namespace host::config
