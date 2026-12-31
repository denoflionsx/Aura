// Debug overlay, Graphics & Display settings, DPI-aware ImGui scaling, and Drag-and-Drop HUD Editor.
#include "include/pc_frames.h"
#include "include/pc_desktop.h"
#include "host/debug_overlay.h"
#include "host/touch.h"
#include "host/mod_install.h"
#include "host/mod_link.h"
#include "host/mod_updates.h"
#include "ps2/auto_attack.h"
#include "include/pc_loc.h"
#include "include/pc_unifont.h"
#include "ps2/loc.h"
#include "host/overlay_online.h"
#include "host/artwork.h"
#include "host/config_file.h"

#include "host/input.h"
#include "host/software_keyboard.h"
#include "host/settings.h"
#include "host/updater.h"
#include "net/looks.h"
#include "net/online.h"
#include "ps2/text_input.h"
#include "ps2/dynlib.h"
#include "host/graphics_options.h"
#include "host/aura.h"
#ifdef IMOQ_UI_MODS
#include "host/ui_mods.h"
#endif
#include "ps2/game_hooks.h"
#include "ps2/gs.h"
#include "ps2/perf.h"
#include "ps2/ps2.h"
#include "ps2/ui_state_host.h"
#include "ps2/ps2_log.h"
#include "ps2/status.h"
#include "ps2/vu.h"
#include "include/pc_hud.h"
#include "host/host.h"
#include "include/pc_timestep.h"
#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#include "assets/language.h"
#include "ps2/zip.h"
#endif
#ifdef IMOQ_VULKAN
#include "vk/vk_renderer.h"
#endif

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#ifdef IMOQ_VULKAN
#ifndef IMGUI_IMPL_VULKAN_USE_VOLK
#define IMGUI_IMPL_VULKAN_USE_VOLK
#endif
#include <imgui_impl_vulkan.h>
#endif

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#endif

#include <algorithm>
#include <functional>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <thread>
#include <vector>

#ifndef _WIN32
extern char** environ; // (the options in effect, for the report)
#endif

extern "C" float PC_Widescreen2DScale(void);

namespace host::overlay {

using namespace online_ui; // (the online windows: overlay_online.cpp)

namespace {

using Clock = std::chrono::steady_clock;

SDL_Window* g_window = nullptr;
SDL_Renderer* g_renderer = nullptr;
void (*g_modal)() = nullptr; // a host screen drawn in the frame (set_modal)
unsigned g_fonts_gen = 0; // font atlas rebuilds (fonts_generation)
#ifdef IMOQ_VULKAN
vk::Renderer* g_vk = nullptr;
ImGuiContext* sShaderProgress = nullptr;
#endif

bool g_ready = false, g_drawn = false;
bool g_menu_visible = false, g_visible = false, g_graphics_visible = false;
bool sControllerMenu = false;
bool sFocusToolbar = false;
bool g_controls_visible = false, g_party_visible = false, g_warp_visible = false, g_mods_visible = false;
std::string g_busy;
Clock::time_point g_busy_since;
bool g_showing = false;        // some overlay window was drawn last frame (mouse_wanted)
int g_confirm = 0;             // asking to confirm: 1 restart, 2 quit (issue #12)

ImGuiStyle g_base_style;
float g_applied_scale = 0.0f, g_applied_density = 0.0f;
bool g_dpi_dirty = true;
const unsigned char* g_applied_font = nullptr;

double process_ram_mib()
{
    // (asked at most twice a second: the Performance window shows it every frame)
    static Clock::time_point at {};
    static double mib = 0.0;
    auto now = Clock::now();
    if (at != Clock::time_point {} && now - at < std::chrono::milliseconds(500)) return mib;
    at = now;
    mib = 0.0;
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pmc {};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) mib = pmc.WorkingSetSize / (1024.0 * 1024.0);
#elif defined(__linux__)
    if (std::FILE* f = std::fopen("/proc/self/statm", "r")) {
        long pages = 0, rss = 0;
        bool ok = std::fscanf(f, "%ld %ld", &pages, &rss) == 2;
        std::fclose(f);
        if (ok) mib = rss * 4096.0 / (1024.0 * 1024.0);
    }
#endif
    return mib;
}

void apply_dpi_and_scale()
{
    if (!g_ready || !g_window) return;
    float ds = SDL_GetWindowDisplayScale(g_window);
    if (ds < 0.5f || ds > 8.0f) ds = 1.0f;
    float pd = SDL_GetWindowPixelDensity(g_window);
    if (pd < 0.5f || pd > 8.0f) pd = 1.0f;

    const auto& lang = PC_LocFont();
    float total = std::clamp((ds / pd) * settings::get().imgui_scale, 0.5f, 4.0f);
    if (!g_dpi_dirty && std::fabs(total - g_applied_scale) < 0.01f && std::fabs(pd - g_applied_density) < 0.01f && g_applied_font == lang.data()) return;

    ImGuiIO& io = ImGui::GetIO();
    ImGui::GetStyle() = g_base_style;
    ImGui::GetStyle().ScaleAllSizes(total);
#ifdef __ANDROID__
    ImGui::GetStyle().ScrollbarSize *= 1.8f; // (for fingers)
    ImGui::GetStyle().FramePadding.y *= 2.2f;
    ImGui::GetStyle().TouchExtraPadding = ImVec2(4.0f * total, 4.0f * total);
#endif
    io.Fonts->Clear();
    g_fonts_gen++; // (UI mods' fonts are gone with it)
    ImFontConfig cfg;
    cfg.SizePixels = std::round(13.0f * total * pd);
    cfg.OversampleH = cfg.OversampleV = 2;
#if IMGUI_VERSION_NUM >= 19200
    ImGui::GetStyle().FontSizeBase = cfg.SizePixels;
    ImGui::GetStyle().FontScaleMain = 1.0f / pd;
    io.DisplayFramebufferScale = ImVec2(pd, pd);
#endif
    if (cfg.SizePixels >= 15.0f) {
        io.Fonts->AddFontDefaultVector(&cfg);
    }
    else {
        io.Fonts->AddFontDefaultBitmap(&cfg);
    }
    cfg.MergeMode = true;
    cfg.FontDataOwnedByAtlas = false;
    if (!lang.empty()) {
        io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(lang.data()), static_cast<int>(lang.size()), cfg.SizePixels, &cfg);
    }
    io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(imoq_unifont), static_cast<int>(imoq_unifont_size), cfg.SizePixels, &cfg);
    g_applied_font = lang.data();
#if IMGUI_VERSION_NUM < 19200
    io.FontGlobalScale = 1.0f / pd;
    io.Fonts->Build();
#ifdef IMOQ_VULKAN
    if (g_vk && g_vk->valid()) { vkDeviceWaitIdle(g_vk->context().device()); ImGui_ImplVulkan_CreateFontsTexture(); }
#endif
    if (g_renderer) { ImGui_ImplSDLRenderer3_DestroyFontsTexture(); ImGui_ImplSDLRenderer3_CreateFontsTexture(); }
#endif
    g_applied_scale = total;
    g_applied_density = pd;
    g_dpi_dirty = false;
}

struct Snapshot {
    Clock::time_point t;
    uint64_t game_frames, host_frames, ee_dma_wait_ns, ee_vsync_wait_ns, dma_busy_ns, raster_busy_ns;
    float frame_ms;
};
struct Rates {
    double secs = 0, host_fps = 0, game_fps = 0, frame_ms_avg = 0, frame_ms_max = 0;
    double ee_dma_wait_ms = 0, ee_vsync_wait_ms = 0, dma_busy_ms = 0, dma_busy_pct = 0, raster_busy_pct = 0;
    int raster_threads = 0;
    bool cpu_raster = true;
};

constexpr int kHistory = 300;
std::deque<Snapshot> g_window_hist;
std::deque<float> g_frame_ms, g_game_fps;
Clock::time_point g_last_frame;
Rates g_rates;

void push_hist(std::deque<float>& d, float v) { d.push_back(v); if (d.size() > kHistory) d.pop_front(); }

Snapshot take(float frame_ms)
{
    const auto& c = ps2::perf::counters();
    auto r = [](const std::atomic<uint64_t>& a) { return a.load(std::memory_order_relaxed); };
    return { Clock::now(), r(c.game_frames), static_cast<uint64_t>(gHostFrame.load()),
        r(c.ee_dma_wait_ns), r(c.ee_vsync_wait_ns), r(c.dma_busy_ns), r(c.raster_busy_ns), frame_ms };
}

Rates compute(const std::deque<Snapshot>& hist)
{
    Rates r;
    if (hist.size() < 2) return r;
    const Snapshot& a = hist.front();
    const Snapshot& b = hist.back();
    r.secs = std::chrono::duration<double>(b.t - a.t).count();
    if (r.secs <= 0) return r;
    double games = static_cast<double>(b.game_frames - a.game_frames), per = games > 0 ? 1.0 / games : 0.0;
    double hosts = static_cast<double>(b.host_frames - a.host_frames);
    auto ms = [](uint64_t ns) { return ns / 1e6; };
    r.game_fps = games / r.secs;
    r.host_fps = hosts / r.secs;
    r.ee_dma_wait_ms = ms(b.ee_dma_wait_ns - a.ee_dma_wait_ns) * per;
    r.ee_vsync_wait_ms = ms(b.ee_vsync_wait_ns - a.ee_vsync_wait_ns) * per;
    r.dma_busy_ms = ms(b.dma_busy_ns - a.dma_busy_ns) * per;
    r.dma_busy_pct = 100.0 * ms(b.dma_busy_ns - a.dma_busy_ns) / (r.secs * 1000.0);
    r.raster_threads = ps2::perf::counters().raster_threads.load();
    if (r.raster_threads > 0) r.raster_busy_pct = 100.0 * ms(b.raster_busy_ns - a.raster_busy_ns) / (r.secs * 1000.0 * r.raster_threads);
#ifdef IMOQ_VULKAN
    r.cpu_raster = !g_vk;
#endif
    double total = 0; int n = 0;
    for (size_t i = 1; i < hist.size(); ++i, ++n) {
        total += hist[i].frame_ms;
        r.frame_ms_max = std::max<double>(r.frame_ms_max, hist[i].frame_ms);
    }
    r.frame_ms_avg = n ? total / n : 0;
    return r;
}

// The rest of the report: what was running and where (a slow spot's report says which spot).
// The build, the options in effect (every IMOQ_ setting: the renderer, its scale, interpolation,
// debugging switches), the scene from the game (scene_report.cpp: the place, the keywords, the
// party, the loaded files), the online session and the mods and looks.
std::string report_context()
{
    std::string out;
    {
        std::string version;
        std::FILE* f = std::fopen((std::filesystem::u8path(ps2::exe_dir()) / "version.txt").string().c_str(), "rb");
        if (f) {
            char v[96] = {};
            std::fgets(v, sizeof v, f);
            std::fclose(f);
            version = v;
            while (!version.empty() && (version.back() == '\n' || version.back() == '\r')) {
                version.pop_back();
            }
        }
        out += "Build: " + (version.empty() ? std::string("a development build (no version.txt)") : version.substr(0, 12)) + "\n";
    }
    std::vector<std::string> opts;
#ifdef _WIN32
    char** env = _environ;
#else
    char** env = environ;
#endif
    for (char** e = env; e && *e; e++) {
        if (std::strncmp(*e, "IMOQ_", 5) == 0 && std::strncmp(*e, "IMOQ_CONFIG_PATH=", 17) != 0) {
            opts.push_back(*e + 5);
        }
    }
    std::sort(opts.begin(), opts.end());
    out += "Options:";
    for (const std::string& o : opts) {
        out += " " + o;
    }
    out += opts.empty() ? " defaults\n" : "\n";
    static char scene[6144];
    imoq_scene_report(scene, sizeof scene);
    out += scene;
    online::Status st = online::status();
    if (st.active) {
        out += std::string("Online: ") + (st.own_server ? "hosting" : st.connected ? "joined" : "joining") + (st.failed.empty() ? "" : " (ended: " + st.failed + ")") + "; " +
            std::to_string(st.peers.size()) + " other(s):";
        for (const net::PeerInfo& p : st.peers) {
            out += " " + std::to_string(p.id) + " " + p.name + (p.rtt_ms >= 0 ? " " + std::to_string(p.rtt_ms) + " ms" : "") + ";";
        }
        online::Party pt = online::party();
        out += pt.in ? " in a party of " + std::to_string(pt.members.size()) + (pt.leading ? ", leading" : "") + ", led by player " + std::to_string(pt.leader) : " no party";
        out += ", field owner " + std::to_string(online::field_owner()); // (a dedicated server's instance, or the party's)
        out += "\n";
        online::looks::View lv = online::looks::view();
        for (const online::looks::PeerView& p : lv.peers) {
            out += "  player " + std::to_string(p.peer) + "'s look: " + (p.body.empty() ? "-" : p.body) + "; portrait: " + (p.portrait.empty() ? "-" : p.portrait) + "; voice: " + (p.voice.empty() ? "-" : p.voice) + "\n";
        }
    }
    else {
        out += "Online: no session\n";
    }
    std::vector<std::string> mods = assets::mods_loaded();
    out += "Mods:";
    for (const std::string& m : mods) {
        out += " " + m + ";";
    }
    out += mods.empty() ? " none\n" : "\n";
    return out;
}

std::string report(const Rates& r)
{
    char buf[2048];
    int n = std::snprintf(buf, sizeof(buf),
        "IMOQ performance (last %.1f s, host frame %ld)\nDisplay: %.1f fps, frame time avg %.1f ms, max %.1f ms\nGame: %.1f fps; Process RAM: %.1f MiB\n",
        r.secs, gHostFrame.load(), r.host_fps, r.frame_ms_avg, r.frame_ms_max, r.game_fps, process_ram_mib());
#ifdef IMOQ_VULKAN
    if (g_vk && g_vk->valid()) {
        auto st = g_vk->stats();
        auto mem = g_vk->memory_telemetry();
        std::snprintf(buf + n, sizeof(buf) - n,
            "Vulkan GPU: %s | Render %ux%u (%dx MSAA) -> Swapchain %ux%u\n"
            "Draws: %u (static %u, skinned %u, shadows %u, UI %u) | Cache: %zu static, %zu skinned, %zu tex\n"
            "VRAM: %.1f MiB used / %.1f MiB budget (VMA alloc %.1f MiB)\n",
            st.gpu_name.c_str(), st.render_w, st.render_h, st.msaa_samples, st.swap_w, st.swap_h,
            st.draw_calls, st.static_draws, st.skinned_draws, st.shadow_draws, st.ui_draws,
            st.cached_static_meshes, st.cached_skinned_meshes, st.cached_textures,
            mem.device_used_bytes / (1024.0 * 1024.0), mem.device_budget_bytes / (1024.0 * 1024.0),
            mem.vma_allocated_bytes / (1024.0 * 1024.0));
    }
#endif
    return std::string(buf) + report_context();
}

void plot(const char* label, const std::deque<float>& d, float lo, float hi, const char* overlay)
{
    float v[kHistory];
    int n = static_cast<int>(d.size());
    for (int i = 0; i < n; i++) v[i] = d[static_cast<size_t>(i)];
    ImGui::PlotLines(label, v, n, 0, overlay, lo, hi, ImVec2(0, px(50)));
}

struct CoopLabel { const char* text = nullptr; ImVec4 color {}; };

CoopLabel coop_label()
{
    static unsigned last_seq = 0;
    static Clock::time_point last_change;
    if (!ps2::coop()) return {};
    const char* name = nullptr; unsigned seq = 0;
    int st = imoq_coop_status(&name, &seq);
    Clock::time_point now = Clock::now();
    if (seq != last_seq) { last_seq = seq; last_change = now; }
    if (!st || now - last_change > std::chrono::milliseconds(500)) return {};
    static char buf[96];
    const char* who = (name && *name) ? name : "Party member";
    static const char* const kFmt[] = { "P2: %s", "AI: %s  (no player 2 controller)", "AI: %s  (returning to Kite)", "AI: %s  (P2: press any button)" };
    static const ImVec4 kCol[] = { { 0.45f, 1, 0.55f, 1 }, { 1, 0.55f, 0.4f, 1 }, { 1, 0.85f, 0.35f, 1 }, { 0.75f, 0.75f, 0.75f, 1 } };
    int idx = (st >= 1 && st <= 3) ? st : 0;
    std::snprintf(buf, sizeof(buf), kFmt[idx], who);
    return { buf, kCol[idx] };
}

// The top left corner (the party's panels are along the bottom); returns where it ends, for the chat.
float draw_coop_label(const CoopLabel& l)
{
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    float m = vp->Size.y * 0.02f;
    float bottom = 0.0f;
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + m, vp->Pos.y + m), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.45f);
    if (ImGui::Begin("##coop", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs
            | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav)) {
        ImGui::TextColored(l.color, "%s", l.text);
        bottom = ImGui::GetWindowPos().y + ImGui::GetWindowSize().y;
    }
    ImGui::End();
    return bottom;
}

