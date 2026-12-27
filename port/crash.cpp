// Fatal-signal reporting: prints the faulting address and a raw backtrace to stderr.
// Resolve the addresses with `llvm-symbolizer --obj=imoq <addr>...` (or addr2line -f -C).
// Installed by a high-priority constructor so it also covers static initialisation.
#include "include/pc_frames.h"
#include "log_file.h"
#include "ps2/game_hooks.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <initializer_list>

static bool g_log_file = false; // stderr is the log file

static void log_time(char* out, size_t size)
{
    std::time_t now = std::time(nullptr);
    std::tm* t = std::localtime(&now);
    if (!t || !std::strftime(out, size, "%Y-%m-%d %H:%M:%S", t)) {
        out[0] = 0;
    }
}

// The log's first line. `version`: the package's version.txt, when there is one.
static void log_file_opened(std::FILE* version)
{
    g_log_file = true;
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    char commit[80] = "", when[32];
    if (version) {
        if (!std::fgets(commit, sizeof commit, version)) {
            commit[0] = 0;
        }
        commit[std::strcspn(commit, "\r\n")] = 0;
        std::fclose(version);
    }
    log_time(when, sizeof when);
    std::fprintf(stderr, "[log] Aura %s, started %s\n", commit[0] ? commit : "(a build without version.txt)", when);
}

void log_file_closed(const char* how)
{
    if (g_log_file) {
        char when[32];
        log_time(when, sizeof when);
        std::fprintf(stderr, "[log] closed normally %s (%s)\n", when, how);
    }
}

void log_file_release()
{
    if (g_log_file) {
#ifdef _WIN32
        (void)!std::freopen("NUL", "w", stderr); // (an open file can't be renamed there)
#endif
    }
}

#ifndef __EMSCRIPTEN__
#ifdef _WIN32
#include <windows.h>
typedef wchar_t PathChar;
static bool path_move(const PathChar* from, const PathChar* to) { return MoveFileExW(from, to, MOVEFILE_REPLACE_EXISTING) != 0; }
#else
typedef char PathChar;
static bool path_move(const PathChar* from, const PathChar* to) { return std::rename(from, to) == 0; }
#endif

constexpr size_t kLogPath = 4096 + 8;

// "imoq.log" -> "imoq.N.log".
static void log_numbered(const PathChar* path, int n, PathChar* out)
{
    size_t end = 0, dot = 0;
    for (; path[end]; end++) {
        if (path[end] == '/' || path[end] == '\\') {
            dot = 0;
        }
        else if (path[end] == '.') {
            dot = end;
        }
    }
    if (!dot) {
        dot = end;
    }
    size_t k = 0;
    for (; k < dot; k++) {
        out[k] = path[k];
    }
    out[k++] = '.';
    out[k++] = static_cast<PathChar>('0' + n);
    for (size_t i = dot; i <= end; i++) {
        out[k++] = path[i];
    }
}

// The last logs stay as imoq.1.log (the newest) to imoq.5.log: a player who starts the game again
// after a crash still has its log (#28).
static void log_keep_last(const PathChar* path)
{
    constexpr int kKept = 5;
    static PathChar from[kLogPath], to[kLogPath];
    log_numbered(path, 0, to);
    if (!path_move(path, to)) { // (none yet, or on Windows another copy of the game has it open)
        return;
    }
    for (int n = kKept - 1; n >= 0; n--) {
        log_numbered(path, n, from);
        log_numbered(path, n + 1, to);
        path_move(from, to);
    }
}
#endif

