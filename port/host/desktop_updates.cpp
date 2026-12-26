// The desktop's Updates page (docs/desktop.md, milestone 6): its rows for the game's page
// (port/include/pc_desktop.h, dtmenu.cpp), forwarded from desktop_options.cpp; the updater's work
// is port/host/updater.cpp's.
#include "include/pc_desktop.h"
#include "include/pc_loc.h"

#include "host/config_file.h"
#include "host/updater.h"

#include <cstdio>
#include <string>

namespace {

using host::updater::Phase;

#ifdef IMOQ_ANDROID_APP
enum { kInstalled, kLatest, kNotes, kCheck, kDownload, kAtStart, kRows, kInstall }; // (no install: Android's own does it)
#else
enum { kInstalled, kLatest, kNotes, kCheck, kDownload, kInstall, kAtStart, kRows };
#endif

void copy(char* dst, int size, const std::string& s)
{
    if (dst && size > 0) {
        std::snprintf(dst, static_cast<size_t>(size), "%s", s.c_str());
    }
}

std::string mb(uint64_t n)
{
    char b[32];
    std::snprintf(b, sizeof b, TRG("updates.mb", "%.1f MB"), static_cast<double>(n) / 1e6);
    return b;
}

} // namespace

extern "C" int imoq_dt_updates_rows(void)
{
    return kRows;
}

extern "C" int imoq_dt_updates_kind(int i)
{
    if (i == kInstall) { // (it restarts the game, perhaps from a field)
        return host::updater::state().phase == Phase::Ready ? PC_DT_CONFIRM : PC_DT_DISABLED;
    }
    return i == kAtStart ? PC_DT_CHOICE : i >= kCheck ? PC_DT_ACTION : PC_DT_INFO;
}

extern "C" void imoq_dt_updates_row(int i, char* label, int label_size, char* value, int value_size)
{
    host::updater::State s = host::updater::state();
    switch (i) {
    case kInstalled:
        copy(label, label_size, TRG("updates.installed", "Installed"));
        copy(value, value_size, s.installed.empty() ? TRG("updates.a_development_build", "a development build") : host::updater::short_version(s.installed));
        return;
    case kLatest: {
        copy(label, label_size, TRG("updates.latest", "Latest"));
        std::string v;
        switch (s.phase) {
        case Phase::Idle: v = TRG("updates.not_checked", "not checked"); break;
        case Phase::Checking: v = TRG("updates.checking", "Checking..."); break;
        case Phase::UpToDate: v = TRG("updates.up_to_date", "Up to date"); break;
        case Phase::Failed: v = s.error; break;
        default: v = PC_LocFormat(s.phase == Phase::Installed ? TRG("updates.version_installed", "{0} (installed)") : TRG("updates.new", "{0} (new)"), { host::updater::short_version(s.latest) }); break;
        }
        copy(value, value_size, v.size() > 30 ? v.substr(0, 28) + ".." : v);
        return;
    }
    case kNotes: {
        copy(label, label_size, TRG("updates.whats_new", "What's new"));
        std::string n = s.notes.substr(0, s.notes.find('\n'));
        bool newer = s.phase == Phase::Available || s.phase == Phase::Downloading || s.phase == Phase::Ready;
        copy(value, value_size, !newer || n.empty() ? "" : n.size() > 30 ? n.substr(0, 28) + ".." : n);
        return;
    }
    case kCheck:
        copy(label, label_size, TRG("updates.check_now", "Check now"));
        copy(value, value_size, "");
        return;
    case kDownload:
        if (host::updater::From_Store()) {
            copy(label, label_size, "Google Play"); // (its page there: Play updates the app)
            copy(value, value_size, "");
            return;
        }
        copy(label, label_size, TRG("updates.download", "Download"));
        copy(value, value_size, s.phase == Phase::Downloading ? (s.size ? PC_LocFormat(TRG("updates.of", "{0} of {1}"), { mb(s.got), mb(s.size) }) : mb(s.got))
                : s.phase == Phase::Ready ? std::string(TRG("updates.downloaded", "Downloaded"))
                : s.phase == Phase::Available ? (s.size ? mb(s.size) : std::string())
                : "");
        return;
    case kInstall:
        copy(label, label_size, TRG("updates.install_and_restart", "Install and restart"));
        copy(value, value_size, s.phase == Phase::Ready ? TRG("updates.ready", "Ready") : "");
        return;
    case kAtStart:
        copy(label, label_size, TRG("updates.check_at_start", "Check at start"));
        copy(value, value_size, host::updater::Check_At_Start() ? TRG("updates.on", "On") : TRG("updates.off", "Off"));
        return;
    }
    copy(label, label_size, "");
    copy(value, value_size, "");
}

extern "C" int imoq_dt_updates_step(int i, int dir)
{
    host::updater::State s = host::updater::state();
    switch (i) {
    case kCheck:
        host::updater::check();
        return 1;
    case kDownload:
        if (s.phase != Phase::Available && !host::updater::From_Store()) {
            return 0;
        }
        host::updater::download();
        return 1;
    case kInstall:
        return s.phase == Phase::Ready && host::updater::install() ? 1 : 0;
    case kAtStart:
        return dir && !host::updater::From_Store() && host::config::set("update-check", host::updater::Check_At_Start() ? "false" : "") ? 1 : 0;
    }
    return 0;
}

// The taskbar's start button pulses while an update waits (desktopMode.cpp).
extern "C" int imoq_dt_update_waiting(void)
{
    Phase p = host::updater::state().phase;
    return p == Phase::Available || p == Phase::Ready ? 1 : 0;
}
