#include "host/config_file.h"
#include "include/pc_holiday.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>

namespace host::config {
namespace {

std::mutex g_mutex;
bool g_loaded = false;
std::vector<std::string> g_lines;
std::vector<Option> g_start;
std::map<std::string, std::string> g_values;
std::map<std::string, std::string> g_paths;
std::atomic<bool> g_restart { false };
std::atomic<bool> g_quit { false };
std::atomic<bool> gLanguageDiscsPending { false };
bool (*g_opener)(const std::string&) = nullptr;

std::filesystem::path Config_Path()
{
    const char* path = std::getenv("IMOQ_CONFIG_PATH");
    return std::filesystem::u8path(path && *path ? path : "imoq.ini");
}

std::string Trim(const std::string& text)
{
    const auto first = text.find_first_not_of(" \t\r\n");
    return first == std::string::npos ? std::string() : text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

Option Parse_Option(const std::string& line, std::size_t number)
{
    const auto text = line.substr(0, line.find_first_of("#;"));
    const auto equals = text.find('=');
    return { Trim(text.substr(0, equals)), equals == std::string::npos ? "true" : Trim(text.substr(equals + 1)), number };
}

void Load()
{
    if (g_loaded) {
        return;
    }
    std::ifstream input(Config_Path());
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        g_lines.push_back(line);
    }

    // Only the last occurrence of each key takes effect.
    for (std::size_t number = g_lines.size(); number > 0; number--) {
        auto option = Parse_Option(g_lines[number - 1], number);
        if (!option.Key.empty() && g_values.emplace(option.Key, option.Value).second) {
            g_start.push_back(std::move(option));
        }
    }
    std::reverse(g_start.begin(), g_start.end());
    g_loaded = true;
}

bool Save(const std::vector<std::string>& lines)
{
    const auto file = Config_Path();
    auto temporary = file;
    temporary += ".tmp";
    std::ofstream output(temporary);
    if (!output) {
        return false;
    }
    for (const auto& line : lines) {
        output << line << '\n';
    }
    output.close();
    std::error_code error;
    if (output) {
        std::filesystem::rename(temporary, file, error);
        if (!error) {
            return true;
        }
    }
    std::filesystem::remove(temporary, error);
    return false;
}

} // namespace

std::vector<Option> Startup_Options()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    Load();
    return g_start;
}

std::string get(const std::string& key)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    Load();
    auto entry = g_values.find(key);
    return entry == g_values.end() ? std::string() : entry->second;
}

std::string at_start(const std::string& key)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    Load();
    for (const auto& option : g_start) {
        if (option.Key == key) {
            return option.Value;
        }
    }
    return {};
}

bool set(const std::string& key, const std::string& value)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    Load();
    if (key.empty() || key.find_first_of("=#;\r\n") != std::string::npos || value.find_first_of("\r\n") != std::string::npos) {
        return false;
    }
    auto lines = g_lines;
    bool replace = !value.empty();
    for (auto cursor = lines.end(); cursor != lines.begin();) {
        auto& line = *--cursor;
        if (Parse_Option(line, 0).Key != key) {
            continue;
        }
        const auto comment = line.find_first_of("#;");
        if (replace) {
            line = key + " = " + value + (comment == std::string::npos ? "" : " " + line.substr(comment));
            replace = false;
        }
        else if (comment != std::string::npos) {
            line.erase(0, comment);
        }
        else {
            cursor = lines.erase(cursor);
        }
    }
    if (replace) {
        lines.push_back(key + " = " + value);
    }
    if (!Save(lines)) {
        return false;
    }
    g_lines = std::move(lines);
    if (value.empty()) {
        g_values.erase(key);
    }
    else {
        g_values[key] = value;
    }
    return true;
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

std::string language_discs_marker()
{
    std::string f = path("folder");
    return f.empty() ? std::string() : (std::filesystem::u8path(f) / "languages" / "choose.txt").u8string();
}

bool Language_Discs_Pending()
{
    return gLanguageDiscsPending.load();
}

bool Set_Language_Discs_Pending(bool pending)
{
    const auto marker = std::filesystem::u8path(language_discs_marker());
    if (marker.empty()) {
        return false;
    }
    std::error_code error;
    if (pending) {
        std::filesystem::create_directories(marker.parent_path(), error);
        if (error || !std::ofstream(marker)) {
            return false;
        }
    }
    else {
        std::filesystem::remove(marker, error);
        if (error) {
            return false;
        }
    }
    gLanguageDiscsPending.store(pending);
    return true;
}

void request_restart()
{
    g_restart.store(true);
}

bool restart_requested()
{
    return g_restart.load();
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


extern "C" int imoq_title_logo()
{
    return host::config::get("title-logo") != "original";
}

namespace {
// The player's clock; IMOQ_TEST_CLOCK="2026-12-31 23:59:30" starts it there instead.
std::tm holiday_clock()
{
    static const std::time_t ahead = [] {
        std::tm d {};
        const char* e = std::getenv("IMOQ_TEST_CLOCK");
        if (!e || std::sscanf(e, "%d-%d-%d %d:%d:%d", &d.tm_year, &d.tm_mon, &d.tm_mday, &d.tm_hour, &d.tm_min, &d.tm_sec) != 6) {
            return std::time_t { 0 };
        }
        d.tm_year -= 1900;
        d.tm_mon -= 1;
        d.tm_isdst = -1;
        return std::mktime(&d) - std::time(nullptr);
    }();
    const std::time_t t = std::time(nullptr) + ahead;
    if (const std::tm* d = std::localtime(&t)) {
        return *d;
    }
    std::tm none {};
    none.tm_mon = 5; // (no clock: a day of no holiday)
    return none;
}
} // namespace

extern "C" bool imoq_new_year(int* since_midnight)
{
    static const bool always = host::config::at_start("holiday") == "new-year";
    const std::tm d = holiday_clock();
    *since_midnight = d.tm_mon == 0 && d.tm_mday == 1 ? d.tm_hour * 3600 + d.tm_min * 60 + d.tm_sec : -1;
    return always || PC_NewYearOn(d.tm_mon + 1, d.tm_mday);
}

extern "C" int imoq_holiday()
{
    static const int now = [] {
        const std::string s = host::config::at_start("holiday");
        if (s == "winter" || s == "new-year") {
            return PC_HOLIDAY_WINTER;
        }
        if (s == "off" || s == "false" || s == "no") {
            return PC_HOLIDAY_NONE;
        }
        const std::tm d = holiday_clock();
        return PC_HolidayOn(d.tm_mon + 1, d.tm_mday);
    }();
    return now;
}

extern "C" int imoq_room_changes()
{
    const char* e = std::getenv("IMOQ_ROOM_CHANGES");
    std::string m = e && *e ? std::string(e) : host::config::get("room-changes");
    return m == "quick" ? 1 : m == "instant" ? 2 : 0;
}