#if defined(__x86_64__)
// Resume x86 DIV/IDIV faults with the R5900 quotient and remainder.
static int emulate_r5900_division(const uint8_t* p, uint64_t* rax, uint64_t* rdx)
{
    const uint8_t* q = p;
    bool narrow = false; // operand-size prefix: 16-bit (unless REX.W)
    for (int i = 0; i < 4; i++) {
        uint8_t b = *q;
        if (b == 0x66) {
            narrow = true;
            q++;
            continue;
        }
        if (b == 0x67 || b == 0xf2 || b == 0xf3 || b == 0x2e || b == 0x3e || b == 0x26 || b == 0x36 || b == 0x64 || b == 0x65) {
            q++;
            continue;
        }
        break;
    }
    bool wide = false;
    if ((*q & 0xf0) == 0x40) {
        wide = (*q & 8) != 0;
        q++;
    }
    if (*q++ != 0xf7) {
        return 0;
    }
    uint8_t modrm = *q++;
    int mod = modrm >> 6;
    int reg = (modrm >> 3) & 7;
    int rm = modrm & 7;
    if (reg != 6 && reg != 7) {
        return 0;
    }
    if (mod != 3) {
        if (rm == 4) {
            uint8_t sib = *q++;
            if (mod == 0 && (sib & 7) == 5) {
                q += 4;
            }
        }
        else if (mod == 0 && rm == 5) {
            q += 4; // RIP-relative
        }
        q += mod == 1 ? 1 : mod == 2 ? 4 : 0;
    }
    bool is_signed = reg == 7;
    if (wide) {
        int64_t d = static_cast<int64_t>(*rax);
        if (is_signed && d == INT64_MIN) {
            *rdx = 0;
        }
        else {
            *rdx = static_cast<uint64_t>(d);
            *rax = (is_signed && d < 0) ? 1 : ~0ull;
        }
    }
    else if (narrow) { // dx:ax / r/m16: quotient in ax, remainder in dx; the upper bits stay
        int16_t d = static_cast<int16_t>(*rax);
        uint16_t lo, hi;
        if (is_signed && d == INT16_MIN) {
            lo = static_cast<uint16_t>(d);
            hi = 0;
        }
        else {
            hi = static_cast<uint16_t>(d);
            lo = (is_signed && d < 0) ? 1 : 0xffff;
        }
        *rax = (*rax & ~0xffffull) | lo;
        *rdx = (*rdx & ~0xffffull) | hi;
    }
    else {
        int32_t d = static_cast<int32_t>(*rax);
        if (is_signed && d == INT32_MIN) {
            *rax = static_cast<uint32_t>(d);
            *rdx = 0;
        }
        else {
            *rdx = static_cast<uint32_t>(d);
            *rax = (is_signed && d < 0) ? 1u : 0xffffffffu;
        }
    }
    return static_cast<int>(q - p);
}

// IMOQ_DIV_LOG=1: every distinct site, once (a census of the divisions still left to port:
// docs/modernization.md, milestone 1); else the first five.
static void note_division_fixup(const void* at)
{
    static int logged;
    static const void* seen[256];
    static int nseen;
    static int all = std::getenv("IMOQ_DIV_LOG") != nullptr;
    if (all) {
        for (int i = 0; i < nseen; i++) {
            if (seen[i] == at) {
                return;
            }
        }
        if (nseen < 256) {
            seen[nseen++] = at;
        }
        std::fprintf(stderr, "[crash] integer division by zero at %p: R5900 result substituted\n", at);
        return;
    }
    if (logged < 5) {
        logged++;
        std::fprintf(stderr, "[crash] integer division by zero at %p: R5900 result substituted\n", at);
    }
}

#endif

#ifndef __EMSCRIPTEN__
// The registers, numbered, four a line: what the code was working on (game_heap_dump shows the
// game's memory they point to). ARM64: x0 to x30 and sp. x64: rax rbx rcx rdx rsi rdi rbp rsp r8 to r15.
static void print_registers(const unsigned long long* registers, int count)
{
    for (int i = 0; i < count; i++) {
        std::fprintf(stderr, "%s %2d=%016llx%s", i % 4 ? "" : "[crash] registers", i, registers[i], i % 4 == 3 || i == count - 1 ? "\n" : "");
    }
}
#endif

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <csignal>
#include <cwchar>

namespace ps2 {
int kernel_current_thread();
}

