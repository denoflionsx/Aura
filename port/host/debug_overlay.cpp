// Debug overlay, Graphics & Display settings, DPI-aware ImGui scaling, and Drag-and-Drop HUD Editor.
#include "host/debug_overlay.h"

#include "host/input.h"
#include "host/settings.h"
#include "ps2/game_hooks.h"
#include "ps2/gs.h"
#include "ps2/gs_gpu.h"
#include "ps2/perf.h"
#include "ps2/ps2.h"
#include "ps2/status.h"
#include "ps2/vu.h"
#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#endif
#ifdef IMOQ_VULKAN
#include "vk/vk_renderer.h"
#endif

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>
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
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <string>
#include <thread>

extern "C" float PC_Widescreen2DScale(void);
#include <vector>

extern "C" long g_host_frame; // port/ps2/libgraph.cpp

namespace host::overlay {

namespace {

using Clock = std::chrono::steady_clock;

SDL_Window* g_window = nullptr;
SDL_Renderer* g_renderer = nullptr;
SDL_GPUDevice* g_gpu = nullptr;
#ifdef IMOQ_VULKAN
vk::Renderer* g_vk = nullptr;
#endif

bool g_ready = false;
bool g_drawn = false;
bool g_menu_visible = false;
bool g_visible = false;          // Performance window
bool g_graphics_visible = false; // Graphics & Display window
bool g_controls_visible = false;
bool g_party_visible = false;
bool g_warp_visible = false;
bool g_mods_visible = false;
std::string g_busy;
Clock::time_point g_busy_since;

// DPI & UI scale tracking
ImGuiStyle g_base_style;
float g_applied_scale = 0.0f;
float g_applied_density = 0.0f;
bool g_dpi_dirty = true;

double process_ram_mib()
{
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pmc {};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        return static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
    }
#elif defined(__linux__)
    if (std::FILE* f = std::fopen("/proc/self/statm", "r")) {
        long pages = 0, rss = 0;
        if (std::fscanf(f, "%ld %ld", &pages, &rss) == 2) {
            std::fclose(f);
            return static_cast<double>(rss) * 4096.0 / (1024.0 * 1024.0);
        }
        std::fclose(f);
    }
#endif
    return 0.0;
}

void apply_dpi_and_scale()
{
    if (!g_ready || !g_window) return;
    float display_scale = SDL_GetWindowDisplayScale(g_window);
    if (display_scale < 0.5f || display_scale > 8.0f) display_scale = 1.0f;
    float pixel_density = SDL_GetWindowPixelDensity(g_window);
    if (pixel_density < 0.5f || pixel_density > 8.0f) pixel_density = 1.0f;

    // On macOS Retina / Wayland, DisplaySize is already in logical points (scaled by pixel_density
    // via DisplayFramebufferScale), whereas on Windows pixel_density == 1.0 and display_scale is DPI.
    float os_ui_scale = display_scale / pixel_density;
    RenderSettings s = settings::get();
    float total_scale = std::clamp(os_ui_scale * s.imgui_scale, 0.5f, 4.0f);

    if (!g_dpi_dirty && std::fabs(total_scale - g_applied_scale) < 0.01f
        && std::fabs(pixel_density - g_applied_density) < 0.01f) {
        return;
    }

    ImGuiIO& io = ImGui::GetIO();
    ImGui::GetStyle() = g_base_style;
    ImGui::GetStyle().ScaleAllSizes(total_scale);

    // Rebuild crisp default font at exact scaled pixel size
    io.Fonts->Clear();
    ImFontConfig cfg;
    cfg.SizePixels = std::round(13.0f * total_scale * pixel_density);
    cfg.OversampleH = 2;
    cfg.OversampleV = 2;
    io.Fonts->AddFontDefault(&cfg);
#if IMGUI_VERSION_NUM >= 19200
    ImGui::GetStyle().FontScaleMain = 1.0f / pixel_density;
#else
    io.FontGlobalScale = 1.0f / pixel_density;
    io.Fonts->Build();

#ifdef IMOQ_VULKAN
    if (g_vk && g_vk->valid()) {
        vkDeviceWaitIdle(g_vk->context().device());
        ImGui_ImplVulkan_CreateFontsTexture();
    }
#endif
    if (g_renderer) {
        ImGui_ImplSDLRenderer3_DestroyFontsTexture();
        ImGui_ImplSDLRenderer3_CreateFontsTexture();
    }
#endif

    g_applied_scale = total_scale;
    g_applied_density = pixel_density;
    g_dpi_dirty = false;
}

struct Snapshot {
    Clock::time_point t;
    uint64_t game_frames, ee_dma_wait_ns, ee_vsync_wait_ns;
    uint64_t dma_busy_ns, dma_chains, dma_raster_wait_ns;
    uint64_t vu1_programs, vu1_pairs, vu1_ns, gif_ticks;
    uint64_t prims, batches, dep_batches, tex_decodes, uploads, uploads_queued, raster_busy_ns, pixels;
    uint64_t parse_busy_ns, gpu_ns;
    bool gpu;
    gs::gpu::Stats g;
};

Snapshot take()
{
    const ps2::perf::Counters& c = ps2::perf::counters();
    auto r = [](const std::atomic<uint64_t>& a) { return a.load(std::memory_order_relaxed); };
    Snapshot s { Clock::now(), r(c.game_frames), r(c.ee_dma_wait_ns), r(c.ee_vsync_wait_ns), r(c.dma_busy_ns), r(c.dma_chains),
        r(c.dma_raster_wait_ns), r(c.vu1_programs), r(c.vu1_pairs), r(c.vu1_ns), r(c.gif_ticks), r(c.prims), r(c.batches), r(c.dep_batches), r(c.tex_decodes),
        r(c.uploads), r(c.uploads_queued), r(c.raster_busy_ns), r(c.pixels), r(c.parse_busy_ns), r(c.gpu_ns), false, {} };
    s.gpu = gs::gpu::stats(s.g);
    return s;
}

struct Rates {
    double secs = 0;
    double host_fps = 0, game_fps = 0;
    double frame_ms_avg = 0, frame_ms_max = 0;
    double ee_dma_wait_ms = 0, ee_vsync_wait_ms = 0;
    double dma_busy_ms = 0, dma_raster_wait_ms = 0, chains = 0;
    double vu1_ms = 0, vu1_programs = 0, vu1_mpairs = 0, vu1_ns_per_pair = 0, gif_ms = 0;
    double prims = 0, batches = 0, dep_pct = 0, decodes = 0, uploads = 0, queued_pct = 0, mpixels = 0;
    double parse_busy_ms = 0, gpu_ms = 0, read_frame_ms = 0;
    double gpu_prims = 0, flushes = 0, tex_uploads = 0, pages_mem = 0, pages_copied = 0, pages_read_back = 0, conversions = 0, snapshots = 0;
    double dma_busy_pct = 0, raster_busy_pct = 0, parse_busy_pct = 0;
    int raster_threads = 0;
    bool gpu = false, cpu_raster = true;
    const char* driver = "";
};

constexpr int kHistory = 300;
std::deque<Snapshot> g_window_hist;
std::deque<float> g_frame_ms;
std::deque<float> g_game_fps;
std::deque<float> g_parse_busy;
Clock::time_point g_last_frame;
Rates g_rates;

void push(std::deque<float>& d, float v)
{
    d.push_back(v);
    if (d.size() > kHistory) d.pop_front();
}

Rates compute(const Snapshot& a, const Snapshot& b, const std::deque<float>& frame_ms)
{
    Rates r;
    r.secs = std::chrono::duration<double>(b.t - a.t).count();
    if (r.secs <= 0) return r;
    double games = static_cast<double>(b.game_frames - a.game_frames);
    double per = games > 0 ? 1.0 / games : 0.0;
    auto ms = [](uint64_t ns) { return static_cast<double>(ns) / 1e6; };
    r.game_fps = games / r.secs;
    r.ee_dma_wait_ms = ms(b.ee_dma_wait_ns - a.ee_dma_wait_ns) * per;
    r.ee_vsync_wait_ms = ms(b.ee_vsync_wait_ns - a.ee_vsync_wait_ns) * per;
    r.dma_busy_ms = ms(b.dma_busy_ns - a.dma_busy_ns) * per;
    r.dma_raster_wait_ms = ms(b.dma_raster_wait_ns - a.dma_raster_wait_ns) * per;
    r.chains = static_cast<double>(b.dma_chains - a.dma_chains) * per;
    r.vu1_ms = ms(b.vu1_ns - a.vu1_ns) * per;
    r.gif_ms = static_cast<double>(b.gif_ticks - a.gif_ticks) * ps2::perf::tsc_ns() / 1e6 * per;
    r.vu1_programs = static_cast<double>(b.vu1_programs - a.vu1_programs) * per;
    r.vu1_mpairs = static_cast<double>(b.vu1_pairs - a.vu1_pairs) * per / 1e6;
    r.prims = static_cast<double>(b.prims - a.prims) * per;
    r.batches = static_cast<double>(b.batches - a.batches) * per;
    r.dep_pct = b.batches > a.batches ? 100.0 * static_cast<double>(b.dep_batches - a.dep_batches) / static_cast<double>(b.batches - a.batches) : 0;
    r.decodes = static_cast<double>(b.tex_decodes - a.tex_decodes) * per;
    r.uploads = static_cast<double>(b.uploads - a.uploads) * per;
    r.mpixels = static_cast<double>(b.pixels - a.pixels) * per / 1e6;
    r.parse_busy_ms = ms(b.parse_busy_ns - a.parse_busy_ns) * per;
    r.parse_busy_pct = 100.0 * ms(b.parse_busy_ns - a.parse_busy_ns) / (r.secs * 1000.0);
    r.gpu = b.gpu && a.gpu;
#ifdef IMOQ_VULKAN
    r.cpu_raster = !g_vk && (!r.gpu || !b.g.raster_off);
#else
    r.cpu_raster = !r.gpu || !b.g.raster_off;
#endif
    r.dma_busy_pct = 100.0 * ms(b.dma_busy_ns - a.dma_busy_ns) / (r.secs * 1000.0);
    r.raster_threads = ps2::perf::counters().raster_threads.load();
    if (r.raster_threads > 0) {
        r.raster_busy_pct = 100.0 * ms(b.raster_busy_ns - a.raster_busy_ns) / (r.secs * 1000.0 * r.raster_threads);
    }
    double total = 0;
    int n = 0;
    for (auto it = frame_ms.rbegin(); it != frame_ms.rend() && total < r.secs * 1000.0; ++it) {
        total += *it;
        r.frame_ms_max = std::max<double>(r.frame_ms_max, *it);
        n++;
    }
    r.frame_ms_avg = n ? total / n : 0;
    r.host_fps = total > 0 ? n * 1000.0 / total : 0;
    return r;
}

std::string report(const Rates& r)
{
    char buf[2048];
    int n = std::snprintf(buf, sizeof(buf),
        "IMOQ performance (last %.1f s, host frame %ld)\n"
        "Display: %.1f fps, frame time avg %.1f ms, max %.1f ms\n"
        "Game: %.1f fps; Process RAM: %.1f MiB\n",
        r.secs, g_host_frame, r.host_fps, r.frame_ms_avg, r.frame_ms_max, r.game_fps, process_ram_mib());
#ifdef IMOQ_VULKAN
    if (g_vk && g_vk->valid()) {
        vk::RendererStats st = g_vk->stats();
        n += std::snprintf(buf + n, sizeof(buf) - n,
            "Vulkan GPU: %s | Render %ux%u (%dx MSAA) -> Swapchain %ux%u\n"
            "Draws: %u (static %u, skinned %u, shadows %u, UI %u) | Cache: %zu static, %zu skinned, %zu tex\n"
            "VRAM: %.1f MiB used / %.1f MiB budget (VMA alloc %.1f MiB)\n",
            st.gpu_name.c_str(), st.render_w, st.render_h, st.msaa_samples, st.swap_w, st.swap_h,
            st.draw_calls, st.static_draws, st.skinned_draws, st.shadow_draws, st.ui_draws,
            st.cached_static_meshes, st.cached_skinned_meshes, st.cached_textures,
            st.mem.device_used_bytes / (1024.0 * 1024.0),
            st.mem.device_budget_bytes / (1024.0 * 1024.0),
            st.mem.vma_allocated_bytes / (1024.0 * 1024.0));
    }
#endif
    (void)n;
    return buf;
}

void plot(const char* label, const std::deque<float>& d, float lo, float hi, const char* overlay)
{
    float v[kHistory];
    int n = static_cast<int>(d.size());
    for (int i = 0; i < n; i++) v[i] = d[static_cast<size_t>(i)];
    ImGui::PlotLines(label, v, n, 0, overlay, lo, hi, ImVec2(0, 50));
}

struct CoopLabel {
    const char* text = nullptr;
    ImVec4 color;
};

CoopLabel coop_label()
{
    static unsigned last_seq = 0;
    static Clock::time_point last_change;
    CoopLabel l;
    if (!ps2::coop()) return l;
    const char* name = nullptr;
    unsigned seq = 0;
    int status = imoq_coop_status(&name, &seq);
    Clock::time_point now = Clock::now();
    if (seq != last_seq) {
        last_seq = seq;
        last_change = now;
    }
    if (!status || now - last_change > std::chrono::milliseconds(500)) return l;
    static char buf[96];
    const char* who = name && *name ? name : "Party member";
    switch (status) {
    case 1: std::snprintf(buf, sizeof(buf), "AI: %s  (no player 2 controller)", who); l.color = ImVec4(1.0f, 0.55f, 0.4f, 1.0f); break;
    case 2: std::snprintf(buf, sizeof(buf), "AI: %s  (returning to Kite)", who); l.color = ImVec4(1.0f, 0.85f, 0.35f, 1.0f); break;
    case 3: std::snprintf(buf, sizeof(buf), "AI: %s  (P2: press any button)", who); l.color = ImVec4(0.75f, 0.75f, 0.75f, 1.0f); break;
    default: std::snprintf(buf, sizeof(buf), "P2: %s", who); l.color = ImVec4(0.45f, 1.0f, 0.55f, 1.0f); break;
    }
    l.text = buf;
    return l;
}

void draw_coop_label(const CoopLabel& l)
{
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    float margin = vp->Size.y * 0.02f;
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + margin, vp->Pos.y + margin), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.45f);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs
        | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
    if (ImGui::Begin("##coop", nullptr, flags)) {
        ImGui::TextColored(l.color, "%s", l.text);
    }
    ImGui::End();
}

