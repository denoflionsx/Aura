// See updater.h. A port of launcher/src/update.rs: comments there say more of the why.
#include "host/updater.h"

#include "host/config_file.h"
#include "ps2/dynlib.h"
#include "ps2/ps2_log.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace host::updater {
namespace {

#ifndef IMOQ_UPDATE_URL
#define IMOQ_UPDATE_URL "https://dothack.online/update.json" // (CMake: the default source)
#endif
#ifdef _WIN32
constexpr const char* kExe = "imoq.exe";
#if defined(__aarch64__) || defined(_M_ARM64)
constexpr const char* kPlatform = "windows-arm64";
#else
constexpr const char* kPlatform = "windows-x64";
#endif
#else
constexpr const char* kExe = "imoq";
#if defined(__aarch64__) || defined(_M_ARM64)
constexpr const char* kPlatform = "linux-arm64";
#else
constexpr const char* kPlatform = "linux-x64";
#endif
#endif
const char* const kWork = ".update"; // in the game's folder, so files move into place by rename

std::mutex g_mutex;
State g_state;                       // (g_mutex)
std::string g_url, g_sha256, g_asset; // the release's package (g_mutex)
uint64_t g_built = 0;                // when its commit was made (0: not said)
fs::path g_download;                 // where it was downloaded
std::atomic<bool> g_busy { false };

fs::path dir()
{
    return fs::u8path(ps2::exe_dir());
}

fs::path work()
{
    return dir() / kWork;
}

std::string read_file(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::string trim(std::string s)
{
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
        s.pop_back();
    }
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) {
        a++;
    }
    return s.substr(a);
}

std::string lower(std::string s)
{
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string installed_version()
{
    return trim(read_file(dir() / "version.txt"));
}

uint64_t built_of(const fs::path& folder)
{
    return std::strtoull(trim(read_file(folder / "built.txt")).c_str(), nullptr, 10);
}

// A setting of the updater's: imoq.ini's, else the launcher's altimit.ini (the transition release).
std::string setting(const std::string& key)
{
    std::string v = config::get(key);
    if (!v.empty()) {
        return v;
    }
    std::ifstream in(dir() / "altimit.ini");
    std::string line;
    while (std::getline(in, line)) {
        size_t eq = line.find('=');
        if (eq != std::string::npos && trim(line.substr(0, eq)) == key) {
            return trim(line.substr(eq + 1));
        }
    }
    return std::string();
}

void fail(const std::string& why)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_state.phase = Phase::Failed;
    g_state.error = why;
    ps2_log("[update] %s", why.c_str());
}

// ---- running curl and tar (no window, output to files) ----

#ifdef _WIN32
std::wstring wide(const std::string& s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(static_cast<size_t>(n > 0 ? n - 1 : 0), L'\0');
    if (n > 1) {
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    }
    return w;
}

std::string system_tool(const std::string& name)
{
    // Windows' own, ahead of the GNU builds Git or MSYS put on PATH (their tar can't read zip).
    if (const char* root = std::getenv("SystemRoot")) {
        fs::path p = fs::u8path(root) / "System32" / (name + ".exe");
        if (fs::exists(p)) {
            return p.u8string();
        }
    }
    return name;
}
#else
std::string system_tool(const std::string& name)
{
    return name;
}
#endif

