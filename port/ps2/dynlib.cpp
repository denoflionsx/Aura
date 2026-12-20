#include "ps2/dynlib.h"

#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#ifdef IMOQ_ANDROID_APP
#include "android/android.h"
#endif

namespace ps2 {

std::string exe_dir()
{
#ifdef _WIN32
    std::wstring buffer(32768, L'\0');
    DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (!length || length >= buffer.size()) {
        return {};
    }
    buffer.resize(length);
    std::filesystem::path executable(buffer);
#elif defined(IMOQ_ANDROID_APP)
    return host::android_folder();
#else
    std::error_code error;
    auto executable = std::filesystem::read_symlink("/proc/self/exe", error);
    if (error) {
        return {};
    }
#endif
#ifndef IMOQ_ANDROID_APP
    return executable.remove_filename().u8string();
#endif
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
#ifdef IMOQ_ANDROID_APP
    std::string path = file; // (the app's libraries are found by name)
#else
    std::string path = exe_dir() + file;
#endif
    return dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
}

void* dynlib_symbol(void* lib, const char* name)
{
#ifdef _WIN32
    return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(lib), name));
#else
    return dlsym(lib, name);
#endif
}

} // namespace ps2
