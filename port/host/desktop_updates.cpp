// The desktop's Updates page (docs/desktop.md, milestone 6): its rows for the game's page
// (port/include/pc_desktop.h, dtmenu.cpp), forwarded from desktop_options.cpp; the updater's work
// is port/host/updater.cpp's.
#include "include/pc_desktop.h"

#include "host/config_file.h"
#include "host/updater.h"

#include <cstdio>
#include <string>

namespace {

using host::updater::Phase;

enum { kInstalled, kLatest, kNotes, kCheck, kDownload, kInstall, kAtStart, kRows };

void copy(char* dst, int size, const std::string& s)
{
    if (dst && size > 0) {
        std::snprintf(dst, static_cast<size_t>(size), "%s", s.c_str());
    }
}

std::string mb(uint64_t n)
{
    char b[32];
    std::snprintf(b, sizeof b, "%.1f MB", static_cast<double>(n) / 1e6);
    return b;
}

bool check_at_start()
{
    std::string v = host::config::get("update-check");
    return !(v == "false" || v == "off" || v == "no" || v == "0");
}

} // namespace

extern "C" int imoq_dt_updates_rows(void)
{
    return kRows;
}

extern "C" int imoq_dt_updates_kind(int i)
{
    return i == kAtStart ? PC_DT_CHOICE : i >= kCheck ? PC_DT_ACTION : PC_DT_INFO;
}

extern "C" void imoq_dt_updates_row(int i, char* label, int label_size, char* value, int value_size)
{
    host::updater::State s = host::updater::state();
    switch (i) {
    case kInstalled:
        copy(label, label_size, "Installed");
        copy(value, value_size, s.installed.empty() ? "a development build" : host::updater::short_version(s.installed));
        return;
    case kLatest: {
        copy(label, label_size, "Latest");
        std::string v;
        switch (s.phase) {
        case Phase::Idle: v = "not checked"; break;
        case Phase::Checking: v = "Checking..."; break;
        case Phase::UpToDate: v = "Up to date"; break;
        case Phase::Failed: v = s.error; break;
        default: v = host::updater::short_version(s.latest) + (s.phase == Phase::Installed ? " (installed)" : " (new)"); break;
        }
        copy(value, value_size, v.size() > 30 ? v.substr(0, 28) + ".." : v);
        return;
    }
    case kNotes: {
        copy(label, label_size, "What's new");
        std::string n = s.notes.substr(0, s.notes.find('\n'));
        bool newer = s.phase == Phase::Available || s.phase == Phase::Downloading || s.phase == Phase::Ready;
        copy(value, value_size, !newer || n.empty() ? "" : n.size() > 30 ? n.substr(0, 28) + ".." : n);
        return;
    }
    case kCheck:
        copy(label, label_size, "Check now");
        copy(value, value_size, "");
        return;
    case kDownload:
        copy(label, label_size, "Download");
        copy(value, value_size, s.phase == Phase::Downloading ? mb(s.got) + (s.size ? " of " + mb(s.size) : std::string())
                : s.phase == Phase::Ready ? "Downloaded"
                : s.phase == Phase::Available ? (s.size ? mb(s.size) : std::string())
                : "");
        return;
    case kInstall:
        copy(label, label_size, "Install and restart");
        copy(value, value_size, s.phase == Phase::Ready ? "Ready" : "");
        return;
    case kAtStart:
        copy(label, label_size, "Check at start");
        copy(value, value_size, check_at_start() ? "On" : "Off");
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
        if (s.phase != Phase::Available) {
            return 0;
        }
        host::updater::download();
        return 1;
    case kInstall:
        return s.phase == Phase::Ready && host::updater::install() ? 1 : 0;
    case kAtStart:
        return dir && host::config::set("update-check", check_at_start() ? "false" : "") ? 1 : 0;
    }
    return 0;
}

// The taskbar's start button pulses while an update waits (desktopMode.cpp).
extern "C" int imoq_dt_update_waiting(void)
{
    Phase p = host::updater::state().phase;
    return p == Phase::Available || p == Phase::Ready ? 1 : 0;
}