// Runs the program with its arguments, its output and errors into files: its exit code (-1 not run).
int run(const std::vector<std::string>& args, const fs::path& out, const fs::path& err)
{
#ifdef _WIN32
    std::wstring cmd;
    for (const std::string& a : args) {
        std::wstring w = wide(a);
        cmd += (cmd.empty() ? L"" : L" ") + std::wstring(L"\"") + w + L"\"";
    }
    SECURITY_ATTRIBUTES sa { sizeof sa, nullptr, TRUE };
    HANDLE ho = CreateFileW(out.wstring().c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, nullptr);
    HANDLE he = CreateFileW(err.wstring().c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, nullptr);
    STARTUPINFOW si = { sizeof si };
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = ho;
    si.hStdError = he;
    PROCESS_INFORMATION pi = {};
    BOOL ok = CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(ho);
    CloseHandle(he);
    if (!ok) {
        return -1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return static_cast<int>(code);
#else
    pid_t pid = fork();
    if (pid < 0) {
        return -1;
    }
    if (pid == 0) {
        std::FILE* o = std::freopen(out.c_str(), "wb", stdout);
        std::FILE* e = std::freopen(err.c_str(), "wb", stderr);
        (void)o;
        (void)e;
        std::vector<char*> av;
        for (const std::string& a : args) {
            av.push_back(const_cast<char*>(a.c_str()));
        }
        av.push_back(nullptr);
        execvp(av[0], av.data());
        _exit(127);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

std::string quote(const std::string& s)
{
    std::string q = "\"";
    for (char c : s) {
        if (c == '\\' || c == '"') {
            q += '\\';
        }
        q += c;
    }
    return q + "\"";
}

// curl with its options in a file (-K): no quoting rules of a shell or of Windows to get right.
// Its body to body_out (or the file -o names); "" or why it failed.
std::string curl(std::vector<std::string> config, const fs::path& body_out)
{
    std::error_code ec;
    fs::create_directories(work(), ec);
    std::string text = "fail\nsilent\nshow-error\nlocation\nproto = \"=https\"\nconnect-timeout = 20\nuser-agent = \"altimit-updater\"\n";
    std::string ca = setting("update-ca");
    if (!ca.empty()) {
        fs::path p = fs::u8path(ca);
        config.push_back("cacert = " + quote((p.is_absolute() ? p : dir() / p).u8string()));
        config.push_back("ssl-no-revoke"); // (Windows' Schannel: a self-made certificate has no revocation list)
    }
    for (const std::string& l : config) {
        text += l + "\n";
    }
    fs::path cfg = work() / "curl.cfg", err = work() / "curl.err";
    std::ofstream(cfg, std::ios::binary) << text;
    int code = run({ system_tool("curl"), "-K", cfg.u8string(), "-o", body_out.u8string() }, work() / "curl.out", err);
    fs::remove(cfg, ec);
    if (code == 0) {
        return std::string();
    }
    std::string e = trim(read_file(err));
    size_t nl = e.find('\n');
    e = nl == std::string::npos ? e : e.substr(0, nl);
    if (e.rfind("curl: ", 0) == 0) {
        e = e.substr(6);
    }
    if (e.rfind("(60)", 0) == 0) {
        return "the server's certificate isn't trusted (update-ca in imoq.ini)";
    }
    return code < 0 ? "curl couldn't be run" : e.empty() ? "curl failed (" + std::to_string(code) + ")" : e;
}

// ---- the update file: a JSON reader, enough for it ----

struct Json {
    enum Kind { Null, Bool, Num, Str, Arr, Obj } kind = Null;
    double num = 0;
    std::string str;
    std::vector<std::pair<std::string, Json>> obj;
    std::vector<Json> arr;
    const Json* get(const std::string& k) const
    {
        for (const auto& [key, v] : obj) {
            if (key == k) {
                return &v;
            }
        }
        return nullptr;
    }
};

struct Parser {
    const std::string& s;
    size_t i = 0;
    void ws()
    {
        while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) {
            i++;
        }
    }
    bool string(std::string* out)
    {
        if (i >= s.size() || s[i] != '"') {
            return false;
        }
        i++;
        while (i < s.size() && s[i] != '"') {
            char c = s[i++];
            if (c == '\\' && i < s.size()) {
                char e = s[i++];
                switch (e) {
                case 'n': c = '\n'; break;
                case 't': c = '\t'; break;
                case 'r': c = '\r'; break;
                case 'u': // (a code point: kept to ASCII, else '?')
                    if (i + 4 <= s.size()) {
                        unsigned v = static_cast<unsigned>(std::strtoul(s.substr(i, 4).c_str(), nullptr, 16));
                        c = v < 0x80 ? static_cast<char>(v) : '?';
                        i += 4;
                    }
                    break;
                default: c = e; break;
                }
            }
            out->push_back(c);
        }
        return i++ < s.size();
    }
    bool value(Json* v, int depth)
    {
        ws();
        if (i >= s.size() || depth > 16) {
            return false;
        }
        char c = s[i];
        if (c == '{') {
            v->kind = Json::Obj;
            i++;
            ws();
            if (i < s.size() && s[i] == '}') {
                i++;
                return true;
            }
            for (;;) {
                ws();
                std::string k;
                Json m;
                if (!string(&k)) {
                    return false;
                }
                ws();
                if (i >= s.size() || s[i++] != ':' || !value(&m, depth + 1)) {
                    return false;
                }
                v->obj.emplace_back(k, m);
                ws();
                if (i < s.size() && s[i] == ',') {
                    i++;
                    continue;
                }
                return i < s.size() && s[i++] == '}';
            }
        }
        if (c == '[') {
            v->kind = Json::Arr;
            i++;
            ws();
            if (i < s.size() && s[i] == ']') {
                i++;
                return true;
            }
            for (;;) {
                Json m;
                if (!value(&m, depth + 1)) {
                    return false;
                }
                v->arr.push_back(m);
                ws();
                if (i < s.size() && s[i] == ',') {
                    i++;
                    continue;
                }
                return i < s.size() && s[i++] == ']';
            }
        }
        if (c == '"') {
            v->kind = Json::Str;
            return string(&v->str);
        }
        for (const char* w : { "true", "false", "null" }) {
            if (s.compare(i, std::strlen(w), w) == 0) {
                i += std::strlen(w);
                v->kind = w[0] == 'n' ? Json::Null : Json::Bool;
                v->num = w[0] == 't';
                return true;
            }
        }
        char* end = nullptr;
        v->num = std::strtod(s.c_str() + i, &end);
        if (end == s.c_str() + i) {
            return false;
        }
        v->kind = Json::Num;
        i = static_cast<size_t>(end - s.c_str());
        return true;
    }
};

// ---- SHA-256 (the download's check) ----

std::string sha256_file(const fs::path& p)
{
    static const uint32_t K[64] = { 0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
        0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
        0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138,
        0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624,
        0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f,
        0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
    uint32_t h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    auto rotr = [](uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
    auto block = [&](const unsigned char* b) {
        uint32_t w[64];
        for (int t = 0; t < 16; t++) {
            w[t] = (uint32_t)b[t * 4] << 24 | (uint32_t)b[t * 4 + 1] << 16 | (uint32_t)b[t * 4 + 2] << 8 | b[t * 4 + 3];
        }
        for (int t = 16; t < 64; t++) {
            uint32_t s0 = rotr(w[t - 15], 7) ^ rotr(w[t - 15], 18) ^ (w[t - 15] >> 3), s1 = rotr(w[t - 2], 17) ^ rotr(w[t - 2], 19) ^ (w[t - 2] >> 10);
            w[t] = w[t - 16] + s0 + w[t - 7] + s1;
        }
        uint32_t a = h[0], bb = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int t = 0; t < 64; t++) {
            uint32_t t1 = hh + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + K[t] + w[t];
            uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & bb) ^ (a & c) ^ (bb & c));
            hh = g, g = f, f = e, e = d + t1, d = c, c = bb, bb = a, a = t1 + t2;
        }
        h[0] += a, h[1] += bb, h[2] += c, h[3] += d, h[4] += e, h[5] += f, h[6] += g, h[7] += hh;
    };
    std::ifstream in(p, std::ios::binary);
    if (!in) {
        return std::string();
    }
    std::vector<unsigned char> buf(1 << 16);
    uint64_t total = 0;
    unsigned char tail[128];
    size_t tail_n = 0;
    while (in) {
        in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
        size_t n = static_cast<size_t>(in.gcount());
        total += n;
        size_t i = 0;
        if (tail_n) {
            while (tail_n < 64 && i < n) {
                tail[tail_n++] = buf[i++];
            }
            if (tail_n == 64) {
                block(tail);
                tail_n = 0;
            }
        }
        for (; i + 64 <= n; i += 64) {
            block(&buf[i]);
        }
        while (i < n) {
            tail[tail_n++] = buf[i++];
        }
    }
    tail[tail_n++] = 0x80;
    if (tail_n > 56) {
        while (tail_n < 64) {
            tail[tail_n++] = 0;
        }
        block(tail);
        tail_n = 0;
    }
    while (tail_n < 56) {
        tail[tail_n++] = 0;
    }
    uint64_t bits = total * 8;
    for (int k = 7; k >= 0; k--) {
        tail[tail_n++] = static_cast<unsigned char>(bits >> (k * 8));
    }
    block(tail);
    char hex[65];
    for (int k = 0; k < 8; k++) {
        std::snprintf(hex + k * 8, 9, "%08x", h[k]);
    }
    return std::string(hex, 64);
}

// ---- versions ----

// A commit and what follows it (-dirty...).
std::pair<std::string, std::string> split_version(const std::string& v)
{
    size_t d = v.find("-dirty");
    return d == std::string::npos ? std::make_pair(v, std::string()) : std::make_pair(v.substr(0, d), v.substr(d));
}

bool same_commit(const std::string& a, const std::string& b)
{
    auto [ac, ad] = split_version(lower(trim(a)));
    auto [bc, bd] = split_version(lower(trim(b)));
    return ad == bd && std::min(ac.size(), bc.size()) >= 7 && (ac.rfind(bc, 0) == 0 || bc.rfind(ac, 0) == 0);
}

// A release made before the installed one (or not saying when, while the installed one does).
bool older(uint64_t installed, uint64_t release)
{
    return installed && (!release || release < installed);
}

// What an update never touches (update.rs kept()).
bool kept(const fs::path& rel)
{
    std::string first = lower(rel.begin() == rel.end() ? std::string() : rel.begin()->u8string());
    std::string name = lower(rel.filename().u8string());
    for (const char* f : { "memcard", "memcard-backup", "mods", "blender-export", "base-build.tmp", kWork }) {
        if (first == f) {
            return true;
        }
    }
    for (const char* n : { "imoq.ini", "altimit.ini", "imoq_input.ini", "imoq_settings.ini", "imgui.ini", "base.zip", "base.zip.tmp", "base.zip.rebuild",
             "pgs_pipelines.bin", "version.txt" }) {
        if (name == n) {
            return true;
        }
    }
    return (name.size() > 4 && name.compare(name.size() - 4, 4, ".log") == 0) || (name.rfind("imoq_", 0) == 0 && name.size() > 4 && name.compare(name.size() - 4, 4, ".txt") == 0);
}

void check_now()
{
    std::string url = setting("update-url");
    if (url.empty()) {
        url = IMOQ_UPDATE_URL;
    }
    fs::path body = work() / "update.json";
    std::string err = curl({ "url = " + quote(url), "max-time = 30" }, body);
    if (!err.empty()) {
        fail("Couldn't check: " + err);
        return;
    }
    Json j;
    std::string text = read_file(body);
    Parser p { text };
    if (!p.value(&j, 0) || j.kind != Json::Obj) {
        fail("The update file isn't valid");
        return;
    }
    const Json* commit = j.get("commit");
    const Json* pkg = j.get(kPlatform);
    const Json* purl = pkg ? pkg->get("url") : nullptr;
    if (!commit || commit->str.empty() || !purl || purl->str.empty()) {
        fail(std::string("The update file has no ") + kPlatform + " package");
        return;
    }
    // A url without a scheme is next to the update file.
    std::string package = purl->str;
    if (package.find("://") == std::string::npos) {
        std::string base = url.substr(0, url.find_first_of("?#"));
        base = base.substr(0, base.rfind('/') + 1);
        package = base + (package.rfind("./", 0) == 0 ? package.substr(2) : package);
    }
    const Json* built = j.get("built");
    const Json* size = pkg->get("size");
    const Json* sha = pkg->get("sha256");
    const Json* notes = j.get("notes");
    std::lock_guard<std::mutex> lock(g_mutex);
    g_state.latest = trim(commit->str);
    g_state.notes = notes ? trim(notes->str) : std::string();
    g_state.size = size ? static_cast<uint64_t>(size->num) : 0;
    g_state.got = 0;
    g_url = package;
    g_sha256 = sha ? lower(sha->str) : std::string();
    std::string name = package.substr(0, package.find_first_of("?#"));
    g_asset = name.substr(name.rfind('/') + 1);
    g_built = built ? static_cast<uint64_t>(built->num) : 0;
    bool newer = !same_commit(g_state.installed, g_state.latest) && !older(built_of(dir()), g_built);
    g_state.phase = newer ? Phase::Available : Phase::UpToDate;
    ps2_log("[update] installed %s, latest %s: %s", g_state.installed.c_str(), g_state.latest.c_str(), newer ? "an update" : "up to date");
}

void download_now()
{
    std::string url, sha, asset;
    uint64_t size;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        url = g_url;
        sha = g_sha256;
        asset = g_asset;
        size = g_state.size;
        g_state.phase = Phase::Downloading;
        g_state.got = 0;
    }
    std::replace(asset.begin(), asset.end(), '\\', '_');
    fs::path out = work() / (asset.empty() ? std::string("update") : asset);
    std::error_code ec;
    fs::remove(out, ec);
    // curl writes the file as it goes: its size is the progress.
    std::atomic<bool> done { false };
    std::thread watch([&] {
        while (!done) {
            std::error_code e;
            uint64_t n = fs::exists(out, e) ? fs::file_size(out, e) : 0;
            {
                std::lock_guard<std::mutex> lock(g_mutex);
                g_state.got = n;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
        }
    });
    std::string err = curl({ "url = " + quote(url) }, out);
    done = true;
    watch.join();
    if (!err.empty()) {
        fail("Couldn't download: " + err);
        return;
    }
    uint64_t len = fs::file_size(out, ec);
    if (size && len != size) {
        fail("The download is the wrong size");
        return;
    }
    if (!sha.empty() && sha256_file(out) != sha) {
        fs::remove(out, ec);
        fail("The download doesn't match its checksum");
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_download = out;
    g_state.got = len;
    g_state.phase = Phase::Ready;
}

void list_files(const fs::path& root, std::vector<fs::path>* out)
{
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(root, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (it->is_regular_file(ec)) {
            out->push_back(fs::relative(it->path(), root, ec));
        }
    }
}

fs::path old_name(const fs::path& p)
{
    for (int n = 0;; n++) {
        fs::path o = fs::u8path(p.u8string() + (n ? ".old" + std::to_string(n) : std::string(".old")));
        std::error_code ec;
        if (!fs::exists(o, ec) || fs::remove(o, ec)) {
            return o;
        }
    }
}

bool background(void (*job)())
{
    if (g_busy.exchange(true)) {
        return false;
    }
    std::thread([job] {
        job();
        g_busy = false;
    }).detach();
    return true;
}

} // namespace

std::string short_version(const std::string& v)
{
    auto [c, rest] = split_version(trim(v));
    return c.substr(0, 7) + rest;
}

State state()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_state;
}

