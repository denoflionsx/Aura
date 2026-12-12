#include "host/updater.h"

#include "assets/json.h"
#include "host/config_file.h"
#include "ps2/dynlib.h"
#include "ps2/ps2_log.h"

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace host::updater {
namespace {

#ifndef IMOQ_UPDATE_URL
#define IMOQ_UPDATE_URL "https://dothack.online/update.json"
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
constexpr const char* kWork = ".update";

std::mutex g_mutex;
State g_state;
std::string g_url, g_sha256;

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

void fail(const std::string& why)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_state.phase = Phase::Failed;
    g_state.error = why;
    ps2_log("[update] %s", why.c_str());
}

#ifdef _WIN32
std::wstring wide(const std::string& s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (n <= 1) {
        return {};
    }
    std::wstring w(static_cast<size_t>(n), L'\0');
    if (!MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n)) {
        return {};
    }
    w.pop_back();
    return w;
}

std::string system_tool(const std::string& name)
{
    // Windows tar accepts ZIP archives.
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

int run(const std::vector<std::string>& args, const fs::path& out, const fs::path& err)
{
#ifdef _WIN32
    std::wstring cmd;
    for (const std::string& a : args) {
        if (a.find_first_of("\"\r\n") != std::string::npos || a.find('\0') != std::string::npos) {
            return -1;
        }
        std::wstring w = wide(a);
        cmd += (cmd.empty() ? L"" : L" ") + std::wstring(L"\"") + w + L"\"";
    }
    SECURITY_ATTRIBUTES sa { sizeof sa, nullptr, TRUE };
    HANDLE ho = CreateFileW(out.wstring().c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, nullptr);
    HANDLE he = CreateFileW(err.wstring().c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, nullptr);
    if (ho == INVALID_HANDLE_VALUE || he == INVALID_HANDLE_VALUE) {
        if (ho != INVALID_HANDLE_VALUE) {
            CloseHandle(ho);
        }
        if (he != INVALID_HANDLE_VALUE) {
            CloseHandle(he);
        }
        return -1;
    }
    STARTUPINFOW si = { sizeof si };
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = ho;
    si.hStdError = he;
    PROCESS_INFORMATION pi = {};
    BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, out.parent_path().c_str(), &si, &pi);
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
    std::vector<char*> arguments;
    for (const auto& arg : args) {
        arguments.push_back(const_cast<char*>(arg.c_str()));
    }
    arguments.push_back(nullptr);
    const auto directory = out.parent_path();
    pid_t pid = fork();
    if (pid < 0) {
        return -1;
    }
    if (pid == 0) {
        int output = open(out.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        int error = open(err.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        if (chdir(directory.c_str()) || dup2(output, STDOUT_FILENO) < 0 || dup2(error, STDERR_FILENO) < 0) {
            _exit(126);
        }
        execvp(arguments[0], arguments.data());
        _exit(127);
    }
    int status;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            return -1;
        }
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

std::string curl(const std::string& url, const fs::path& output, bool checking)
{
    fs::create_directories(work());
    fs::path err = work() / "curl.err";
    std::vector<std::string> args {
        system_tool("curl"), "-q", "--fail", "--silent", "--show-error", "--location", "--globoff", "--proto", "=https",
        "--connect-timeout", "20", "--user-agent", "Aura-updater", "--url", url, "-o", output.u8string()
    };
    if (checking) {
        args.insert(args.end(), { "--max-time", "30" });
    }
    std::string ca = config::get("update-ca");
    if (!ca.empty()) {
        args.insert(args.end(), { "--cacert", (dir() / fs::u8path(ca)).u8string() });
#ifdef _WIN32
        args.push_back("--ssl-no-revoke");
#endif
    }
    int code = run(args, work() / "curl.out", err);
    if (code == 0) {
        return {};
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
        return {};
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
    if (!in.eof()) {
        return {};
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

bool older(uint64_t installed, uint64_t release)
{
    return installed && (!release || release < installed);
}

bool kept(const fs::path& relative)
{
    const auto first = lower(relative.begin()->u8string());
    for (const char* name : { "memcard", "memcard-backup", "mods", "ui-settings", "blender-export", "base-build.tmp", kWork,
             "imoq.ini", "altimit.ini", "imoq_input.ini", "imoq_settings.ini", "imgui.ini", "base.zip", "base.zip.tmp", "base.zip.rebuild", "pgs_pipelines.bin", "version.txt" }) {
        if (first == name) {
            return true;
        }
    }
    const auto extension = fs::u8path(first).extension().u8string();
    return extension == ".log" || (extension == ".txt" && first.rfind("imoq_", 0) == 0);
}

void check_now()
{
    std::string url = config::get("update-url");
    if (url.empty()) {
        url = IMOQ_UPDATE_URL;
    }
    fs::path body = work() / "update.json";
    std::string err = curl(url, body, true);
    if (!err.empty()) {
        fail("Couldn't check: " + err);
        return;
    }
    assets::Json manifest;
    try {
        manifest = assets::parse(read_file(body));
    }
    catch (const std::exception&) {
        fail("The update file isn't valid");
        return;
    }
    const auto* commit = manifest.find("commit");
    const auto* pkg = manifest.find(kPlatform);
    const auto* purl = pkg ? pkg->find("url") : nullptr;
    if (!commit || trim(commit->str()).empty() || !purl || purl->str().empty()) {
        fail(std::string("The update file has no ") + kPlatform + " package");
        return;
    }
    std::string package = purl->str();
    if (package.find("://") == std::string::npos) {
        std::string base = url.substr(0, url.find_first_of("?#"));
        base = base.substr(0, base.rfind('/') + 1);
        package = base + (package.rfind("./", 0) == 0 ? package.substr(2) : package);
    }
    const auto* built = manifest.find("built");
    const auto* size = pkg->find("size");
    const auto* sha = pkg->find("sha256");
    const auto* notes = manifest.find("notes");
    if ((built && (!built->is_int() || built->as_int() < 0)) || (size && (!size->is_int() || size->as_int() < 0))) {
        fail("Invalid build date or package size");
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_state.latest = trim(commit->str());
    g_state.notes = notes ? trim(notes->str()) : std::string();
    g_state.size = size ? static_cast<uint64_t>(size->as_int()) : 0;
    g_state.got = 0;
    g_url = package;
    g_sha256 = sha ? lower(sha->str()) : std::string();
    bool newer = !same_commit(g_state.installed, g_state.latest) && !older(built_of(dir()), built ? built->as_int() : 0);
    g_state.phase = newer ? Phase::Available : Phase::UpToDate;
    ps2_log("[update] installed %s, latest %s: %s", g_state.installed.c_str(), g_state.latest.c_str(), newer ? "an update" : "up to date");
}

void download_now()
{
    std::string url, sha;
    uint64_t size;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        url = g_url;
        sha = g_sha256;
        size = g_state.size;
    }
    const auto out = work() / "package";
    std::error_code ec;
    fs::remove(out, ec);
    std::string err = curl(url, out, false);
    if (!err.empty()) {
        fail("Couldn't download: " + err);
        return;
    }
    uint64_t len = fs::file_size(out, ec);
    if (ec || (size && len != size)) {
        fail("The download is the wrong size");
        return;
    }
    if (!sha.empty() && sha256_file(out) != sha) {
        fs::remove(out, ec);
        fail("The download doesn't match its checksum");
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_state.got = len;
    g_state.phase = Phase::Ready;
}

bool list_files(const fs::path& root, std::vector<fs::path>& files)
{
    std::error_code error;
    for (auto it = fs::recursive_directory_iterator(root, error); !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
        auto type = it->symlink_status(error).type();
        if (error || (type != fs::file_type::directory && type != fs::file_type::regular)) {
            return false;
        }
        auto relative = it->path().lexically_relative(root);
        if (type == fs::file_type::regular && !kept(relative)) {
            files.push_back(relative);
        }
    }
    return !error;
}

fs::path old_name(const fs::path& path, std::error_code& error)
{
    fs::path backup = path;
    backup += ".old";
    for (unsigned index = 1; fs::exists(backup, error); ++index) {
        backup = path;
        backup += ".old" + std::to_string(index);
    }
    return backup;
}

void background(void (*job)())
{
    std::thread([job] {
        try {
            job();
        }
        catch (const std::exception& error) {
            fail(error.what());
        }
    }).detach();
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
    if (g_state.phase == Phase::Downloading) {
        std::error_code error;
        auto bytes = fs::file_size(work() / "package", error);
        g_state.got = error ? 0 : bytes;
    }
    return g_state;
}

void check()
{
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_state.phase == Phase::Checking || g_state.phase == Phase::Downloading || g_state.phase == Phase::Installing) {
            return;
        }
        g_url.clear();
        g_state = {};
        g_state.installed = installed_version();
        if (g_state.installed.empty()) {
            g_state.phase = Phase::Failed;
            g_state.error = "A development build: not updated";
            return;
        }
        g_state.phase = Phase::Checking;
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
        g_state.phase = Phase::Downloading;
        g_state.got = 0;
        g_state.error.clear();
    }
    background(download_now);
}

bool install()
{
    const auto archive = work() / "package";
    std::string version;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_state.phase != Phase::Ready) {
            return false;
        }
        g_state.phase = Phase::Installing;
        version = g_state.latest;
    }
    std::error_code ec;
    fs::path staging = work() / "new";
    fs::remove_all(staging, ec);
    if (ec || !fs::create_directories(staging, ec)) {
        fail("Couldn't prepare the update folder");
        return false;
    }
    // Windows tar loses non-ASCII characters in absolute paths.
    if (run({ system_tool("tar"), "-xf", "package", "-C", "new" }, work() / "tar.out", work() / "tar.err") != 0) {
        fail("Couldn't unpack the package: " + trim(read_file(work() / "tar.err")));
        return false;
    }
    fs::path root = staging;
    std::vector<fs::path> top;
    for (const auto& e : fs::directory_iterator(staging, ec)) {
        top.push_back(e.path());
    }
    if (top.size() == 1 && fs::is_directory(fs::symlink_status(top[0], ec))) {
        root = top[0];
    }
    if (!fs::is_regular_file(root / kExe, ec) || trim(read_file(root / "version.txt")) != version) {
        fail("The download doesn't match the Aura release");
        return false;
    }
    if (older(built_of(dir()), built_of(root))) {
        fs::remove_all(staging, ec);
        fail("The package is older than the game installed here: not installed");
        return false;
    }
    std::vector<fs::path> files;
    if (!list_files(root, files)) {
        fail("Couldn't read the full update package");
        return false;
    }
    files.emplace_back("version.txt");
    // Keep backups until all files are in place.
    std::vector<std::pair<fs::path, fs::path>> moved;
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
        if (ec) {
            undo();
            fail("Couldn't create the folder for " + r.u8string() + ": " + ec.message());
            return false;
        }
        fs::path old;
        if (fs::exists(target, ec)) {
            if (!fs::is_regular_file(target, ec)) {
                undo();
                fail("Expected a file at " + r.u8string());
                return false;
            }
            old = old_name(target, ec);
            if (!ec) {
                fs::rename(target, old, ec);
            }
        }
        if (ec) {
            undo();
            fail("Couldn't move " + r.u8string() + " aside: " + ec.message());
            return false;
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
    fs::remove_all(staging, ec);
    fs::remove(archive, ec);
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_state.phase = Phase::Installed;
    }
    ps2_log("[update] %s installed: restarting", version.c_str());
    config::request_restart();
    return true;
}

void at_start()
{
    // Windows holds the old executable until restart.
    std::error_code ec;
    fs::path list = work() / "old.txt";
    if (fs::exists(list, ec)) {
        std::stringstream ss(read_file(list));
        std::string line, left;
        while (std::getline(ss, line)) {
            fs::path p = fs::u8path(line);
            auto relative = p.lexically_normal().lexically_relative(dir());
            auto extension = p.extension().u8string();
            bool backup = extension.rfind(".old", 0) == 0 && extension.find_first_not_of("0123456789", 4) == std::string::npos;
            if (backup && !relative.empty() && *relative.begin() != ".." && fs::is_regular_file(p, ec) && !fs::remove(p, ec)) {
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
    std::string on = lower(config::get("update-check"));
    if (!g_state.installed.empty() && on != "false" && on != "off" && on != "no" && on != "0") {
        check();
    }
}

} // namespace host::updater
