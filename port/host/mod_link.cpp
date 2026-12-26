// See mod_link.h. The running game holds a lock file in its folder; a link for it is left beside it, in a
// file it looks for twice a second.
#include "host/mod_link.h"

#include "ps2/ps2.h"
#include "ps2/ps2_log.h"

#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#elif !defined(__EMSCRIPTEN__)
#include <fcntl.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace host::mod_link {

namespace {

namespace fs = std::filesystem;
using namespace std::chrono_literals;

constexpr const char* kLock = ".aura-running";
constexpr const char* kLeft = ".aura-link"; // (android: AuraActivity.java writes it too)

std::mutex g_mutex;
std::string g_link;
bool g_have = false;

void keep(const std::string& link)
{
    std::lock_guard lock(g_mutex);
    g_link = link;
    g_have = true;
}

const char* scheme()
{
    // IMOQ_TEST_LINK_SCHEME=NAME (testing): NAME:// links instead of aura://, registered in automated runs too
    const char* e = std::getenv("IMOQ_TEST_LINK_SCHEME");
    return e && *e ? e : "aura";
}

#ifndef __EMSCRIPTEN__

// The folder's lock, held until the game ends (however it ends). `held`: another game has it.
class Lock {
public:
    bool take(bool* held)
    {
        *held = false;
#ifdef _WIN32
        m_file = CreateFileA(kLock, GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        *held = m_file == INVALID_HANDLE_VALUE && GetLastError() == ERROR_SHARING_VIOLATION;
        return m_file != INVALID_HANDLE_VALUE;
#else
        m_file = ::open(kLock, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
        if (m_file >= 0 && flock(m_file, LOCK_EX | LOCK_NB) != 0) {
            *held = errno == EWOULDBLOCK;
            drop();
        }
        return m_file >= 0;
#endif
    }
    void drop()
    {
#ifdef _WIN32
        if (m_file != INVALID_HANDLE_VALUE) {
            CloseHandle(m_file);
            m_file = INVALID_HANDLE_VALUE;
        }
#else
        if (m_file >= 0) {
            ::close(m_file);
            m_file = -1;
        }
#endif
    }

private:
#ifdef _WIN32
    HANDLE m_file = INVALID_HANDLE_VALUE;
#else
    int m_file = -1;
#endif
};

void listen(void (*to_front)())
{
    static Lock lock;
    bool mine = false;
    for (;; std::this_thread::sleep_for(500ms)) {
        bool held = false;
        if (!mine && !(mine = lock.take(&held))) { // (another game's, for now)
            continue;
        }
        std::error_code ec;
        const auto when = fs::last_write_time(kLeft, ec);
        if (ec) {
            continue;
        }
        std::string link;
        {
            std::ifstream f(kLeft, std::ios::binary);
            char text[512];
            f.read(text, sizeof text);
            link.assign(text, static_cast<size_t>(f.gcount()));
        }
        const bool old = fs::file_time_type::clock::now() - when > 60s; // (its game ended before it looked)
        if (!fs::remove(kLeft, ec) || old) {
            continue;
        }
        keep(link);
        to_front();
    }
}

#endif

} // namespace

std::string mod_of(const std::string& link)
{
    const std::string start = std::string(scheme()) + "://mod/";
    if (link.size() <= start.size()) {
        return "";
    }
    for (size_t i = 0; i < start.size(); i++) {
        if (std::tolower(static_cast<unsigned char>(link[i])) != start[i]) {
            return "";
        }
    }
    std::string mod = link.substr(start.size());
    if (mod.back() == '/') { // (some browsers' own)
        mod.pop_back();
    }
    return mod.size() <= 64 && mod.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_") == std::string::npos ? mod : "";
}

bool open(const std::string& link)
{
#ifndef __EMSCRIPTEN__
    if (std::getenv("IMOQ_LINK_DONE")) { // (set below, for the games this one starts)
        return false; // (the game that had it started this one: Restart)
    }
#ifdef _WIN32
    _putenv_s("IMOQ_LINK_DONE", "1");
#else
    setenv("IMOQ_LINK_DONE", "1", 1);
#endif
    bool held = false;
    Lock lock;
    if (!lock.take(&held) && held) {
        const std::string part = std::string(kLeft) + ".part";
        std::error_code ec;
        {
            std::ofstream f(part, std::ios::binary);
            f << link;
        }
#ifdef _WIN32
        AllowSetForegroundWindow(ASFW_ANY); // (the click gave this one the right to come to the front)
#endif
        fs::rename(part, kLeft, ec);
        for (int i = 0; !ec && i < 50; i++) {
            std::this_thread::sleep_for(100ms);
            if (!fs::exists(kLeft, ec)) {
                return true;
            }
        }
        fs::remove(kLeft, ec);
        if (!lock.take(&held) && held) {
            return true; // (it's there and doesn't answer: two games in one folder would be worse)
        }
    }
    lock.drop();
    keep(link);
#else
    (void)link;
#endif
    return false;
}

void start(bool automated, void (*to_front)())
{
#ifndef __EMSCRIPTEN__
    const char* test = std::getenv("IMOQ_TEST_LINK_SCHEME");
    if (automated && !(test && *test)) {
        return;
    }
#if !defined(__ANDROID__)
    // (Android's are in the app's manifest. A testing build leaves the player's own game theirs.)
    if ((!IMOQ_TEST_SWITCHES || (test && *test)) && !register_scheme(scheme(), "--link")) {
        ps2_log("[mods] couldn't register %s:// links: the website can't open this game", scheme());
    }
#endif
    std::thread(listen, to_front).detach();
#else
    (void)automated, (void)to_front;
#endif
}

bool take(std::string* mod)
{
    std::lock_guard lock(g_mutex);
    if (!g_have) {
        return false;
    }
    g_have = false;
    *mod = mod_of(g_link);
    ps2_log("[mods] a link: %s", mod->empty() ? "not a mod's" : mod->c_str());
    return true;
}

bool register_scheme(const std::string& scheme, const std::string& option)
{
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__)
    (void)scheme, (void)option;
    return false;
#else
#ifdef _WIN32
    wchar_t exe[2048], folder[2048];
    const DWORD n = GetModuleFileNameW(nullptr, exe, 2048), m = GetCurrentDirectoryW(2048, folder);
    if (!n || n >= 2048 || !m || m >= 2048) {
        return false;
    }
    std::wstring in = folder;
    if (in.back() == L'\\') {
        in += L'.'; // (a \ before the closing quote would escape it)
    }
    const std::wstring key = L"Software\\Classes\\" + std::wstring(scheme.begin(), scheme.end());
    auto set = [](const std::wstring& k, const wchar_t* name, const std::wstring& v) {
        HKEY h;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, k.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &h, nullptr) != ERROR_SUCCESS) {
            return false;
        }
        const bool ok = RegSetValueExW(h, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(v.c_str()), static_cast<DWORD>((v.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
        RegCloseKey(h);
        return ok;
    };
    return set(key, nullptr, L"URL:Aura") && set(key, L"URL Protocol", L"")
        && set(key + L"\\shell\\open\\command", nullptr, L"\"" + std::wstring(exe, n) + L"\" --folder \"" + in + L"\"" + (option.empty() ? L"" : L" " + std::wstring(option.begin(), option.end()) + L" \"%1\""));
#else
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path exe = fs::read_symlink("/proc/self/exe", ec), folder = fs::current_path(ec);
    const char *data = std::getenv("XDG_DATA_HOME"), *home = std::getenv("HOME");
    if (exe.empty() || folder.empty() || !((data && *data) || (home && *home))) {
        return false;
    }
    auto argument = [](const std::string& s) { // (an Exec line's: quoted, then escaped once more as a string)
        std::string o = "\"";
        for (char c : s) {
            if (c == '"' || c == '`' || c == '$') {
                o += "\\\\";
            }
            else if (c == '\\') {
                o += "\\\\\\";
            }
            else if (c == '%') {
                o += '%';
            }
            o += c;
        }
        return o + "\"";
    };
    const fs::path apps = (data && *data ? fs::path(data) : fs::path(home) / ".local/share") / "applications";
    const std::string name = scheme + ".desktop";
    const std::string text = "[Desktop Entry]\nType=Application\nName=Aura\nNoDisplay=true\nExec=" + argument(exe.string()) + " --folder " + argument(folder.string()) + (option.empty() ? "" : " " + option + " %u")
        + "\nMimeType=x-scheme-handler/" + scheme + ";\n";
    std::string was;
    {
        std::ifstream f(apps / name, std::ios::binary);
        was.assign(std::istreambuf_iterator<char>(f), {});
    }
    if (was == text) {
        return true;
    }
    fs::create_directories(apps, ec);
    bool ok = false;
    {
        std::ofstream f(apps / name, std::ios::binary);
        f << text;
        f.flush();
        ok = f.good();
    }
    if (ok) {
        const std::string type = "x-scheme-handler/" + scheme;
        const pid_t pid = fork();
        if (pid == 0) {
            execlp("xdg-mime", "xdg-mime", "default", name.c_str(), type.c_str(), static_cast<char*>(nullptr));
            _exit(127);
        }
        int status = -1;
        ok = pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
    }
    return ok;
#endif
#endif
}

} // namespace host::mod_link