void check()
{
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_state.installed = installed_version();
        if (g_state.installed.empty()) {
            g_state.phase = Phase::Failed;
            g_state.error = "A development build: not updated";
            return;
        }
        if (g_busy) {
            return;
        }
        g_state.phase = Phase::Checking;
        g_state.error.clear();
    }
    background(check_now);
}

void download()
{
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_state.phase != Phase::Available && g_state.phase != Phase::Failed) {
            return;
        }
        if (g_url.empty()) {
            return;
        }
    }
    background(download_now);
}

bool install()
{
    fs::path archive;
    std::string version;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_state.phase != Phase::Ready) {
            return false;
        }
        archive = g_download;
        version = g_state.latest;
    }
    std::error_code ec;
    fs::path staging = work() / "new";
    fs::remove_all(staging, ec);
    fs::create_directories(staging, ec);
    if (run({ system_tool("tar"), "-xf", archive.u8string(), "-C", staging.u8string() }, work() / "tar.out", work() / "tar.err") != 0) {
        fail("Couldn't unpack the package: " + trim(read_file(work() / "tar.err")));
        return false;
    }
    // The packages hold one folder, IMOQ-online-<version>-<platform>.
    fs::path root = staging;
    std::vector<fs::path> top;
    for (const auto& e : fs::directory_iterator(staging, ec)) {
        top.push_back(e.path());
    }
    if (top.size() == 1 && fs::is_directory(top[0], ec)) {
        root = top[0];
    }
    if (!fs::exists(root / kExe, ec)) {
        fail("The download isn't an IMOQ package");
        return false;
    }
    if (older(built_of(dir()), built_of(root))) {
        fs::remove_all(staging, ec);
        fail("The package is older than the game installed here: not installed");
        return false;
    }
    std::vector<fs::path> files;
    list_files(root, &files);
    files.erase(std::remove_if(files.begin(), files.end(), kept), files.end());
    // Each file it replaces renamed aside first, then the new one moved in; any failure puts them back.
    std::vector<std::pair<fs::path, fs::path>> moved; // (target, where the old one went: empty none)
    auto undo = [&] {
        for (auto it = moved.rbegin(); it != moved.rend(); ++it) {
            std::error_code e;
            fs::remove(it->first, e);
            if (!it->second.empty()) {
                fs::rename(it->second, it->first, e);
            }
        }
    };
    for (const fs::path& r : files) {
        fs::path target = dir() / r;
        fs::create_directories(target.parent_path(), ec);
        fs::path old;
        if (fs::exists(target, ec)) {
            old = old_name(target);
            fs::rename(target, old, ec);
            if (ec) {
                undo();
                fail("Couldn't move " + r.u8string() + " aside: " + ec.message());
                return false;
            }
        }
        fs::rename(root / r, target, ec);
        if (ec) {
            if (!old.empty()) {
                std::error_code e;
                fs::rename(old, target, e);
            }
            undo();
            fail("Couldn't put " + r.u8string() + " in place: " + ec.message());
            return false;
        }
        moved.emplace_back(target, old);
    }
    std::string olds;
    for (const auto& [t, o] : moved) {
        if (!o.empty()) {
            olds += o.u8string() + "\n";
        }
    }
    std::ofstream(work() / "old.txt", std::ios::binary) << olds;
    std::ofstream(dir() / "version.txt", std::ios::binary) << version << "\n";
    fs::remove_all(staging, ec);
    fs::remove(archive, ec);
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_state.phase = Phase::Installed;
    }
    ps2_log("[update] %s installed: restarting", version.c_str());
    config::request_restart(); // (the new executable at the game's path: port/main.cpp)
    return true;
}

void at_start()
{
    // What the last update renamed aside (<file>.old or .oldN, in the game's folder), now that it's not running.
    std::error_code ec;
    fs::path list = work() / "old.txt";
    if (fs::exists(list, ec)) {
        std::stringstream ss(read_file(list));
        std::string line, left;
        while (std::getline(ss, line)) {
            fs::path p = fs::u8path(line);
            bool ours = !line.empty() && p.u8string().rfind(dir().u8string(), 0) == 0 && p.extension().u8string().rfind(".old", 0) == 0;
            if (ours && fs::exists(p, ec) && !fs::remove(p, ec)) {
                left += line + "\n";
            }
        }
        if (left.empty()) {
            fs::remove_all(work(), ec);
        }
        else {
            std::ofstream(list, std::ios::binary) << left;
        }
    }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_state.installed = installed_version();
    }
    std::string on = lower(setting("update-check"));
    if (!g_state.installed.empty() && on != "false" && on != "off" && on != "no" && on != "0") {
        check();
    }
}

} // namespace host::updater
