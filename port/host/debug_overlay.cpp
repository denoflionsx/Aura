// Debug overlay: see debug_overlay.h.
#include "host/debug_overlay.h"

#include "host/input.h"
#ifdef IMOQ_UI_MODS
#include "host/ui_mods.h"
#endif
#include "ps2/game_hooks.h"
#include "ps2/gs.h"
#include "ps2/gs_gpu.h"
#include "ps2/ps2.h"
#include "ps2/vu.h"
#include "ps2/perf.h"
#include "ps2/status.h"
#ifdef IMOQ_HAVE_ASSETS
#include "assets/ccs.h"
#endif

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <string>
#include <thread>

extern "C" long g_host_frame; // port/ps2/libgraph.cpp

namespace host::overlay {

namespace {

using Clock = std::chrono::steady_clock;

SDL_Renderer* g_renderer; // drawn with SDL's renderer, or
SDL_GPUDevice* g_gpu;     // with SDL_GPU (render_gpu)
bool g_ready;
bool g_drawn; // this frame has windows (render_gpu draws them)
// The tools menu (`): a bar across the top that opens every window and runs the debug actions.
bool g_menu_visible;
bool g_visible;          // performance window (menu: Debug)
bool g_controls_visible; // controller window (menu: Game)
bool g_party_visible;    // party member window (menu: Debug)
bool g_warp_visible;     // debug warp window (menu: Debug)
bool g_mods_visible;     // the mod list (menu: Game)
std::string g_busy;      // a long job's title (set_busy): its status box is shown
Clock::time_point g_busy_since;

// The counters at one moment.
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

// Rates over the last second (from the oldest snapshot no older than that).
struct Rates {
    double secs = 0;
    double host_fps = 0, game_fps = 0;
    double frame_ms_avg = 0, frame_ms_max = 0;
    // per game frame
    double ee_dma_wait_ms = 0, ee_vsync_wait_ms = 0;
    double dma_busy_ms = 0, dma_raster_wait_ms = 0, chains = 0;
    double vu1_ms = 0, vu1_programs = 0, vu1_mpairs = 0, vu1_ns_per_pair = 0, gif_ms = 0;
    double prims = 0, batches = 0, dep_pct = 0, decodes = 0, uploads = 0, queued_pct = 0, mpixels = 0;
    double parse_busy_ms = 0, gpu_ms = 0, read_frame_ms = 0;
    double gpu_prims = 0, flushes = 0, tex_uploads = 0, pages_mem = 0, pages_copied = 0, pages_read_back = 0, conversions = 0, snapshots = 0;
    // fractions of wall time
    double dma_busy_pct = 0, raster_busy_pct = 0, parse_busy_pct = 0;
    int raster_threads = 0;
    // The renderer: the GPU's (gs_gpu.h), and whether the CPU rasterizer draws too.
    bool gpu = false, cpu_raster = true;
    const char* driver = "";
};

constexpr int kHistory = 300;
std::deque<Snapshot> g_window;    // about one second of snapshots
std::deque<float> g_frame_ms;     // host frame times
std::deque<float> g_game_fps;     // game frame rate, sampled every frame over the window
std::deque<float> g_parse_busy;   // GS parse thread busy fraction over the window
Clock::time_point g_last_frame;
Rates g_rates;

void push(std::deque<float>& d, float v)
{
    d.push_back(v);
    if (d.size() > kHistory) {
        d.pop_front();
    }
}

Rates compute(const Snapshot& a, const Snapshot& b, const std::deque<float>& frame_ms)
{
    Rates r;
    r.secs = std::chrono::duration<double>(b.t - a.t).count();
    if (r.secs <= 0) {
        return r;
    }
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
    r.vu1_ns_per_pair = b.vu1_pairs > a.vu1_pairs ? static_cast<double>(b.vu1_ns - a.vu1_ns) / static_cast<double>(b.vu1_pairs - a.vu1_pairs) : 0;
    r.prims = static_cast<double>(b.prims - a.prims) * per;
    r.batches = static_cast<double>(b.batches - a.batches) * per;
    r.dep_pct = b.batches > a.batches ? 100.0 * static_cast<double>(b.dep_batches - a.dep_batches) / static_cast<double>(b.batches - a.batches) : 0;
    r.decodes = static_cast<double>(b.tex_decodes - a.tex_decodes) * per;
    r.uploads = static_cast<double>(b.uploads - a.uploads) * per;
    r.queued_pct = b.uploads > a.uploads ? 100.0 * static_cast<double>(b.uploads_queued - a.uploads_queued) / static_cast<double>(b.uploads - a.uploads) : 0;
    r.mpixels = static_cast<double>(b.pixels - a.pixels) * per / 1e6;
    r.parse_busy_ms = ms(b.parse_busy_ns - a.parse_busy_ns) * per;
    r.parse_busy_pct = 100.0 * ms(b.parse_busy_ns - a.parse_busy_ns) / (r.secs * 1000.0);
    r.gpu = b.gpu && a.gpu;
    r.cpu_raster = !r.gpu || !b.g.raster_off;
    if (r.gpu) {
        auto d = [&](uint64_t x, uint64_t y) { return static_cast<double>(y - x) * per; };
        r.driver = b.g.driver;
        r.gpu_ms = ms(b.gpu_ns - a.gpu_ns) * per;
        r.read_frame_ms = ms(b.g.read_frame_ns - a.g.read_frame_ns) * per;
        r.gpu_prims = d(a.g.prims, b.g.prims);
        r.flushes = d(a.g.flushes, b.g.flushes);
        r.tex_uploads = d(a.g.tex_uploads, b.g.tex_uploads);
        r.pages_mem = d(a.g.pages_from_memory, b.g.pages_from_memory);
        r.pages_copied = d(a.g.pages_copied, b.g.pages_copied);
        r.pages_read_back = d(a.g.pages_read_back, b.g.pages_read_back);
        r.conversions = d(a.g.conversions, b.g.conversions);
        r.snapshots = d(a.g.snapshots, b.g.snapshots);
    }
    r.dma_busy_pct = 100.0 * ms(b.dma_busy_ns - a.dma_busy_ns) / (r.secs * 1000.0);
    r.raster_threads = ps2::perf::counters().raster_threads.load();
    if (r.raster_threads > 0) {
        r.raster_busy_pct = 100.0 * ms(b.raster_busy_ns - a.raster_busy_ns) / (r.secs * 1000.0 * r.raster_threads);
    }
    // Host frames: the newest second of frame times.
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
    char buf[3072];
    int n = std::snprintf(buf, sizeof(buf),
        "IMOQ performance (last %.1f s, host frame %ld)\n"
        "Display: %.1f fps, frame time avg %.1f ms, max %.1f ms\n"
        "Game: %.1f fps; per game frame the game thread waited %.1f ms for the DMA thread and %.1f ms for vsync\n"
        "DMA thread: busy %.0f%% (%.1f ms per game frame, %.1f chains)\n"
        "GS parse thread: busy %.0f%% (%.1f ms per game frame)\n",
        r.secs, g_host_frame, r.host_fps, r.frame_ms_avg, r.frame_ms_max, r.game_fps, r.ee_dma_wait_ms, r.ee_vsync_wait_ms, r.dma_busy_pct, r.dma_busy_ms,
        r.chains, r.parse_busy_pct, r.parse_busy_ms);
    if (r.gpu) {
        n += std::snprintf(buf + n, sizeof(buf) - n,
            "GPU renderer: SDL_GPU on %s%s; per game frame on the parse thread %.1f ms for primitives and %.1f ms reading back the display; %.0f primitives,"
            " %.1f submissions, %.1f textures uploaded, %.1f frame buffers copied, %.1f pages converted from Z; GS memory pages: %.1f loaded, %.1f copied between"
            " targets, %.1f read back\n",
            r.driver, r.cpu_raster ? ", the CPU rasterizer drawing too" : "", r.gpu_ms, r.read_frame_ms, r.gpu_prims, r.flushes, r.tex_uploads, r.snapshots,
            r.conversions, r.pages_mem, r.pages_copied, r.pages_read_back);
    }
    if (r.cpu_raster) {
        n += std::snprintf(buf + n, sizeof(buf) - n,
            "CPU rasterizer: %d threads, %.0f%% busy, the DMA thread waiting %.1f ms for it; %.0f primitives, %.1f batches (%.0f%% waiting on an earlier one),"
            " %.2f Mpixels per game frame\n",
            r.raster_threads, r.raster_busy_pct, r.dma_raster_wait_ms, r.prims, r.batches, r.dep_pct, r.mpixels);
    }
    n += std::snprintf(buf + n, sizeof(buf) - n, "GS: %.1f image transfers, %.1f CLUT texture decodes per game frame\n", r.uploads, r.decodes);
    if (r.vu1_programs > 0) {
        n += std::snprintf(buf + n, sizeof(buf) - n, "VU1 microcode: %.1f ms per game frame, %.0f programs, %.2f M instruction pairs\n", r.vu1_ms, r.vu1_programs, r.vu1_mpairs);
    }
    std::snprintf(buf + n, sizeof(buf) - n, "CPU: %u hardware threads\n", std::thread::hardware_concurrency());
    return buf;
}

void plot(const char* label, const std::deque<float>& d, float lo, float hi, const char* overlay)
{
    float v[kHistory];
    int n = static_cast<int>(d.size());
    for (int i = 0; i < n; i++) {
        v[i] = d[static_cast<size_t>(i)];
    }
    ImGui::PlotLines(label, v, n, 0, overlay, lo, hi, ImVec2(0, 50));
}

// Co-op (--coop): which side controls the party member, as a small label at the bottom left.
// Hidden in town and whenever the game stops asking (events, menus, loading).
struct CoopLabel {
    const char* text = nullptr;
    ImVec4 color;
};

CoopLabel coop_label()
{
    static unsigned last_seq = 0;
    static Clock::time_point last_change;
    CoopLabel l;
    if (!ps2::coop()) {
        return l;
    }
    const char* name = nullptr;
    unsigned seq = 0;
    int status = imoq_coop_status(&name, &seq);
    Clock::time_point now = Clock::now();
    if (seq != last_seq) {
        last_seq = seq;
        last_change = now;
    }
    if (!status || now - last_change > std::chrono::milliseconds(500)) {
        return l;
    }
    static char buf[96];
    const char* who = name && *name ? name : "Party member";
    switch (status) {
    case 1:
        std::snprintf(buf, sizeof(buf), "AI: %s  (no player 2 controller)", who);
        l.color = ImVec4(1.0f, 0.55f, 0.4f, 1.0f);
        break;
    case 2:
        std::snprintf(buf, sizeof(buf), "AI: %s  (returning to Kite)", who);
        l.color = ImVec4(1.0f, 0.85f, 0.35f, 1.0f);
        break;
    case 3:
        std::snprintf(buf, sizeof(buf), "AI: %s  (P2: press any button)", who);
        l.color = ImVec4(0.75f, 0.75f, 0.75f, 1.0f);
        break;
    default:
        std::snprintf(buf, sizeof(buf), "P2: %s", who);
        l.color = ImVec4(0.45f, 1.0f, 0.55f, 1.0f);
        break;
    }
    l.text = buf;
    return l;
}

// The top left corner (the party's panels are along the bottom).
void draw_coop_label(const CoopLabel& l)
{
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    float margin = vp->Size.y * 0.02f;
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + margin, vp->Pos.y + margin), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.45f);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs
        | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
    if (ImGui::Begin("##coop", nullptr, flags)) {
        ImGui::SetWindowFontScale(std::max(1.0f, vp->Size.y / 560.0f));
        ImGui::TextColored(l.color, "%s", l.text);
    }
    ImGui::End();
}