// "module+offset" for a code address, so frames in injected DLLs (overlays, capture
// hooks) are told apart from the game's own.
static void describe(const void* addr, char* out, size_t size)
{
    HMODULE mod = nullptr;
    char path[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            static_cast<LPCSTR>(addr), &mod) && mod) {
        GetModuleFileNameA(mod, path, sizeof(path));
    }
    const char* name = path;
    for (const char* c = path; *c; c++) {
        if (*c == '\\' || *c == '/') {
            name = c + 1;
        }
    }
    std::snprintf(out, size, "%p %s+0x%llx", addr, name,
        static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(addr) - reinterpret_cast<uintptr_t>(mod)));
}

static LONG WINAPI report(EXCEPTION_POINTERS* info)
{
    char where[MAX_PATH + 64];
    describe(info->ExceptionRecord->ExceptionAddress, where, sizeof(where));
    std::fprintf(stderr, "[crash] exception 0x%08lX at %s (fault address %p), EE thread %d\n",
        static_cast<unsigned long>(info->ExceptionRecord->ExceptionCode), where,
        info->ExceptionRecord->NumberParameters > 1 ? reinterpret_cast<void*>(info->ExceptionRecord->ExceptionInformation[1]) : nullptr,
        ps2::kernel_current_thread());
    std::fprintf(stderr, "[crash] host frame %ld, game frame %d\n", gHostFrame.load(), gSwapCount.load());
    std::fprintf(stderr, "[crash] imoq.exe loaded at %p\n", static_cast<void*>(GetModuleHandleW(nullptr)));
    CONTEXT ctx = *info->ContextRecord;
#if defined(__aarch64__)
    constexpr int count = 32;
    unsigned long long registers[count];
    for (int i = 0; i < 31; i++) {
        registers[i] = ctx.X[i];
    }
    registers[31] = ctx.Sp;
#else
    const unsigned long long registers[] = { ctx.Rax, ctx.Rbx, ctx.Rcx, ctx.Rdx, ctx.Rsi, ctx.Rdi, ctx.Rbp, ctx.Rsp, ctx.R8, ctx.R9, ctx.R10,
        ctx.R11, ctx.R12, ctx.R13, ctx.R14, ctx.R15 };
    constexpr int count = 16;
#endif
#if defined(__aarch64__)
    auto& pc = ctx.Pc;
    std::fprintf(stderr, "[crash] pc=%llx lr=%llx fp=%llx sp=%llx\n", pc, ctx.Lr, ctx.Fp, ctx.Sp);
#else
    auto& pc = ctx.Rip;
    std::fprintf(stderr, "[crash] rip=%llx rax=%llx rbx=%llx rcx=%llx rdx=%llx\n[crash] rsi=%llx rdi=%llx rbp=%llx rsp=%llx\n",
        ctx.Rip, ctx.Rax, ctx.Rbx, ctx.Rcx, ctx.Rdx, ctx.Rsi, ctx.Rdi, ctx.Rbp, ctx.Rsp);
#endif
    for (int index = 0; index < 48 && pc; index++) {
        describe(reinterpret_cast<void*>(pc), where, sizeof(where));
        std::fprintf(stderr, "[crash]   %s\n", where);
        DWORD64 image_base = 0;
        PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(pc, &image_base, nullptr);
        if (!fn) {
#if defined(__aarch64__)
            if (pc == ctx.Lr) {
                break;
            }
            pc = ctx.Lr;
#else
            pc = *reinterpret_cast<DWORD64*>(ctx.Rsp);
            ctx.Rsp += 8;
#endif
            continue;
        }
        void* handler_data = nullptr;
        DWORD64 frame = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, pc, fn, &ctx, &handler_data, &frame, nullptr);
    }
    print_registers(registers, count);
    std::fflush(stderr);
    imoq_game_heap_dump(registers, count);
    std::fflush(stderr);
    return EXCEPTION_CONTINUE_SEARCH;
}