// Drag & Drop HUD Layout Editor: lets user move and resize Minimap & Party Panels live on screen.
void draw_hud_layout_editor()
{
    RenderSettings s = settings::get();
    if (!s.hud_edit_mode) return;

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    float vw = std::max(1.0f, vp->Size.x);
    float vh = std::max(1.0f, vp->Size.y);

    // Match the exact presented game viewport rect (accounting for 4:3/16:9/fixed-aspect pillarboxes).
    float win_aspect = vw / vh;
    float content_aspect = win_aspect;
    if (ps2::fixed_aspect_now() || s.aspect_mode == AspectMode::Ratio4x3) {
        content_aspect = 4.0f / 3.0f;
    }
    else if (s.aspect_mode == AspectMode::Ratio16x9) {
        content_aspect = 16.0f / 9.0f;
    }
    float cw = vw, ch = vh, cx = vp->Pos.x, cy = vp->Pos.y;
    if (win_aspect > content_aspect + 0.001f) {
        cw = vh * content_aspect;
        cx = vp->Pos.x + (vw - cw) * 0.5f;
    }
    else if (win_aspect < content_aspect - 0.001f) {
        ch = vw / content_aspect;
        cy = vp->Pos.y + (vh - ch) * 0.5f;
    }

    bool changed = false;

    // Top instruction & precision scale bar
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vw * 0.5f, vp->Pos.y + 36.0f), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.90f);
    if (ImGui::Begin("##hud_edit_bar", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::TextUnformatted("HUD Layout Edit Mode — Drag box to move, drag highlighted corner or scroll to resize.");
        ImGui::SetNextItemWidth(110.0f);
        if (ImGui::SliderFloat("Minimap##hud_ms", &s.hud_minimap_scale, 0.4f, 1.5f, "%.2fx")) changed = true;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(110.0f);
        if (ImGui::SliderFloat("Party##hud_ps", &s.hud_party_scale, 0.4f, 1.5f, "%.2fx")) changed = true;
        ImGui::SameLine();
        if (ImGui::Button("Reset")) {
            settings::reset_hud_layout(s);
            changed = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Done")) {
            s.hud_edit_mode = false;
            changed = true;
            settings::set(s);
            settings::save();
        }
    }
    ImGui::End();

    // Live metrics from the game (exact map frame & active party count) + current widescreen 2D scale
    settings::HudMetrics hm = settings::get_hud_metrics();
    float wide = PC_Widescreen2DScale();
    bool anchor = s.hud_anchor_edges;

    // 0=none, 1=move, 2=resize-BR, 3=resize-BL, 4=resize-TR
    static int s_drag_widget = 0;
    static int s_drag_mode = 0;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        s_drag_widget = 0;
        s_drag_mode = 0;
    }

    auto widget_box = [&](int id, const char* label,
                          float unscaled_w_norm, float unscaled_h_norm,
                          float anchor_norm_x, float anchor_norm_y,
                          bool anchor_right, bool anchor_bottom,
                          float& dx, float& dy, float& wscale) {
        auto compute_rect = [&](float ws, float& out_bx, float& out_by, float& out_cw, float& out_ch,
                                float& out_x0, float& out_y0) {
            float eff = std::clamp(s.hud_scale * ws, 0.4f, 1.5f);
            out_cw = std::min(1.0f, unscaled_w_norm * eff);
            out_ch = std::min(1.0f, unscaled_h_norm * eff);
            out_bx = anchor_right ? (anchor_norm_x - out_cw) : anchor_norm_x;
            out_by = anchor_bottom ? (anchor_norm_y - out_ch) : anchor_norm_y;
            float max_x0 = std::max(0.0f, 1.0f - out_cw);
            float max_y0 = std::max(0.0f, 1.0f - out_ch);
            out_x0 = std::clamp(out_bx + dx, 0.0f, max_x0);
            out_y0 = std::clamp(out_by + dy, 0.0f, max_y0);
        };

        float base_x0 = 0.0f, base_y0 = 0.0f, cur_w = 0.0f, cur_h = 0.0f, x0 = 0.0f, y0 = 0.0f;
        compute_rect(wscale, base_x0, base_y0, cur_w, cur_h, x0, y0);

        float x = cx + x0 * cw;
        float y = cy + y0 * ch;
        float w = cur_w * cw;
        float h = cur_h * ch;

        ImGui::SetNextWindowPos(ImVec2(x, y), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.24f);
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.25f, 0.90f, 1.0f, 0.98f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(16.0f, 16.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.0f, 4.0f));
        ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove
            | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings
            | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

        char win_id[64];
        std::snprintf(win_id, sizeof(win_id), "##hud_proxy_%d", id);
        if (ImGui::Begin(win_id, nullptr, flags)) {
            float eff_scale = std::clamp(s.hud_scale * wscale, 0.4f, 1.5f);
            ImGui::Text("%s (%.0f%%)", label, eff_scale * 100.0f);

            ImVec2 mpos = ImGui::GetIO().MousePos;
            const float hit = std::clamp(std::min(w, h) * 0.25f, 16.0f, 28.0f);
            bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
            bool near_br = (mpos.x >= x + w - hit && mpos.x <= x + w + 4.0f)
                        && (mpos.y >= y + h - hit && mpos.y <= y + h + 4.0f);
            bool near_bl = !anchor_bottom
                        && (mpos.x >= x - 4.0f && mpos.x <= x + hit)
                        && (mpos.y >= y + h - hit && mpos.y <= y + h + 4.0f);
            bool near_tr = anchor_bottom
                        && (mpos.x >= x + w - hit && mpos.x <= x + w + 4.0f)
                        && (mpos.y >= y - 4.0f && mpos.y <= y + hit);

            // Draw prominent corner resize grips (BR + inward outer corner: BL for Minimap, TR for Party)
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float grip = std::clamp(std::min(w, h) * 0.18f, 12.0f, 20.0f);
            ImU32 col_br = (near_br || (s_drag_widget == id && s_drag_mode == 2))
                ? IM_COL32(255, 230, 80, 240) : IM_COL32(80, 225, 255, 210);
            dl->AddTriangleFilled(ImVec2(x + w, y + h - grip), ImVec2(x + w, y + h), ImVec2(x + w - grip, y + h), col_br);
            if (!anchor_bottom) {
                ImU32 col_bl = (near_bl || (s_drag_widget == id && s_drag_mode == 3))
                    ? IM_COL32(255, 230, 80, 240) : IM_COL32(80, 225, 255, 210);
                dl->AddTriangleFilled(ImVec2(x, y + h - grip), ImVec2(x, y + h), ImVec2(x + grip, y + h), col_bl);
            }
            else {
                ImU32 col_tr = (near_tr || (s_drag_widget == id && s_drag_mode == 4))
                    ? IM_COL32(255, 230, 80, 240) : IM_COL32(80, 225, 255, 210);
                dl->AddTriangleFilled(ImVec2(x + w - grip, y), ImVec2(x + w, y), ImVec2(x + w, y + grip), col_tr);
            }

            if (hovered || s_drag_widget == id) {
                int cursor_mode = (s_drag_widget == id) ? s_drag_mode : (near_br ? 2 : (near_bl ? 3 : (near_tr ? 4 : 1)));
                if (cursor_mode == 2) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
                else if (cursor_mode == 3 || cursor_mode == 4) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNESW);
                else ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
            }

            // Latch move vs corner-resize on initial left click
            if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                s_drag_widget = id;
                s_drag_mode = near_br ? 2 : (near_bl ? 3 : (near_tr ? 4 : 1));
            }

            if (s_drag_widget == id && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f)) {
                ImVec2 delta = ImGui::GetIO().MouseDelta;
                if (s_drag_mode >= 2) {
                    float signed_dx = (s_drag_mode == 3) ? -delta.x : delta.x;
                    float signed_dy = (s_drag_mode == 4) ? -delta.y : delta.y;
                    float denom = std::max(80.0f, (unscaled_w_norm * cw + unscaled_h_norm * ch) * s.hud_scale);
                    float next_scale = std::clamp(wscale + (signed_dx + signed_dy) / denom, 0.4f, 1.5f);
                    if (std::fabs(next_scale - wscale) > 1e-5f) {
                        wscale = next_scale;
                        float nb_x = 0, nb_y = 0, nc_w = 0, nc_h = 0, nx0 = 0, ny0 = 0;
                        compute_rect(wscale, nb_x, nb_y, nc_w, nc_h, nx0, ny0);
                        dx = std::clamp(nx0 - nb_x, -1.0f, 1.0f);
                        dy = std::clamp(ny0 - nb_y, -1.0f, 1.0f);
                        changed = true;
                    }
                }
                else if (s_drag_mode == 1) {
                    // Clamp dx/dy directly to exact [0..1] screen edges (never exceed right, always reach left)
                    float max_x0 = std::max(0.0f, 1.0f - cur_w);
                    float max_y0 = std::max(0.0f, 1.0f - cur_h);
                    float nx0 = std::clamp(x0 + delta.x / cw, 0.0f, max_x0);
                    float ny0 = std::clamp(y0 + delta.y / ch, 0.0f, max_y0);
                    dx = std::clamp(nx0 - base_x0, -1.0f, 1.0f);
                    dy = std::clamp(ny0 - base_y0, -1.0f, 1.0f);
                    changed = true;
                }
            }
            if (hovered && std::fabs(ImGui::GetIO().MouseWheel) > 0.01f) {
                wscale = std::clamp(wscale + ImGui::GetIO().MouseWheel * 0.05f, 0.4f, 1.5f);
                float nb_x = 0, nb_y = 0, nc_w = 0, nc_h = 0, nx0 = 0, ny0 = 0;
                compute_rect(wscale, nb_x, nb_y, nc_w, nc_h, nx0, ny0);
                dx = std::clamp(nx0 - nb_x, -1.0f, 1.0f);
                dy = std::clamp(ny0 - nb_y, -1.0f, 1.0f);
                changed = true;
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor();
    };

    // Exact Minimap box (matches sysview.cpp SetFrame + SetLayerScreen bit-for-bit)
    float map_unscaled_w = (hm.map_w / 512.0f) * wide;
    float map_unscaled_h = (hm.map_h / 384.0f);
    float map_orig_right = (hm.map_x + hm.map_w) / 512.0f;
    float map_anchor_x = (anchor && wide != 1.0f) ? map_orig_right : (0.5f + (map_orig_right - 0.5f) * wide);
    float map_anchor_y = hm.map_y / 384.0f;
    widget_box(1, "Minimap", map_unscaled_w, map_unscaled_h, map_anchor_x, map_anchor_y, true, false,
        s.hud_minimap_dx, s.hud_minimap_dy, s.hud_minimap_scale);

    // Exact Party Panels box (matches menu.cpp FacePanelDisp + hud_scale.cpp PC_HudBegin(2) bit-for-bit)
    float party_unscaled_w = std::min(1.0f, static_cast<float>(hm.party_count) * 170.0f / 512.0f) * wide;
    float party_unscaled_h = 96.0f / 448.0f;
    float party_anchor_x = (anchor && wide != 1.0f) ? 0.0f : (0.5f - 0.5f * wide);
    float party_anchor_y = 1.0f;
    widget_box(2, "Party", party_unscaled_w, party_unscaled_h, party_anchor_x, party_anchor_y, false, true,
        s.hud_party_dx, s.hud_party_dy, s.hud_party_scale);

    if (changed) {
        settings::set(s);
    }
}

