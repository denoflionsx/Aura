// What UI mods keep with a save: see savedata.h.
#include "ps2/savedata.h"

#include "ps2/memory.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>

namespace {

std::mutex g_mutex;
std::map<std::string, std::string> g_mods; // each mod's JSON text
std::string g_loaded;                      // the last save's file, as it came
unsigned g_serial;
bool g_taken = true;                       // the mods' runtime has put the loaded file's values in g_mods

void put_string(std::string& out, const std::string& s) // as a JSON string
{
    out += '"';
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += (char)c;
        }
        else if (c < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof buf, "\\u%04x", c);
            out += buf;
        }
        else {
            out += (char)c;
        }
    }
    out += '"';
}

} // namespace

extern "C" int imoq_savedata_file(unsigned char* out, int max)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_taken && (int)g_loaded.size() <= max) { // no UI mod is running: what they kept stays with the save
        std::memcpy(out, g_loaded.data(), g_loaded.size());
        return (int)g_loaded.size();
    }
    if (g_mods.empty()) {
        return 0;
    }
    std::string text = "{";
    for (const auto& [mod, json] : g_mods) {
        if (text.size() > 1) {
            text += ",";
        }
        put_string(text, mod);
        text += ":";
        text += json;
    }
    text += "}";
    if ((int)text.size() > max) {
        return 0;
    }
    std::memcpy(out, text.data(), text.size());
    return (int)text.size();
}

extern "C" void imoq_savedata_loaded(const unsigned char* data, int n)
{
    ps2::HostAllocScope host;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_loaded.assign(data && n > 0 ? reinterpret_cast<const char*>(data) : "", data && n > 0 ? (size_t)n : 0);
    g_mods.clear(); // (the runtime puts back each mod's, the ones not loaded now too)
    g_taken = false;
    g_serial++;
}

namespace ps2::savedata {

unsigned serial(std::string* loaded)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (loaded) {
        *loaded = g_loaded;
        g_taken = true;
    }
    return g_serial;
}

void put(const std::string& mod, const std::string& json)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (json.empty()) {
        g_mods.erase(mod);
    }
    else {
        g_mods[mod] = json;
    }
}

std::string get(const std::string& mod)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_mods.find(mod);
    return it == g_mods.end() ? std::string() : it->second;
}

} // namespace ps2::savedata

extern "C" int imoq_savedata_read_path(const char* path, unsigned char* out, int max)
{
    std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
    if (!in) {
        return -1;
    }
    in.read(reinterpret_cast<char*>(out), max);
    return static_cast<int>(in.gcount());
}

extern "C" int imoq_savedata_write_path(const char* path, const unsigned char* data, int n)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path p = fs::u8path(path);
    fs::create_directories(p.parent_path(), ec);
    fs::path tmp = p;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(data), n > 0 ? n : 0);
        if (!out) {
            return 0;
        }
    }
    fs::rename(tmp, p, ec);
    if (ec) { // (Windows: the old file removed first)
        fs::remove(p, ec);
        fs::rename(tmp, p, ec);
    }
    if (ec) {
        fs::remove(tmp, ec);
        return 0;
    }
    return 1;
}