// abort() (fatal asserts, std::terminate) raises SIGABRT instead of an exception.
static void report_abort(int)
{
    std::fprintf(stderr, "[crash] abort, EE thread %d\n", ps2::kernel_current_thread());
    void* frames[48];
    USHORT n = RtlCaptureStackBackTrace(0, 48, frames, nullptr);
    char where[MAX_PATH + 64];
    for (USHORT i = 0; i < n; i++) {
        describe(frames[i], where, sizeof(where));
        std::fprintf(stderr, "[crash]   %s\n", where);
    }
    std::fflush(stderr);
}

// Lets go of a console that is only the game's, so no empty window stays open beside it. What
// still points at it goes to NUL first: the closed handles' numbers may be used again for files.
// A redirected stdin or stdout stays.
static void drop_own_console()
{
    auto to_nul = [](DWORD which, FILE* stream, const wchar_t* mode) {
        HANDLE h = GetStdHandle(which);
        DWORD m;
        if (!h || h == INVALID_HANDLE_VALUE || GetConsoleMode(h, &m)) {
            _wfreopen(L"NUL", mode, stream);
        }
    };
    to_nul(STD_INPUT_HANDLE, stdin, L"r");
    to_nul(STD_OUTPUT_HANDLE, stdout, L"w");
    FreeConsole();
}

// Started from Explorer (or `start`), the console is the game's own (or there is none:
// port/imoq.manifest) and vanishes with it, taking any crash report along: send stderr to imoq.log
// next to the executable instead, and close the console.
static void log_to_file_without_parent_console()
{
    DWORD ids[2];
    if (GetConsoleProcessList(ids, 2) > 1 || std::getenv("IMOQ_NO_LOG_FILE")) {
        return; // run from a shell: keep printing there
    }
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH - 16) {
        return;
    }
    wchar_t* slash = path;
    for (wchar_t* c = path; *c; c++) {
        if (*c == L'\\' || *c == L'/') {
            slash = c + 1;
        }
    }
    wchar_t* const folder_end = slash;
    // IMOQ_LOG_NAME overrides the log filename.
    const char* name = std::getenv("IMOQ_LOG_NAME");
    if (name && *name && std::strlen(name) < static_cast<size_t>(path + MAX_PATH - slash) && !std::strpbrk(name, "\\/:")) {
        for (const char* c = name; *c; c++) {
            *slash++ = static_cast<wchar_t>(static_cast<unsigned char>(*c));
        }
        *slash = 0;
    }
    else {
        wcscpy(slash, L"imoq.log");
    }
    log_keep_last(path);
    if (_wfreopen(path, L"w", stderr)) {
        // ps2_log and crash reports flush explicitly. Unbuffered UCRT writes one byte at a time.
        std::setvbuf(stderr, nullptr, _IOFBF, 4096);
        wcscpy(folder_end, L"version.txt");
        log_file_opened(_wfopen(path, L"r"));
        drop_own_console();
    }
}

#if defined(__x86_64__)
static LONG WINAPI division_fixup(EXCEPTION_POINTERS* info)
{
    DWORD code = info->ExceptionRecord->ExceptionCode;
    if (code != EXCEPTION_INT_DIVIDE_BY_ZERO && code != EXCEPTION_INT_OVERFLOW) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    CONTEXT* ctx = info->ContextRecord;
    int len = emulate_r5900_division(reinterpret_cast<const uint8_t*>(ctx->Rip), &ctx->Rax, &ctx->Rdx);
    if (!len) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    note_division_fixup(reinterpret_cast<void*>(ctx->Rip));
    ctx->Rip += static_cast<DWORD64>(len);
    return EXCEPTION_CONTINUE_EXECUTION;
}
#endif

__attribute__((constructor(101))) static void install_crash_handler()
{
    log_to_file_without_parent_console();
#if defined(__x86_64__)
    AddVectoredExceptionHandler(1, division_fixup);
#endif
    SetUnhandledExceptionFilter(report);
    signal(SIGABRT, report_abort);
}

