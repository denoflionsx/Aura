// See config_file.h.
#include "host/config_file.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <vector>

namespace host::config {
namespace {

std::mutex g_mutex;
bool g_loaded = false;
std::vector<std::string> g_lines;
std::map<std::string, std::string> g_start; // (the values when first read)
std::atomic<bool> g_restart { false };
std::map<std::string, std::string> g_paths; // (g_mutex)
bool (*g_opener)(const std::string&) = nullptr;

std::string path()
{
    const char* p = std::getenv("IMOQ_CONFIG_PATH");
    return p && *p ? p : "imoq.ini";
}

std::string trim(const std::string& s)
{
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

// The line holding key (not commented out), or -1; its value in *value.
int find(const std::string& key, std::string* value)
{
    for (size_t i = 0; i < g_lines.size(); i++) {
        std::string s = g_lines[i];
        size_t hash = s.find_first_of("#;");
        if (hash != std::string::npos) {
            s.resize(hash);
        }
        size_t eq = s.find('=');
        std::string k = trim(s.substr(0, eq));
        if (k == key) {
            if (value) {
                *value = eq == std::string::npos ? "true" : trim(s.substr(eq + 1));
            }
            return static_cast<int>(i);
        }
    }
    return -1;
}

void load()
{
    if (g_loaded) {
        return;
    }
    g_loaded = true;
    std::ifstream in(path());
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        g_lines.push_back(line);
    }
    for (const std::string& l : g_lines) {
        std::string s = l.substr(0, l.find_first_of("#;"));
        size_t eq = s.find('=');
        std::string k = trim(s.substr(0, eq));
        if (!k.empty()) {
            g_start[k] = eq == std::string::npos ? "true" : trim(s.substr(eq + 1));
        }
    }
}

} // namespace

std::string get(const std::string& key)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    load();
    std::string v;
    find(key, &v);
    return v;
}

std::string at_start(const std::string& key)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    load();
    auto it = g_start.find(key);
    return it == g_start.end() ? std::string() : it->second;
}

bool set(const std::string& key, const std::string& value)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    load();
    int at = find(key, nullptr);
    if (value.empty()) {
        if (at >= 0) {
            g_lines.erase(g_lines.begin() + at);
        }
    }
    else if (at >= 0) {
        g_lines[static_cast<size_t>(at)] = key + " = " + value;
    }
    else {
        g_lines.push_back(key + " = " + value);
    }
    std::ofstream out(path(), std::ios::trunc);
    for (const std::string& l : g_lines) {
        out << l << "\n";
    }
    return static_cast<bool>(out);
}

void set_path(const std::string& name, const std::string& p)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_paths[name] = p;
}

std::string path(const std::string& name)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_paths.find(name);
    return it == g_paths.end() ? std::string() : it->second;
}

void set_opener(bool (*open)(const std::string& path))
{
    g_opener = open;
}

bool open_folder(const std::string& p)
{
    return g_opener && !p.empty() && g_opener(p);
}

std::string rebuild_marker()
{
    std::string b = path("base");
    return b.empty() ? std::string() : b + ".rebuild";
}

void request_restart()
{
    g_restart.store(true);
}

bool restart_requested()
{
    return g_restart.load();
}

namespace {
std::atomic<bool> g_quit { false };
}

void request_quit()
{
    g_quit.store(true);
}

bool quit_requested()
{
    return g_quit.load();
}

} // namespace host::config

// Autosave (issue #7: port/game/autosave.cpp): its settings ("autosave": leave, enter, both;
// "autosave-files": how many of the card's last files it keeps in rotation, 2-4, 3 by default),
// and its own record ("autosave-written": the files it wrote, from 0; "autosave-next": its turn).
extern "C" int imoq_autosave_config(int* files)
{
    std::string m = host::config::get("autosave"), f = host::config::get("autosave-files");
    int n = f.empty() ? 3 : std::atoi(f.c_str());
    *files = n < 2 ? 2 : n > 4 ? 4 : n;
    return m == "leave" ? 1 : m == "enter" ? 2 : m == "both" || m == "true" || m == "on" ? 3 : 0;
}

extern "C" int imoq_autosave_owned(int file)
{
    std::string w = "," + host::config::get("autosave-written") + ",";
    return w.find("," + std::to_string(file) + ",") != std::string::npos ? 1 : 0;
}

extern "C" void imoq_autosave_mark(int file)
{
    if (!imoq_autosave_owned(file)) {
        std::string w = host::config::get("autosave-written");
        host::config::set("autosave-written", w.empty() ? std::to_string(file) : w + "," + std::to_string(file));
    }
}

extern "C" int imoq_autosave_next()
{
    return std::atoi(host::config::get("autosave-next").c_str());
}

extern "C" void imoq_autosave_set_next(int n)
{
    host::config::set("autosave-next", std::to_string(n));
}


// Room changes in dungeons (issue #14: game/src/source/mother.cpp, RoomFadeTicks): "room-changes"
// in imoq.ini, or $IMOQ_ROOM_CHANGES first: "" the game's fades (0), "quick" short ones (1),
// "instant" a cut (2).
extern "C" int imoq_room_changes()
{
    const char* e = std::getenv("IMOQ_ROOM_CHANGES");
    std::string m = e && *e ? std::string(e) : host::config::get("room-changes");
    return m == "quick" ? 1 : m == "instant" ? 2 : 0;
}