void draw_graphics_window()
{
    ImGui::SetNextWindowSize(ImVec2(480, 0), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Graphics & Display", &g_graphics_visible)) {
        ImGui::End();
        return;
    }

    RenderSettings s = settings::get();
    bool changed = false;

    // Presets
    ImGui::SeparatorText("Presets");
    if (ImGui::Button("Modern PC (Recommended)")) {
        float keep_ui = s.imgui_scale;
        s = settings::make_modern_preset();
        s.imgui_scale = keep_ui;
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Classic PS2")) {
        float keep_ui = s.imgui_scale;
        s = settings::make_classic_preset();
        s.imgui_scale = keep_ui;
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Save Settings")) {
        settings::set(s);
        settings::save();
    }

    // Display & Resolution
    ImGui::SeparatorText("Resolution & Aspect Ratio");
    {
        int rm = static_cast<int>(s.resolution_mode);
        const char* modes[] = { "Match Window (Recommended)", "Window Scale (%)", "PS2 Multiple (512x448 x N)" };
        if (ImGui::Combo("Resolution Mode", &rm, modes, 3)) {
            s.resolution_mode = static_cast<ResolutionMode>(rm);
            changed = true;
        }
        if (s.resolution_mode == ResolutionMode::ScalePercent) {
            if (ImGui::SliderInt("Render Scale", &s.resolution_percent, 50, 200, "%d%%")) changed = true;
        }
        else if (s.resolution_mode == ResolutionMode::Ps2Multiple) {
            if (ImGui::SliderInt("PS2 Multiplier", &s.ps2_scale, 1, 8, "%dx")) changed = true;
        }
    }
    {
        int am = static_cast<int>(s.aspect_mode);
        const char* amodes[] = { "Free Aspect / Widescreen (Recommended)", "16:9 Widescreen", "4:3 Classic PS2" };
        if (ImGui::Combo("Aspect Ratio", &am, amodes, 3)) {
            s.aspect_mode = static_cast<AspectMode>(am);
            changed = true;
        }
    }
    {
        int fb = static_cast<int>(s.fixed_aspect_backdrop);
        const char* bmodes[] = { "Ambient Mode (YouTube Glow)", "Classic Black Bars" };
        if (ImGui::Combo("Fixed-Aspect Backdrop", &fb, bmodes, 2)) {
            s.fixed_aspect_backdrop = static_cast<FixedAspectBackdrop>(fb);
            changed = true;
        }
        if (s.fixed_aspect_backdrop == FixedAspectBackdrop::AmbientMode) {
            if (ImGui::SliderFloat("Ambient Brightness", &s.ambient_brightness, 0.1f, 1.0f, "%.2f")) changed = true;
            if (ImGui::SliderFloat("Ambient Blur", &s.ambient_blur, 0.25f, 2.0f, "%.2f")) changed = true;
        }
    }
    {
        int uf = static_cast<int>(s.upscale_filter);
        const char* umodes[] = { "Sharp Bilinear (Recommended)", "Bilinear", "Nearest (Classic)" };
        if (ImGui::Combo("Upscale Filter", &uf, umodes, 3)) {
            s.upscale_filter = static_cast<UpscaleFilter>(uf);
            changed = true;
        }
    }

    // Visual Quality & Classic Options
    ImGui::SeparatorText("Quality & Classic Visuals");
    {
        int tf = static_cast<int>(s.texture_filter);
        const char* tmodes[] = { "16x Anisotropic (Modern)", "Trilinear", "Bilinear", "Classic PS2 (Per-Material)" };
        if (ImGui::Combo("Texture Filtering", &tf, tmodes, 4)) {
            s.texture_filter = static_cast<TextureFilterMode>(tf);
            changed = true;
        }
    }
    {
        int ms_idx = (s.msaa_samples >= 4) ? 2 : (s.msaa_samples >= 2) ? 1 : 0;
        const char* mmodes[] = { "Off (Classic)", "2x MSAA", "4x MSAA (Recommended)" };
        if (ImGui::Combo("Anti-Aliasing (MSAA)", &ms_idx, mmodes, 3)) {
            s.msaa_samples = (ms_idx == 2) ? 4 : (ms_idx == 1) ? 2 : 1;
            changed = true;
        }
    }
    {
        int dm = static_cast<int>(s.dof_mode);
        const char* dmodes[] = { "Modern (Half-Res CoC Bokeh)", "Classic PS2 Approximation", "Off" };
        if (ImGui::Combo("Depth of Field", &dm, dmodes, 3)) {
            s.dof_mode = static_cast<DofMode>(dm);
            changed = true;
        }
    }
    {
        int sm = static_cast<int>(s.shadow_mode);
        const char* smodes[] = { "Full-Res Soft (Modern)", "Full-Res Sharp", "Classic Low-Res", "Off" };
        if (ImGui::Combo("Shadows", &sm, smodes, 4)) {
            s.shadow_mode = static_cast<ShadowMode>(sm);
            changed = true;
        }
    }
    if (ImGui::Checkbox("Classic PS2 Anti-Flicker (1-scanline blend)", &s.ps2_anti_flicker)) changed = true;

    // Pacing & Interpolation
    ImGui::SeparatorText("Framerate & Interpolation");
    if (ImGui::Checkbox("Smooth High-FPS Interpolation (Crack-Free)", &s.interpolation)) changed = true;
    if (ImGui::Checkbox("VSync (Caps GPU Usage to Refresh Rate)", &s.vsync)) changed = true;
    {
        static const int caps[] = { 0, 30, 60, 120, 144, 240 };
        static const char* cap_names[] = { "Display Refresh / Uncapped", "30 FPS (Classic)", "60 FPS", "120 FPS", "144 FPS", "240 FPS" };
        int idx = 0;
        for (int i = 0; i < 6; i++) if (s.fps_cap == caps[i]) idx = i;
        if (ImGui::Combo("FPS Cap", &idx, cap_names, 6)) {
            s.fps_cap = caps[idx];
            changed = true;
        }
    }

    // HUD Layout (Drag & Drop)
    ImGui::SeparatorText("HUD Layout (Minimap & Party Panels)");
    if (ImGui::SliderFloat("Global HUD Scale", &s.hud_scale, 0.4f, 1.5f, "%.2fx")) changed = true;
    if (ImGui::Checkbox("Anchor HUD to Widescreen Edges", &s.hud_anchor_edges)) changed = true;
    if (ImGui::Button(s.hud_edit_mode ? "Finish HUD Edit Mode" : "Edit HUD Layout (Drag & Drop)")) {
        s.hud_edit_mode = !s.hud_edit_mode;
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset HUD Layout")) {
        settings::reset_hud_layout(s);
        changed = true;
    }

    // ImGui DPI Scaling
    ImGui::SeparatorText("Overlay / ImGui");
    float os_dpi = g_window ? SDL_GetWindowDisplayScale(g_window) : 1.0f;
    ImGui::TextDisabled("OS Display DPI Scale: %.0f%%", os_dpi * 100.0f);
    if (ImGui::SliderFloat("ImGui UI Scale", &s.imgui_scale, 0.5f, 3.0f, "%.2fx")) {
        g_dpi_dirty = true;
        changed = true;
    }

    if (changed) {
        settings::set(s);
        if (!s.hud_edit_mode) {
            settings::save();
        }
    }

    ImGui::End();
}

