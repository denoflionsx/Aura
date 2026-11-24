// Persistent graphics, display, HUD layout, and ImGui settings (imoq_settings.ini).
#include "host/settings.h"

#include "ps2/dynlib.h"
#include "ps2/ps2_log.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>

extern "C" void imoq_set_hud_scale(float s);

namespace host::settings {

namespace {

std::mutex g_mutex;
RenderSettings g_settings;
std::atomic<uint64_t> g_gen { 1 };
bool g_loaded = false;

template <typename T>
T clamp_val(T v, T lo, T hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

void sanitize(RenderSettings& s)
{
    int rm = static_cast<int>(s.resolution_mode);
    s.resolution_mode = static_cast<ResolutionMode>(clamp_val(rm, 0, 2));
    s.resolution_percent = clamp_val(s.resolution_percent, 50, 200);
    s.ps2_scale = clamp_val(s.ps2_scale, 1, 8);

    int am = static_cast<int>(s.aspect_mode);
    s.aspect_mode = static_cast<AspectMode>(clamp_val(am, 0, 2));

    int fb = static_cast<int>(s.fixed_aspect_backdrop);
    s.fixed_aspect_backdrop = static_cast<FixedAspectBackdrop>(clamp_val(fb, 0, 1));
    s.ambient_brightness = clamp_val(s.ambient_brightness, 0.05f, 1.0f);
    s.ambient_blur = clamp_val(s.ambient_blur, 0.25f, 2.0f);

    int uf = static_cast<int>(s.upscale_filter);
    s.upscale_filter = static_cast<UpscaleFilter>(clamp_val(uf, 0, 2));

    int tf = static_cast<int>(s.texture_filter);
    s.texture_filter = static_cast<TextureFilterMode>(clamp_val(tf, 0, 3));

    if (s.msaa_samples != 1 && s.msaa_samples != 2 && s.msaa_samples != 4) {
        s.msaa_samples = 4;
    }

    int dm = static_cast<int>(s.dof_mode);
    s.dof_mode = static_cast<DofMode>(clamp_val(dm, 0, 2));

    int sm = static_cast<int>(s.shadow_mode);
    s.shadow_mode = static_cast<ShadowMode>(clamp_val(sm, 0, 3));

    s.fps_cap = clamp_val(s.fps_cap, 0, 480);

    s.hud_scale = clamp_val(s.hud_scale, 0.4f, 1.5f);
    s.hud_minimap_dx = clamp_val(s.hud_minimap_dx, -1.0f, 1.0f);
    s.hud_minimap_dy = clamp_val(s.hud_minimap_dy, -1.0f, 1.0f);
    s.hud_minimap_scale = clamp_val(s.hud_minimap_scale, 0.4f, 1.5f);
    s.hud_party_dx = clamp_val(s.hud_party_dx, -1.0f, 1.0f);
    s.hud_party_dy = clamp_val(s.hud_party_dy, -1.0f, 1.0f);
    s.hud_party_scale = clamp_val(s.hud_party_scale, 0.4f, 1.5f);

    s.imgui_scale = clamp_val(s.imgui_scale, 0.5f, 3.0f);
}

std::filesystem::path settings_path()
{
    std::string dir = ps2::exe_dir();
    if (dir.empty()) {
        return std::filesystem::path("imoq_settings.ini");
    }
    return std::filesystem::u8path(dir) / "imoq_settings.ini";
}

std::string trim(const std::string& str)
{
    size_t a = 0;
    while (a < str.size() && (str[a] == ' ' || str[a] == '\t' || str[a] == '\r' || str[a] == '\n')) {
        a++;
    }
    size_t b = str.size();
    while (b > a && (str[b - 1] == ' ' || str[b - 1] == '\t' || str[b - 1] == '\r' || str[b - 1] == '\n')) {
        b--;
    }
    return str.substr(a, b - a);
}

} // namespace

RenderSettings make_modern_preset()
{
    RenderSettings s;
    s.resolution_mode = ResolutionMode::MatchWindow;
    s.resolution_percent = 100;
    s.ps2_scale = 2;
    s.aspect_mode = AspectMode::FreeAspect;
    s.fixed_aspect_backdrop = FixedAspectBackdrop::AmbientMode;
    s.ambient_brightness = 0.45f;
    s.ambient_blur = 1.0f;
    s.upscale_filter = UpscaleFilter::SharpBilinear;
    s.texture_filter = TextureFilterMode::Modern16xAF;
    s.msaa_samples = 4;
    s.dof_mode = DofMode::Modern;
    s.shadow_mode = ShadowMode::FullResSoft;
    s.ps2_anti_flicker = false;
    s.interpolation = true;
    s.vsync = true;
    s.fps_cap = 0;
    s.hud_anchor_edges = true;
    return s;
}

RenderSettings make_classic_preset()
{
    RenderSettings s;
    s.resolution_mode = ResolutionMode::Ps2Multiple;
    s.resolution_percent = 100;
    s.ps2_scale = 1;
    s.aspect_mode = AspectMode::Ratio4x3;
    s.fixed_aspect_backdrop = FixedAspectBackdrop::BlackBars;
    s.ambient_brightness = 0.45f;
    s.ambient_blur = 1.0f;
    s.upscale_filter = UpscaleFilter::SharpBilinear;
    s.texture_filter = TextureFilterMode::ClassicPS2;
    s.msaa_samples = 1;
    s.dof_mode = DofMode::Classic;
    s.shadow_mode = ShadowMode::ClassicLowRes;
    s.ps2_anti_flicker = true;
    s.interpolation = false;
    s.vsync = true;
    s.fps_cap = 0;
    s.hud_anchor_edges = false;
    return s;
}

void reset_hud_layout(RenderSettings& s)
{
    s.hud_scale = 1.0f;
    s.hud_minimap_dx = 0.0f;
    s.hud_minimap_dy = 0.0f;
    s.hud_minimap_scale = 1.0f;
    s.hud_party_dx = 0.0f;
    s.hud_party_dy = 0.0f;
    s.hud_party_scale = 1.0f;
}

void load()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    RenderSettings s = make_modern_preset();

