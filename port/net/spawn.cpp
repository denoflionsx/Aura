// Starting and stopping other processes: see spawn.h.
#include "net/spawn.h"

#include <cstdlib>
#include <cstring>
#include <filesystem>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <csignal>
#include <fcntl.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace spawn {

namespace {
// Whether variable e ("NAME=value") is replaced by one of the additions.
bool replaced(const char* e, const std::vector<std::string>& env)
{
    const char* eq = std::strchr(e, '=');
    size_t n = eq ? static_cast<size_t>(eq - e) : std::strlen(e);
    for (const std::string& a : env) {
        if (a.size() > n && a[n] == '=' && a.compare(0, n, e, n) == 0) {
            return true;
        }
    }
    return false;
}
} // namespace

std::string self_exe()
{
#ifdef _WIN32
    char buf[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, buf, sizeof buf);
    return std::string(buf, n);
#else
    std::error_code ec;
    return std::filesystem::read_symlink("/proc/self/exe", ec).string();
#endif
}

#ifdef _WIN32

long long start(const std::string& exe, const std::vector<std::string>& args, const std::string& dir, const std::vector<std::string>& env,
    const std::string& log)
{
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    // A job that ends its processes when this one ends (its handle closes with us).
    static HANDLE job = [] {
        HANDLE j = CreateJobObjectA(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {};
        li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (j) {
            SetInformationJobObject(j, JobObjectExtendedLimitInformation, &li, sizeof li);
        }
        return j;
    }();
    std::string cmd = "\"" + exe + "\"";
    for (const std::string& a : args) {
        cmd += " \"" + a + "\"";
    }
    // The environment: this process's, less what the additions replace, then the additions.
    std::string block;
    for (char* e = GetEnvironmentStringsA(), *p = e; p && *p; p += std::strlen(p) + 1) {
        if (!replaced(p, env)) {
            block.append(p).push_back('\0');
        }
    }
    for (const std::string& e : env) {
        block.append(e).push_back('\0');
    }
    block.push_back('\0');
    STARTUPINFOA si = {};
    si.cb = sizeof si;
    HANDLE out = INVALID_HANDLE_VALUE;
    if (!log.empty()) {
        SECURITY_ATTRIBUTES sa = { sizeof sa, nullptr, TRUE };
        out = CreateFileA(log.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (out != INVALID_HANDLE_VALUE) {
            si.dwFlags = STARTF_USESTDHANDLES;
            si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
            si.hStdOutput = si.hStdError = out;
        }
    }
    PROCESS_INFORMATION pi = {};
    std::vector<char> line(cmd.begin(), cmd.end());
    line.push_back('\0');
    BOOL ok = CreateProcessA(nullptr, line.data(), nullptr, nullptr, out != INVALID_HANDLE_VALUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, block.data(),
        dir.c_str(), &si, &pi);
    if (out != INVALID_HANDLE_VALUE) {
        CloseHandle(out);
    }
    if (!ok) {
        return 0;
    }
    if (job) {
        AssignProcessToJobObject(job, pi.hProcess);
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    return reinterpret_cast<long long>(pi.hProcess);
}

bool running(long long handle)
{
    DWORD code = 0;
    return handle && GetExitCodeProcess(reinterpret_cast<HANDLE>(handle), &code) && code == STILL_ACTIVE;
}

void stop(long long handle)
{
    if (handle) {
        TerminateProcess(reinterpret_cast<HANDLE>(handle), 0);
        CloseHandle(reinterpret_cast<HANDLE>(handle));
    }
}

#else

long long start(const std::string& exe, const std::vector<std::string>& args, const std::string& dir, const std::vector<std::string>& env,
    const std::string& log)
{
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    // Everything the child needs is made before fork: between fork and exec a child of a process
    // with threads may only make async-signal-safe calls (no allocation).
    std::vector<std::string> envs; // this process's, less what the additions replace, then the additions
    for (char** e = environ; *e; e++) {
        if (!replaced(*e, env)) {
            envs.emplace_back(*e);
        }
    }
    envs.insert(envs.end(), env.begin(), env.end());
    std::vector<char*> envp;
    for (const std::string& e : envs) {
        envp.push_back(const_cast<char*>(e.c_str()));
    }
    envp.push_back(nullptr);
    std::vector<char*> argv;
    argv.push_back(const_cast<char*>(exe.c_str()));
    for (const std::string& a : args) {
        argv.push_back(const_cast<char*>(a.c_str()));
    }
    argv.push_back(nullptr);
    int out = log.empty() ? -1 : open(log.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    pid_t parent = getpid();
    pid_t pid = fork();
    if (pid < 0) {
        if (out >= 0) {
            close(out);
        }
        return 0;
    }
    if (pid == 0) {
        prctl(PR_SET_PDEATHSIG, SIGTERM); // it ends with us
        if (getppid() != parent) {
            _exit(0);
        }
        if (out >= 0) {
            dup2(out, STDOUT_FILENO); // (dup2's copies don't close on exec)
            dup2(out, STDERR_FILENO);
        }
        if (chdir(dir.c_str()) != 0) {
            _exit(127);
        }
        execve(exe.c_str(), argv.data(), envp.data());
        _exit(127);
    }
    if (out >= 0) {
        close(out);
    }
    return pid;
}

bool running(long long handle)
{
    if (handle <= 0) {
        return false;
    }
    int status;
    return waitpid(static_cast<pid_t>(handle), &status, WNOHANG) == 0;
}

void stop(long long handle)
{
    if (handle > 0) {
        kill(static_cast<pid_t>(handle), SIGTERM);
        int status;
        waitpid(static_cast<pid_t>(handle), &status, 0);
    }
}

#endif

} // namespace spawn
