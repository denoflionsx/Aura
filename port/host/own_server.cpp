// The background server of a player who hosts (own_server.h).
#include "host/own_server.h"

#include "host/config_file.h"
#include "ps2/dynlib.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#endif

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#elif !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#define OWN_SERVER_POSIX 1
#endif

namespace fs = std::filesystem;

namespace {

#if defined(_WIN32) || defined(OWN_SERVER_POSIX)
std::mutex g_mutex;
std::string g_assets; // the --assets folder in use
std::string g_disc;   // the disc image the game runs from (--from-iso)
bool g_keeps_gains;   // (own_server_keeps_gains)

#ifdef _WIN32
const char* const kProgram = "imoq_mmo.exe";
HANDLE g_process = nullptr; // (the server's)
HANDLE g_console = nullptr; // our end of its standard input: closed, it stops, however we went
#else
const char* const kProgram = "imoq_mmo";
pid_t g_process = 0;
int g_console = -1;
#endif

// The mods whose files players must share, as folders the server can read tables from, in load order. (A
// zip of the game's packed files holds none: the server only needs to know it's there, `--content-id`.)
std::vector<fs::path> shared_mods()
{
    std::vector<fs::path> out;
#ifdef IMOQ_HAVE_ASSETS
    const auto folders = assets::mods_loaded_folders();
    for (const std::string& name : assets::content_id().shared_mods) {
        auto it = std::find_if(folders.begin(), folders.end(), [&](const auto& f) { return f.first == name; });
        if (it != folders.end()) {
            out.push_back(it->second);
        }
    }
#endif
    if (!g_assets.empty()) {
        out.push_back(fs::u8path(g_assets));
    }
    return out;
}

// imoq.ini's `randomizer-api`: on (the usual port), or a port; 0 off (docs/randomizer-api.md).
int randomizer_port()
{
    std::string v = host::config::get("randomizer-api");
    std::transform(v.begin(), v.end(), v.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    if (v == "on" || v == "true" || v == "yes" || v == "1") {
        return 47271;
    }
    if (v.empty() || v == "off" || v == "false" || v == "no" || v == "0") {
        return 0;
    }
    const int port = v.size() <= 5 && std::all_of(v.begin(), v.end(), [](unsigned char c) { return std::isdigit(c) != 0; }) ? std::atoi(v.c_str()) : 0;
    if (port < 1024 || port > 65535) {
        ps2_log("[host] randomizer-api = %s: neither on, off nor a port from 1024 to 65535 (off)", v.c_str());
        return 0;
    }
    return port;
}

fs::path program()
{
    return fs::u8path(ps2::exe_dir()) / kProgram;
}

// (With g_mutex held.)
bool running()
{
#ifdef _WIN32
    return g_process && WaitForSingleObject(g_process, 0) == WAIT_TIMEOUT;
#else
    if (g_process > 0 && waitpid(g_process, nullptr, WNOHANG) != 0) {
        g_process = 0;
    }
    return g_process > 0;
#endif
}

// (With g_mutex held.) Closing its console has it save and stop; one that doesn't is ended.
void stop_now()
{
#ifdef _WIN32
    if (g_console) {
        CloseHandle(g_console);
        g_console = nullptr;
    }
    if (g_process) {
        if (WaitForSingleObject(g_process, 5000) != WAIT_OBJECT_0) {
            ps2_log("[host] the server didn't stop: ended");
            TerminateProcess(g_process, 1);
        }
        CloseHandle(g_process);
        g_process = nullptr;
        ps2_log("[host] the server stopped");
    }
#else
    if (g_console >= 0) {
        close(g_console);
        g_console = -1;
    }
    if (g_process > 0) {
        for (int i = 0; i < 500 && running(); i++) {
            usleep(10000);
        }
        if (g_process > 0) {
            ps2_log("[host] the server didn't stop: ended");
            kill(g_process, SIGKILL);
            waitpid(g_process, nullptr, 0);
            g_process = 0;
        }
        ps2_log("[host] the server stopped");
    }
#endif
}

#ifdef _WIN32
// An argument as the C runtime reads it back (backslashes count before a quote).
std::wstring quoted(const std::string& s)
{
    std::wstring w = fs::u8path(s).wstring(), out = L"\"";
    size_t slashes = 0;
    for (wchar_t c : w) {
        if (c == L'\\') {
            slashes++;
            continue;
        }
        out.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        slashes = 0;
        out += c;
    }
    out.append(slashes * 2, L'\\');
    return out + L"\"";
}
#endif

bool launch(const std::vector<std::string>& args, const fs::path& folder)
{
#ifdef _WIN32
    std::wstring cmd;
    for (const std::string& a : args) {
        cmd += (cmd.empty() ? L"" : L" ") + quoted(a);
    }
    SECURITY_ATTRIBUTES sa { sizeof sa, nullptr, TRUE };
    HANDLE in = nullptr, ours = nullptr;
    if (!CreatePipe(&in, &ours, &sa, 0)) {
        return false;
    }
    SetHandleInformation(ours, HANDLE_FLAG_INHERIT, 0);
    HANDLE out = CreateFileW((folder / "start.log").c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, nullptr);
    // (only these two are passed on, not whatever else of ours could be)
    HANDLE pass[2] = { in, out };
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<char> room(size);
    auto* list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(room.data());
    STARTUPINFOEXW si = {};
    si.StartupInfo.cb = sizeof si;
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = in;
    si.StartupInfo.hStdOutput = out;
    si.StartupInfo.hStdError = out;
    si.lpAttributeList = list;
    PROCESS_INFORMATION pi = {};
    bool ok = out != INVALID_HANDLE_VALUE && InitializeProcThreadAttributeList(list, 1, 0, &size);
    if (ok) {
        ok = UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, pass, sizeof pass, nullptr, nullptr)
            && CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, folder.c_str(), &si.StartupInfo, &pi);
        DeleteProcThreadAttributeList(list);
    }
    CloseHandle(in);
    if (out != INVALID_HANDLE_VALUE) {
        CloseHandle(out);
    }
    if (!ok) {
        CloseHandle(ours);
        return false;
    }
    CloseHandle(pi.hThread);
    g_process = pi.hProcess;
    g_console = ours;
    return true;
#else
    std::vector<char*> argv; // (made before the fork: the child only opens, duplicates and runs)
    for (const std::string& a : args) {
        argv.push_back(const_cast<char*>(a.c_str()));
    }
    argv.push_back(nullptr);
    const std::string out = (folder / "start.log").string(), in = folder.string();
    int fd[2];
    if (pipe2(fd, O_CLOEXEC) != 0) {
        return false;
    }
    pid_t pid = fork();
    if (pid == 0) {
        int o = open(out.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (o < 0 || dup2(fd[0], STDIN_FILENO) < 0 || dup2(o, STDOUT_FILENO) < 0 || dup2(o, STDERR_FILENO) < 0 || chdir(in.c_str()) != 0) {
            _exit(127);
        }
        execv(argv[0], argv.data());
        _exit(127);
    }
    close(fd[0]);
    if (pid < 0) {
        close(fd[1]);
        return false;
    }
    g_process = pid;
    g_console = fd[1];
    return true;
#endif
}
#endif

} // namespace