void draw_warp()
{
    static int area = 17, floor = -1, room = -1;
    ImGui::SetNextWindowSize(ImVec2(px(360), px(0)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(px(100), px(100)), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Warp", &g_warp_visible)) {
        ImGui::End();
        return;
    }
    int here[4], points[32], busy = 0;
    int n = imoq_warp_info(here, points, 16, &busy);
    static const char* const kWhere[3] = { "town", "field", "dungeon" };
    if (here[0] < 0 || here[0] > 2) {
        ImGui::TextWrapped("Load a game and enter The World first.");
        ImGui::End();
        return;
    }
    if (here[0] == 2) ImGui::Text("Now: area %d's dungeon, floor %d, room %d", here[1], here[2], here[3]);
    else ImGui::Text("Now: %s %d", kWhere[here[0]], here[1]);
    if (busy) ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "Warping...");
    ImGui::Separator();
    ImGui::SetNextItemWidth(px(120));
    ImGui::InputInt("Area", &area);
    ImGui::SameLine();
    ImGui::TextDisabled("(17: Sea of Sand)");
    ImGui::SetNextItemWidth(px(120));
    ImGui::InputInt("Floor", &floor);
    ImGui::SameLine();
    ImGui::TextDisabled("(-1: the field)");
    ImGui::SetNextItemWidth(px(120));
    ImGui::InputInt("Room", &room);
    ImGui::SameLine();
    ImGui::TextDisabled("(-1: where the stairs arrive)");
    if (ImGui::Button("Warp") && area > 0) {
        imoq_warp_to(area, floor, room);
    }
    ImGui::TextDisabled("From a town.");
    ImGui::SeparatorText("Give Kite an item");
    static int category = 0, item = 60, count = 1;
    ImGui::SetNextItemWidth(px(120));
    ImGui::InputInt("Category", &category);
    ImGui::SetNextItemWidth(px(120));
    ImGui::InputInt("Item", &item);
    ImGui::SameLine();
    ImGui::TextDisabled("(category 0, item 60: Spiral Edge)");
    ImGui::SetNextItemWidth(px(120));
    ImGui::InputInt("Count", &count);
    if (ImGui::Button("Give") && count > 0) {
        imoq_give_item(category, item, count);
    }
    if (n > 0 && here[0] != 0) {
        ImGui::SeparatorText("Story event points here");
        for (int i = 0; i < n; i++) {
            char label[64];
            std::snprintf(label, sizeof label, "Floor %d, room %d##ev%d", points[i * 2], points[i * 2 + 1], i);
            if (ImGui::Button(label)) imoq_warp_to(here[1], points[i * 2], points[i * 2 + 1]);
        }
    }
    ImGui::End();
}