void draw_hud_layout_editor()
{
    RenderSettings s = settings::get();
    if (!s.hud_edit_mode) return;

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    float vw = std::max(1.0f, vp->Size.x), vh = std::max(1.0f, vp->Size.y), win_a = vw / vh;
    float content_a = (ps2::fixed_aspect_now() || s.aspect_mode == AspectMode::Ratio4x3) ? (4.0f / 3.0f)
        : (s.aspect_mode == AspectMode::Ratio16x9) ? (16.0f / 9.0f) : std::clamp(win_a, 4.0f / 3.0f, 4.0f);
    float cw = vw, ch = vh, cx = vp->Pos.x, cy = vp->Pos.y;
    if (win_a > content_a + 0.001f) { cw = vh * content_a; cx = vp->Pos.x + (vw - cw) * 0.5f; }
    else if (win_a < content_a - 0.001f) { ch = vw / content_a; cy = vp->Pos.y + (vh - ch) * 0.5f; }

    bool changed = false;
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vw * 0.5f, vp->Pos.y + 36.0f), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.90f);
    if (ImGui::Begin("##hud_edit_bar", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        if (sControllerMenu || (aura::Active() && input::last_device() == "pad")) {
            auto position = [&](const char* label, float& x, float& y) {
                float offset[] = { x, y };
                ImGui::SetNextItemWidth(px(200));
                if (ImGui::SliderFloat2(label, offset, -1.0f, 1.0f, "%.2f")) {
                    x = offset[0];
                    y = offset[1];
                    changed = true;
                }
            };
            position(TR("overlay.minimap_position", "Minimap position"), s.hud_minimap_dx, s.hud_minimap_dy);
            position(TR("overlay.party_position", "Party position"), s.hud_party_dx, s.hud_party_dy);
        }
        else {
            ImGui::TextUnformatted(TR("overlay.drag_to_move_drag_a_corner", "Drag to move. Drag a corner or scroll to resize."));
        }
        ImGui::SetNextItemWidth(110.0f); changed |= ImGui::SliderFloat(TR("overlay.minimap", "Minimap##hud_ms"), &s.hud_minimap_scale, 0.4f, 1.5f, "%.2fx");
        ImGui::SameLine(); ImGui::SetNextItemWidth(110.0f); changed |= ImGui::SliderFloat(TR("overlay.party", "Party##hud_ps"), &s.hud_party_scale, 0.4f, 1.5f, "%.2fx");
        ImGui::SameLine(); if (ImGui::Button(TR("overlay.reset", "Reset"))) { settings::reset_hud_layout(s); changed = true; }
        ImGui::SameLine();
        const bool back = aura::Active() && !ImGui::IsAnyItemActive() &&
            (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false));
        if (ImGui::Button(TR("overlay.done", "Done")) || back) {
            s.hud_edit_mode = false;
            changed = true;
        }
    }
    ImGui::End();

    settings::HudMetrics hm = settings::get_hud_metrics();
    float wide = PC_Widescreen2DScale();
    bool anchor = s.hud_anchor_edges;
    static int s_drag_widget = 0, s_drag_mode = 0; // 0=none, 1=move, 2=BR, 3=BL, 4=TR
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) s_drag_widget = s_drag_mode = 0;

    auto widget_box = [&](int id, const char* label, float uw, float uh, float ax, float ay, bool anchor_r, bool anchor_b,
                          float& dx, float& dy, float& wscale) {
        auto rect = [&](float ws, float& bx, float& by, float& cur_w, float& cur_h, float& x0, float& y0) {
            float eff = std::clamp(s.hud_scale * ws, 0.4f, 1.5f);
            cur_w = std::min(1.0f, uw * eff); cur_h = std::min(1.0f, uh * eff);
            bx = anchor_r ? (ax - cur_w) : ax; by = anchor_b ? (ay - cur_h) : ay;
            x0 = std::clamp(bx + dx, 0.0f, std::max(0.0f, 1.0f - cur_w));
            y0 = std::clamp(by + dy, 0.0f, std::max(0.0f, 1.0f - cur_h));
        };
        auto apply_scale = [&](float next) {
            next = std::clamp(next, 0.4f, 1.5f);
            if (std::fabs(next - wscale) <= 1e-5f) return;
            wscale = next;
            float nbx, nby, ncw, nch, nx0, ny0;
            rect(wscale, nbx, nby, ncw, nch, nx0, ny0);
            dx = std::clamp(nx0 - nbx, -1.0f, 1.0f);
            dy = std::clamp(ny0 - nby, -1.0f, 1.0f);
            changed = true;
        };

        float bx, by, cur_w, cur_h, x0, y0;
        rect(wscale, bx, by, cur_w, cur_h, x0, y0);
        float x = cx + x0 * cw, y = cy + y0 * ch, w = cur_w * cw, h = cur_h * ch;

        ImGui::SetNextWindowPos(ImVec2(x, y), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.24f);
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.25f, 0.90f, 1.0f, 0.98f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(16.0f, 16.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.0f, 4.0f));
        ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove
            | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse
            | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing;

        char wid[32]; std::snprintf(wid, sizeof(wid), "##hud_proxy_%d", id);
        if (ImGui::Begin(wid, nullptr, flags)) {
            ImGui::Text("%s (%.0f%%)", label, std::clamp(s.hud_scale * wscale, 0.4f, 1.5f) * 100.0f);
            ImVec2 mp = ImGui::GetIO().MousePos;
            float hit = std::clamp(std::min(w, h) * 0.25f, 16.0f, 28.0f), grip = std::clamp(std::min(w, h) * 0.18f, 12.0f, 20.0f);
            bool hov = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
            bool br = mp.x >= x + w - hit && mp.x <= x + w + 4 && mp.y >= y + h - hit && mp.y <= y + h + 4;
            bool bl = !anchor_b && mp.x >= x - 4 && mp.x <= x + hit && mp.y >= y + h - hit && mp.y <= y + h + 4;
            bool tr = anchor_b && mp.x >= x + w - hit && mp.x <= x + w + 4 && mp.y >= y - 4 && mp.y <= y + hit;

            auto grip_col = [&](bool hot, int m) { return (hot || (s_drag_widget == id && s_drag_mode == m)) ? IM_COL32(255, 230, 80, 240) : IM_COL32(80, 225, 255, 210); };
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddTriangleFilled(ImVec2(x + w, y + h - grip), ImVec2(x + w, y + h), ImVec2(x + w - grip, y + h), grip_col(br, 2));
            if (!anchor_b) dl->AddTriangleFilled(ImVec2(x, y + h - grip), ImVec2(x, y + h), ImVec2(x + grip, y + h), grip_col(bl, 3));
            else dl->AddTriangleFilled(ImVec2(x + w - grip, y), ImVec2(x + w, y), ImVec2(x + w, y + grip), grip_col(tr, 4));

            if (hov || s_drag_widget == id) {
                int cm = (s_drag_widget == id) ? s_drag_mode : (br ? 2 : bl ? 3 : tr ? 4 : 1);
                ImGui::SetMouseCursor(cm == 2 ? ImGuiMouseCursor_ResizeNWSE : (cm >= 3 ? ImGuiMouseCursor_ResizeNESW : ImGuiMouseCursor_ResizeAll));
            }
            if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) { s_drag_widget = id; s_drag_mode = br ? 2 : bl ? 3 : tr ? 4 : 1; }
            if (s_drag_widget == id && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f)) {
                ImVec2 d = ImGui::GetIO().MouseDelta;
                if (s_drag_mode >= 2) {
                    float sdx = (s_drag_mode == 3) ? -d.x : d.x, sdy = (s_drag_mode == 4) ? -d.y : d.y;
                    apply_scale(wscale + (sdx + sdy) / std::max(80.0f, (uw * cw + uh * ch) * s.hud_scale));
                } else if (s_drag_mode == 1) {
                    float nx0 = std::clamp(x0 + d.x / cw, 0.0f, std::max(0.0f, 1.0f - cur_w));
                    float ny0 = std::clamp(y0 + d.y / ch, 0.0f, std::max(0.0f, 1.0f - cur_h));
                    dx = std::clamp(nx0 - bx, -1.0f, 1.0f); dy = std::clamp(ny0 - by, -1.0f, 1.0f);
                    changed = true;
                }
            }
            if (hov && std::fabs(ImGui::GetIO().MouseWheel) > 0.01f) apply_scale(wscale + ImGui::GetIO().MouseWheel * 0.05f);
        }
        ImGui::End();
        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor();
    };

    float map_r = (hm.map_x + hm.map_w) / 512.0f;
    widget_box(1, TR("overlay.minimap", "Minimap"), (hm.map_w / 512.0f) * wide, hm.map_h / 384.0f,
        (anchor && wide != 1.0f) ? map_r : (0.5f + (map_r - 0.5f) * wide), hm.map_y / 384.0f, true, false,
        s.hud_minimap_dx, s.hud_minimap_dy, s.hud_minimap_scale);
    widget_box(2, TR("overlay.party", "Party"), std::min(1.0f, hm.party_count * 170.0f / 512.0f) * wide, 96.0f / 448.0f,
        (anchor && wide != 1.0f) ? 0.0f : (0.5f - 0.5f * wide), 1.0f, false, true,
        s.hud_party_dx, s.hud_party_dy, s.hud_party_scale);

    if (changed) {
        settings::set(s);
        if (!s.hud_edit_mode) {
            settings::save();
        }
    }
}

