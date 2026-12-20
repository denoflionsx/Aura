#include "android/android.h"

#include "log_file.h"
#include "ps2/zip.h"

#include <SDL3/SDL.h>
#include <jni.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

namespace host {

static std::string g_folder;

// A file chosen in Android's picker, opened by the activity (SDL's own opening doesn't survive a file
// the app may no longer read). Each call opens it anew, with a place of its own.
static std::FILE* open_content(const char* address)
{
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (!env || !activity) {
        return nullptr;
    }
    int fd = -1;
    jclass type = env->GetObjectClass(activity);
    jstring text = env->NewStringUTF(address);
    if (jmethodID open = env->GetMethodID(type, "openContent", "(Ljava/lang/String;)I"); open && text) {
        fd = env->CallIntMethod(activity, open, text);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        fd = -1;
    }
    env->DeleteLocalRef(text);
    env->DeleteLocalRef(type);
    env->DeleteLocalRef(activity);
    std::FILE* file = fd >= 0 ? fdopen(fd, "rb") : nullptr;
    if (!file && fd >= 0) {
        close(fd);
    }
    return file;
}

void android_start(int* argc, char** argv)
{
    ps2::g_open_content = open_content;
    const char* path = SDL_GetAndroidExternalStoragePath(); // Android/data/<package>/files: a computer sees it over USB
    if (!path || !*path) {
        path = SDL_GetAndroidInternalStoragePath();
    }
    g_folder = std::string(path ? path : "/") + "/";
    if (chdir(g_folder.c_str()) != 0) {
        SDL_Log("%s can't be opened", g_folder.c_str());
    }
    if (const char* cache = SDL_GetAndroidCachePath()) {
        setenv("TMPDIR", cache, 1);
    }
    int kept = 0;
    for (int i = 0; i < *argc; i++) {
        char* equals = std::strncmp(argv[i], "env:", 4) == 0 ? std::strchr(argv[i], '=') : nullptr;
        if (equals) {
            setenv(std::string(argv[i] + 4, equals).c_str(), equals + 1, 1);
        }
        else {
            argv[kept++] = argv[i];
        }
    }
    argv[kept] = nullptr;
    *argc = kept;
    // The package's version, beside the game as elsewhere (the log's first line, the overlay).
    size_t size = 0;
    if (void* version = SDL_LoadFile("version.txt", &size)) { // (from the app's assets)
        if (std::FILE* f = std::fopen((g_folder + "version.txt").c_str(), "wb")) {
            std::fwrite(version, 1, size, f);
            std::fclose(f);
        }
        SDL_free(version);
    }
    log_file_open_in(g_folder.c_str());
}

const std::string& android_folder()
{
    return g_folder;
}

void android_restart()
{
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (!env || !activity) {
        return;
    }
    jclass type = env->GetObjectClass(activity);
    if (jmethodID restart = env->GetMethodID(type, "restart", "()V")) {
        env->CallVoidMethod(activity, restart);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
}

} // namespace host