#elif defined(__EMSCRIPTEN__)
// The web build: a trap ends the run, and Node (or the browser) prints the wasm stack itself.
#else
#include <dirent.h>
#include <execinfo.h>
#include <signal.h>
#include <ucontext.h>
#include <sys/syscall.h>
#include <unistd.h>


static void print_backtrace()
{
    void* frames[64];
    int n = backtrace(frames, 64);
    backtrace_symbols_fd(frames, n, STDERR_FILENO);
}

// SIGUSR2: another thread asked for this thread's stack (see report()).
static void report_thread(int, siginfo_t*, void*)
{
    char line[64];
    int len = std::snprintf(line, sizeof(line), "[crash] --- thread %ld ---\n", static_cast<long>(syscall(SYS_gettid)));
    (void)!write(STDERR_FILENO, line, static_cast<size_t>(len));
    print_backtrace();
}

static void report(int sig, siginfo_t* info, void* context);

static void on_sigfpe(int sig, siginfo_t* info, void* context)
{
#if defined(__x86_64__)
    if (info->si_code == FPE_INTDIV || info->si_code == FPE_INTOVF) {
        greg_t* r = static_cast<ucontext_t*>(context)->uc_mcontext.gregs;
        uint64_t rax = static_cast<uint64_t>(r[REG_RAX]);
        uint64_t rdx = static_cast<uint64_t>(r[REG_RDX]);
        int len = emulate_r5900_division(reinterpret_cast<const uint8_t*>(r[REG_RIP]), &rax, &rdx);
        if (len) {
            note_division_fixup(reinterpret_cast<void*>(r[REG_RIP]));
            r[REG_RAX] = static_cast<greg_t>(rax);
            r[REG_RDX] = static_cast<greg_t>(rdx);
            r[REG_RIP] += len;
            return;
        }
    }
#endif
    report(sig, info, context);
}

static void report(int sig, siginfo_t* info, void* context)
{
    char line[256];
    int len = std::snprintf(line, sizeof(line), "[crash] signal %d, fault address %p, host frame %ld, game frame %d\n", sig, info->si_addr, gHostFrame.load(), gSwapCount.load());
    (void)!write(STDERR_FILENO, line, static_cast<size_t>(len));
#if defined(__x86_64__)
    if (context) {
        const greg_t* r = static_cast<ucontext_t*>(context)->uc_mcontext.gregs;
        len = std::snprintf(line, sizeof(line),
            "[crash] rip=%llx rax=%llx rbx=%llx rcx=%llx rdx=%llx\n[crash] rsi=%llx rdi=%llx rbp=%llx rsp=%llx\n",
            (unsigned long long)r[REG_RIP], (unsigned long long)r[REG_RAX], (unsigned long long)r[REG_RBX],
            (unsigned long long)r[REG_RCX], (unsigned long long)r[REG_RDX], (unsigned long long)r[REG_RSI],
            (unsigned long long)r[REG_RDI], (unsigned long long)r[REG_RBP], (unsigned long long)r[REG_RSP]);
        (void)!write(STDERR_FILENO, line, static_cast<size_t>(len));
    }
#elif defined(__aarch64__)
    if (context) {
        const auto& registers = static_cast<ucontext_t*>(context)->uc_mcontext;
        len = std::snprintf(line, sizeof(line), "[crash] pc=%llx lr=%llx fp=%llx sp=%llx\n", registers.pc, registers.regs[30], registers.regs[29], registers.sp);
        (void)!write(STDERR_FILENO, line, static_cast<size_t>(len));
    }
#endif
    print_backtrace();
    unsigned long long registers[32] = {};
    int count = 0;
#if defined(__x86_64__)
    if (context) {
        for (int r : { REG_RAX, REG_RBX, REG_RCX, REG_RDX, REG_RSI, REG_RDI, REG_RBP, REG_RSP, REG_R8, REG_R9, REG_R10, REG_R11, REG_R12, REG_R13, REG_R14, REG_R15 }) {
            registers[count++] = static_cast<unsigned long long>(static_cast<ucontext_t*>(context)->uc_mcontext.gregs[r]);
        }
    }
#elif defined(__aarch64__)
    if (context) {
        for (; count < 31; count++) {
            registers[count] = static_cast<ucontext_t*>(context)->uc_mcontext.regs[count];
        }
        registers[count++] = static_cast<ucontext_t*>(context)->uc_mcontext.sp;
    }
#endif
    print_registers(registers, count);
    imoq_game_heap_dump(registers, count); // the game's (port/ps2/game_hooks.h), if it has one
    if (sig == SIGABRT) {
        // An external abort (e.g. `timeout -s ABRT` on a hang): dump every thread's stack.
        long self = syscall(SYS_gettid);
        if (DIR* d = opendir("/proc/self/task")) {
            while (dirent* e = readdir(d)) {
                long tid = std::atol(e->d_name);
                if (tid > 0 && tid != self) {
                    syscall(SYS_tgkill, getpid(), tid, SIGUSR2);
                    usleep(100000);
                }
            }
            closedir(d);
        }
    }
    _exit(128 + sig);
}