bool Edit_Graphics_Row(const settings::GraphicsRow& row, RenderSettings& current)
{
    using Row = settings::GraphicsRow;
    const int initial = row.Read(current);
    int value = initial;
    if (row.Kind == Row::Toggle) {
        bool on = initial != 0;
        ImGui::Checkbox(PC_LocGameToUi(row.Text(current)).append("###toggle").c_str(), &on);
        value = on;
    }
    else if (!row.Names.empty()) {
        if (!ImGui::BeginCombo("##choice", PC_LocGameToUi(row.Text(current)).c_str())) {
            return false;
        }
        for (int choice = 0; choice < static_cast<int>(row.Names.size()); ++choice) {
            ImGui::BeginDisabled(!row.Allows(current, choice));
            if (ImGui::Selectable(PC_LocGameToUi(PC_LocGameText(row.Names[choice])).c_str(), choice == initial)) {
                value = choice;
            }
            if (choice == initial) {
                ImGui::SetItemDefaultFocus();
            }
            ImGui::EndDisabled();
        }
        ImGui::EndCombo();
    }
    else if (row.Kind == Row::Percent) {
        ImGui::SliderInt("##percent", &value, row.Min, row.Max, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    }
    else if (row.Kind == Row::RenderScale) {
        // Resize targets only on release.
        static int pending;
        if (ImGui::GetActiveID() != ImGui::GetID("##scale")) {
            pending = initial;
        }
        ImGui::SliderInt("##scale", &pending, row.Min, row.Max, "%d%%", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            value = pending;
        }
    }
    else {
        float scale = initial * 0.01f;
        const char* format = row.Kind == Row::Offset ? "%+.2f" : "%.2fx";
        ImGui::SliderFloat("##size", &scale, row.Min * 0.01f, row.Max * 0.01f, format, ImGuiSliderFlags_AlwaysClamp);
        value = static_cast<int>(std::round(scale * 100));
    }
    if (value == initial) {
        return false;
    }
    row.Write(current, value);
    return true;
}

void draw_graphics_window()
{
    using Row = settings::GraphicsRow;
    const auto available = ImGui::GetMainViewport()->WorkSize;
    ImGui::SetNextWindowSize(ImVec2(std::min(px(525), available.x), std::min(px(494), available.y)), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(TR("overlay.graphics_display", "Graphics & Display###Graphics & Display"), &g_graphics_visible)) {
        ImGui::End();
        return;
    }

    auto current = settings::get();
    bool changed = false;
    const char* hint = nullptr;
    if (ImGui::BeginTabBar("##graphics")) {
        for (int page : { PC_DT_PAGE_DISPLAY, PC_DT_PAGE_GRAPHICS, PC_DT_PAGE_LIGHTING, PC_DT_PAGE_MOTION, PC_DT_PAGE_HUD }) {
            const int count = settings::Graphics_Count(page);
            if (!count || !ImGui::BeginTabItem(PC_LocGameToUi(imoq_dt_title(page)).c_str())) {
                continue;
            }
            ImGui::Spacing();
            if (ImGui::BeginTable("##options", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("##name", ImGuiTableColumnFlags_WidthStretch, 0.52f);
                ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch, 0.48f);
                for (int index = 0; index < count; ++index) {
                    const auto& row = settings::Graphics_Option(page, index, current);
                    if (row.Kind == Row::Link) {
                        continue;
                    }
                    const char* blocked = row.Blocked(current);
                    const char* help = blocked ? blocked : row.Help(current);
                    ImGui::PushID(index);
                    ImGui::BeginDisabled(blocked != nullptr);
                    ImGui::TableNextColumn();
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextWrapped("%s", PC_LocGameToUi(PC_LocGameText(row.Label)).c_str());
                    const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
                    ImGui::TableNextColumn();
                    ImGui::SetNextItemWidth(-1);
                    changed |= Edit_Graphics_Row(row, current);
                    if (help && (hovered || ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) || ImGui::IsItemFocused())) {
                        hint = help;
                    }
                    ImGui::EndDisabled();
                    ImGui::PopID();
                }
                if (page == PC_DT_PAGE_DISPLAY || page == PC_DT_PAGE_GRAPHICS) {
                    const int total = imoq_dt_rows(page);
                    for (int index = count; index < total; ++index) {
                        const auto row = imoq_dt_row(page, index);
                        ImGui::PushID(index);
                        ImGui::TableNextColumn();
                        ImGui::AlignTextToFramePadding();
                        ImGui::TextWrapped("%s", PC_LocGameToUi(row.Label).c_str());
                        ImGui::TableNextColumn();
                        if (ImGui::Button(PC_LocGameToUi(row.Value).append("  >###next").c_str(), ImVec2(-1, 0))) {
                            imoq_dt_step(page, index, 1);
                        }
                        if (ImGui::IsItemHovered() || ImGui::IsItemFocused()) {
                            hint = row.Hint;
                        }
                        ImGui::PopID();
                    }
                }
                ImGui::EndTable();
            }
            if (page == PC_DT_PAGE_HUD) {
                if (ImGui::Button(current.hud_edit_mode ? TR("overlay.finish_hud_edit_mode", "Finish HUD Edit Mode") : TR("overlay.edit_hud_layout", "Edit HUD Layout"))) {
                    current.hud_edit_mode = !current.hud_edit_mode;
                    changed = true;
                }
                ImGui::SameLine();
                if (ImGui::Button(PC_LocGameToUi(TRG("options.reset_hud", "Reset HUD layout")).c_str())) {
                    settings::reset_hud_layout(current);
                    changed = true;
                }
            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    if (hint) {
        ImGui::TextWrapped("%s", PC_LocGameToUi(hint).c_str());
    }
    static bool save_pending = false;
    if (changed) {
        settings::set(current);
        save_pending = true;
    }
    if (save_pending && !ImGui::IsAnyItemActive()) {
        settings::save();
        save_pending = false;
    }
    ImGui::End();
}

void draw_warp()
{
    static int area = 17, floor = -1, room = -1, category = 0, item = 60, count = 1;
    ImGui::SetNextWindowSize(ImVec2(px(360), 0), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(px(100), px(100)), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Warp", &g_warp_visible)) { ImGui::End(); return; }
    int here[4], points[32], busy = 0, n = imoq_warp_info(here, points, 16, &busy);
    static const char* const kWhere[3] = { "town", "field", "dungeon" };
    if (here[0] < 0 || here[0] > 2) { ImGui::TextWrapped("Load a game and enter The World first."); ImGui::End(); return; }
    if (here[0] == 2) ImGui::Text("Now: area %d's dungeon, floor %d, room %d", here[1], here[2], here[3]);
    else ImGui::Text("Now: %s %d", kWhere[here[0]], here[1]);
    if (busy) ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "Warping...");
    ImGui::Separator();
    ImGui::SetNextItemWidth(px(120)); ImGui::InputInt("Area", &area); ImGui::SameLine(); ImGui::TextDisabled("(17: Sea of Sand)");
    ImGui::SetNextItemWidth(px(120)); ImGui::InputInt("Floor", &floor); ImGui::SameLine(); ImGui::TextDisabled("(-1: the field)");
    ImGui::SetNextItemWidth(px(120)); ImGui::InputInt("Room", &room); ImGui::SameLine(); ImGui::TextDisabled("(-1: where the stairs arrive)");
    if (ImGui::Button("Warp") && area > 0) imoq_warp_to(area, floor, room);
    ImGui::TextDisabled("From a town; a party's leader takes the party.");
    ImGui::SeparatorText("Give Kite an item");
    ImGui::SetNextItemWidth(px(120)); ImGui::InputInt("Category", &category);
    ImGui::SetNextItemWidth(px(120)); ImGui::InputInt("Item", &item); ImGui::SameLine(); ImGui::TextDisabled("(category 0, item 60: Spiral Edge)");
    ImGui::SetNextItemWidth(px(120)); ImGui::InputInt("Count", &count);
    if (ImGui::Button("Give") && count > 0) imoq_give_item(category, item, count);
    if (n > 0 && here[0] != 0) {
        ImGui::SeparatorText("Story event points here");
        for (int i = 0; i < n; i++) {
            char lbl[64]; std::snprintf(lbl, sizeof(lbl), "Floor %d, room %d##ev%d", points[i * 2], points[i * 2 + 1], i);
            if (ImGui::Button(lbl)) imoq_warp_to(here[1], points[i * 2], points[i * 2 + 1]);
        }
    }
    ImGui::End();
}

constexpr const char* kMembers[] = { "Kite", "Mia", "Orca", "Marlo", "Sanjuro", "Nuke Usagimaru", "Balmung", "Moonstone",
    "Piros", "Wiseman", "Elk", "Natsume", "Rachel", "Gardenia", "Terajima Ryoko", "BlackRose", "Mistral", "Helba" };

void Unlock_Members()
{
    for (int member : { 8, 11, 15, 16 }) {
        imoq_party_request(member, 1);
    }
}

void draw_party()
{
    ImGui::SetNextWindowSize(ImVec2(px(420), px(520)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(px(80), px(60)), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Party members", &g_party_visible)) { ImGui::End(); return; }
    int state = 0;
    if (!imoq_party_info(1, &state)) { ImGui::TextWrapped("Load or start a game first."); ImGui::End(); return; }
    if (ImGui::Button("Unlock this volume's members")) {
        Unlock_Members();
    }
    ImGui::Separator();
    for (int n = 1; n < static_cast<int>(std::size(kMembers)); n++) {
        if (!imoq_party_info(n, &state)) continue;
        bool on = (state & 1) != 0;
        char lbl[64]; std::snprintf(lbl, sizeof(lbl), "%s##%d", kMembers[n], n);
        ImGui::BeginDisabled((state & 4) != 0);
        if (ImGui::Checkbox(lbl, &on)) imoq_party_request(n, on ? 1 : 0);
        ImGui::EndDisabled();
    }
    ImGui::End();
}


void draw_perf(const Rates& r)
{
    ImGui::SetNextWindowPos(ImVec2(px(8), px(36)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(0.85f);
    if (!ImGui::Begin("Performance", &g_visible, ImGuiWindowFlags_AlwaysAutoResize)) { ImGui::End(); return; }
    char text[64];
    ImGui::Text("Game %.1f fps    Display %.1f fps", r.game_fps, r.host_fps);
    ImGui::Text("Process RAM: %.1f MiB", process_ram_mib());
    std::snprintf(text, sizeof(text), "avg %.1f ms, max %.1f ms", r.frame_ms_avg, r.frame_ms_max);
    plot("Frame ms", g_frame_ms, 0.0f, 50.0f, text);
    std::snprintf(text, sizeof(text), "%.1f fps", r.game_fps);
    float fps_hi = 65.0f;
    for (float v : g_game_fps) fps_hi = std::max(fps_hi, v * 1.15f);
    plot("Game fps", g_game_fps, 0.0f, fps_hi, text);
    if (PC_DynamicTimestepActive()) {
        ImGui::TextDisabled("Timestep: Dynamic (dtScale=%.3f, fixedTicks=%d)", PC_DtScale(), PC_FixedTicks());
    }

#ifdef IMOQ_VULKAN
    if (g_vk && g_vk->valid() && ImGui::CollapsingHeader("Native Vulkan Renderer", ImGuiTreeNodeFlags_DefaultOpen)) {
        auto st = g_vk->stats();
        static vk::MemoryTelemetry cached_mem {};
        static Clock::time_point last_mem_t {};
        auto now = Clock::now();
        if (now - last_mem_t >= std::chrono::milliseconds(500)) {
            cached_mem = g_vk->memory_telemetry();
            last_mem_t = now;
        }
        ImGui::Text("GPU: %s", st.gpu_name.c_str());
        ImGui::BulletText("Resolution: %ux%u (%dx MSAA) -> Swapchain %ux%u", st.render_w, st.render_h, st.msaa_samples, st.swap_w, st.swap_h);
        ImGui::BulletText("Draws: %u (static %u, skinned %u, shadows %u, UI %u)", st.draw_calls, st.static_draws, st.skinned_draws, st.shadow_draws, st.ui_draws);
        ImGui::BulletText("GPU Cache: %zu static, %zu skinned, %zu textures (%.1f MiB)",
            st.cached_static_meshes, st.cached_skinned_meshes, st.cached_textures, st.tex_vram_bytes / (1024.0 * 1024.0));
        ImGui::BulletText("VRAM Usage: %.1f MiB / %.1f MiB budget (VMA %.1f MiB, %u allocs)",
            cached_mem.device_used_bytes / (1024.0 * 1024.0), cached_mem.device_budget_bytes / (1024.0 * 1024.0),
            cached_mem.vma_allocated_bytes / (1024.0 * 1024.0), cached_mem.vma_allocation_count);
    }
#endif
    if (ImGui::CollapsingHeader("Threads")) {
        ImGui::BulletText("Game: waits %.1f ms DMA, %.1f ms vsync", r.ee_dma_wait_ms, r.ee_vsync_wait_ms);
        ImGui::BulletText("DMA: busy %.1f ms (%.0f%%)", r.dma_busy_ms, r.dma_busy_pct);
        if (r.cpu_raster) ImGui::BulletText("CPU Rasterizer: %d threads, %.0f%% busy", r.raster_threads, r.raster_busy_pct);
    }
    ImGui::Separator();
    ImGui::Text("Host frame %ld   CPU threads %u", gHostFrame.load(), std::thread::hardware_concurrency());
    if (ImGui::Button("Copy report")) SDL_SetClipboardText(report(r).c_str());
    ImGui::SameLine(); if (ImGui::Button("Graphics...")) g_graphics_visible = true;
    ImGui::SameLine(); if (ImGui::Button("Controller...")) g_controls_visible = true;
    ImGui::End();
}

#ifdef IMOQ_HAVE_ASSETS
// A button in a line of text; on a phone, one a finger finds.
bool small_button(const char* label)
{
#ifdef IMOQ_ANDROID_APP
    return ImGui::Button(label);
#else
    return ImGui::SmallButton(label);
#endif
}

std::vector<mod_updates::Info> g_mod_info; // (mod_updates::list(), as of the last frame: mod_update_notice)

bool Mod_Downloading(const std::string& name)
{
    return std::any_of(g_mod_info.begin(), g_mod_info.end(), [&](const auto& mod) {
        return mod.mod == name && mod.phase == mod_updates::Info::kDownloading;
    });
}

// The mods' versions and what their own update checks said (docs/ui-mods-api.md, "Versions and updates").
void draw_mod_updates(const std::set<std::string>& waits)
{
    if (g_mod_info.empty()) {
        return;
    }
    ImGui::Separator();
    ImGui::Text("%s", TR("overlay.mod_versions", "Versions"));
    bool on = mod_updates::enabled();
    ImGui::SameLine();
    if (ImGui::Checkbox(TR("overlay.look_for_mod_updates", "Look for updates when the game starts"), &on)) {
        mod_updates::enable(on);
    }
    if (on) {
        ImGui::SameLine();
        if (small_button(TR("overlay.check_mods_now", "Check now"))) {
            mod_updates::check();
        }
    }
    for (const mod_updates::Info& i : g_mod_info) {
        if (i.phase != mod_updates::Info::kReady && i.phase != mod_updates::Info::kDownloading && waits.count(i.mod)) {
            continue; // (its row says what the next start does with it)
        }
        ImGui::PushID(i.mod.c_str());
        if (!i.site.empty()) {
            bool mine = !i.off;
            ImGui::BeginDisabled(!on);
            if (ImGui::Checkbox("##check", &mine)) {
                mod_updates::enable_mod(i.mod, mine);
            }
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", PC_LocFormat(TR("overlay.looks_for_updates_at", "Looks for updates at {0}"), { i.site }).c_str());
            }
            ImGui::SameLine();
        }
        ImGui::TextUnformatted((i.title + " " + (i.version.empty() ? std::string(TR("overlay.no_version", "(no version: an old copy)")) : i.version)).c_str());
        switch (i.phase) {
        case mod_updates::Info::kWaiting:
            ImGui::SameLine();
            ImGui::TextDisabled("%s", TR("overlay.checking", "checking..."));
            break;
        case mod_updates::Info::kCurrent:
            ImGui::SameLine();
            ImGui::TextDisabled("%s", TR("overlay.up_to_date", "up to date"));
            break;
        case mod_updates::Info::kFailed:
            ImGui::SameLine();
            ImGui::TextDisabled("%s", TR("overlay.couldnt_check", "couldn't check"));
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s", i.error.c_str());
            }
            break;
        case mod_updates::Info::kNewer:
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.6f, 0.85f, 1.0f, 1.0f), "%s", PC_LocFormat(TR("overlay.mod_0_is_out", "{0} is out"), { i.latest }).c_str());
            if (i.can_update) {
                ImGui::SameLine();
                if (small_button(TR("overlay.update_mod", "Update"))) {
                    if (i.changed) {
                        ImGui::OpenPopup("###changed");
                    }
                    else {
                        mod_updates::update(i.mod);
                    }
                }
                if (ImGui::BeginPopupModal((i.title + "###changed").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                    ImGui::PushTextWrapPos(px(420));
                    ImGui::TextUnformatted(TR("overlay.mod_changed", "This copy isn't a released version as it came: it's an old one, or its files were changed. The update replaces it whole. Your copy is kept in the mods folder, in .old."));
                    ImGui::PopTextWrapPos();
                    if (ImGui::Button(TR("overlay.update_mod", "Update"), ImVec2(px(120), 0))) {
                        mod_updates::update(i.mod);
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(TR("overlay.cancel", "Cancel"), ImVec2(px(120), 0))) {
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::EndPopup();
                }
            }
            if (i.too_new) {
                ImGui::SameLine();
                ImGui::TextDisabled("%s", TR("overlay.mod_needs_newer_aura", "(it needs a newer Aura)"));
            }
            if (!i.page.empty()) {
                ImGui::SameLine();
                if (small_button(TR("overlay.get_it", "Get it..."))) {
                    SDL_OpenURL(i.page.c_str()); // (https only: mod_updates.cpp)
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", i.page.c_str());
                }
            }
            if (!i.error.empty()) {
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.5f, 1.0f), "%s", PC_LocFormat(TR("overlay.couldnt_update_0", "Couldn't update: {0}"), { i.error }).c_str());
                ImGui::PopTextWrapPos();
            }
            if (!i.notes.empty()) {
                ImGui::Indent();
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextUnformatted(i.notes.c_str());
                ImGui::PopTextWrapPos();
                ImGui::Unindent();
            }
            break;
        case mod_updates::Info::kDownloading:
            ImGui::SameLine();
            ImGui::TextDisabled("%s", PC_LocFormat(TR("overlay.downloading_0", "downloading {0}..."), { i.latest }).c_str());
            break;
        case mod_updates::Info::kReady:
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.6f, 1.0f, 0.65f, 1.0f), "%s", PC_LocFormat(TR("overlay.0_is_ready_on_restart", "{0} is ready: the next start has it"), { i.latest }).c_str());
            ImGui::SameLine();
            if (small_button(TR("overlay.restart_dots", "Restart..."))) {
                ask_restart();
            }
            break;
        case mod_updates::Info::kNone:
            break;
        }
        ImGui::PopID();
    }
}

#ifdef __EMSCRIPTEN__
constexpr bool kAddMods = false; // (the page's own: port/web)
#else
constexpr bool kAddMods = true;
#endif

// The Mods window's "Add a mod...": a zip the player chooses, copied and looked at on a thread of its
// own (mod_install.h).
struct AddMod {
    enum State { kIdle, kWorking, kAsk, kAdded, kFailed };
    std::mutex mutex;
    State state = kIdle;
    ModArchive what;
    std::string error;
};
AddMod g_add;
std::string g_getting; // (the listed mod being added, or that last failed: "Get mods...")

std::filesystem::path add_mod_file()
{
    return assets::mods_folder() / ".updates" / ".adding" / "mod.zip"; // (what's left there goes at the next start)
}

void add_mod_end(const ModArchive& what, const std::string& error)
{
    std::error_code ec;
    std::filesystem::remove_all(add_mod_file().parent_path(), ec);
    if (error.empty() && what.replaces.empty()) {
        auto mods = assets::mods_list();
        for (auto& mod : mods) {
            if (!mod.enabled && mod.name == what.name + ".zip") {
                mod.enabled = true;
                assets::mods_save(mods);
                break;
            }
        }
    }
    ps2_log("[mods] %s: %s", what.name.empty() ? "a file" : what.name.c_str(), error.empty() ? "added; the next start loads it" : ("couldn't be added: " + error).c_str());
    std::lock_guard lock(g_add.mutex);
    g_add.what = what;
    g_add.error = error;
    g_add.state = error.empty() ? AddMod::kAdded : AddMod::kFailed;
}

void add_mod_put()
{
    ModArchive what;
    {
        std::lock_guard lock(g_add.mutex);
        g_add.state = AddMod::kWorking;
        what = g_add.what;
    }
    std::thread([what] { add_mod_end(what, mod_add(assets::mods_folder(), add_mod_file(), what)); }).detach();
}

// `fetch` puts the mod's zip in add_mod_file() and says what the file was called; its answer: why it couldn't.
void add_mod_with(std::function<std::string(std::string*)> fetch)
{
    {
        std::lock_guard lock(g_add.mutex);
        if (g_add.state == AddMod::kWorking || g_add.state == AddMod::kAsk) {
            return;
        }
        g_add.state = AddMod::kWorking;
    }
    std::thread([fetch = std::move(fetch)] {
        ModArchive what;
        std::string file, error = fetch(&file);
        if (error.empty()) {
            what = mod_look(assets::mods_folder(), add_mod_file(), file);
            error = what.error;
        }
        if (error.empty() && !what.replaces.empty()) {
            std::lock_guard lock(g_add.mutex);
            g_add.what = what;
            g_add.state = AddMod::kAsk;
            return;
        }
        if (error.empty()) {
            error = mod_add(assets::mods_folder(), add_mod_file(), what);
        }
        add_mod_end(what, error);
    }).detach();
}

void add_mod_from(const std::string& source)
{
    add_mod_with([source](std::string* file) {
        *file = ps2::is_content(source) ? (ps2::g_content_name ? ps2::g_content_name(source.c_str()) : std::string()) : std::filesystem::u8path(source).filename().u8string();
        return mod_fetch(source, add_mod_file());
    });
}

#ifndef __EMSCRIPTEN__
// (SDL: perhaps on another thread)
void SDLCALL add_mod_chosen(void*, const char* const* files, int)
{
    if (files && files[0]) {
        add_mod_from(files[0]);
    }
    else if (!files) {
        add_mod_end({}, SDL_GetError());
    }
}

void add_mod_choose()
{
    g_getting.clear();
    if (const char* e = std::getenv("IMOQ_TEST_ADD_MOD"); e && *e) { // IMOQ_TEST_ADD_MOD=FILE (testing): the Mods window's "Add a mod..." takes FILE, without asking for one
        add_mod_from(e);
        return;
    }
    static const SDL_DialogFileFilter filters[] = { { "Mods (.zip)", "zip" }, { "All files", "*" } };
#ifdef IMOQ_ANDROID_APP
    SDL_ShowOpenFileDialog(add_mod_chosen, nullptr, g_window, nullptr, 0, nullptr, false); // (its apps know types, not endings: all files)
#else
    SDL_ShowOpenFileDialog(add_mod_chosen, nullptr, g_window, filters, 2, nullptr, false);
#endif
    (void)filters;
}
#endif

bool g_get_mods = false; // (the Mods window's "Get mods...")

#ifndef __EMSCRIPTEN__
// What dothack.online lists, each added by a click as a chosen zip is.
void get_mod(const std::string& id)
{
    g_getting = id;
    add_mod_with([id](std::string* file) {
        *file = id + ".zip";
        return mod_updates::catalog_fetch(id, add_mod_file());
    });
}

// The listed mod's place among those in mods/ (NAME or NAME.zip), or the end.
std::vector<assets::ModEntry>::const_iterator find_mod(const std::vector<assets::ModEntry>& rows, const std::string& id)
{
    return std::find_if(rows.begin(), rows.end(), [&](const assets::ModEntry& row) {
        std::string name = row.name;
        for (char& c : name) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return name == id || name == id + ".zip";
    });
}

// The website's Add to Aura (mod_link.h): the mod it names is found in the list, asked about, and added
// as the list's own Add does.
enum class Linked { kNone, kListing, kAsk, kGetting, kReady, kSaid };
Linked g_linked = Linked::kNone;
std::string g_linked_mod;
std::string g_linked_said; // (kSaid)
mod_updates::Listed g_linked_as;

bool mod_link_update()
{
    if (g_linked != Linked::kGetting && mod_link::take(&g_linked_mod)) {
        g_linked = Linked::kListing;
        if (g_linked_mod.empty()) {
            g_linked = Linked::kSaid;
            g_linked_said = TR("overlay.link_unknown", "That link isn't for one of Aura's official mods.");
        }
        else if (assets::mods_folder().empty()) {
            g_linked = Linked::kSaid;
            g_linked_said = TR("overlay.link_mods_off", "This game was started without mods.");
        }
        else {
            mod_updates::catalog_ask();
        }
    }
    if (g_linked == Linked::kListing) {
        const mod_updates::Catalog list = mod_updates::catalog();
        if (list.state == mod_updates::Catalog::kFailed) {
            g_linked = Linked::kSaid;
            g_linked_said = PC_LocFormat(TR("overlay.couldnt_list_mods_0", "The list couldn't be read: {0}"), { list.error });
        }
        else if (list.state == mod_updates::Catalog::kReady) {
            const auto mod = std::find_if(list.mods.begin(), list.mods.end(), [](const mod_updates::Listed& m) { return m.id == g_linked_mod; });
            const std::vector<assets::ModEntry> rows = assets::mods_list();
            g_linked = Linked::kSaid;
            if (mod == list.mods.end()) {
                g_linked_said = TR("overlay.link_unknown", "That link isn't for one of Aura's official mods.");
            }
            else if (const auto own = find_mod(rows, mod->id); own != rows.end()) {
                g_linked_as = *mod;
                if (own->enabled && !own->loaded) {
                    g_linked = Linked::kReady;
                }
                g_linked_said = PC_LocFormat(TR("overlay.link_have_0", "You already have {0}. It's in Aura Settings, under Mods and interface."), { mod->title });
            }
            else if (mod->too_new) {
                g_linked_said = PC_LocFormat(TR("overlay.link_too_new_0", "{0} needs a newer Aura."), { mod->title });
            }
            else {
                g_linked = Linked::kAsk;
                g_linked_as = *mod;
            }
        }
    }
    if (g_linked == Linked::kGetting) {
        std::lock_guard lock(g_add.mutex);
        if (g_add.state == AddMod::kFailed) {
            g_linked = Linked::kSaid;
            g_linked_said = PC_LocFormat(TR("overlay.couldnt_add_0", "Couldn't add it: {0}"), { g_add.error });
            g_add.state = AddMod::kIdle;
        }
        else if (g_add.state == AddMod::kAsk) { // (there under another name: the Mods window's question)
            g_linked = Linked::kNone;
            g_mods_visible = true;
        }
        else if (g_add.state != AddMod::kWorking) {
            g_linked = Linked::kReady;
            if (!g_mods_visible) { // (else its row is still to come)
                g_add.state = AddMod::kIdle;
            }
        }
    }
    return g_linked != Linked::kNone;
}

void draw_mod_link()
{
    float rx = 0, ry = 0, rw = ImGui::GetIO().DisplaySize.x, rh = ImGui::GetIO().DisplaySize.y;
    picture_window_rect(&rx, &ry, &rw, &rh);
    ImGui::SetNextWindowPos(ImVec2(rx + rw * 0.5f, ry + rh * 0.4f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowBgAlpha(0.95f);
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.35f, 0.75f, 1.0f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(16), px(12)));
    if (ImGui::Begin("##mod_link", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        static Linked shown = Linked::kNone;
        const bool fresh = ImGui::IsWindowAppearing() || shown != g_linked;
        shown = g_linked;
        ImGui::PushTextWrapPos(std::min(px(380), rw * 0.8f));
        auto title = [](const std::string& s) {
            ImGui::SetWindowFontScale(1.25f);
            ImGui::TextWrapped("%s", s.c_str());
            ImGui::SetWindowFontScale(1.0f);
        };
        auto button = [&](const char* label, bool first) {
            const bool pressed = ImGui::Button(label);
            if (first && fresh) {
                ImGui::SetItemDefaultFocus();
            }
            return pressed;
        };
        if (g_linked == Linked::kListing) {
            ImGui::TextUnformatted(TR("overlay.checking", "checking..."));
        }
        else if (g_linked == Linked::kGetting) {
            ImGui::TextWrapped("%s", PC_LocFormat(TR("overlay.downloading_0", "downloading {0}..."), { g_linked_as.title }).c_str());
        }
        else if (g_linked == Linked::kAsk) {
            char size[32];
            std::snprintf(size, sizeof size, "%.1f MB", static_cast<double>(g_linked_as.size) / 1e6);
            title(PC_LocFormat(TR("overlay.link_add_0", "Add {0}?"), { g_linked_as.title + " " + g_linked_as.version }));
            ImGui::TextWrapped("%s", g_linked_as.about.c_str());
            ImGui::TextDisabled("%s", PC_LocFormat(TR("overlay.link_from_0_1", "An official mod from {0}, {1}"), { mod_updates::kCatalogSite, size }).c_str());
            ImGui::Spacing();
            bool busy;
            {
                std::lock_guard lock(g_add.mutex);
                busy = g_add.state == AddMod::kWorking || g_add.state == AddMod::kAsk;
            }
            ImGui::BeginDisabled(busy); // (another mod is being added)
            if (button(TR("overlay.link_add", "Add###add"), true)) {
                g_linked = Linked::kGetting;
                get_mod(g_linked_as.id);
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (button(TR("join.cancel", "Cancel###cancel"), false)) {
                g_linked = Linked::kNone;
            }
        }
        else if (g_linked == Linked::kReady) {
            ImGui::TextWrapped("%s", PC_LocFormat(TR("overlay.0_is_ready_on_restart", "{0} is ready: the next start has it"), { g_linked_as.title }).c_str());
            ImGui::Spacing();
            if (button(TR("overlay.restart_dots", "Restart..."), true)) {
                g_linked = Linked::kNone;
                ask_restart(); // (unsaved progress: it asks)
            }
            ImGui::SameLine();
            if (button(TR("servermods.later", "Later###later"), false)) {
                g_linked = Linked::kNone;
            }
        }
        else {
            ImGui::TextWrapped("%s", g_linked_said.c_str());
            ImGui::Spacing();
            if (button(TR("overlay.link_ok", "OK###ok"), true)) {
                g_linked = Linked::kNone;
            }
        }
        ImGui::PopTextWrapPos();
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

void draw_get_mods(const std::vector<assets::ModEntry>& rows, bool working, const std::string& note, bool restart)
{
    const ImVec2 screen = ImGui::GetMainViewport()->WorkSize;
    ImGui::SetNextWindowSize(ImVec2(std::min(px(560), screen.x * 0.95f), std::min(px(420), screen.y * 0.9f)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(screen.x * 0.5f, screen.y * 0.5f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    if (!ImGui::Begin(TR("overlay.get_mods_title", "Get mods###GetMods"), &g_get_mods)) {
        ImGui::End();
        return;
    }
    const mod_updates::Catalog list = mod_updates::catalog();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", PC_LocFormat(TR("overlay.mods_from_0", "Aura's own mods, from {0}"), { mod_updates::kCatalogSite }).c_str());
    ImGui::PopTextWrapPos();
    if (list.state == mod_updates::Catalog::kAsking) {
        ImGui::TextDisabled("%s", TR("overlay.checking", "checking..."));
    }
    if (list.state == mod_updates::Catalog::kFailed) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.5f, 1.0f), "%s", PC_LocFormat(TR("overlay.couldnt_list_mods_0", "The list couldn't be read: {0}"), { list.error }).c_str());
        ImGui::PopTextWrapPos();
        if (ImGui::Button(TR("overlay.try_again", "Try again"))) {
            mod_updates::catalog_ask();
        }
    }
    if (ImGui::BeginChild("list", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() * (note.empty() ? 0.2f : 2.4f)))) {
        for (const mod_updates::Listed& m : list.mods) {
            ImGui::PushID(m.id.c_str());
            ImGui::Separator();
            char size[32];
            std::snprintf(size, sizeof size, "%.1f MB", static_cast<double>(m.size) / 1e6);
            ImGui::Text("%s %s", m.title.c_str(), m.version.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("%s", size);
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(m.about.c_str());
            ImGui::PopTextWrapPos();
            if (find_mod(rows, m.id) != rows.end()) {
                ImGui::TextColored(ImVec4(0.6f, 1.0f, 0.65f, 1.0f), "%s", TR("overlay.have_mod", "You have it"));
            }
            else if (m.too_new) {
                ImGui::TextDisabled("%s", TR("overlay.mod_needs_newer_aura", "(it needs a newer Aura)"));
            }
            else if (working && g_getting == m.id) {
                ImGui::TextDisabled("%s", PC_LocFormat(TR("overlay.downloading_0", "downloading {0}..."), { m.title }).c_str());
            }
            else {
                ImGui::BeginDisabled(working);
                if (ImGui::Button(TR("overlay.get_mod", "Add"), ImVec2(px(120), 0))) {
                    get_mod(m.id);
                }
                ImGui::EndDisabled();
            }
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    if (!note.empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(note.c_str());
        ImGui::PopTextWrapPos();
        if (restart && ImGui::Button(TR("overlay.restart_dots", "Restart..."))) {
            ask_restart();
        }
    }
    ImGui::End();
}
#endif

void draw_mods()
{
    static std::vector<assets::ModEntry> rows;
    static std::map<std::string, ModPending> pending; // (what the next start does with them)
    static std::string note, removing;                // (removing: the one the question is about)
    auto look_again = [] {
        pending.clear();
        for (const assets::ModEntry& m : rows) {
            pending[m.name] = mod_pending(assets::mods_folder(), m.name);
        }
    };
    ImGui::SetNextWindowSize(ImVec2(px(620), px(460)), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(TR("overlay.mods", "Mods###Mods"), &g_mods_visible)) { ImGui::End(); return; }
    if (ImGui::IsWindowAppearing()) { rows = assets::mods_list(true); note.clear(); look_again(); g_get_mods = false; }
    auto folder = assets::mods_folder();
    ImGui::TextDisabled("%s", folder.empty() ? TR("overlay.mods_are_off_no_mods", "(mods are off: --no-mods)") : folder.u8string().c_str());
    if (rows.empty()) {
        if (!folder.empty()) {
            ImGui::TextWrapped("%s", kAddMods ? TR("overlay.no_mods_yet_add_one", "No mods yet. The button below adds one from its .zip file.") : TR("overlay.no_mods_yet_put_mod_folders", "No mods yet: put mod folders or .zip files in the folder above."));
        }
    }
    else if (ImGui::BeginTable("mods", kAddMods ? 5 : 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit,
                 ImVec2(0, std::min(ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing() * 2.2f, (static_cast<float>(rows.size()) + 1.5f) * ImGui::GetFrameHeightWithSpacing())))) {
        ImGui::TableSetupColumn(TR("overlay.on", "On")); ImGui::TableSetupColumn(TR("overlay.order", "Order"));
        ImGui::TableSetupColumn(TR("overlay.mod", "Mod"), ImGuiTableColumnFlags_WidthStretch); ImGui::TableSetupColumn(TR("overlay.kind", "Kind"));
        if (kAddMods) ImGui::TableSetupColumn("");
        ImGui::TableHeadersRow();
        int mf = -1, mt = -1;
        for (int i = 0; i < static_cast<int>(rows.size()); i++) {
            auto& m = rows[static_cast<size_t>(i)];
            ImGui::PushID(i); ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::Checkbox("##on", &m.enabled);
            ImGui::TableNextColumn();
            ImGui::BeginDisabled(i == 0); if (ImGui::ArrowButton("##up", ImGuiDir_Up)) { mf = i; mt = i - 1; } ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(i + 1 == static_cast<int>(rows.size())); if (ImGui::ArrowButton("##dn", ImGuiDir_Down)) { mf = i; mt = i + 1; } ImGui::EndDisabled();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(m.name.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(m.kind.c_str());
            const ModPending next = pending[m.name];
            if (next != ModPending::kNone) {
                ImGui::TextColored(ImVec4(0.6f, 1.0f, 0.65f, 1.0f), "%s", next == ModPending::kRemoved ? TR("overlay.mod_goes_on_restart", "gone at the next start") : TR("overlay.mod_new_on_restart", "new copy at the next start"));
            }
            if (kAddMods) {
                ImGui::TableNextColumn();
                ImGui::BeginDisabled(Mod_Downloading(m.name));
                if (next == ModPending::kRemoved) {
                    if (small_button(TR("overlay.keep_mod", "Keep it"))) {
                        mod_keep(folder, m.name);
                        pending[m.name] = ModPending::kNone;
                    }
                }
                else if (small_button(TR("overlay.remove_mod", "Remove..."))) {
                    removing = m.name;
                }
                ImGui::EndDisabled();
            }
            ImGui::PopID();
        }
        if (mf >= 0) std::swap(rows[static_cast<size_t>(mf)], rows[static_cast<size_t>(mt)]);
        ImGui::EndTable();
    }
    if (ImGui::Button(TR("overlay.save", "Save")) && assets::mods_save(rows)) { note = TR("overlay.saved_applies_on_restart", "Saved (applies on restart)."); }
    ImGui::SameLine(); if (ImGui::Button(TR("overlay.refresh", "Refresh"))) { rows = assets::mods_list(true); note.clear(); look_again(); }
#ifndef __EMSCRIPTEN__
    AddMod::State adding;
    ModArchive what;
    std::string why;
    {
        std::lock_guard lock(g_add.mutex);
        adding = g_add.state;
        what = g_add.what;
        why = g_add.error;
    }
    if (!folder.empty()) {
        ImGui::SameLine();
        ImGui::BeginDisabled(adding == AddMod::kWorking || adding == AddMod::kAsk);
        if (ImGui::Button(TR("overlay.add_a_mod", "Add a mod..."))) {
            add_mod_choose();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(TR("overlay.get_mods", "Get mods..."))) {
            g_get_mods = true;
            mod_updates::catalog_ask();
        }
    }
    static bool restart_to_load = false;
    if (adding == AddMod::kAdded) { // (its row, the others' changes kept)
        for (const assets::ModEntry& m : assets::mods_list(true)) {
            if (std::none_of(rows.begin(), rows.end(), [&](const assets::ModEntry& r) { return r.name == m.name; })) {
                rows.push_back(m);
            }
        }
        look_again();
        note = PC_LocFormat(TR("overlay.0_is_ready_on_restart", "{0} is ready: the next start has it"), { what.name });
        restart_to_load = true;
        std::lock_guard lock(g_add.mutex);
        g_add.state = AddMod::kIdle;
    }
    if (adding == AddMod::kWorking) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", TR("overlay.adding_mod", "adding it..."));
    }
    if (adding == AddMod::kFailed) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.5f, 1.0f), "%s", PC_LocFormat(TR("overlay.couldnt_add_0", "Couldn't add it: {0}"), { why }).c_str());
        ImGui::PopTextWrapPos();
    }
    const bool any_pending = std::any_of(pending.begin(), pending.end(), [](const auto& p) { return p.second != ModPending::kNone; });
    if (adding == AddMod::kAsk && !ImGui::IsPopupOpen("###replace")) {
        ImGui::OpenPopup("###replace");
    }
    if (ImGui::BeginPopupModal((what.replaces + "###replace").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushTextWrapPos(px(420));
        ImGui::TextUnformatted(TR("overlay.ask_replace_mod", "You already have this mod. Replace your copy with this one? Yours is kept in the mods folder, in .old."));
        if (!what.version.empty() && !what.replaces_version.empty()) {
            ImGui::TextDisabled("%s", (what.replaces_version + " -> " + what.version).c_str());
        }
        ImGui::PopTextWrapPos();
        if (ImGui::Button(TR("overlay.replace_mod", "Replace"), ImVec2(px(120), 0))) {
            add_mod_put();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(TR("overlay.cancel", "Cancel"), ImVec2(px(120), 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            std::error_code ec;
            std::filesystem::remove_all(add_mod_file().parent_path(), ec);
            std::lock_guard lock(g_add.mutex);
            g_add.state = AddMod::kIdle;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!removing.empty() && !ImGui::IsPopupOpen("###remove")) {
        ImGui::OpenPopup("###remove");
    }
    if (ImGui::BeginPopupModal((removing + "###remove").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushTextWrapPos(px(420));
#ifdef IMOQ_ANDROID_APP
        ImGui::TextUnformatted(TR("overlay.ask_delete_mod", "Remove this mod? The next start deletes it. Its settings are kept."));
#else
        ImGui::TextUnformatted(TR("overlay.ask_remove_mod", "Remove this mod? The next start takes it out. It's kept in the mods folder, in .old."));
#endif
        ImGui::PopTextWrapPos();
        const bool yes = ImGui::Button(TR("overlay.remove_mod_yes", "Remove"), ImVec2(px(120), 0));
        ImGui::SameLine();
        if (ImGui::Button(TR("overlay.cancel", "Cancel"), ImVec2(px(120), 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape) || yes) {
            if (yes) {
                note = mod_remove(folder, removing) ? "" : TR("overlay.mods_folder_not_written", "The mods folder can't be written to.");
                mod_updates::dropped(removing);
                look_again();
            }
            removing.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (any_pending || restart_to_load) {
        ImGui::SameLine();
        if (ImGui::Button(TR("overlay.restart_dots", "Restart..."))) {
            ask_restart();
        }
    }
#endif
    if (!note.empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("%s", note.c_str());
        ImGui::PopTextWrapPos();
    }
    std::set<std::string> waits;
    for (const auto& [name, next] : pending) {
        if (next != ModPending::kNone) {
            waits.insert(name);
        }
    }
    draw_mod_updates(waits);
#ifdef IMOQ_UI_MODS
    // UI mods (docs/ui-mods.md): the mods' ui/ scripts, as loaded now.
    std::vector<ui_mods::Status> ui = ui_mods::status();
    ImGui::Separator();
    ImGui::Text("%s", TR("overlay.ui_scripts", "UI scripts"));
    ImGui::SameLine();
    if (small_button(TR("overlay.load_again", "Load again"))) {
        ui_mods::request_reload();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(Ctrl+F5)");
    ImGui::SameLine();
    if (small_button(ui_mods::in_layout() ? TR("overlay.done_moving", "Done moving") : TR("overlay.move_windows", "Move windows"))) {
        ui_mods::toggle_layout();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(Ctrl+F6)");
    if (ui.empty()) {
        ImGui::TextDisabled("%s", TR("overlay.no_mod_thats_on_has_a", "No mod that's on has a ui/ folder of .lua files."));
    }
    for (const ui_mods::Status& st : ui) {
        ImGui::Text(st.running ? TR("overlay.s_d_files_running", "%s: %d files, running") : TR("overlay.s_d_files_stopped_by_an", "%s: %d files, stopped by an error"), st.mod.c_str(), st.files);
        ImGui::PushID(st.mod.c_str());
        if (st.has_settings) {
            ImGui::SameLine();
            if (small_button(TR("overlay.settings", "Settings"))) {
                ui_mods::open_settings(st.mod);
            }
        }
        ImGui::SameLine();
        if (small_button(TR("overlay.reset_layout", "Reset layout"))) {
            ui_mods::reset_layout(st.mod);
        }
        ImGui::PopID();
        if (!st.hides.empty()) { // (its own line, wrapped: a long list kept the buttons off the window)
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled(TR("overlay.hides_the_games_s", "Hides the game's %s."), st.hides.c_str());
            ImGui::PopTextWrapPos();
        }
        ui_mods::draw_hotkeys(st.mod); // (its hotkeys: click one to give it another key)
        if (!st.error.empty()) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "%s", st.error.c_str());
            ImGui::PopTextWrapPos();
        }
    }
#endif
    ImGui::End();
#ifndef __EMSCRIPTEN__
    if (g_get_mods && !folder.empty()) {
        const std::string said = adding == AddMod::kFailed ? PC_LocFormat(TR("overlay.couldnt_add_0", "Couldn't add it: {0}"), { why }) : restart_to_load ? note : std::string();
        draw_get_mods(rows, adding == AddMod::kWorking || adding == AddMod::kAsk, said, restart_to_load);
    }
#endif
}
#endif

#if !defined(IMOQ_HAVE_ASSETS) || defined(__EMSCRIPTEN__)
bool mod_link_update() { return false; } // (the page adds its own mods)
bool mod_link_asking() { return false; }
void draw_mod_link() { }
#else
bool mod_link_asking() { return g_linked != Linked::kNone; }
#endif

// Restart or Quit, asked first (issue #12).
void draw_confirm()
{
    const char* id = g_confirm == 1 ? TR("overlay.ask_restart", "Restart the game?##confirm") : TR("overlay.ask_quit", "Quit?##confirm");
    if (!ImGui::IsPopupOpen(id)) {
        ImGui::OpenPopup(id);
    }
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::TextUnformatted(g_confirm == 1 ? TR("overlay.restart_the_game_from_its_start", "Restart the game from its start? Unsaved progress is lost.") : TR("overlay.quit_the_game_unsaved_progress_is", "Quit the game? Unsaved progress is lost."));
        if (online::started()) {
            ImGui::TextDisabled("%s", TR("overlay.you_leave_the_online_session", "You leave the online session."));
        }
        ImGui::Spacing();
        if (ImGui::Button(g_confirm == 1 ? TR("overlay.restart", "Restart") : TR("overlay.quit", "Quit"), ImVec2(px(100), 0))) {
            if (g_confirm == 1) {
                config::request_restart(); // (the host quits, then the game starts again: port/main.cpp)
            }
            else {
                config::request_quit();
            }
            g_confirm = 0;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(TR("overlay.cancel", "Cancel"), ImVec2(px(100), 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight)) {
            g_confirm = 0;
            ImGui::CloseCurrentPopup();
            sFocusToolbar = sControllerMenu;
        }
        ImGui::SetItemDefaultFocus();
        ImGui::EndPopup();
    }
    else {
        g_confirm = 0;
    }
}

void draw_menu()
{
    if (!ImGui::BeginMainMenuBar()) return;
    if (sFocusToolbar) {
        // The main menu bar has its own navigation layer.
        ImGui::SetWindowFocus();
        ImGui::SetFocusID(ImGui::GetID(TR("overlay.game", "Game###game_menu")), ImGui::GetCurrentWindow());
        ImGui::SetNavCursorVisible(true);
        sFocusToolbar = false;
    }
    bool online_on = online::started();
    if (ImGui::BeginMenu(TR("overlay.game", "Game###game_menu"))) {
        ImGui::MenuItem(TR("overlay.graphics_display", "Graphics & Display"), "F2", &g_graphics_visible);
        ImGui::MenuItem(TR("overlay.controller", "Controller"), nullptr, &g_controls_visible);
        bool smooth_running = imoq_smooth_running();
        if (ImGui::MenuItem(TR("overlay.smooth_run_cycles", "Smooth run cycles"), nullptr, &smooth_running)) {
            config::set("smooth-running", smooth_running ? "true" : "");
        }
        if (ImGui::BeginMenu(PC_LocGameToUi(TRG("options.holiday", "Holiday decorations")).c_str())) {
            const auto normalize = [](const std::string& value) {
                if (value == "winter" || value == "new-year") {
                    return value;
                }
                return std::string(value == "off" || value == "false" || value == "no" ? "off" : "");
            };
            const auto holiday = normalize(config::get("holiday"));
            const auto startup = normalize(config::at_start("holiday"));
            const auto choice = [&](const char* label, const char* value) {
                if (!ImGui::MenuItem(PC_LocGameToUi(label).c_str(), nullptr, holiday == value) || holiday == value) {
                    return;
                }
                if (config::set("holiday", value) && startup != value) {
                    ask_restart();
                }
            };
            choice(TRG("options.in_season", "In season"), "");
            choice(TRG("options.off", "Off"), "off");
            choice(TRG("options.winter", "Winter"), "winter");
            choice(TRG("options.new_year", "New Year's"), "new-year");
            if (holiday != startup) {
                ImGui::TextDisabled("%s", TR("overlay.saved_applies_on_restart", "Saved (applies on restart)."));
            }
            ImGui::EndMenu();
        }
#ifdef IMOQ_HAVE_ASSETS
        if (assets::language_count() && ImGui::BeginMenu(TR("overlay.language", "Language"))) {
            for (size_t index = 0; index < assets::language_count(); ++index) {
                const auto option = assets::language_option(index);
                ImGui::PushID(option.id.c_str());
                if (ImGui::MenuItem(PC_LocGameToUi(option.name).c_str(), nullptr, option.selected)) {
                    assets::language_request(option.id);
                }
                ImGui::PopID();
            }
#ifndef __EMSCRIPTEN__
            ImGui::Separator();
            bool pending = config::Language_Discs_Pending();
            if (ImGui::MenuItem(TR("overlay.add_languages", "Import from discs on next launch"), nullptr, &pending)) {
                config::Set_Language_Discs_Pending(pending);
            }
#endif
            ImGui::EndMenu();
        }
        ImGui::MenuItem(TR("overlay.mods", "Mods"), nullptr, &g_mods_visible);
#endif
        ImGui::MenuItem(TR("overlay.kites_look", "Kite's look"), "F7", &g_look_visible);
        ImGui::Separator();
        RenderSettings s = settings::get();
        if (ImGui::MenuItem(TR("overlay.edit_hud_layout", "Edit HUD Layout"), nullptr, &s.hud_edit_mode)) settings::set(s);
        ImGui::Separator();
        if (ImGui::MenuItem(TR("overlay.restart_the_game", "Restart the game..."))) ask_restart();
        if (ImGui::MenuItem(TR("overlay.quit_menu", "Quit..."))) ask_quit();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(TR("overlay.online", "Online###online_menu"))) {
        ImGui::MenuItem(TR("overlay.session_and_lobby", "Session and lobby"), "F4", &g_online_visible);
        if (ImGui::MenuItem(TR("overlay.chat", "Chat"), "T", false, online_on && !g_chat_open && !g_mail_visible && !g_bbs_visible)) {
            open_chat();
            g_menu_visible = sControllerMenu;
        }
        if (ImGui::MenuItem(TR("overlay.mail", "Mail"), "F6", g_mail_visible, online_on)) {
            if (g_mail_visible) {
                close_mail();
            }
            else {
                open_mail();
            }
        }
        if (ImGui::MenuItem(TR("overlay.board", "Board"), "F8", g_bbs_visible, online_on)) {
            if (g_bbs_visible) {
                close_bbs();
            }
            else {
                open_bbs();
            }
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Debug")) {
        ImGui::MenuItem("Performance", nullptr, &g_visible);
        ImGui::MenuItem("Party members", nullptr, &g_party_visible);
#if IMOQ_TEST_SWITCHES // (testing tools: not in shipped builds)
        ImGui::MenuItem("Warp", nullptr, &g_warp_visible);
        ImGui::Separator();
        if (ImGui::MenuItem("Save anywhere (slot 12)")) ps2::request_debug_save();
#else
        ImGui::Separator();
#endif
        if (ImGui::MenuItem("GS capture")) { gs::request_capture(); ps2::vu::request_capture(); }
        ImGui::EndMenu();
    }
#ifdef IMOQ_UI_MODS
    ui_mods::draw_menu();
#endif
    const char* hint = sControllerMenu ? TR("overlay.d_pad_move_l3_r3_close", "D-pad  Move  |  L3 + R3  Close") : TR("overlay.or_l3_r3_menu_f2_graphics", "` or L3 + R3  Menu  |  F2  Graphics");
    const float hint_x = touch::in_use() ? 0.0f : ImGui::GetWindowWidth() - ImGui::CalcTextSize(hint).x - ImGui::GetStyle().ItemSpacing.x * 2;
    if (hint_x > ImGui::GetCursorPosX()) {
        ImGui::SameLine(hint_x);
        ImGui::TextDisabled("%s", hint);
    }
    ImGui::EndMainMenuBar();
}

void draw_busy()
{
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(vp->WorkSize.x * 0.55f, 0), ImVec2(vp->WorkSize.x * 0.85f, vp->WorkSize.y));
    ImGui::Begin("##busy", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    double elapsed = std::chrono::duration<double>(Clock::now() - g_busy_since).count();
    static const char* const SPIN[] = { "|", "/", "-", "\\" };
    ImGui::Text("%s  %s", g_busy.c_str(), SPIN[static_cast<int>(elapsed * 4) % 4]);
    ImGui::Separator();
    std::string status = ps2::status_get();
    ImGui::TextWrapped("%s", status.empty() ? "Starting..." : status.c_str());
    ImGui::TextDisabled("%d:%02d", static_cast<int>(elapsed) / 60, static_cast<int>(elapsed) % 60);
    ImGui::End();
}

void init_common(SDL_Window* window)
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::StyleColorsDark();
    g_base_style = ImGui::GetStyle();
    g_window = window;
    g_dpi_dirty = g_ready = true;
    aura::Enable();
    if (const char* e = std::getenv("IMOQ_OVERLAY")) { // IMOQ_OVERLAY=1|mods: start with the performance window open, or the Mods window
        g_mods_visible = std::strcmp(e, "mods") == 0;
        g_visible = !g_mods_visible;
    }
    load_look();
    g_last_frame = Clock::now();
}

} // namespace

void init(SDL_Window* window, SDL_Renderer* renderer)
{
    init_common(window);
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);
    g_renderer = renderer;
    apply_dpi_and_scale();
}

#ifdef IMOQ_VULKAN
void init_vulkan(SDL_Window* window, vk::Renderer* renderer)
{
    init_common(window);
    ImGui_ImplSDL3_InitForVulkan(window);
    auto loader = [](const char* fn, void* user) -> PFN_vkVoidFunction {
        return vkGetInstanceProcAddr(static_cast<vk::Context*>(user)->instance(), fn);
    };
#if IMGUI_VERSION_NUM >= 19200
    ImGui_ImplVulkan_LoadFunctions(renderer->context().api_version(), loader, &renderer->context());
#else
    ImGui_ImplVulkan_LoadFunctions(loader, &renderer->context());
#endif
    ImGui_ImplVulkan_InitInfo info {};
    info.Instance = renderer->context().instance();
    info.PhysicalDevice = renderer->context().physical_device();
    info.Device = renderer->context().device();
    info.QueueFamily = renderer->context().graphics_family();
    info.Queue = renderer->context().graphics_queue();
    info.PipelineCache = renderer->context().pipeline_cache();
#if IMGUI_VERSION_NUM >= 19200
    info.ApiVersion = renderer->context().api_version();
    info.DescriptorPoolSize = 128;
    info.PipelineInfoMain.RenderPass = renderer->swapchain().render_pass();
    info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
#else
    info.DescriptorPool = renderer->imgui_pool();
    info.RenderPass = renderer->swapchain().render_pass();
    info.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
#endif
    info.MinImageCount = 2;
    info.ImageCount = std::max(2u, renderer->swapchain().image_count());
    ImGui_ImplVulkan_Init(&info);
    g_vk = renderer;
    apply_dpi_and_scale();
}

namespace {
void flush_vk_uploads();
}

void shader_progress(VkCommandBuffer cmd, unsigned count, float elapsed_seconds)
{
    // The game UI may already have a frame queued.
    ImGuiContext* game = ImGui::GetCurrentContext();
    if (!sShaderProgress) {
        sShaderProgress = ImGui::CreateContext();
        sShaderProgress->IO.IniFilename = nullptr;
        sShaderProgress->IO.BackendFlags = ImGuiBackendFlags_RendererHasTextures;
        sShaderProgress->IO.Fonts->AddFontDefaultVector();
    }
    ImGui::SetCurrentContext(sShaderProgress);
    const auto extent = g_vk->swapchain().extent();
    const float scale = std::min({ ui_scale() * g_applied_density, extent.width / 320.0f, extent.height / 120.0f });
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = { extent.width / scale, extent.height / scale };
    io.DisplayFramebufferScale = { scale, scale };
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, { 0.5f, 0.5f });
    ImGui::SetNextWindowSize({ std::clamp(io.DisplaySize.x * 0.55f, 280.0f, 540.0f), 76.0f });
    ImGui::Begin("##shaders", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextUnformatted(TR("overlay.compiling_shaders", "Compiling shaders"));
    ImGui::SameLine(ImGui::GetWindowWidth() - 56.0f);
    const int seconds = static_cast<int>(elapsed_seconds);
    ImGui::TextDisabled("%d:%02d", seconds / 60, seconds % 60);
    ImGui::ProgressBar(-elapsed_seconds, { -1.0f, 8.0f });
    ImGui::TextDisabled("%s  %u", TR("overlay.pipelines_ready", "Pipelines ready"), count);
    ImGui::End();
    ImGui::Render();
    ImDrawData* draw = ImGui::GetDrawData();
    ImGui::SetCurrentContext(game);
    std::lock_guard lock(g_vk->context().queue_mutex());
    ImGui_ImplVulkan_RenderDrawData(draw, cmd);
}

void render_vulkan(VkCommandBuffer cmd)
{
    flush_vk_uploads(); // (any made after the frame's windows: before the draw that may use them)
    ImDrawData* draw = ImGui::GetDrawData();
    if (g_ready && g_vk && g_drawn && draw && draw->CmdListsCount > 0) ImGui_ImplVulkan_RenderDrawData(draw, cmd);
}
#endif

#ifdef IMOQ_VULKAN
namespace {
// A texture made for drawing in the overlay with Vulkan: by its ImGui id (the descriptor set).
struct VkTexture {
    VkImage image = VK_NULL_HANDLE;
    VmaAllocation alloc = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
};
std::map<unsigned long long, VkTexture> g_vk_textures;
// Uploads made this frame, sent together (flush_vk_uploads) before the overlay draws: one submit
// and wait each, a window opening with many icons waited on the GPU once per icon.
struct VkUpload {
    VkImage image;
    VkExtent3D extent;
    VkBuffer staging;
    VmaAllocation staging_alloc;
};
std::vector<VkUpload> g_vk_uploads;

void Free_Overlay_Texture(vk::Context& context, unsigned long long id, const VkTexture& texture)
{
    ImGui_ImplVulkan_RemoveTexture(reinterpret_cast<VkDescriptorSet>(static_cast<uintptr_t>(id)));
    vkDestroyImageView(context.device(), texture.view, nullptr);
    vmaDestroyImage(context.allocator(), texture.image, texture.alloc);
}

void flush_vk_uploads()
{
    if (g_vk_uploads.empty() || !g_vk || !g_vk->valid()) {
        return;
    }
    vk::Context& ctx = g_vk->context();
    ctx.submit_immediate([&](VkCommandBuffer cmd) {
        for (const VkUpload& u : g_vk_uploads) {
            VkImageMemoryBarrier b { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = u.image;
            b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
            VkBufferImageCopy region {};
            region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            region.imageExtent = u.extent;
            vkCmdCopyBufferToImage(cmd, u.staging, u.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
            b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        }
    });
    for (const VkUpload& u : g_vk_uploads) {
        vmaDestroyBuffer(ctx.allocator(), u.staging, u.staging_alloc);
    }
    g_vk_uploads.clear();
}

unsigned long long make_vk_texture(int w, int h, const TextureWriter& write)
{
    vk::Context& ctx = g_vk->context();
    VkImageCreateInfo ii { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = VK_FORMAT_R8G8B8A8_UNORM;
    ii.extent = { static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1 };
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo ai {};
    ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    VkTexture t;
    if (vmaCreateImage(ctx.allocator(), &ii, &ai, &t.image, &t.alloc, nullptr) != VK_SUCCESS) {
        return 0;
    }
    // The pixels through a staging buffer, copied with this frame's other uploads (flush_vk_uploads).
    VkDeviceSize bytes = static_cast<VkDeviceSize>(w) * static_cast<VkDeviceSize>(h) * 4;
    VkBufferCreateInfo bi { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bi.size = bytes;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    VmaAllocationCreateInfo sai {};
    sai.usage = VMA_MEMORY_USAGE_AUTO;
    sai.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VkBuffer staging = VK_NULL_HANDLE;
    VmaAllocation staging_alloc = VK_NULL_HANDLE;
    VmaAllocationInfo staging_info {};
    if (vmaCreateBuffer(ctx.allocator(), &bi, &sai, &staging, &staging_alloc, &staging_info) != VK_SUCCESS || !staging_info.pMappedData) {
        vmaDestroyImage(ctx.allocator(), t.image, t.alloc);
        return 0;
    }
    write(static_cast<unsigned int*>(staging_info.pMappedData));
    vmaFlushAllocation(ctx.allocator(), staging_alloc, 0, VK_WHOLE_SIZE);
    g_vk_uploads.push_back({ t.image, ii.extent, staging, staging_alloc }); // (sent with the frame's others)
    bool ok = true;
    VkImageViewCreateInfo vi { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vi.image = t.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = ii.format;
    vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    if (!ok || vkCreateImageView(ctx.device(), &vi, nullptr, &t.view) != VK_SUCCESS) {
        flush_vk_uploads(); // (its copy is queued: sent before the image goes)
        vmaDestroyImage(ctx.allocator(), t.image, t.alloc);
        return 0;
    }
    // (the backend's pool holds 128 sets: the font's and these)
    VkDescriptorSet set = ImGui_ImplVulkan_AddTexture(t.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    if (set == VK_NULL_HANDLE) {
        flush_vk_uploads();
        vkDestroyImageView(ctx.device(), t.view, nullptr);
        vmaDestroyImage(ctx.allocator(), t.image, t.alloc);
        return 0;
    }
    unsigned long long id = reinterpret_cast<uintptr_t>(set);
    g_vk_textures[id] = t;
    return id;
}
} // namespace
#endif

unsigned fonts_generation() { return g_fonts_gen; }

unsigned long long map_texture()
{
#ifdef IMOQ_VULKAN
    if (!g_ready || !g_vk || !g_vk->valid() || !g_vk->map_view()) {
        return 0;
    }
    render::want_map();
    static VkDescriptorSet set = VK_NULL_HANDLE; // (the image lives as long as the renderer)
    if (!set) {
        set = ImGui_ImplVulkan_AddTexture(g_vk->map_view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    return set && g_vk->map_drawn() ? reinterpret_cast<uintptr_t>(set) : 0;
#else
    return 0;
#endif
}

unsigned long long heads_texture()
{
#ifdef IMOQ_VULKAN
    if (!g_ready || !g_vk || !g_vk->valid() || !g_vk->heads_view()) {
        return 0;
    }
    render::want_heads();
    static VkDescriptorSet set = VK_NULL_HANDLE; // (the image lives as long as the renderer)
    if (!set) {
        set = ImGui_ImplVulkan_AddTexture(g_vk->heads_view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    return set ? reinterpret_cast<uintptr_t>(set) : 0;
#else
    return 0;
#endif
}

void want_heads()
{
#ifdef IMOQ_VULKAN
    if (g_ready && g_vk && g_vk->valid()) {
        render::want_heads();
    }
#endif
}

bool head_ready(int slot)
{
#ifdef IMOQ_VULKAN
    if (!g_ready || !g_vk || !g_vk->valid()) {
        return false;
    }
    unsigned long long at = g_vk->head_drawn(slot);
    return at && g_vk->heads_frame() - at < 30;
#else
    (void)slot;
    return false;
#endif
}

unsigned long long make_texture(int w, int h, const TextureWriter& write)
{
    if (!g_ready || w <= 0 || h <= 0) {
        return 0;
    }
#ifdef IMOQ_VULKAN
    if (g_vk && g_vk->valid()) {
        return make_vk_texture(w, h, write);
    }
#endif
    if (g_renderer) {
        SDL_Texture* t = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h); // (R, G, B, A bytes)
        if (!t) {
            return 0;
        }
        std::vector<unsigned int> pixels(static_cast<size_t>(w) * h);
        write(pixels.data());
        SDL_UpdateTexture(t, nullptr, pixels.data(), w * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
        return reinterpret_cast<uintptr_t>(t);
    }
    return 0;
}

void free_textures(const unsigned long long* ids, int n)
{
    if (!g_ready || n <= 0) {
        return;
    }
#ifdef IMOQ_VULKAN
    if (g_vk && g_vk->valid()) {
        vk::Context& ctx = g_vk->context();
        flush_vk_uploads(); // (a texture made and freed before the overlay drew)
        vkDeviceWaitIdle(ctx.device()); // (none may be in a frame still drawing)
        for (int i = 0; i < n; i++) {
            auto it = g_vk_textures.find(ids[i]);
            if (it == g_vk_textures.end()) {
                continue;
            }
            Free_Overlay_Texture(ctx, it->first, it->second);
            g_vk_textures.erase(it);
        }
        return;
    }
#endif
    for (int i = 0; i < n; i++) {
        if (ids[i] && g_renderer) {
            SDL_DestroyTexture(reinterpret_cast<SDL_Texture*>(static_cast<uintptr_t>(ids[i])));
        }
    }
}

void on_dpi_changed() { g_dpi_dirty = true; }
float ui_scale() { return g_applied_scale > 0.0f ? g_applied_scale : 1.0f; }

bool wants_pointer()
{
    return g_ready && (g_menu_visible || (g_visible && !aura::Active()) || g_graphics_visible || g_controls_visible
        || g_party_visible || g_warp_visible || g_mods_visible || g_online_visible || g_look_visible || g_mail_visible || g_bbs_visible
        || g_confirm || join_asking() || server_mods_asking() || mod_link_asking() || terms_asking() || report_asking() || settings::get().hud_edit_mode);
}

bool window_at(float x, float y)
{
    if (!g_ready || !ImGui::GetCurrentContext() || !g_drawn) {
        return false;
    }
    ImGuiWindow* found = nullptr;
    ImGuiWindow* under = nullptr;
    ImGui::FindHoveredWindowEx(ImVec2(x, y), false, &found, &under);
    return found != nullptr;
}

bool scroll_at(float x, float y, float dy)
{
    if (!g_ready || !ImGui::GetCurrentContext() || !g_drawn) {
        return false;
    }
    ImGuiWindow* w = nullptr;
    ImGuiWindow* under = nullptr;
    const ImVec2 at(x, y);
    ImGui::FindHoveredWindowEx(at, false, &w, &under);
    for (; w; w = (w->Flags & ImGuiWindowFlags_ChildWindow) ? w->ParentWindow : nullptr) {
        if (w->TitleBarRect().Contains(at) || (w->ScrollbarY && x >= w->InnerRect.Max.x)) {
            return false;
        }
        if (w->ScrollMax.y > 0.0f && !(w->Flags & ImGuiWindowFlags_NoScrollWithMouse)) {
            if (dy != 0.0f) {
                ImGui::SetScrollY(w, std::clamp(w->Scroll.y - dy, 0.0f, w->ScrollMax.y));
            }
            return true;
        }
    }
    return false;
}

bool screen_up()
{
    return g_modal || !g_busy.empty();
}

void toggle_menu()
{
    if (!g_ready || screen_up()) {
        return;
    }
    if (sControllerMenu) {
        Toggle_Controller_Menu();
    }
    else {
        g_menu_visible = !g_menu_visible;
    }
}

void close_menu()
{
    if (g_menu_visible) {
        toggle_menu();
    }
}

bool Controller_Menu()
{
    return sControllerMenu;
}

static void Close_Panels()
{
    g_visible = g_graphics_visible = g_controls_visible = false;
    g_party_visible = g_warp_visible = g_mods_visible = false;
    g_online_visible = g_look_visible = false;
    if (g_chat_open) {
        close_chat();
    }
    if (g_mail_visible) {
        close_mail();
    }
    if (g_bbs_visible) {
        close_bbs();
    }
    close_report();
    RenderSettings current = settings::get();
    if (current.hud_edit_mode) {
        current.hud_edit_mode = false;
        settings::set(current);
        settings::save();
    }
}

void Toggle_Controller_Menu()
{
    if (!g_ready || g_modal || !g_busy.empty()) {
        return;
    }
    if (sControllerMenu) {
        Close_Panels();
        g_confirm = 0;
        if (!ImGui::GetCurrentContext()->OpenPopupStack.empty()) {
            ImGui::ClosePopupToLevel(0, true);
        }
    }
    input::Wait_For_Release();
    sControllerMenu = !sControllerMenu;
    g_menu_visible = sControllerMenu;
    sFocusToolbar = sControllerMenu;
}

void ask_restart()
{
    g_confirm = 1;
}

void ask_quit()
{
    g_confirm = 2;
}

void shutdown()
{
    if (!g_ready) return;
#ifdef IMOQ_VULKAN
    if (g_vk) {
        flush_vk_uploads();
        vkDeviceWaitIdle(g_vk->context().device());
        for (const auto& [id, texture] : g_vk_textures) {
            Free_Overlay_Texture(g_vk->context(), id, texture);
        }
        g_vk_textures.clear();
        // Let the shared backend release both font atlases.
        if (sShaderProgress) {
            for (auto* texture : sShaderProgress->PlatformIO.Textures) {
                ImGui::GetPlatformIO().Textures.push_back(texture);
            }
        }
        ImGui_ImplVulkan_Shutdown();
        if (sShaderProgress) {
            ImGui::DestroyContext(sShaderProgress);
            sShaderProgress = nullptr;
        }
        g_vk = nullptr;
    }
    else
#endif
    if (g_renderer) { ImGui_ImplSDLRenderer3_Shutdown(); g_renderer = nullptr; }
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    g_window = nullptr;
    g_ready = false;
}

std::string key_use(int sc, int mods)
{
    bool ctrl = (mods & SDL_KMOD_CTRL) != 0;
    if (sc == SDL_SCANCODE_GRAVE) return TR("keys.menu", "menu (`)");
    if ((sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) && (mods & SDL_KMOD_ALT)) return "full screen (Alt+Enter)";
    if (sc == SDL_SCANCODE_F2 && !ctrl) return TR("keys.graphics_display_f2", "Graphics & Display (F2)");
    if (sc == SDL_SCANCODE_F5 && ctrl) return TR("keys.load_again_ctrl_f5", "Load again (Ctrl+F5)");
    if (sc == SDL_SCANCODE_F6 && ctrl) return TR("keys.move_windows_ctrl_f6", "Move windows (Ctrl+F6)");
    // The online branch's: its windows, the chat, and targeting (input.cpp).
    if (sc == SDL_SCANCODE_F4) return TR("keys.session_and_lobby_f4", "Session and lobby (F4)");
    if (sc == SDL_SCANCODE_F6) return TR("keys.mail_f6", "Mail (F6)");
    if (sc == SDL_SCANCODE_F7) return TR("keys.look_f7", "Look (F7)");
    if (sc == SDL_SCANCODE_F8) return TR("keys.board_f8", "board (F8)");
    if (sc == SDL_SCANCODE_T && !mods) return TR("keys.chat_t", "chat (T)");
    if (sc == SDL_SCANCODE_TAB) return TR("keys.targeting_tab", "targeting (Tab)");
    if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F3 && ctrl) return TR("keys.heal_target_ctrl_f1_f3", "Heal target (Ctrl+F1-F3)");
    if (sc == SDL_SCANCODE_R && !mods && imoq_auto_attack_enabled()) return TR("keys.auto_attack_r", "Auto-attack (R)");
    return "";
}

static bool g_keyboard_hidden = false; // a phone's on-screen keyboard was put away

void event(const SDL_Event& e)
{
    if (!g_ready) return;
    if (e.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) g_dpi_dirty = true;
    if (e.type == SDL_EVENT_SCREEN_KEYBOARD_HIDDEN) g_keyboard_hidden = true;
    // Typing, into a box of ours or one of the game's own (a name, an address, a link code): letters
    // are text, not hotkeys (T opened the chat, and the rest of a code went to everyone).
    const bool typing = ImGui::GetIO().WantTextInput || ps2::text::wanted();
#ifdef IMOQ_UI_MODS
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_AC_BACK && !e.key.repeat && !typing && ui_mods::live_navigation()) {
        ui_mods::hotkey_key(SDL_SCANCODE_ESCAPE, 0, false, false);
        return;
    }
    // Mods' hotkeys (input.bind), and the Mods window's rebinding of one (it takes the key).
    if (e.type == SDL_EVENT_KEY_DOWN && ui_mods::hotkey_key(e.key.scancode, e.key.mod, e.key.repeat, typing)) return;
#endif
    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && !input::capturing() && !typing) {
        if (e.key.scancode == SDL_SCANCODE_GRAVE) {
            toggle_menu();
        }
        else if (e.key.scancode == SDL_SCANCODE_AC_BACK) { // (Android's Back)
            toggle_menu();
        }
        else if (e.key.scancode == SDL_SCANCODE_F2 && !(e.key.mod & SDL_KMOD_CTRL)) g_graphics_visible = !g_graphics_visible;
        if (e.key.scancode == SDL_SCANCODE_F4) {
            g_online_visible = !g_online_visible;
        }
        if (e.key.scancode == SDL_SCANCODE_F7) {
            g_look_visible = !g_look_visible;
        }
        if (e.key.scancode == SDL_SCANCODE_T && !g_chat_open && !g_mail_visible && !g_bbs_visible && online::started()) {
            open_chat();
        }
        if (e.key.scancode == SDL_SCANCODE_F6 && !(e.key.mod & SDL_KMOD_CTRL) && online::started()) { // (Ctrl+F6: UI mods' layout)
            if (g_mail_visible) {
                close_mail();
            }
            else {
                open_mail();
            }
        }
        if (e.key.scancode == SDL_SCANCODE_F8 && online::started()) {
            if (g_bbs_visible) {
                close_bbs();
            }
            else {
                open_bbs();
            }
        }
#ifdef IMOQ_UI_MODS
        if (e.key.scancode == SDL_SCANCODE_F5 && (e.key.mod & SDL_KMOD_CTRL)) {
            ui_mods::request_reload(); // (Ctrl+F5: the UI mods' scripts loaded again)
        }
        if (e.key.scancode == SDL_SCANCODE_F6 && (e.key.mod & SDL_KMOD_CTRL)) {
            ui_mods::toggle_layout(); // (Ctrl+F6: move the UI mods' windows)
        }
#endif
    }
    ImGui_ImplSDL3_ProcessEvent(&e);
}

// UI mods' chat (port/host/ui_mods_chat.cpp): open, just opened (its box takes the keyboard: the
// "t" that opened it is dropped), close, and draw the window itself this frame.
bool chat_open()
{
    return g_chat_open;
}

bool chat_just_opened()
{
    if (g_chat_open && g_chat_focus) {
        ImGui::GetIO().InputQueueCharacters.resize(0);
        return true;
    }
    return false;
}

void chat_close()
{
    if (g_chat_open) {
        close_chat();
    }
}

// UI mods' chat.open() (on the player's click): as T, when T would open it.
bool chat_request_open()
{
    if (!g_chat_open && !g_mail_visible && !g_bbs_visible && online::started()) {
        open_chat();
    }
    return g_chat_open;
}

// UI mods' chat.say/chat.tell with opts.keep_open (request 59): the chat stays open, and next
// frame just_opened() is true again so the mod's box (which Enter let go) takes the keyboard back.
void chat_keep_open()
{
    if (g_chat_open) {
        g_chat_refocus = true;
    }
}

void chat_replace()
{
    g_chat_replaced = true;
}

bool mouse_wanted()
{
    return g_showing && ImGui::GetIO().WantCaptureMouse;
}

void set_modal(void (*draw)())
{
    g_modal = draw;
}

void set_busy(const std::string& title)
{
    if (!title.empty() && g_busy.empty()) g_busy_since = Clock::now();
    g_busy = title;
}

// Autosave's notice (issue #7): its text, whether it saved, until when (SDL ticks).
std::string g_autosave_notice;
bool g_autosave_ok = false;
uint64_t g_autosave_until = 0;

#ifdef IMOQ_HAVE_ASSETS
// Once a start, when every mod's check is done: which have a newer version out, for a while.
std::vector<std::string> g_mod_notice;
uint64_t g_mod_notice_until = 0;

bool mod_update_notice()
{
    static unsigned seen = ~0u;
    static bool told = false;
    const unsigned now = mod_updates::generation();
    if (now != seen) {
        seen = now;
        g_mod_info = mod_updates::list();
        bool waiting = false;
        std::vector<std::string> lines;
        for (const mod_updates::Info& i : g_mod_info) {
            waiting |= i.phase == mod_updates::Info::kWaiting;
            if (i.phase == mod_updates::Info::kNewer) {
                lines.push_back(i.version.empty() ? PC_LocFormat(TR("overlay.mod_0_1_is_out_old_copy", "{0} {1} is out: you have an old copy"), { i.title, i.latest })
                                                  : PC_LocFormat(TR("overlay.mod_0_1_is_out_you_have_2", "{0} {1} is out: you have {2}"), { i.title, i.latest, i.version }));
            }
        }
        if (!told && !waiting && !lines.empty()) {
            told = true;
            g_mod_notice = lines;
            g_mod_notice_until = SDL_GetTicks() + 15000;
        }
    }
    return SDL_GetTicks() < g_mod_notice_until;
}

void draw_mod_update_notice(float above)
{
    const float a = std::min(1.0f, static_cast<float>(g_mod_notice_until - SDL_GetTicks()) / 1000.0f);
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x - px(12), (above > 0.0f ? above + px(6) : px(12))), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.75f * a);
    if (ImGui::Begin("##modupdates", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav)) {
        for (const std::string& l : g_mod_notice) {
            ImGui::TextColored(ImVec4(0.6f, 0.85f, 1.0f, a), "%s", l.c_str());
        }
        ImGui::TextColored(ImVec4(0.85f, 0.85f, 0.85f, a), "%s", TR("overlay.see_the_mods_window", "See the Mods window"));
    }
    ImGui::End();
}
#endif

#if IMOQ_TEST_SWITCHES
// IMOQ_TEST_KEYS=T@2000,Return@2030,... (testing): each key (SDL's name) pressed at that frame and let go
// 3 on, as SDL events, whatever window has the keyboard.
static void test_keys()
{
    static const char* keys = std::getenv("IMOQ_TEST_KEYS");
    static int frame;
    if (!keys) {
        return;
    }
    frame++;
    for (const char* k = keys; k && *k; k = std::strchr(k, ',') ? std::strchr(k, ',') + 1 : nullptr) {
        char name[32];
        int at;
        if (std::sscanf(k, "%31[^@]@%d", name, &at) != 2 || (frame != at && frame != at + 3)) {
            continue;
        }
        SDL_Event e = {};
        e.type = frame == at ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.windowID = SDL_GetWindowID(g_window);
        e.key.scancode = SDL_GetScancodeFromName(name);
        e.key.key = SDL_GetKeyFromScancode(e.key.scancode, SDL_KMOD_NONE, false);
        e.key.down = frame == at;
        SDL_PushEvent(&e);
        if (frame == at) {
            ps2_log("[test] key %s (WantTextInput %d)", name, ImGui::GetIO().WantTextInput ? 1 : 0);
        }
    }
}

// IMOQ_TEST_CLICK=X,Y,START,GAP,N (testing): N left clicks on the overlay at X, Y (the window's pixels),
// the first START frames in, then every GAP: what a UI mod only does on the player's click, in a
// scripted run whose window nobody has in front. More after a ';', in the order they start.
static void test_click()
{
    static int x, y, start, gap, n = -1, frame;
    static const char* more = nullptr;
    if (n < 0 || (n && more && frame + 1 >= start + gap * n)) {
        const char* e = n < 0 ? std::getenv("IMOQ_TEST_CLICK") : more;
        n = e && std::sscanf(e, "%d,%d,%d,%d,%d", &x, &y, &start, &gap, &n) == 5 && gap > 20 && n > 0 ? n : 0;
        more = e ? std::strchr(e, ';') : nullptr;
        more = more ? more + 1 : nullptr;
    }
    if (!n || ++frame < start || frame >= start + gap * n) {
        return;
    }
    int at = (frame - start) % gap;
    ImGuiIO& io = ImGui::GetIO();
    if (at < 12) { // (the real pointer's events may come between: put back every frame of the click)
        io.AddMousePosEvent(static_cast<float>(x), static_cast<float>(y));
    }
    if (at == 4 || at == 8) {
        io.AddMouseButtonEvent(0, at == 4);
        if (at == 4) {
            ps2_log("[overlay] IMOQ_TEST_CLICK: %d,%d at frame %d", x, y, frame);
        }
    }
}
#endif

#ifdef IMOQ_HAVE_ASSETS
#ifndef __EMSCRIPTEN__
// Text as rows of its own, broken between words to fit the page.
static void Aura_Text(aura::Page& page, const std::string& text)
{
    constexpr size_t kWidth = 38;
    for (size_t at = 0; at < text.size();) {
        size_t end = text.size();
        if (end - at > kWidth) {
            end = text.rfind(' ', at + kWidth);
            if (end == std::string::npos || end <= at) {
                end = std::min(text.find(' ', at), text.size());
            }
        }
        page.Add({ text.substr(at, end - at), " ", PC_DT_INFO });
        at = end + 1;
    }
}

// "Get mods...", as the Mods window has it: a mod's row opens what it is and its Add.
static void Aura_Get_Mods(aura::Page& page)
{
    static std::vector<assets::ModEntry> have;
    static Clock::time_point asked;
    static bool was_adding;
    if (assets::mods_folder().empty()) {
        return;
    }
    const auto list = mod_updates::catalog();
    if (page.Entered && page.Path.empty() && (list.state != mod_updates::Catalog::kReady || Clock::now() - asked > std::chrono::minutes(5))) {
        asked = Clock::now();
        mod_updates::catalog_ask();
    }
    AddMod::State adding;
    std::string why;
    {
        std::lock_guard lock(g_add.mutex);
        adding = g_add.state;
        why = g_add.error;
        if (adding == AddMod::kAdded && !g_mods_visible) {
            g_add.state = AddMod::kIdle;
        }
    }
    const bool busy = adding == AddMod::kWorking || adding == AddMod::kAsk;
    if (page.Entered || was_adding != busy) {
        have = assets::mods_list();
        was_adding = busy;
    }
    if (page.Path.empty() && list.state == mod_updates::Catalog::kAsking) {
        page.Add({ TRG("options.checking", "Checking..."), " ", PC_DT_INFO });
    }
    if (page.Path.empty() && list.state == mod_updates::Catalog::kFailed) {
        if (page.Add({ TRG("options.add_failed", "Try again"), "", PC_DT_ACTION, TRG("options.list_failed", "The list of mods couldn't be read.") })) {
            mod_updates::catalog_ask();
        }
        Aura_Text(page, list.error);
    }
    const char* add = TRG("options.get_mod", "Add");
    for (const auto& mod : list.mods) {
        const auto own = find_mod(have, mod.id);
        const bool waits = own != have.end() && own->enabled && !own->loaded;
        const bool getting = busy && g_getting == mod.id;
        const char* status = getting ? TRG("options.downloading", "Downloading...")
            : waits ? TRG("options.ready", "Ready on restart")
            : own != have.end() ? TRG("options.have_mod", "You have it")
            : mod.too_new ? TRG("options.needs_newer", "Needs a newer Aura")
            : "";
        if (!page.Submenu(mod.title + " " + mod.version, true, status, TRG("options.about_mod", "See what this mod does and add it."))) {
            continue;
        }
        if (waits) {
            if (page.Add({ TRG("options.restart_now", "Restart now"), status, PC_DT_CONFIRM, TRG("options.unsaved", "Unsaved progress will be lost.") })) {
                config::request_restart();
            }
        }
        else if (status[0]) {
            page.Add({ status, " ", PC_DT_INFO });
        }
        else {
            char size[32];
            std::snprintf(size, sizeof(size), "%.1f MB", static_cast<double>(mod.size) / 1e6);
            if (page.Add({ add, size, busy ? PC_DT_DISABLED : PC_DT_ACTION, TRG("options.get_mod_hint", "Download this mod. It loads on restart.") })) {
                get_mod(mod.id);
            }
            if (adding == AddMod::kFailed && g_getting == mod.id) {
                Aura_Text(page, PC_LocFormat(TRG("options.couldnt_add", "Couldn't add it: {0}"), { why }));
            }
        }
        Aura_Text(page, mod.about);
        break;
    }
}
#endif

#if defined(IMOQ_HAVE_ASSETS) && !defined(__EMSCRIPTEN__)
static std::string Artwork_Size(uint64_t bytes)
{
    char text[24];
    std::snprintf(text, sizeof text, bytes >= 1000000000 ? "%.1f GB" : "%.0f MB", static_cast<double>(bytes) / (bytes >= 1000000000 ? 1e9 : 1e6));
    return text;
}

// Enhanced artwork (artwork.h): each pack a group with its state and what can be done with it.
static void Aura_Artwork(aura::Page& page)
{
    using artwork::Pack;
    if (!artwork::available()) {
        return;
    }
    if (page.Entered) {
        artwork::ask();
    }
    // (asked twice a second: it looks at the files)
    static artwork::List list;
    static Clock::time_point asked;
    static bool again;
    if (page.Entered || again || Clock::now() - asked > std::chrono::milliseconds(500)) {
        list = artwork::list();
        asked = Clock::now();
        again = false;
    }
    if (page.Path.empty() && list.state == artwork::List::kAsking) {
        page.Add({ TRG("options.checking", "Checking..."), " ", PC_DT_INFO });
    }
    if (page.Path.empty() && list.state == artwork::List::kFailed) {
        if (page.Add({ TRG("options.add_failed", "Try again"), "", PC_DT_ACTION, TRG("options.artwork_list_failed", "The list of artwork couldn't be read.") })) {
            artwork::ask();
        }
        Aura_Text(page, list.error);
    }
    const char* restart_hint = TRG("options.unsaved", "Unsaved progress will be lost.");
    for (const Pack& pack : list.packs) {
        const bool busy = pack.state == Pack::kWaiting || pack.state == Pack::kDownloading || pack.state == Pack::kChecking;
        const int percent = pack.size ? static_cast<int>(100 * (pack.size - pack.left) / pack.size) : 0;
        const std::string progress = std::to_string(percent) + "%";
        std::string status;
        if (pack.removed) {
            status = TRG("options.artwork_removing", "Removed on restart");
        }
        else if (pack.state == Pack::kFailed) {
            status = TRG("options.artwork_failed", "Download failed");
        }
        else if (busy) {
            status = pack.state == Pack::kWaiting ? TRG("options.artwork_waiting", "Waiting") : progress;
        }
        else if (pack.state == Pack::kPaused) {
            status = PC_LocFormat(TRG("options.artwork_paused", "Paused, {0}"), { progress });
        }
        else if (pack.too_new && !pack.installed) {
            status = TRG("options.needs_newer", "Needs a newer Aura");
        }
        else if (pack.update) {
            status = TRG("options.update", "Update");
        }
        else if (pack.installed) {
            status = pack.stale ? TRG("options.ready", "Ready on restart") : pack.on ? TRG("options.on", "On") : TRG("options.off", "Off");
        }
        else {
            status = Artwork_Size(pack.size);
        }
        if (!page.Submenu(pack.title, true, status, TRG("options.artwork_open", "View details, download or remove."))) {
            continue;
        }
        if (busy) {
            if (page.Add({ TRG("options.artwork_pause", "Pause"), pack.state == Pack::kChecking ? TRG("options.checking", "Checking...") : progress, PC_DT_ACTION,
                    TRG("options.artwork_pause_hint", "Progress is saved, even if you close the game.") })) {
                artwork::pause(pack.id);
                again = true;
            }
            page.Add({ TRG("options.artwork_left", "Remaining"), Artwork_Size(pack.left), PC_DT_INFO });
        }
        else if ((pack.left || pack.update || !pack.installed) && !pack.too_new && !pack.removed) {
            const bool begun = pack.state == Pack::kPaused || pack.state == Pack::kFailed;
            const char* label = pack.state == Pack::kFailed ? TRG("options.add_failed", "Try again")
                : begun ? TRG("options.artwork_continue", "Continue")
                : pack.installed ? TRG("options.artwork_get_update", "Download update")
                : TRG("options.artwork_download", "Download");
            if (page.Add({ label, Artwork_Size(pack.left), PC_DT_ACTION, TRG("options.artwork_download_hint", "Keep playing, then restart to use it.") })) {
                artwork::download(pack.id);
                again = true;
            }
            page.Add({ TRG("options.artwork_space", "Free disk space"), Artwork_Size(artwork::free_space()), PC_DT_INFO });
        }
        if (pack.state == Pack::kFailed) {
            Aura_Text(page, PC_LocFormat(TRG("options.artwork_why", "Download stopped: {0}"), { pack.error }));
        }
        if (pack.installed && !pack.removed) {
            bool on = pack.on;
            if (page.Toggle(TRG("options.artwork_use", "Use this artwork"), on, nullptr, TRG("options.artwork_use_hint", "Takes effect after a restart."))) {
                artwork::enable(pack.id, on);
                again = true;
            }
        }
        if (pack.stale && !busy && page.Add({ TRG("options.restart_now", "Restart now"), TRG("options.to_apply_the_changes", "to apply the changes"), PC_DT_CONFIRM, restart_hint })) {
            config::request_restart();
        }
        if (pack.removed) {
            if (page.Add({ TRG("options.keep", "Keep"), "", PC_DT_ACTION, TRG("options.removing", "Will be removed on restart. Select Keep to undo.") })) {
                artwork::remove(pack.id, false);
                again = true;
            }
        }
        else if (!busy && (pack.installed || pack.left < pack.size)) {
            const bool whole = pack.installed;
            if (page.Add({ whole ? TRG("options.remove", "Remove") : TRG("options.artwork_give_up", "Delete partial download"), Artwork_Size(whole ? pack.size : pack.size - pack.left), PC_DT_CONFIRM,
                    TRG("options.artwork_remove_hint", "Frees disk space. You can download it again.") })) {
                artwork::remove(pack.id, true);
                again = true;
            }
        }
        Aura_Text(page, pack.about);
        break;
    }
}
#endif

static void Aura_Mods(aura::Page& page)
{
#ifndef __EMSCRIPTEN__
    if (page.Id == PC_DT_PAGE_GET_MODS) {
        Aura_Get_Mods(page);
        return;
    }
#endif
    if (page.Id == PC_DT_PAGE_UPDATES) {
        bool enabled = mod_updates::enabled();
        const char* check = TRG("options.updates_summary", "Check for new mod versions.");
        if (page.Toggle(TRG("options.check_startup", "Check at startup"), enabled, nullptr, check)) {
            mod_updates::enable(enabled);
        }
        const char* blocked = enabled ? nullptr : TRG("options.updates_hint", "Turn on update checks first.");
        if (page.Add({ TRG("options.check_now", "Check now"), "", enabled ? PC_DT_ACTION : PC_DT_DISABLED, blocked ? blocked : check })) {
            mod_updates::check();
        }
        for (const auto& mod : g_mod_info) {
            if (!mod.site.empty()) {
                bool on = !mod.off;
                if (page.Toggle(mod.title.c_str(), on, blocked, TRG("options.check_mod_hint", "Include this mod in update checks."))) {
                    mod_updates::enable_mod(mod.mod, on);
                }
            }
            if (mod.phase == mod_updates::Info::kNewer) {
                const char* hint = mod.changed ? TRG("options.update_warning", "Replaces your modified copy on restart.")
                    : TRG("options.replacing", "A new copy will load on restart.");
                if (mod.can_update && page.Add({ mod.title, TRG("options.update", "Update"), PC_DT_CONFIRM, hint })) {
                    mod_updates::update(mod.mod);
                }
                if (!mod.page.empty() && page.Add({ mod.title, TRG("options.website", "Open website"), PC_DT_CONFIRM,
                        TRG("options.website_hint", "Open this mod's page in a browser.") })) {
                    SDL_OpenURL(mod.page.c_str());
                }
            }
            else if (mod.phase != mod_updates::Info::kNone) {
                const char* status = nullptr;
                switch (mod.phase) {
                case mod_updates::Info::kCurrent: status = TRG("options.current", "Up to date"); break;
                case mod_updates::Info::kWaiting: status = TRG("options.checking", "Checking..."); break;
                case mod_updates::Info::kFailed: status = TRG("options.check_failed", "Check failed"); break;
                case mod_updates::Info::kDownloading: status = TRG("options.downloading", "Downloading..."); break;
                default: status = TRG("options.ready", "Ready on restart"); break;
                }
                page.Add({ mod.title + " " + mod.version, status, PC_DT_INFO });
            }
        }
        return;
    }
#ifndef __EMSCRIPTEN__
    const auto folder = assets::mods_folder();
    if (folder.empty()) {
        return;
    }
    static std::vector<std::pair<std::string, ModPending>> files;
    static bool refresh;
    if (page.Entered || refresh) {
        files.clear();
        for (const auto& mod : assets::mods_list()) {
            files.emplace_back(mod.name, mod_pending(folder, mod.name));
        }
        refresh = false;
    }
    {
        std::unique_lock lock(g_add.mutex);
        if (g_add.state == AddMod::kWorking) {
            page.Add({ TRG("options.adding", "Adding mod..."), "", PC_DT_INFO });
        }
        else if (g_add.state == AddMod::kAsk) {
            const char* hint = TRG("options.replace_hint", "Your old copy is kept in the mods folder.");
            if (page.Add({ TRG("options.replace", "Replace mod"), g_add.what.replaces, PC_DT_CONFIRM, hint })) {
                lock.unlock();
                add_mod_put();
            }
            else if (page.Add({ TRG("options.cancel_add", "Cancel installation"), "", PC_DT_ACTION,
                         TRG("options.cancel_install_hint", "Discard the pending installation.") })) {
                std::error_code error;
                std::filesystem::remove_all(add_mod_file().parent_path(), error);
                g_add.state = AddMod::kIdle;
            }
        }
        else {
            if (g_add.state == AddMod::kAdded) {
                refresh = true;
                g_add.state = AddMod::kIdle;
            }
            const bool failed = g_add.state == AddMod::kFailed;
            if (page.Add({ TRG("options.add_mod", "Add a mod"), failed ? TRG("options.add_failed", "Try again") : "ZIP", PC_DT_ACTION,
                    TRG("options.add_mod_hint", "Choose a ZIP file to install.") })) {
                lock.unlock();
                add_mod_choose();
            }
        }
    }
    if (page.Add({ TRG("options.refresh", "Refresh"), "", PC_DT_ACTION, TRG("options.refresh_hint", "Scan the mods folder again.") })) {
        refresh = true;
    }
    for (const auto& [name, pending] : files) {
        const bool busy = Mod_Downloading(name);
        const bool keep = pending == ModPending::kRemoved;
        const char* hint = keep ? TRG("options.removing", "Will be removed on restart. Select Keep to undo.")
            : pending == ModPending::kNewCopy ? TRG("options.replacing", "A new copy will load on restart.")
            : TRG("options.remove_hint", "Changes apply the next time the game starts.");
        if (!page.Add({ name, keep ? TRG("options.keep", "Keep") : TRG("options.remove", "Remove"), busy ? PC_DT_DISABLED : PC_DT_CONFIRM, hint })) {
            continue;
        }
        if (keep) {
            mod_keep(folder, name);
        }
        else if (mod_remove(folder, name)) {
            mod_updates::dropped(name);
        }
        refresh = true;
    }
#endif
}
#endif

static void Aura_Tools(aura::Page& page)
{
    if (page.Id == PC_DT_PAGE_TOOLS) {
        page.Toggle(TRG("options.performance", "Performance monitor"), g_visible, nullptr, TRG("options.monitor_hint", "Show frame rate and rendering time."));
        if (g_visible) {
            char rates[48];
            std::snprintf(rates, sizeof(rates), "%.1f FPS  %.2f ms", g_rates.host_fps, g_rates.frame_ms_avg);
            page.Add({ TRG("options.display", "Display"), rates, PC_DT_INFO, TRG("options.monitor_hint", "Show frame rate and rendering time.") });
        }
        int state;
        const bool loaded = imoq_party_info(1, &state);
        const char* blocked = loaded ? nullptr : TRG("options.load_first", "Load a game first.");
        page.Link(PC_DT_PAGE_PARTY, blocked);
    }
    else if (page.Id == PC_DT_PAGE_PARTY) {
        const char* load = TRG("options.load_first", "Load a game first.");
        int state;
        if (!imoq_party_info(1, &state)) {
            page.Add({ load, "", PC_DT_INFO });
            return;
        }
        const char* hint = TRG("options.party_hint", "Change who can join the party.");
        if (page.Add({ TRG("options.unlock_members", "Unlock this volume's members"), "", PC_DT_CONFIRM, hint })) {
            Unlock_Members();
        }
        for (int member = 1; member < static_cast<int>(std::size(kMembers)); ++member) {
            if (imoq_party_info(member, &state)) {
                bool unlocked = state & 1;
                const char* blocked = state & 4 ? TRG("options.already_in_party", "Already in your party.") : nullptr;
                if (page.Toggle(kMembers[member], unlocked, blocked, hint)) {
                    imoq_party_request(member, unlocked);
                }
            }
        }
    }
}

static void Aura_Page(aura::Page& page)
{
    switch (page.Id) {
    case PC_DT_PAGE_CONTROLS:
    case PC_DT_PAGE_BINDINGS:
    case PC_DT_PAGE_POINTER:
        aura::Controls(page);
        break;
    case PC_DT_PAGE_INTERFACE:
    case PC_DT_PAGE_MOD_MENU:
    case PC_DT_PAGE_SHORTCUTS:
#ifdef IMOQ_UI_MODS
        aura::Interface(page);
#else
        page.Link(PC_DT_PAGE_MODS);
#endif
        break;
    case PC_DT_PAGE_ARTWORK:
#if defined(IMOQ_HAVE_ASSETS) && !defined(__EMSCRIPTEN__)
        Aura_Artwork(page);
#endif
        break;
    case PC_DT_PAGE_GET_MODS:
    case PC_DT_PAGE_PACKS:
    case PC_DT_PAGE_UPDATES:
#ifdef IMOQ_HAVE_ASSETS
        Aura_Mods(page);
#endif
        break;
    default:
        Aura_Tools(page);
        break;
    }
}

void frame()
{
    if (!g_ready) return;
#if IMOQ_TEST_SWITCHES
    test_keys();
#endif
    ps2::perf::g_count_pixels.store(g_visible && g_rates.cpu_raster, std::memory_order_relaxed);
    static bool sampled = false;
    if (g_visible && !sampled) { // (reopened: no sample spanning the time hidden)
        g_last_frame = Clock::now();
        g_window_hist.clear();
    }
    sampled = g_visible;
    if (g_visible) {
        Clock::time_point now = Clock::now();
        float fm = std::chrono::duration<float, std::milli>(now - g_last_frame).count();
        push_hist(g_frame_ms, fm);
        g_last_frame = now;
        g_window_hist.push_back(take(fm));
        while (g_window_hist.size() > 2 && std::chrono::duration<double>(g_window_hist.back().t - g_window_hist[1].t).count() >= 1.0)
            g_window_hist.pop_front();
        g_rates = compute(g_window_hist);
        push_hist(g_game_fps, static_cast<float>(g_rates.game_fps));
    }

    CoopLabel coop = coop_label();
#ifdef IMOQ_UI_MODS
    bool ui_mods_on = ui_mods::active(); // (UI mods draw every frame, the overlay's windows closed or not)
#else
    bool ui_mods_on = false;
#endif
    // Autosave's results (issue #7): a notice for a few seconds; UI mods hear of each (on("autosave")).
    {
        imoq_autosave got[8];
        int n = ps2::autosave_take(got, 8);
        for (int i = 0; i < n; i++) {
            char line[192];
            if (got[i].ok) {
                std::snprintf(line, sizeof line, TR("overlay.autosaved_file_d", "Autosaved (file %d)"), got[i].file + 1);
            }
            else {
                std::snprintf(line, sizeof line, TR("overlay.autosave_skipped_s", "Autosave skipped: %s"), got[i].why);
            }
            g_autosave_notice = line;
            g_autosave_ok = got[i].ok != 0;
            g_autosave_until = SDL_GetTicks() + 3500;
#ifdef IMOQ_UI_MODS
            ui_mods::autosave_event(got[i].file, got[i].ok != 0, got[i].why);
#endif
        }
    }
    bool chat = chat_showing();
    std::vector<online::LootOffer> loot_offers;
    // --loot-native: the game asks in its own window instead (port/game/net_enemies.cpp).
    static const bool loot_native = std::getenv("IMOQ_LOOT_NATIVE") && *std::getenv("IMOQ_LOOT_NATIVE") && *std::getenv("IMOQ_LOOT_NATIVE") != '0';
    if (!loot_native && online::started()) {
        loot_offers = online::loot_offers();
    }
    bool loot = !loot_offers.empty();
    bool toasts = pickup_toasts_update();
    bool connection = connection_notice_update();
    board_request_update();
    bool friend_join = join_notice_update();
    const bool server_mods = server_mods_update();
    const bool link = mod_link_update();
    const bool safety = terms_asking() || report_asking();
    bool auto_marker = auto_attack_marker_wanted();
    bool notice = !g_autosave_notice.empty() && SDL_GetTicks() < g_autosave_until;
    // The check at start found an update: said once, for 15 s, in the top right corner (PC
    // Settings' Updates row says so too, for as long as it waits).
    static uint64_t update_until = 0;
    static std::string update_line;
    if (update_line.empty()) {
        updater::State u = updater::state();
        if (u.automatic && u.phase == updater::Phase::Available) {
            update_line = PC_LocFormat(TR("overlay.update_available_0", "Update available: {0}"), { updater::short_version(u.latest) });
            update_until = SDL_GetTicks() + 15000;
        }
    }
    const bool update_notice = !update_line.empty() && SDL_GetTicks() < update_until;
#ifdef IMOQ_HAVE_ASSETS
    const bool mod_notice = mod_update_notice();
#else
    const bool mod_notice = false;
#endif
    const bool popup = !GImGui->OpenPopupStack.empty();
    const bool pointer = input::Cursor_Active();
    bool navigate = g_modal || popup || server_mods || link || safety || (aura::Active() && settings::get().hud_edit_mode);
#ifdef IMOQ_UI_MODS
    const bool menu = ui_mods::menu_takes_pad();
    navigate |= menu || ui_mods::editor_open();
#endif
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigNavCursorVisibleAlways = !pointer && (sControllerMenu || (navigate && input::last_device() == "pad"));
    constexpr ImGuiConfigFlags navigation_flags = ImGuiConfigFlags_NavEnableGamepad | ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags &= ~navigation_flags;
    if (navigate) {
        io.ConfigFlags |= navigation_flags;
    }
    else if (sControllerMenu) {
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    }
    SoftwareKeyboard::Update(g_window, input::Navigation_Pad());
    // Run a final frame to release the software cursor and text focus.
    if (!aura::Needs_Frame() && !wants_pointer() && !pointer && !io.MouseDrawCursor && !io.WantTextInput && !coop.text && g_busy.empty() && !ui_mods_on &&
        !g_modal && !notice && !mod_notice && !chat && !loot && !toasts && !connection && !friend_join && !server_mods && !link && !safety && !update_notice && !auto_marker && !touch::visible() && !SoftwareKeyboard::Active()) {
        g_showing = g_drawn = false;
        return;
    }

    apply_dpi_and_scale();
    if (!g_showing) {
        // The first frame after a while with no window: ImGui saw every event meanwhile (they
        // all go to it) but ran no frames, and handles a queue's button changes one a frame, so
        // the clicks and mouse-look drags of a stretch of play would be replayed for seconds
        // before a window that just opened (a loot roll's) could be clicked. They
        // are dropped, with any key or button it still thought held.
        io.ClearEventsQueue();
        io.ClearInputKeys();
        io.ClearInputMouse();
    }
    g_showing = true;

#ifdef IMOQ_VULKAN
    if (g_vk) ImGui_ImplVulkan_NewFrame(); else
#endif
    ImGui_ImplSDLRenderer3_NewFrame();
    SDL_Gamepad* controller = input::Navigation_Pad();
    const bool typing = SoftwareKeyboard::Active();
    if (typing || pointer) {
        controller = nullptr;
        for (int key = ImGuiKey_GamepadStart; key <= ImGuiKey_GamepadRStickDown; ++key) {
            io.AddKeyEvent(static_cast<ImGuiKey>(key), false);
        }
    }
#ifdef IMOQ_UI_MODS
    const bool manual_nav = !typing && !pointer && !g_modal && !server_mods && !link && !safety && !sControllerMenu && !ui_mods::in_layout() && (menu || ui_mods::live_navigation());
    if (manual_nav) {
        controller = nullptr;
    }
#endif
    ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_Manual, &controller, controller ? 1 : 0);
    ImGui_ImplSDL3_NewFrame();
    input::Cursor_Frame();
#ifdef IMOQ_UI_MODS
    if (manual_nav) {
        io.ConfigNavCursorVisibleAlways = input::last_device() == "pad";
        ui_mods::navigation_frame();
        input::Navigation_Sticks(menu || popup);
    }
#endif
#if IMOQ_TEST_SWITCHES
    test_click();
#endif
    // ImGui handles Back inside a popup, a child window or an active widget first.
    ImGuiContext& context = *ImGui::GetCurrentContext();
    const bool back = sControllerMenu && !context.ActiveId && context.OpenPopupStack.empty()
        && !(context.NavWindow && (context.NavWindow->Flags & ImGuiWindowFlags_ChildWindow));
    ImGui::NewFrame();
    aura::Pump(Aura_Page);
    if (back && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
        if (context.NavWindow && context.NavWindow->Flags & ImGuiWindowFlags_MenuBar) {
            Toggle_Controller_Menu();
        }
        else {
            Close_Panels();
            sFocusToolbar = true;
        }
    }
    if (g_keyboard_hidden) {
        g_keyboard_hidden = false;
        if (!typing && io.WantTextInput && !SDL_ScreenKeyboardShown(g_window)) {
            ImGui::ClearActiveID(); // (the next tap in the box asks for the keyboard again)
            if (g_chat_open) {
                close_chat();
            }
        }
    }
    const bool hud_edit = settings::get().hud_edit_mode;
    if (touch::visible()) {
        touch::draw();
    }
#ifdef IMOQ_UI_MODS
    if (ui_mods_on) {
        ui_mods::frame(); // (first: the mods' parts are under the overlay's windows)
    }
#endif

    float coop_bottom = 0.0f;
    if (coop.text) coop_bottom = draw_coop_label(coop);
    if (notice) { // (autosave's notice: top centre, fading)
        float left = (float)(g_autosave_until - SDL_GetTicks()) / 1000.0f;
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, px(12)), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        ImGui::SetNextWindowBgAlpha(0.7f * std::min(1.0f, left));
        if (ImGui::Begin("##autosave", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav)) {
            ImGui::TextColored(g_autosave_ok ? ImVec4(0.6f, 1.0f, 0.65f, std::min(1.0f, left)) : ImVec4(1.0f, 0.75f, 0.5f, std::min(1.0f, left)), "%s", g_autosave_notice.c_str());
        }
        ImGui::End();
    }
    float notices_bottom = 0.0f; // (the game's own update first, the mods' under it)
    if (update_notice) {
        float left = (float)(update_until - SDL_GetTicks()) / 1000.0f;
        float a = std::min(1.0f, left);
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - px(12), px(12)), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
        ImGui::SetNextWindowBgAlpha(0.75f * a);
        if (ImGui::Begin("##update", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav)) {
            ImGui::TextColored(ImVec4(0.6f, 0.85f, 1.0f, a), "%s", update_line.c_str());
            ImGui::TextColored(ImVec4(0.85f, 0.85f, 0.85f, a), "%s", TR("overlay.install_it_from_the_desktop_pc", "Install it from the desktop: Aura Settings > Updates"));
        }
        notices_bottom = ImGui::GetWindowPos().y + ImGui::GetWindowSize().y;
        ImGui::End();
    }
#ifdef IMOQ_HAVE_ASSETS
    if (mod_notice) {
        draw_mod_update_notice(notices_bottom);
    }
#endif
    if (!g_busy.empty()) draw_busy();
    if (g_modal) g_modal();
    if (sControllerMenu && !context.NavWindow) {
        sFocusToolbar = true;
    }
    if (g_menu_visible) draw_menu();
    if (g_confirm) draw_confirm();
    if (g_graphics_visible) draw_graphics_window();
    if (g_visible && !aura::Active()) {
        draw_perf(g_rates);
    }
    if (g_controls_visible) input::draw_window(&g_controls_visible);
    if (g_party_visible) draw_party();
    if (g_warp_visible) draw_warp();
#ifdef IMOQ_HAVE_ASSETS
    if (g_mods_visible) draw_mods();
#endif
    if (hud_edit) draw_hud_layout_editor();
    if (g_online_visible) {
        draw_online();
    }
    if (g_look_visible) {
        draw_look();
    }
    if (g_chat_open && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        close_chat(); // (Esc closes the chat, its window replaced by a UI mod's or not)
    }
    if (chat && !g_chat_replaced) {
        draw_chat(coop_bottom);
    }
    else if (g_chat_replaced && g_chat_focus) {
        g_chat_focus = false; // (a mod's box took the keyboard this frame: chat.just_opened)
    }
    g_chat_replaced = false;
    if (g_chat_refocus) { // (after the mods ran this frame: just_opened() is true in the next one)
        g_chat_refocus = false;
        g_chat_focus = g_chat_open;
    }
    if (loot && !imoq_hud_hidden(PC_HUD_LOOT_ROLL)) { // (a UI mod draws them: game.loot)
        draw_loot(loot_offers);
    }
    if (toasts) {
        draw_pickup_toasts();
    }
    if (connection) {
        draw_connection_notice();
    }
    if (friend_join) {
        draw_join_notice();
    }
    if (server_mods) {
        draw_server_mods();
    }
    if (link && !g_confirm) {
        draw_mod_link();
    }
    if (auto_marker) {
        draw_auto_attack_marker();
    }
    if (g_mail_visible) {
        draw_mail();
    }
    if (g_bbs_visible) {
        draw_bbs();
    }
    draw_terms();
    draw_report();
    SoftwareKeyboard::Draw();

#ifdef IMOQ_VULKAN
    flush_vk_uploads(); // the textures this frame's windows made, in one submit
#endif
    ImGui::Render();
    g_drawn = true;
    if (g_renderer) ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), g_renderer);
}

} // namespace host::overlay