    std::ifstream f(settings_path());
    if (f.is_open()) {
        std::string line;
        while (std::getline(f, line)) {
            line = trim(line);
            if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[') {
                continue;
            }
            size_t eq = line.find('=');
            if (eq == std::string::npos) {
                continue;
            }
            std::string k = trim(line.substr(0, eq));
            std::string v = trim(line.substr(eq + 1));
            auto to_int = [&]() { return std::atoi(v.c_str()); };
            auto to_float = [&]() { return static_cast<float>(std::atof(v.c_str())); };
            auto to_bool = [&]() { return v == "1" || v == "true" || v == "on"; };

            if (k == "resolution_mode") s.resolution_mode = static_cast<ResolutionMode>(to_int());
            else if (k == "resolution_percent") s.resolution_percent = to_int();
            else if (k == "ps2_scale") s.ps2_scale = to_int();
            else if (k == "aspect_mode") s.aspect_mode = static_cast<AspectMode>(to_int());
            else if (k == "fixed_aspect_backdrop") s.fixed_aspect_backdrop = static_cast<FixedAspectBackdrop>(to_int());
            else if (k == "ambient_brightness") s.ambient_brightness = to_float();
            else if (k == "ambient_blur") s.ambient_blur = to_float();
            else if (k == "upscale_filter") s.upscale_filter = static_cast<UpscaleFilter>(to_int());
            else if (k == "texture_filter") s.texture_filter = static_cast<TextureFilterMode>(to_int());
            else if (k == "msaa_samples") s.msaa_samples = to_int();
            else if (k == "dof_mode") s.dof_mode = static_cast<DofMode>(to_int());
            else if (k == "shadow_mode") s.shadow_mode = static_cast<ShadowMode>(to_int());
            else if (k == "ps2_anti_flicker") s.ps2_anti_flicker = to_bool();
            else if (k == "interpolation") s.interpolation = to_bool();
            else if (k == "vsync") s.vsync = to_bool();
            else if (k == "fps_cap") s.fps_cap = to_int();
            else if (k == "hud_scale") s.hud_scale = to_float();
            else if (k == "hud_anchor_edges") s.hud_anchor_edges = to_bool();
            else if (k == "hud_minimap_dx") s.hud_minimap_dx = to_float();
            else if (k == "hud_minimap_dy") s.hud_minimap_dy = to_float();
            else if (k == "hud_minimap_scale") s.hud_minimap_scale = to_float();
            else if (k == "hud_party_dx") s.hud_party_dx = to_float();
            else if (k == "hud_party_dy") s.hud_party_dy = to_float();
            else if (k == "hud_party_scale") s.hud_party_scale = to_float();
            else if (k == "imgui_scale") s.imgui_scale = to_float();
        }
    }

    // Apply explicit environment / CLI overrides on top of saved settings.
    if (const char* e = std::getenv("IMOQ_WIDESCREEN")) {
        if (*e == '0') {
            s.aspect_mode = AspectMode::Ratio4x3;
        }
        else if (*e) {
            if (s.aspect_mode == AspectMode::Ratio4x3) {
                s.aspect_mode = AspectMode::FreeAspect;
            }
        }
    }
    if (const char* e = std::getenv("IMOQ_INTERP")) {
        s.interpolation = (*e && *e != '0');
    }
    if (const char* e = std::getenv("IMOQ_HUD_SCALE")) {
        if (*e) {
            s.hud_scale = static_cast<float>(std::atof(e));
        }
    }
    if (const char* e = std::getenv("IMOQ_GPU_SCALE")) {
        if (*e && std::atoi(e) > 0) {
            s.resolution_mode = ResolutionMode::Ps2Multiple;
            s.ps2_scale = std::atoi(e);
        }
    }

