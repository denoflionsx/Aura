#include "host/https_get.h"

#ifdef IMOQ_ANDROID_APP
#include "android/android.h"
#endif

#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#elif !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace host {
namespace {

#ifdef _WIN32
std::wstring wide(const std::string& s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (n <= 1) {
        return {};
    }
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    w.pop_back();
    return w;
}

// The system's own curl, never one beside the game or in the working folder.
std::string curl_path()
{
    if (const char* root = std::getenv("SystemRoot")) {
        fs::path p = fs::u8path(root) / "System32" / "curl.exe";
        std::error_code ec;
        if (fs::exists(p, ec)) {
            return p.u8string();
        }
    }
    return {};
}

// The exit code, or -1: it couldn't be run. What it prints of errors goes to `err`.
int run(const std::vector<std::string>& args, const fs::path& err)
{
    std::wstring cmd;
    for (const std::string& a : args) {
        cmd += (cmd.empty() ? L"\"" : L" \"") + wide(a) + L"\""; // (no argument has a quote: https_get)
    }
    SECURITY_ATTRIBUTES sa { sizeof sa, nullptr, TRUE };
    HANDLE e = CreateFileW(err.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, nullptr);
    if (e == INVALID_HANDLE_VALUE) {
        return -1;
    }
    STARTUPINFOW si = {};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdError = e;
    PROCESS_INFORMATION pi = {};
    BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(e);
    if (!ok) {
        return -1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return static_cast<int>(code);
}
#elif !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
std::string curl_path()
{
    return "curl";
}

int run(const std::vector<std::string>& args, const fs::path& err)
{
    std::vector<char*> argv; // (made before the fork: the child only opens, duplicates and runs)
    for (const std::string& a : args) {
        argv.push_back(const_cast<char*>(a.c_str()));
    }
    argv.push_back(nullptr);
    const std::string err_name = err.string();
    pid_t pid = fork();
    if (pid < 0) {
        return -1;
    }
    if (pid == 0) {
        int null = open("/dev/null", O_RDWR);
        int e = open(err_name.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (null < 0 || e < 0 || dup2(null, STDIN_FILENO) < 0 || dup2(null, STDOUT_FILENO) < 0 || dup2(e, STDERR_FILENO) < 0) {
            _exit(127);
        }
        execvp(argv[0], argv.data());
        _exit(127);
    }
    int status;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            return -1;
        }
    }
    return WIFEXITED(status) && WEXITSTATUS(status) != 127 ? WEXITSTATUS(status) : -1;
}
#endif

} // namespace

std::string https_get(const std::string& url, const fs::path& out, size_t max_bytes, int max_seconds)
{
#if defined(__EMSCRIPTEN__) || (defined(__ANDROID__) && !defined(IMOQ_ANDROID_APP))
    (void)url, (void)out, (void)max_bytes, (void)max_seconds;
    return "not in this version";
#else
    if (url.rfind("https://", 0) != 0) {
        return "not an https address";
    }
    for (unsigned char c : url) {
        if (c <= ' ' || c == '"' || c == '\\' || c >= 0x7F) {
            return "not a valid address";
        }
    }
    std::error_code ec;
    fs::create_directories(out.parent_path(), ec);
    if (!fs::is_directory(out.parent_path(), ec)) {
        return "this folder can't be made: " + out.parent_path().u8string();
    }
    fs::remove(out, ec);
#ifdef IMOQ_ANDROID_APP
    const std::string why = android_download(url, out.string(), max_bytes, max_seconds);
#else
    const std::string curl = curl_path();
    if (curl.empty()) {
        return "this system has no curl";
    }
    fs::path err = out;
    err += ".err";
    int code = run({ curl, "-q", "--fail", "--silent", "--show-error", "--location", "--max-redirs", "5", "--globoff", "--proto", "=https",
                       "--connect-timeout", "15", "--max-time", std::to_string(max_seconds), "--max-filesize", std::to_string(max_bytes),
                       "--user-agent", "Aura", "--url", url, "-o", out.u8string() },
        err);
    std::string why;
    if (code != 0) {
        std::ifstream f(err, std::ios::binary);
        std::getline(f, why);
        while (!why.empty() && (why.back() == '\r' || why.back() == ' ')) {
            why.pop_back();
        }
        if (why.rfind("curl: ", 0) == 0) {
            why = why.substr(6);
        }
        if (why.empty()) {
            why = code < 0 ? "curl couldn't be run" : "curl failed (" + std::to_string(code) + ")";
        }
    }
    else if (fs::file_size(out, ec) > max_bytes || ec) { // (a size the server didn't say beforehand)
        why = "the file is too big";
    }
    fs::remove(err, ec);
#endif
    if (!why.empty()) {
        fs::remove(out, ec);
    }
    return why;
#endif
}

} // namespace host