// Warp (menu: Debug), debugging: straight to an event area's field, a floor of its dungeon or a room there
// (port/game/debug_tools.cpp). The story's event points (the rooms
// its events wait in) each have a button.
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
    if (here[0] == 2) {
        ImGui::Text("Now: area %d's dungeon, floor %d, room %d", here[1], here[2], here[3]);
    }
    else {
        ImGui::Text("Now: %s %d", kWhere[here[0]], here[1]);
    }
    if (busy) {
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "Warping (waits while a scene plays)...");
    }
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
            snprintf(label, sizeof label, "Floor %d, room %d##ev%d", points[i * 2], points[i * 2 + 1], i);
            if (ImGui::Button(label)) {
                imoq_warp_to(here[1], points[i * 2], points[i * 2 + 1]);
            }
        }
    }
    ImGui::End();
}

// Party members (menu: Debug): unlock member addresses for testing (port/game/debug_party.cpp).
void draw_party()
{
    // The members who join Kite's party in this volume (the others work too).
    static const int kInfection = (1 << 8) | (1 << 11) | (1 << 15) | (1 << 16); // Piros, Natsume, BlackRose, Mistral
    // charTbl (DEMO.PRG): the save's name pointers are not safe to read before a game loads.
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
    ImGui::TextWrapped("Ticking a member gives Kite their member address. Invite them from the member "
                       "address menu in a town, then gate out.");
    if (ImGui::Button("Unlock this volume's members")) {
        for (int n = 1; n < 18; n++) {
            if (kInfection & (1 << n)) {
                imoq_party_request(n, 1);
            }
        }
    }
    ImGui::Separator();
    for (int n = 1; n < 18; n++) {
        if (!imoq_party_info(n, &state)) {
            continue;
        }
        bool on = (state & 1) != 0;
        char label[64];
        std::snprintf(label, sizeof(label), "%s##%d", kNames[n], n);
        ImGui::BeginDisabled((state & 4) != 0);
        if (ImGui::Checkbox(label, &on)) {
            imoq_party_request(n, on ? 1 : 0);
        }
        ImGui::EndDisabled();
        if (state & 4) {
            ImGui::SameLine();
            ImGui::TextDisabled("(in party)");
        }
        else if ((state & 1) && !(state & 2)) {
            ImGui::SameLine();
            ImGui::TextDisabled("(no mail reply)");
        }
    }
    ImGui::End();
}

