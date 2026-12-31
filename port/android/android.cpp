#include "android/android.h"

#include "log_file.h"
#include "ps2/zip.h"

#include <SDL3/SDL.h>
#include <jni.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

namespace host {

static std::string g_folder;
static bool g_from_store;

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

static std::string content_name(const char* address)
{
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (!env || !activity) {
        return {};
    }
    std::string name;
    jclass type = env->GetObjectClass(activity);
    jstring text = env->NewStringUTF(address);
    if (jmethodID ask = env->GetMethodID(type, "contentName", "(Ljava/lang/String;)Ljava/lang/String;"); ask && text) {
        auto said = static_cast<jstring>(env->CallObjectMethod(activity, ask, text));
        if (const char* s = !env->ExceptionCheck() && said ? env->GetStringUTFChars(said, nullptr) : nullptr) {
            name = s;
            env->ReleaseStringUTFChars(said, s);
        }
        env->DeleteLocalRef(said);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    env->DeleteLocalRef(text);
    env->DeleteLocalRef(type);
    env->DeleteLocalRef(activity);
    return name;
}

void android_start(int* argc, char** argv)
{
    ps2::g_open_content = open_content;
    ps2::g_content_name = content_name;
    const char* path = SDL_GetAndroidExternalStoragePath(); // Android/data/<package>/files: a computer sees it over USB
    if (!path || !*path) {
        path = SDL_GetAndroidInternalStoragePath();
    }
    g_folder = std::string(path ? path : "/") + "/";
    if (chdir(g_folder.c_str()) != 0) {
        SDL_Log("%s can't be opened", g_folder.c_str());
    }
    mkdir("mods", 0770); // (made by a computer's copying instead, the game couldn't update what's in it)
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
    // The package's version and its commit's time, beside the game as elsewhere (the log's first line, the
    // overlay, the update check).
    for (const char* name : { "version.txt", "built.txt" }) {
        size_t size = 0;
        if (void* text = SDL_LoadFile(name, &size)) { // (from the app's assets)
            if (std::FILE* f = std::fopen((g_folder + name).c_str(), "wb")) {
                std::fwrite(text, 1, size, f);
                std::fclose(f);
            }
            SDL_free(text);
        }
    }
    if (void* store = SDL_LoadFile("store.txt", nullptr)) {
        SDL_free(store);
        g_from_store = true;
    }
    log_file_open_in(g_folder.c_str());
}

bool android_from_store()
{
    return g_from_store;
}

const std::string& android_folder()
{
    return g_folder;
}

void android_open_url(const std::string& url, void (*failed)())
{
    struct Page {
        std::string url;
        void (*failed)();
    };
    auto* page = new Page { url, failed };
    auto open = [](void* p) {
        auto* page = static_cast<Page*>(p);
        if (!SDL_OpenURL(page->url.c_str())) {
            SDL_Log("no app opened %s", page->url.c_str());
            if (page->failed) {
                page->failed();
            }
        }
        delete page;
    };
    if (!SDL_RunOnMainThread(open, page, false)) {
        delete page;
        if (failed) {
            failed();
        }
    }
}

static void call(const char* name)
{
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (!env || !activity) {
        return;
    }
    jclass type = env->GetObjectClass(activity);
    if (jmethodID method = env->GetMethodID(type, name, "()V")) {
        env->CallVoidMethod(activity, method);
    }
    env->DeleteLocalRef(type);
    env->DeleteLocalRef(activity);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
}

void android_restart()
{
    call("restart");
}

void android_new_text()
{
    call("newText");
}

std::string android_download(const std::string& url, const std::string& out, size_t max_bytes, int max_seconds)
{
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv()); // (also makes this thread one of Java's)
    auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (!env || !activity) {
        return "the app is closing";
    }
    std::string why = "the download couldn't be started";
    jclass type = env->GetObjectClass(activity);
    jstring address = env->NewStringUTF(url.c_str());
    jstring path = env->NewStringUTF(out.c_str());
    jmethodID download = env->GetMethodID(type, "download", "(Ljava/lang/String;Ljava/lang/String;JI)Ljava/lang/String;");
    if (download && address && path) {
        auto said = static_cast<jstring>(env->CallObjectMethod(activity, download, address, path, static_cast<jlong>(max_bytes), static_cast<jint>(max_seconds)));
        if (const char* text = !env->ExceptionCheck() && said ? env->GetStringUTFChars(said, nullptr) : nullptr) {
            why = text;
            env->ReleaseStringUTFChars(said, text);
        }
        env->DeleteLocalRef(said);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    env->DeleteLocalRef(path);
    env->DeleteLocalRef(address);
    env->DeleteLocalRef(type);
    env->DeleteLocalRef(activity);
    return why;
}

} // namespace host