void draw_party()
{
    static const int kInfection = (1 << 8) | (1 << 11) | (1 << 15) | (1 << 16);
    static const char* const kNames[18] = { "Kite", "Mia", "Orca", "Marlo", "Sanjuro", "Nuke Usagimaru", "Balmung", "Moonstone",
        "Piros", "Wiseman", "Elk", "Natsume", "Rachel", "Gardenia", "Terajima Ryoko", "BlackRose", "Mistral", "Helba" };
    ImGui::SetNextWindowSize(ImVec2(px(420), px(520)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(px(80), px(60)), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Party members", &g_party_visible)) {
        ImGui::End();
        return;
    }
    int state = 0;
    if (!imoq_party_info(1, &state)) {
        ImGui::TextWrapped("Load or start a game first.");
        ImGui::End();
        return;
    }
    if (ImGui::Button("Unlock this volume's members")) {
        for (int n = 1; n < 18; n++) if (kInfection & (1 << n)) imoq_party_request(n, 1);
    }
    ImGui::Separator();
    for (int n = 1; n < 18; n++) {
        if (!imoq_party_info(n, &state)) continue;
        bool on = (state & 1) != 0;
        char label[64];
        std::snprintf(label, sizeof(label), "%s##%d", kNames[n], n);
        ImGui::BeginDisabled((state & 4) != 0);
        if (ImGui::Checkbox(label, &on)) imoq_party_request(n, on ? 1 : 0);
        ImGui::EndDisabled();
    }
    ImGui::End();
}

void draw_perf(const Rates& r)
{
    ImGui::SetNextWindowPos(ImVec2(px(8), px(36)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(0.85f);
    if (!ImGui::Begin("Performance", &g_visible, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }
    char text[64];
    ImGui::Text("Game %.1f fps    Display %.1f fps", r.game_fps, r.host_fps);
    ImGui::Text("Process RAM: %.1f MiB", process_ram_mib());
    std::snprintf(text, sizeof(text), "avg %.1f ms, max %.1f ms", r.frame_ms_avg, r.frame_ms_max);
    plot("Frame ms", g_frame_ms, 0.0f, 50.0f, text);
    std::snprintf(text, sizeof(text), "%.1f fps", r.game_fps);
    plot("Game fps", g_game_fps, 0.0f, 65.0f, text);

#ifdef IMOQ_VULKAN
    if (g_vk && g_vk->valid() && ImGui::CollapsingHeader("Native Vulkan Renderer", ImGuiTreeNodeFlags_DefaultOpen)) {
        vk::RendererStats st = g_vk->stats();
        ImGui::Text("GPU: %s", st.gpu_name.c_str());
        ImGui::BulletText("Resolution: %ux%u (%dx MSAA) -> Swapchain %ux%u", st.render_w, st.render_h, st.msaa_samples, st.swap_w, st.swap_h);
        ImGui::BulletText("Draws: %u (static %u, skinned %u, shadows %u, UI %u)",
            st.draw_calls, st.static_draws, st.skinned_draws, st.shadow_draws, st.ui_draws);
        ImGui::BulletText("GPU Cache: %zu static, %zu skinned, %zu textures (%.1f MiB)",
            st.cached_static_meshes, st.cached_skinned_meshes, st.cached_textures,
            st.tex_vram_bytes / (1024.0 * 1024.0));
        ImGui::BulletText("VRAM Usage: %.1f MiB / %.1f MiB budget (VMA %.1f MiB, %u allocs)",
            st.mem.device_used_bytes / (1024.0 * 1024.0),
            st.mem.device_budget_bytes / (1024.0 * 1024.0),
            st.mem.vma_allocated_bytes / (1024.0 * 1024.0),
            st.mem.vma_allocation_count);
    }
#endif

    if (ImGui::CollapsingHeader("Threads")) {
        ImGui::BulletText("Game: waits %.1f ms DMA, %.1f ms vsync", r.ee_dma_wait_ms, r.ee_vsync_wait_ms);
        ImGui::BulletText("DMA: busy %.1f ms (%.0f%%)", r.dma_busy_ms, r.dma_busy_pct);
        if (r.cpu_raster) {
            ImGui::BulletText("CPU Rasterizer: %d threads, %.0f%% busy", r.raster_threads, r.raster_busy_pct);
        }
    }

    ImGui::Separator();
    ImGui::Text("Host frame %ld   CPU threads %u", g_host_frame, std::thread::hardware_concurrency());
    if (ImGui::Button("Copy report")) {
        SDL_SetClipboardText(report(r).c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button("Graphics...")) {
        g_graphics_visible = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Controller...")) {
        g_controls_visible = true;
    }
    ImGui::End();
}

#ifdef IMOQ_HAVE_ASSETS
void draw_mods()
{
    static std::vector<assets::ModEntry> rows, saved;
    static std::string note;
    ImGui::SetNextWindowSize(ImVec2(px(620), px(360)), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Mods", &g_mods_visible)) {
        ImGui::End();
        return;
    }
    if (ImGui::IsWindowAppearing()) {
        rows = saved = assets::mods_list();
        note.clear();
    }
    std::filesystem::path folder = assets::mods_folder();
    ImGui::TextDisabled("%s", folder.empty() ? "(mods are off: --no-mods)" : folder.u8string().c_str());
    if (rows.empty()) {
        ImGui::TextWrapped("No mods yet: put mod folders or .zip files in the folder above.");
    }
    else if (ImGui::BeginTable("mods", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY,
                 ImVec2(0, ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing() * 2.2f))) {
        ImGui::TableSetupColumn("On");
        ImGui::TableSetupColumn("Order");
        ImGui::TableSetupColumn("Mod", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Kind");
        ImGui::TableHeadersRow();
        int mf = -1, mt = -1;
        for (int i = 0; i < static_cast<int>(rows.size()); i++) {
            auto& m = rows[static_cast<size_t>(i)];
            ImGui::PushID(i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::Checkbox("##on", &m.enabled);
            ImGui::TableNextColumn();
            ImGui::BeginDisabled(i == 0);
            if (ImGui::ArrowButton("##up", ImGuiDir_Up)) { mf = i; mt = i - 1; }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(i + 1 == static_cast<int>(rows.size()));
            if (ImGui::ArrowButton("##dn", ImGuiDir_Down)) { mf = i; mt = i + 1; }
            ImGui::EndDisabled();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(m.name.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(m.kind.c_str());
            ImGui::PopID();
        }
        if (mf >= 0) std::swap(rows[static_cast<size_t>(mf)], rows[static_cast<size_t>(mt)]);
        ImGui::EndTable();
    }
    if (ImGui::Button("Save")) {
        if (assets::mods_save(rows)) { saved = rows; note = "Saved (applies on restart)."; }
    }
    ImGui::SameLine();
    if (ImGui::Button("Refresh")) { rows = saved = assets::mods_list(); note.clear(); }
    if (!note.empty()) { ImGui::SameLine(); ImGui::TextDisabled("%s", note.c_str()); }
    ImGui::End();
}
#endif

void draw_menu()
{
    if (!ImGui::BeginMainMenuBar()) return;
    if (ImGui::BeginMenu("Game")) {
        ImGui::MenuItem("Graphics & Display", "F2", &g_graphics_visible);
        ImGui::MenuItem("Controller", nullptr, &g_controls_visible);
#ifdef IMOQ_HAVE_ASSETS
        ImGui::MenuItem("Mods", nullptr, &g_mods_visible);
#endif
        ImGui::Separator();
        RenderSettings s = settings::get();
        if (ImGui::MenuItem("Edit HUD Layout (Drag & Drop)", nullptr, &s.hud_edit_mode)) {
            settings::set(s);
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Debug")) {
        ImGui::MenuItem("Performance", nullptr, &g_visible);
        ImGui::MenuItem("Party members", nullptr, &g_party_visible);
        ImGui::MenuItem("Warp", nullptr, &g_warp_visible);
        ImGui::Separator();
        if (ImGui::MenuItem("Save anywhere (slot 12)")) ps2::request_debug_save();
        if (ImGui::MenuItem("GS capture")) { gs::request_capture(); ps2::vu::request_capture(); }
        ImGui::EndMenu();
    }
    const char* hint = "` menu  |  F2 graphics";
    ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::CalcTextSize(hint).x - ImGui::GetStyle().ItemSpacing.x * 2);
    ImGui::TextDisabled("%s", hint);
    ImGui::EndMainMenuBar();
}

void draw_busy()
{
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(vp->WorkSize.x * 0.55f, 0), ImVec2(vp->WorkSize.x * 0.85f, vp->WorkSize.y));
    ImGui::Begin("##busy", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    double elapsed = std::chrono::duration<double>(Clock::now() - g_busy_since).count();
    int secs = static_cast<int>(elapsed);
    static const char* const SPIN[] = { "|", "/", "-", "\\" };
    ImGui::Text("%s  %s", g_busy.c_str(), SPIN[static_cast<int>(elapsed * 4) % 4]);
    ImGui::Separator();
    std::string status = ps2::status_get();
    ImGui::TextWrapped("%s", status.empty() ? "Starting..." : status.c_str());
    ImGui::TextDisabled("%d:%02d", secs / 60, secs % 60);
    ImGui::End();
}

void init_common(SDL_Window* window)
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ImGui::StyleColorsDark();
    g_base_style = ImGui::GetStyle();
    g_window = window;
    g_dpi_dirty = true;
    g_ready = true;
    g_visible = std::getenv("IMOQ_OVERLAY") != nullptr;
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

void init_gpu(SDL_Window* window, SDL_GPUDevice* device, SDL_GPUTextureFormat format)
{
    init_common(window);
    ImGui_ImplSDL3_InitForSDLGPU(window);
    ImGui_ImplSDLGPU3_InitInfo info {};
    info.Device = device;
    info.ColorTargetFormat = format;
    info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
    ImGui_ImplSDLGPU3_Init(&info);
    g_gpu = device;
    apply_dpi_and_scale();
}

#ifdef IMOQ_VULKAN
void init_vulkan(SDL_Window* window, vk::Renderer* renderer)
{
    init_common(window);
    ImGui_ImplSDL3_InitForVulkan(window);

#if IMGUI_VERSION_NUM >= 19200
    ImGui_ImplVulkan_LoadFunctions(VK_API_VERSION_1_2, [](const char* fn, void* user) -> PFN_vkVoidFunction {
        auto* ctx = static_cast<vk::Context*>(user);
        return vkGetInstanceProcAddr(ctx->instance(), fn);
    }, &renderer->context());
#else
    ImGui_ImplVulkan_LoadFunctions([](const char* fn, void* user) -> PFN_vkVoidFunction {
        auto* ctx = static_cast<vk::Context*>(user);
        return vkGetInstanceProcAddr(ctx->instance(), fn);
    }, &renderer->context());
#endif

    ImGui_ImplVulkan_InitInfo info {};
#if IMGUI_VERSION_NUM >= 19200
    info.ApiVersion = VK_API_VERSION_1_2;
#endif
    info.Instance = renderer->context().instance();
    info.PhysicalDevice = renderer->context().physical_device();
    info.Device = renderer->context().device();
    info.QueueFamily = renderer->context().graphics_family();
    info.Queue = renderer->context().graphics_queue();
    info.PipelineCache = renderer->context().pipeline_cache();
#if IMGUI_VERSION_NUM >= 19200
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

void render_vulkan(VkCommandBuffer cmd)
{
    ImDrawData* draw = ImGui::GetDrawData();
    if (!g_ready || !g_vk || !g_drawn || !draw || draw->CmdListsCount == 0) {
        return;
    }
    ImGui_ImplVulkan_RenderDrawData(draw, cmd);
}
#endif

void render_gpu(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* target)
{
    ImDrawData* draw = ImGui::GetDrawData();
    if (!g_ready || !g_gpu || !g_drawn || !draw || draw->CmdListsCount == 0) {
        return;
    }
#if IMGUI_VERSION_NUM >= 19200
    ImGui_ImplSDLGPU3_PrepareDrawData(draw, cmd);
#else
    Imgui_ImplSDLGPU3_PrepareDrawData(draw, cmd);
#endif
    SDL_GPUColorTargetInfo ct {};
    ct.texture = target;
    ct.load_op = SDL_GPU_LOADOP_LOAD;
    ct.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
    ImGui_ImplSDLGPU3_RenderDrawData(draw, cmd, rp);
    SDL_EndGPURenderPass(rp);
}

void on_dpi_changed()
{
    g_dpi_dirty = true;
}

float ui_scale()
{
    return g_applied_scale > 0.0f ? g_applied_scale : 1.0f;
}

bool wants_pointer()
{
    if (!g_ready) return false;
    return g_menu_visible || g_visible || g_graphics_visible || g_controls_visible
        || g_party_visible || g_warp_visible || g_mods_visible || settings::get().hud_edit_mode;
}

void shutdown()
{
    if (!g_ready) return;
#ifdef IMOQ_VULKAN
    if (g_vk) {
        vkDeviceWaitIdle(g_vk->context().device());
        ImGui_ImplVulkan_Shutdown();
        g_vk = nullptr;
    }
    else
#endif
    if (g_gpu) {
        ImGui_ImplSDLGPU3_Shutdown();
        g_gpu = nullptr;
    }
    else if (g_renderer) {
        ImGui_ImplSDLRenderer3_Shutdown();
        g_renderer = nullptr;
    }
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    g_window = nullptr;
    g_ready = false;
}

void event(const SDL_Event& e)
{
    if (!g_ready) return;
    if (e.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) {
        g_dpi_dirty = true;
    }
    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && !input::capturing()) {
        if (e.key.scancode == SDL_SCANCODE_GRAVE && !ImGui::GetIO().WantTextInput) {
            g_menu_visible = !g_menu_visible;
        }
        else if (e.key.scancode == SDL_SCANCODE_F2 && !ImGui::GetIO().WantTextInput) {
            g_graphics_visible = !g_graphics_visible;
        }
    }
    ImGui_ImplSDL3_ProcessEvent(&e);
}

void set_busy(const std::string& title)
{
    if (title != g_busy && !title.empty() && g_busy.empty()) {
        g_busy_since = Clock::now();
    }
    g_busy = title;
}

void frame()
{
    if (!g_ready) return;

    ps2::perf::g_count_pixels.store(g_visible && g_rates.cpu_raster, std::memory_order_relaxed);
    Clock::time_point now = Clock::now();
    push(g_frame_ms, std::chrono::duration<float, std::milli>(now - g_last_frame).count());
    g_last_frame = now;
    g_window_hist.push_back(take());
    while (g_window_hist.size() > 2 && std::chrono::duration<double>(g_window_hist.back().t - g_window_hist[1].t).count() >= 1.0) {
        g_window_hist.pop_front();
    }
    g_rates = compute(g_window_hist.front(), g_window_hist.back(), g_frame_ms);
    push(g_game_fps, static_cast<float>(g_rates.game_fps));
    push(g_parse_busy, static_cast<float>(g_rates.parse_busy_pct));

    CoopLabel coop = coop_label();
    bool hud_edit = settings::get().hud_edit_mode;
    static bool shown = false;
    if (!g_menu_visible && !g_visible && !g_graphics_visible && !g_controls_visible
        && !g_party_visible && !g_warp_visible && !g_mods_visible && !hud_edit && !coop.text && g_busy.empty()) {
        shown = false;
        g_drawn = false;
        return;
    }

    apply_dpi_and_scale();

    if (!shown) {
        ImGuiIO& io = ImGui::GetIO();
        io.ClearEventsQueue();
        io.ClearInputKeys();
        io.ClearInputMouse();
    }
    shown = true;
#ifdef IMOQ_VULKAN
    if (g_vk) {
        ImGui_ImplVulkan_NewFrame();
    }
    else
#endif
    if (g_gpu) {
        ImGui_ImplSDLGPU3_NewFrame();
    }
    else {
        ImGui_ImplSDLRenderer3_NewFrame();
    }
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    if (coop.text) draw_coop_label(coop);
    if (!g_busy.empty()) draw_busy();
    if (g_menu_visible) draw_menu();
    if (g_graphics_visible) draw_graphics_window();
    if (g_visible) draw_perf(g_rates);
    if (g_controls_visible) input::draw_window(&g_controls_visible);
    if (g_party_visible) draw_party();
    if (g_warp_visible) draw_warp();
#ifdef IMOQ_HAVE_ASSETS
    if (g_mods_visible) draw_mods();
#endif
    if (hud_edit) draw_hud_layout_editor();

    ImGui::Render();
    g_drawn = true;

    if (g_renderer) {
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), g_renderer);
    }
}

} // namespace host::overlay