void draw(const Rates& r)
{
    ImGui::SetNextWindowPos(ImVec2(px(8), px(8)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(0.85f);
    if (!ImGui::Begin("Performance", &g_visible, ImGuiWindowFlags_AlwaysAutoResize)) { // (fits what's open)
        ImGui::End();
        return;
    }
    char text[64];
    ImGui::Text("Game %.1f fps    Display %.1f fps", r.game_fps, r.host_fps);
    std::snprintf(text, sizeof(text), "avg %.1f ms, max %.1f ms", r.frame_ms_avg, r.frame_ms_max);
    plot("Frame ms", g_frame_ms, 0.0f, 50.0f, text);
    std::snprintf(text, sizeof(text), "%.1f fps", r.game_fps);
    plot("Game fps", g_game_fps, 0.0f, 65.0f, text);

    if (ImGui::CollapsingHeader("Threads", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Text("Per game frame:");
        ImGui::BulletText("Game: waits %.1f ms for DMA, %.1f ms for vsync", r.ee_dma_wait_ms, r.ee_vsync_wait_ms);
        ImGui::BulletText("DMA: busy %.1f ms (%.0f%%)", r.dma_busy_ms, r.dma_busy_pct);
        ImGui::BulletText("GS parse: busy %.1f ms (%.0f%%)", r.parse_busy_ms, r.parse_busy_pct);
        std::snprintf(text, sizeof(text), "GS parse busy %.0f%%", r.parse_busy_pct);
        plot("Parse %", g_parse_busy, 0.0f, 100.0f, text);
    }
    if (r.gpu && ImGui::CollapsingHeader("GPU renderer", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Text("SDL_GPU on %s%s", r.driver, r.cpu_raster ? " (the CPU rasterizer drawing too)" : "");
        ImGui::Text("Per game frame:");
        ImGui::BulletText("%.0f primitives, %.1f submissions", r.gpu_prims, r.flushes);
        ImGui::BulletText("Parse thread: %.1f ms primitives, %.1f ms display read-back", r.gpu_ms, r.read_frame_ms);
        ImGui::BulletText("%.1f textures uploaded, %.1f buffers copied", r.tex_uploads, r.snapshots);
        ImGui::BulletText("Pages: %.1f loaded, %.1f copied, %.1f Z converted", r.pages_mem, r.pages_copied, r.conversions);
        ImGui::BulletText("Pages read back into GS memory: %.1f", r.pages_read_back);
    }
    if (r.cpu_raster && ImGui::CollapsingHeader("CPU rasterizer", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Text("Per game frame:");
        ImGui::BulletText("%d threads, %.0f%% busy; DMA waits %.1f ms for it", r.raster_threads, r.raster_busy_pct, r.dma_raster_wait_ms);
        ImGui::BulletText("%.0f primitives, %.2f Mpixels", r.prims, r.mpixels);
        ImGui::BulletText("%.1f batches (%.0f%% wait on an earlier one)", r.batches, r.dep_pct);
    }
    ImGui::Text("GS per game frame: %.1f image transfers, %.1f CLUT decodes", r.uploads, r.decodes);
    if (r.vu1_programs > 0) { // (IMOQ_NATIVE_RENDER=0: the microcode runs)
        ImGui::Text("VU1 microcode per game frame: %.1f ms, %.0f programs", r.vu1_ms, r.vu1_programs);
    }
    ImGui::Separator();
    ImGui::Text("Host frame %ld   CPU threads %u", g_host_frame, std::thread::hardware_concurrency());
    if (ImGui::Button("Copy report")) {
        SDL_SetClipboardText(report(r).c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button("Controller...")) {
        g_controls_visible = true;
    }
    ImGui::End();
}

} // namespace

SDL_Window* g_sdl_window; // (ui_scale: its size)
float g_ui_scale;         // the scale the font and style were made at (0: not yet)

float ui_scale_wanted()
{
    static const float forced = [] {
        const char* e = std::getenv("IMOQ_UI_SCALE"); // IMOQ_UI_SCALE=S: the overlay's windows at S times (default: the window's height over 720)
        return e && *e ? static_cast<float>(std::atof(e)) : 0.0f;
    }();
    if (forced > 0.0f) {
        return std::clamp(forced, 0.5f, 4.0f);
    }
    int w = 0, h = 0;
    if (!g_sdl_window || !SDL_GetWindowSizeInPixels(g_sdl_window, &w, &h) || h <= 0) {
        return 1.0f;
    }
    // The larger of the window's height over 720 and the screen's own scale (Windows' display
    // scaling, a high-DPI screen's), so a small window on such a screen is readable too.
    float dpi = SDL_GetWindowDisplayScale(g_sdl_window);
    float s = std::max(h / 720.0f, dpi > 0.0f ? dpi : 1.0f);
    return std::clamp(std::round(s * 4.0f) / 4.0f, 1.0f, 4.0f);
}

// The font made again at the scale's size (the default font scaled by drawing would blur) and the
// style's sizes scaled, when the scale changes (the window resized, made fullscreen).
void apply_ui_scale()
{
    float s = ui_scale_wanted();
    if (s == g_ui_scale) {
        return;
    }
    g_ui_scale = s;
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    ImFontConfig cfg;
    cfg.SizePixels = std::round(13.0f * s);
    io.Fonts->AddFontDefault(&cfg);
    ImGuiStyle& style = ImGui::GetStyle();
    style = ImGuiStyle();
    ImGui::StyleColorsDark(&style);
    style.ScaleAllSizes(s);
    if (g_gpu) {
        std::lock_guard<std::recursive_mutex> rec(gs::gpu::record_lock()); // (an upload on the renderer's device)
        ImGui_ImplSDLGPU3_DestroyFontsTexture();
        ImGui_ImplSDLGPU3_CreateFontsTexture();
    }
    else {
        ImGui_ImplSDLRenderer3_DestroyFontsTexture();
        ImGui_ImplSDLRenderer3_CreateFontsTexture();
    }
}

void init(SDL_Window* window, SDL_Renderer* renderer)
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr; // no imgui.ini next to the game
    ImGui::StyleColorsDark();
    g_sdl_window = window;
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);
    g_renderer = renderer;
    g_ready = true;
    g_visible = std::getenv("IMOQ_OVERLAY") != nullptr; // start with it shown
    g_last_frame = Clock::now();
}

void init_gpu(SDL_Window* window, SDL_GPUDevice* device, SDL_GPUTextureFormat format)
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ImGui::StyleColorsDark();
    g_sdl_window = window;
    ImGui_ImplSDL3_InitForSDLGPU(window);
    ImGui_ImplSDLGPU3_InitInfo info {};
    info.Device = device;
    info.ColorTargetFormat = format;
    info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
    ImGui_ImplSDLGPU3_Init(&info);
    g_gpu = device;
    g_ready = true;
    g_visible = std::getenv("IMOQ_OVERLAY") != nullptr;
    g_last_frame = Clock::now();
}

void render_gpu(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* target)
{
    ImDrawData* draw = ImGui::GetDrawData();
    if (!g_ready || !g_gpu || !g_drawn || !draw || draw->CmdListsCount == 0) {
        return;
    }
    Imgui_ImplSDLGPU3_PrepareDrawData(draw, cmd);
    SDL_GPUColorTargetInfo ct {};
    ct.texture = target;
    ct.load_op = SDL_GPU_LOADOP_LOAD;
    ct.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
    ImGui_ImplSDLGPU3_RenderDrawData(draw, cmd, rp);
    SDL_EndGPURenderPass(rp);
}

unsigned long long make_texture(const unsigned int* rgba, int w, int h)
{
    if (!g_ready || w <= 0 || h <= 0) {
        return 0;
    }
    if (g_gpu) {
        static SDL_GPUSampler* sampler = [] {
            SDL_GPUSamplerCreateInfo si {};
            si.min_filter = SDL_GPU_FILTER_LINEAR;
            si.mag_filter = SDL_GPU_FILTER_LINEAR;
            si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
            si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
            return SDL_CreateGPUSampler(g_gpu, &si);
        }();
        SDL_GPUTextureCreateInfo ti {};
        ti.type = SDL_GPU_TEXTURETYPE_2D;
        ti.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ti.width = static_cast<Uint32>(w);
        ti.height = static_cast<Uint32>(h);
        ti.layer_count_or_depth = 1;
        ti.num_levels = 1;
        SDL_GPUTexture* tex = SDL_CreateGPUTexture(g_gpu, &ti);
        if (!tex || !sampler) {
            return 0;
        }
        Uint32 bytes = static_cast<Uint32>(w) * static_cast<Uint32>(h) * 4u;
        SDL_GPUTransferBufferCreateInfo tbi {};
        tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        tbi.size = bytes;
        SDL_GPUTransferBuffer* tb = SDL_CreateGPUTransferBuffer(g_gpu, &tbi);
        if (!tb) {
            SDL_ReleaseGPUTexture(g_gpu, tex);
            return 0;
        }
        std::memcpy(SDL_MapGPUTransferBuffer(g_gpu, tb, false), rgba, bytes);
        SDL_UnmapGPUTransferBuffer(g_gpu, tb);
        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(g_gpu);
        SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureTransferInfo src {};
        src.transfer_buffer = tb;
        SDL_GPUTextureRegion dst {};
        dst.texture = tex;
        dst.w = static_cast<Uint32>(w);
        dst.h = static_cast<Uint32>(h);
        dst.d = 1;
        SDL_UploadToGPUTexture(cp, &src, &dst, false);
        SDL_EndGPUCopyPass(cp);
        SDL_SubmitGPUCommandBuffer(cmd);
        SDL_ReleaseGPUTransferBuffer(g_gpu, tb);
        auto* binding = new SDL_GPUTextureSamplerBinding { tex, sampler }; // (ImGui's SDL_GPU backend takes its address as the id)
        return reinterpret_cast<uintptr_t>(binding);
    }
    if (g_renderer) {
        SDL_Texture* t = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h); // (R, G, B, A bytes)
        if (!t) {
            return 0;
        }
        SDL_UpdateTexture(t, nullptr, rgba, w * 4);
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
    if (g_gpu) {
        SDL_WaitForGPUIdle(g_gpu); // (none may be in a frame still drawing)
    }
    for (int i = 0; i < n; i++) {
        if (!ids[i]) {
            continue;
        }
        if (g_gpu) {
            auto* binding = reinterpret_cast<SDL_GPUTextureSamplerBinding*>(static_cast<uintptr_t>(ids[i]));
            SDL_ReleaseGPUTexture(g_gpu, binding->texture);
            delete binding;
        }
        else if (g_renderer) {
            SDL_DestroyTexture(reinterpret_cast<SDL_Texture*>(static_cast<uintptr_t>(ids[i])));
        }
    }
}

float ui_scale()
{
    return g_ui_scale > 0.0f ? g_ui_scale : 1.0f;
}

bool wants_pointer()
{
    return g_ready && (g_menu_visible || g_visible || g_controls_visible || g_party_visible || g_warp_visible);
}

void shutdown()
{
    if (!g_ready) {
        return;
    }
    if (g_gpu) {
        ImGui_ImplSDLGPU3_Shutdown();
    }
    else {
        ImGui_ImplSDLRenderer3_Shutdown();
    }
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    g_ready = false;
}

extern "C" float imoq_hud_scale(void);       // port/ps2/display_opts.cpp
extern "C" void imoq_set_hud_scale(float s);

// The tools menu (`).
#ifdef IMOQ_HAVE_ASSETS
// The mod list: each mod in the mods folder, on or off and in load order (later over earlier),
// saved to load_order.txt; mods load at start-up, so a change applies at the next launch.
void draw_mods()
{
    static std::vector<assets::ModEntry> rows, saved;
    static std::string note;
    ImGui::SetNextWindowSize(ImVec2(px(620), px(360)), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Mods", &g_mods_visible)) {
        ImGui::End();
        return;
    }
    if (ImGui::IsWindowAppearing()) { // (read again each time it opens: the folder may have changed)
        rows = saved = assets::mods_list();
        note.clear();
    }
    std::filesystem::path folder = assets::mods_folder();
    ImGui::TextDisabled("%s", folder.empty() ? "(mods are off: --no-mods)" : folder.u8string().c_str());
    ImGui::TextWrapped("Later mods load over earlier ones. Changes apply the next time the game starts.");
    if (rows.empty()) {
        ImGui::Spacing();
        ImGui::TextWrapped("No mods yet: put mod folders or .zip files in the folder above.");
    }
    else if (ImGui::BeginTable("mods", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY,
                 ImVec2(0, ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing() * 2.2f))) {
        ImGui::TableSetupColumn("On");
        ImGui::TableSetupColumn("Order");
        ImGui::TableSetupColumn("Mod", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Kind");
        ImGui::TableSetupColumn("Changes");
        ImGui::TableHeadersRow();
        int move_from = -1, move_to = -1;
        const std::vector<std::string> loaded = assets::mods_loaded(); // (live: start-up may still be loading them)
        for (int i = 0; i < static_cast<int>(rows.size()); i++) {
            assets::ModEntry& m = rows[static_cast<size_t>(i)];
            ImGui::PushID(i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Checkbox("##on", &m.enabled);
            ImGui::TableNextColumn();
            ImGui::BeginDisabled(i == 0);
            if (ImGui::ArrowButton("##up", ImGuiDir_Up)) {
                move_from = i;
                move_to = i - 1;
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(i + 1 == static_cast<int>(rows.size()));
            if (ImGui::ArrowButton("##down", ImGuiDir_Down)) {
                move_from = i;
                move_to = i + 1;
            }
            ImGui::EndDisabled();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(m.name.c_str());
            if (std::find(loaded.begin(), loaded.end(), m.name) != loaded.end()) {
                ImGui::SameLine();
                ImGui::TextDisabled("(loaded)");
            }
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(m.kind.c_str());
            ImGui::TableNextColumn();
            std::string changes;
            auto add = [&](int n, const char* one, const char* many) {
                if (n) {
                    changes += (changes.empty() ? "" : ", ") + std::to_string(n) + " " + (n == 1 ? one : many);
                }
            };
            add(m.members, "model file", "model files");
            add(m.text, "text unit", "text units");
            add(m.streams, "cutscene file", "cutscene files");
            add(m.banks, "sound bank", "sound banks");
            add(m.textures, "replacement texture", "replacement textures");
            add(m.files, "other file", "other files");
            ImGui::TextUnformatted(changes.empty() ? "-" : changes.c_str());
            ImGui::PopID();
        }
        if (move_from >= 0) {
            std::swap(rows[static_cast<size_t>(move_from)], rows[static_cast<size_t>(move_to)]);
        }
        ImGui::EndTable();
    }
    auto names = [](const std::vector<assets::ModEntry>& v) {
        std::vector<std::string> out;
        for (const auto& m : v) {
            out.push_back((m.enabled ? "+" : "-") + m.name);
        }
        return out;
    };
    bool changed = names(rows) != names(saved);
    // What the saved list loads, against what this session loaded.
    std::vector<std::string> wanted;
    for (const auto& m : saved) {
        if (m.enabled) {
            wanted.push_back(m.name);
        }
    }
    bool restart = wanted != assets::mods_loaded();
    ImGui::BeginDisabled(!changed);
    if (ImGui::Button("Save")) {
        bool ok = assets::mods_save(rows);
        note = ok ? "Saved: it applies the next time the game starts." : "load_order.txt couldn't be written.";
        if (ok) {
            saved = rows;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Revert")) {
        rows = saved;
        note.clear();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Refresh")) {
        rows = saved = assets::mods_list();
        note.clear();
    }
    ImGui::SameLine();
    if (ImGui::Button("Open folder") && !folder.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(folder, ec);
        std::string url = folder.generic_u8string();
        url = ((url.size() > 1 && url[1] == ':') ? "file:///" : "file://") + url;
        SDL_OpenURL(url.c_str());
    }
    if (!note.empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", note.c_str());
    }
    else if (restart && !changed) {
        ImGui::SameLine();
        ImGui::TextDisabled("Restart the game to load this list.");
    }
#ifdef IMOQ_UI_MODS
    // UI mods (docs/ui-mods.md): the mods' ui/ scripts, as loaded now.
    std::vector<ui_mods::Status> ui = ui_mods::status();
    ImGui::Separator();
    ImGui::Text("UI scripts");
    ImGui::SameLine();
    if (ImGui::SmallButton("Load again")) {
        ui_mods::request_reload();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(Ctrl+F5)");
    ImGui::SameLine();
    if (ImGui::SmallButton(ui_mods::in_layout() ? "Done moving" : "Move windows")) {
        ui_mods::toggle_layout();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(Ctrl+F6)");
    if (ui.empty()) {
        ImGui::TextDisabled("No mod that's on has a ui/ folder of .lua files.");
    }
    for (const ui_mods::Status& st : ui) {
        ImGui::Text("%s: %d file%s, %s", st.mod.c_str(), st.files, st.files == 1 ? "" : "s", st.running ? "running" : "stopped by an error");
        if (!st.hides.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("(hides the game's %s)", st.hides.c_str());
        }
        ImGui::PushID(st.mod.c_str());
        if (st.has_settings) {
            ImGui::SameLine();
            if (ImGui::SmallButton("Settings")) {
                ui_mods::open_settings(st.mod);
            }
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Reset layout")) {
            ui_mods::reset_layout(st.mod);
        }
        ImGui::PopID();
        if (!st.error.empty()) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "%s", st.error.c_str());
            ImGui::PopTextWrapPos();
        }
    }
#endif
    ImGui::End();
}
#endif

void draw_menu()
{
    if (!ImGui::BeginMainMenuBar()) {
        return;
    }
    if (ImGui::BeginMenu("Game")) {
        ImGui::MenuItem("Controller", nullptr, &g_controls_visible);
#ifdef IMOQ_HAVE_ASSETS
        ImGui::MenuItem("Mods", nullptr, &g_mods_visible);
#endif
        ImGui::Separator();
        // The map and the party's panels, smaller (--hud-scale), applied at once.
        float hud = imoq_hud_scale() * 100.0f;
        ImGui::SetNextItemWidth(px(160.0f));
        if (ImGui::SliderFloat("HUD size", &hud, 40.0f, 100.0f, "%.0f%%")) {
            imoq_set_hud_scale(hud / 100.0f);
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Debug")) {
        ImGui::MenuItem("Performance", nullptr, &g_visible);
        ImGui::MenuItem("Party members", nullptr, &g_party_visible);
        ImGui::MenuItem("Warp", nullptr, &g_warp_visible);
        ImGui::Separator();
        if (ImGui::MenuItem("Save anywhere (slot 12)")) {
            ps2::request_debug_save();
        }
        if (ImGui::MenuItem("GS capture")) { // for offline debugging
            gs::request_capture();
            ps2::vu::request_capture();
        }
        ImGui::EndMenu();
    }
    const char* hint = "` closes this menu";
    ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::CalcTextSize(hint).x - ImGui::GetStyle().ItemSpacing.x * 2);
    ImGui::TextDisabled("%s", hint);
    ImGui::EndMainMenuBar();
}

void event(const SDL_Event& e)
{
    if (!g_ready) {
        return;
    }
    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && !input::capturing()) {
        if (e.key.scancode == SDL_SCANCODE_GRAVE && !ImGui::GetIO().WantTextInput) { // not while typing a `
            g_menu_visible = !g_menu_visible;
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

void set_busy(const std::string& title)
{
    if (title != g_busy && !title.empty() && g_busy.empty()) {
        g_busy_since = Clock::now();
    }
    g_busy = title;
}

void draw_busy()
{
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(vp->WorkSize.x * 0.6f, 0), ImVec2(vp->WorkSize.x * 0.9f, vp->WorkSize.y));
    ImGui::Begin("##busy", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing
        | ImGuiWindowFlags_NoNav);
    ImGui::SetWindowFontScale(std::max(1.0f, vp->WorkSize.y / 600.0f)); // (readable at any window size)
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

void frame()
{
    if (!g_ready) {
        return;
    }
    static const bool opened = [] { // IMOQ_OVERLAY=mods (or controls): that window open from the start (screenshots, tests)
        if (const char* e = std::getenv("IMOQ_OVERLAY")) {
            std::string w = e;
            g_mods_visible = w.find("mods") != std::string::npos;
            g_controls_visible = w.find("controls") != std::string::npos;
        }
        return true;
    }();
    (void)opened;
    ps2::perf::g_count_pixels.store(g_visible && g_rates.cpu_raster, std::memory_order_relaxed); // (per-pixel counting: the CPU rasterizer's)
    // Sample every frame (cheap), so the numbers are current when the overlay opens.
    Clock::time_point now = Clock::now();
    push(g_frame_ms, std::chrono::duration<float, std::milli>(now - g_last_frame).count());
    g_last_frame = now;
    g_window.push_back(take());
    while (g_window.size() > 2 && std::chrono::duration<double>(g_window.back().t - g_window[1].t).count() >= 1.0) {
        g_window.pop_front();
    }
    g_rates = compute(g_window.front(), g_window.back(), g_frame_ms);
    push(g_game_fps, static_cast<float>(g_rates.game_fps));
    push(g_parse_busy, static_cast<float>(g_rates.parse_busy_pct));
    CoopLabel coop = coop_label();
    static bool shown; // a window was drawn last frame
#ifdef IMOQ_UI_MODS
    bool ui_mods_on = ui_mods::active(); // (UI mods draw every frame, the overlay's windows closed or not)
#else
    bool ui_mods_on = false;
#endif
    if (!g_menu_visible && !g_visible && !g_controls_visible && !g_party_visible && !g_warp_visible && !g_mods_visible && !coop.text && g_busy.empty() && !ui_mods_on) {
        shown = false;
        g_drawn = false;
        return;
    }
    if (!shown) {
        // The first frame after a while with no window: ImGui saw every event meanwhile (they
        // all go to it) but ran no frames, and handles a queue's button changes one a frame, so
        // the clicks and mouse-look drags of a stretch of play would be replayed for seconds
        // before a window that just opened (the tools menu) could be clicked. They are dropped,
        // with any key or button it still thought held; this frame runs before the next click
        // comes (one queued straight after the clear would be lost).
        ImGuiIO& io = ImGui::GetIO();
        io.ClearEventsQueue();
        io.ClearInputKeys();
        io.ClearInputMouse();
    }
    shown = true;
    apply_ui_scale();
    if (g_gpu) {
        ImGui_ImplSDLGPU3_NewFrame();
    }
    else {
        ImGui_ImplSDLRenderer3_NewFrame();
    }
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
#ifdef IMOQ_UI_MODS
    if (ui_mods_on) {
        ui_mods::frame(); // (first: the mods' parts are under the overlay's windows)
    }
#endif
    if (coop.text) {
        draw_coop_label(coop);
    }
    if (!g_busy.empty()) {
        draw_busy();
    }
    if (g_menu_visible) {
        draw_menu();
    }
    if (g_visible) {
        draw(g_rates);
    }
    if (g_controls_visible) {
        input::draw_window(&g_controls_visible);
    }
    if (g_party_visible) {
        draw_party();
    }
    if (g_warp_visible) {
        draw_warp();
    }
#ifdef IMOQ_HAVE_ASSETS
    if (g_mods_visible) {
        draw_mods();
    }
#endif
    ImGui::Render();
    g_drawn = true;
    // In window pixels: the renderer has no logical presentation (host_sdl.cpp letterboxes the
    // game picture itself). With SDL_GPU the host draws it (render_gpu).
    if (g_renderer) {
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), g_renderer);
    }
}

} // namespace host::overlay