void host::own_server_data(const std::string& assets, const std::string& disc)
{
#if defined(_WIN32) || defined(OWN_SERVER_POSIX)
    g_assets = assets;
    g_disc = disc;
#else
    (void)assets, (void)disc;
#endif
}

bool host::own_server_there()
{
#if defined(_WIN32) || defined(OWN_SERVER_POSIX)
    ps2::HostAllocScope scope;
    std::error_code ec;
    return fs::is_regular_file(program(), ec);
#else
    return false;
#endif
}

bool host::own_server_start(uint16_t port, const std::string& name, const std::string& lobby, std::string* why)
{
#if defined(_WIN32) || defined(OWN_SERVER_POSIX)
    ps2::HostAllocScope scope;
    std::lock_guard<std::mutex> lock(g_mutex);
    stop_now();
    std::error_code ec;
    if (!fs::is_regular_file(program(), ec)) {
        *why = std::string(kProgram) + " isn't beside the game";
        return false;
    }
    const std::string base = g_disc.empty() ? host::config::path("base") : g_disc;
    if (!fs::is_regular_file(fs::u8path(base), ec)) {
        *why = "the game's data isn't here (" + base + ")";
        return false;
    }
    const fs::path folder = fs::absolute(fs::u8path(ps2::exe_dir()) / "hosting", ec);
    fs::create_directories(folder, ec);
    std::vector<std::string> args = { program().u8string(), "--hosted", "--no-keep", "--no-websocket", "--no-update-check", "--max-players", "16",
        "--base", base, "--data", folder.u8string(), "--log", (folder / "server.log").u8string(), "--port", std::to_string(port), "--name", name };
    for (const fs::path& m : shared_mods()) {
        args.push_back("--mods");
        args.push_back(fs::absolute(m, ec).u8string());
    }
    if (!g_assets.empty()) {
        args.push_back("--no-mod-sharing"); // (a whole unpacked disc: not ours to hand out)
    }
#ifdef IMOQ_HAVE_ASSETS
    // The game data players must have: what this game says it plays with, packed files and all.
    const assets::ContentId content = assets::content_id();
    std::string names;
    for (const std::string& m : content.shared_mods) {
        names += (names.empty() ? "" : ", ") + m;
    }
    args.insert(args.end(), { "--content-id", content.fingerprint, "--content-mods", names });
#endif
    // An Archipelago room's items come to the game past the server, which would take them back.
    g_keeps_gains = !host::config::get("archipelago-server").empty();
    if (g_keeps_gains) {
        args.push_back("--keep-gains");
    }
    if (!lobby.empty()) {
        args.push_back("--lobby");
        args.push_back(lobby);
    }
    if (const int api = randomizer_port()) {
        args.push_back("--randomizer-api");
        args.push_back(std::to_string(api));
    }
    if (const char* local = std::getenv("IMOQ_NET_LOCAL"); local && *local && *local != '0') {
        args.push_back("--bind");
        args.push_back("127.0.0.1");
    }
    if (!launch(args, folder)) {
        *why = "the server couldn't be started";
        return false;
    }
    ps2_log("[host] the server is starting on UDP port %u (its log: hosting/server.log)", port);
    return true;
#else
    (void)port, (void)name, (void)lobby;
    *why = "no server here";
    return false;
#endif
}

bool host::own_server_randomizer()
{
#if defined(_WIN32) || defined(OWN_SERVER_POSIX)
    ps2::HostAllocScope scope;
    return randomizer_port() != 0;
#else
    return false;
#endif
}

bool host::own_server_running()
{
#if defined(_WIN32) || defined(OWN_SERVER_POSIX)
    ps2::HostAllocScope scope;
    std::lock_guard<std::mutex> lock(g_mutex);
    return running();
#else
    return false;
#endif
}

bool host::own_server_keeps_gains()
{
#if defined(_WIN32) || defined(OWN_SERVER_POSIX)
    ps2::HostAllocScope scope;
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_keeps_gains && running();
#else
    return false;
#endif
}

void host::own_server_stop()
{
#if defined(_WIN32) || defined(OWN_SERVER_POSIX)
    ps2::HostAllocScope scope;
    std::lock_guard<std::mutex> lock(g_mutex);
    stop_now();
#endif
}