// Not started from a terminal (the launcher, a file manager): the log, crash reports included, would
// go nowhere anyone sees; stderr goes to imoq.log next to the executable instead, as on Windows
// (IMOQ_LOG_NAME: another name; IMOQ_NO_LOG_FILE: keep it as it is).
#ifdef IMOQ_ANDROID_APP
void log_file_open_in(const char* folder)
{
    char path[4096];
    if (std::strlen(folder) > sizeof path - 64) {
        return;
    }
    std::strcpy(path, folder);
    char* name = path + std::strlen(path);
    std::strcpy(name, "imoq.log");
    log_keep_last(path);
    if (std::freopen(path, "w", stderr)) {
        std::strcpy(name, "version.txt");
        log_file_opened(std::fopen(path, "r"));
    }
}
#else
static void log_to_file_without_terminal()
{
    if (isatty(STDERR_FILENO) || std::getenv("IMOQ_NO_LOG_FILE")) {
        return;
    }
    char path[4096];
    ssize_t n = readlink("/proc/self/exe", path, sizeof(path) - 64);
    if (n <= 0) {
        return;
    }
    path[n] = 0;
    char* slash = std::strrchr(path, '/');
    slash = slash ? slash + 1 : path;
    const char* name = std::getenv("IMOQ_LOG_NAME");
    if (name && *name && std::strlen(name) < 60 && !std::strchr(name, '/')) {
        std::strcpy(slash, name);
    }
    else {
        std::strcpy(slash, "imoq.log");
    }
    log_keep_last(path);
    if (std::freopen(path, "w", stderr)) {
        std::strcpy(slash, "version.txt");
        log_file_opened(std::fopen(path, "r"));
    }
}
#endif

__attribute__((constructor(101))) static void install_crash_handler()
{
#ifndef IMOQ_ANDROID_APP
    log_to_file_without_terminal();
#endif
    // Its own stack, so stack overflows are reported too.
    static char alt_stack[64 * 1024];
    stack_t ss = {};
    ss.ss_sp = alt_stack;
    ss.ss_size = sizeof(alt_stack);
    sigaltstack(&ss, nullptr);

    struct sigaction sa = {};
    sa.sa_sigaction = report;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, nullptr);
    sigaction(SIGBUS, &sa, nullptr);
    sigaction(SIGILL, &sa, nullptr);
    struct sigaction sf = sa;
    sf.sa_sigaction = on_sigfpe;
    sigaction(SIGFPE, &sf, nullptr);
    sigaction(SIGABRT, &sa, nullptr);

    struct sigaction st = {};
    st.sa_sigaction = report_thread;
    st.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&st.sa_mask);
    sigaction(SIGUSR2, &st, nullptr);
}
#endif
