#include "ps2/dynlib.h"

#include <string>

#ifdef _WIN32
// windows.h would clash with the EE kernel names elsewhere in the port; declare only these.
extern "C" __declspec(dllimport) void* __stdcall LoadLibraryA(const char* name);
extern "C" __declspec(dllimport) void* __stdcall GetProcAddress(void* module, const char* name);
extern "C" __declspec(dllimport) unsigned long __stdcall GetModuleFileNameA(void* module, char* name, unsigned long size);
#else
#include <dlfcn.h>
#include <unistd.h>
#endif

namespace ps2 {

std::string exe_dir()
{
    char exe[4096];
#ifdef _WIN32
    unsigned long n = GetModuleFileNameA(nullptr, exe, sizeof(exe));
    if (n == 0 || n >= sizeof(exe)) {
        return "";
    }
    std::string path(exe, n);
    size_t slash = path.find_last_of("\\/");
#else
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n <= 0) {
        return "";
    }
    std::string path(exe, static_cast<size_t>(n));
    size_t slash = path.rfind('/');
#endif
    return slash == std::string::npos ? "" : path.substr(0, slash + 1);
}

const char* dynlib_file(const char* base)
{
    static thread_local std::string name;
#ifdef _WIN32
    name = std::string(base) + ".dll";
#else
    name = "lib" + std::string(base) + ".so";
#endif
    return name.c_str();
}

void* dynlib_open(const char* base)
{
    std::string file = dynlib_file(base);
#ifdef _WIN32
    return LoadLibraryA(file.c_str()); // the executable's directory is searched first
#else
    char exe[4096];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    std::string path = file;
    if (n > 0) {
        exe[n] = 0;
        std::string dir(exe);
        size_t slash = dir.rfind('/');
        if (slash != std::string::npos) {
            path = dir.substr(0, slash + 1) + file;
        }
    }
    return dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
}

void* dynlib_symbol(void* lib, const char* name)
{
#ifdef _WIN32
    return GetProcAddress(lib, name);
#else
    return dlsym(lib, name);
#endif
}

} // namespace ps2