    sanitize(s);
    g_settings = s;
    g_loaded = true;
    g_gen.fetch_add(1, std::memory_order_release);
}

bool save()
{
    RenderSettings s;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        s = g_settings;
    }
    std::filesystem::path p = settings_path();
    std::ofstream f(p, std::ios::trunc);
    if (!f.is_open()) {
        ps2_log("[settings] could not write %s", p.u8string().c_str());
        return false;
    }
    f << "# IMOQ_Recomp graphics and UI settings\n";
    f << "resolution_mode=" << static_cast<int>(s.resolution_mode) << "\n";
    f << "resolution_percent=" << s.resolution_percent << "\n";
    f << "ps2_scale=" << s.ps2_scale << "\n";
    f << "aspect_mode=" << static_cast<int>(s.aspect_mode) << "\n";
    f << "fixed_aspect_backdrop=" << static_cast<int>(s.fixed_aspect_backdrop) << "\n";
    f << "ambient_brightness=" << s.ambient_brightness << "\n";
    f << "ambient_blur=" << s.ambient_blur << "\n";
    f << "upscale_filter=" << static_cast<int>(s.upscale_filter) << "\n";
    f << "texture_filter=" << static_cast<int>(s.texture_filter) << "\n";
    f << "msaa_samples=" << s.msaa_samples << "\n";
    f << "dof_mode=" << static_cast<int>(s.dof_mode) << "\n";
    f << "shadow_mode=" << static_cast<int>(s.shadow_mode) << "\n";
    f << "ps2_anti_flicker=" << (s.ps2_anti_flicker ? 1 : 0) << "\n";
    f << "interpolation=" << (s.interpolation ? 1 : 0) << "\n";
    f << "vsync=" << (s.vsync ? 1 : 0) << "\n";
    f << "fps_cap=" << s.fps_cap << "\n";
    f << "hud_scale=" << s.hud_scale << "\n";
    f << "hud_anchor_edges=" << (s.hud_anchor_edges ? 1 : 0) << "\n";
    f << "hud_minimap_dx=" << s.hud_minimap_dx << "\n";
    f << "hud_minimap_dy=" << s.hud_minimap_dy << "\n";
    f << "hud_minimap_scale=" << s.hud_minimap_scale << "\n";
    f << "hud_party_dx=" << s.hud_party_dx << "\n";
    f << "hud_party_dy=" << s.hud_party_dy << "\n";
    f << "hud_party_scale=" << s.hud_party_scale << "\n";
    f << "imgui_scale=" << s.imgui_scale << "\n";
    return f.good();
}

RenderSettings get()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_loaded) {
        g_settings = make_modern_preset();
    }
    return g_settings;
}

void set(const RenderSettings& in)
{
    RenderSettings s = in;
    sanitize(s);
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_settings = s;
        g_loaded = true;
    }
    g_gen.fetch_add(1, std::memory_order_release);
}

uint64_t generation()
{
    return g_gen.load(std::memory_order_acquire);
}

namespace {
std::mutex g_hud_metrics_mutex;
HudMetrics g_hud_metrics;
} // namespace

HudMetrics get_hud_metrics()
{
    std::lock_guard<std::mutex> lock(g_hud_metrics_mutex);
    return g_hud_metrics;
}

void publish_hud_map(bool active, float x, float y, float w, float h)
{
    std::lock_guard<std::mutex> lock(g_hud_metrics_mutex);
    g_hud_metrics.map_active = active;
    if (active && w > 1.0f && h > 1.0f) {
        g_hud_metrics.map_x = x;
        g_hud_metrics.map_y = y;
        g_hud_metrics.map_w = w;
        g_hud_metrics.map_h = h;
    }
}

void publish_hud_party(int count)
{
    std::lock_guard<std::mutex> lock(g_hud_metrics_mutex);
    g_hud_metrics.party_count = std::clamp(count, 1, 3);
}

} // namespace host::settings

// C bridge for port/game/hud_scale.cpp (compiled in C++98).
extern "C" {

void imoq_hud_widget_layout(int part, float* out_dx, float* out_dy, float* out_scale, int* out_anchor_edges)
{
    host::RenderSettings s = host::settings::get();
    if (out_anchor_edges) {
        *out_anchor_edges = s.hud_anchor_edges ? 1 : 0;
    }
    if (part == 1) {
        if (out_dx) *out_dx = s.hud_minimap_dx;
        if (out_dy) *out_dy = s.hud_minimap_dy;
        if (out_scale) *out_scale = std::clamp(s.hud_scale * s.hud_minimap_scale, 0.4f, 1.5f);
    }
    else {
        if (out_dx) *out_dx = s.hud_party_dx;
        if (out_dy) *out_dy = s.hud_party_dy;
        if (out_scale) *out_scale = std::clamp(s.hud_scale * s.hud_party_scale, 0.4f, 1.5f);
    }
}

void imoq_hud_publish_map(int active, float x, float y, float w, float h)
{
    host::settings::publish_hud_map(active != 0, x, y, w, h);
}

void imoq_hud_publish_party(int count)
{
    host::settings::publish_hud_party(count);
}

uint64_t imoq_settings_generation(void)
{
    return host::settings::generation();
}

}
