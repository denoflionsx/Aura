// Persistent graphics, display, HUD layout, and ImGui settings (imoq_settings.ini).
#include "host/settings.h"

#include "ps2/dynlib.h"
#include "ps2/ps2_log.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

namespace host::settings {

namespace {

std::mutex g_mutex;
RenderSettings g_settings;
std::atomic<uint64_t> g_gen { 1 };
LightingQuality g_default_quality = LightingQuality::High;
bool g_gi_set = false, g_shadows_set = false;

std::mutex g_hud_mutex;
HudMetrics g_hud_metrics;

void sanitize(RenderSettings& s)
{
    auto ce = [](auto& e, int hi) { e = static_cast<std::decay_t<decltype(e)>>(std::clamp(static_cast<int>(e), 0, hi)); };
    ce(s.resolution_mode, 2);
    s.resolution_percent = std::clamp(s.resolution_percent, 50, 200);
    s.ps2_scale = std::clamp(s.ps2_scale, 1, 8);
    ce(s.aspect_mode, 2);
    ce(s.fixed_aspect_backdrop, 1);
    s.ambient_brightness = std::clamp(s.ambient_brightness, 0.05f, 1.0f);
    s.ambient_blur = std::clamp(s.ambient_blur, 0.25f, 2.0f);
    ce(s.upscale_filter, 2);
    ce(s.texture_filter, 3);
    if (s.msaa_samples != 1 && s.msaa_samples != 2 && s.msaa_samples != 4) s.msaa_samples = 1;
    ce(s.dof_mode, 3);
    ce(s.field_distance, 1);
    ce(s.actor_shading, 2);
    s.grass_distance = std::clamp(s.grass_distance, 16, 128);
    s.grass_density = std::clamp(s.grass_density, 50, 150);
    s.grass_width = std::clamp(s.grass_width, 50, 150);
    s.grass_wind = std::clamp(s.grass_wind, 0, 150);
    ce(s.lighting_gi, 4);
    ce(s.lighting_shadows, 4);
    ce(s.lighting_fog, 1);
    ce(s.lighting_godrays, 4);
    if (s.fps_cap != kMonitorRefreshFps && (s.fps_cap <= 0 || s.fps_cap > kMaxFps)) {
        s.fps_cap = kMaxFps;
    }
    s.hud_scale = std::clamp(s.hud_scale, 0.4f, 1.5f);
    s.hud_minimap_dx = std::clamp(s.hud_minimap_dx, -1.0f, 1.0f);
    s.hud_minimap_dy = std::clamp(s.hud_minimap_dy, -1.0f, 1.0f);
    s.hud_minimap_scale = std::clamp(s.hud_minimap_scale, 0.4f, 1.5f);
    s.hud_party_dx = std::clamp(s.hud_party_dx, -1.0f, 1.0f);
    s.hud_party_dy = std::clamp(s.hud_party_dy, -1.0f, 1.0f);
    s.hud_party_scale = std::clamp(s.hud_party_scale, 0.4f, 1.5f);
    s.imgui_scale = std::clamp(s.imgui_scale, 0.5f, 3.0f);
}

std::filesystem::path settings_path()
{
    std::string dir = ps2::exe_dir();
    return dir.empty() ? std::filesystem::path("imoq_settings.ini") : (std::filesystem::u8path(dir) / "imoq_settings.ini");
}

std::string trim(const std::string& str)
{
    size_t a = str.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    return str.substr(a, str.find_last_not_of(" \t\r\n") - a + 1);
}

template <typename Fn>
void visit_fields(RenderSettings& s, Fn&& fn)
{
    fn("resolution_mode", s.resolution_mode);
    fn("resolution_percent", s.resolution_percent);
    fn("ps2_scale", s.ps2_scale);
    fn("aspect_mode", s.aspect_mode);
    fn("fixed_aspect_backdrop", s.fixed_aspect_backdrop);
    fn("ambient_brightness", s.ambient_brightness);
    fn("ambient_blur", s.ambient_blur);
    fn("upscale_filter", s.upscale_filter);
    fn("texture_filter", s.texture_filter);
    fn("msaa_samples", s.msaa_samples);
    fn("dof_mode", s.dof_mode);
    fn("modern_lighting", s.modern_lighting);
    fn("lighting_stylized_actors", s.actor_shading);
    fn("lighting_grass", s.lighting_grass);
    fn("field_distance", s.field_distance);
    fn("grass_distance", s.grass_distance);
    fn("grass_density", s.grass_density);
    fn("grass_width", s.grass_width);
    fn("grass_wind", s.grass_wind);
    fn("lighting_skybox_ambient", s.lighting_skybox_ambient);
    fn("lighting_gi", s.lighting_gi);
    fn("lighting_shadows", s.lighting_shadows);
    fn("lighting_fog", s.lighting_fog);
    fn("lighting_godrays", s.lighting_godrays);
    fn("lighting_streaks", s.lighting_streaks);
    fn("lighting_hatching", s.lighting_hatching);
    fn("lighting_dust", s.lighting_dust);
    fn("lighting_bloom", s.lighting_bloom);
    fn("lighting_delight_vertices", s.lighting_delight_vertices);
    fn("lighting_prebake_cache", s.lighting_prebake_cache);
    fn("ps2_anti_flicker", s.ps2_anti_flicker);
    fn("dynamic_timestep", s.dynamic_timestep);
    fn("interpolation", s.interpolation);
    fn("vsync", s.vsync);
    fn("fps_cap", s.fps_cap);
    fn("hud_scale", s.hud_scale);
    fn("hud_anchor_edges", s.hud_anchor_edges);
    fn("hud_minimap_dx", s.hud_minimap_dx);
    fn("hud_minimap_dy", s.hud_minimap_dy);
    fn("hud_minimap_scale", s.hud_minimap_scale);
    fn("hud_party_dx", s.hud_party_dx);
    fn("hud_party_dy", s.hud_party_dy);
    fn("hud_party_scale", s.hud_party_scale);
    fn("imgui_scale", s.imgui_scale);
}

} // namespace

std::pair<uint32_t, uint32_t> Render_Size(const RenderSettings& settings, uint32_t width, uint32_t height, uint32_t max_width, uint32_t max_height)
{
    width = std::max(1u, width);
    height = std::max(1u, height);
    uint64_t numerator = 1, denominator = 1;
    if (settings.resolution_mode == ResolutionMode::ScalePercent) {
        numerator = settings.resolution_percent;
        denominator = 100;
    }
    else if (settings.resolution_mode == ResolutionMode::Ps2Multiple) {
        numerator = 448u * settings.ps2_scale;
        denominator = height;
    }
    if (width * numerator > max_width * denominator) {
        numerator = max_width;
        denominator = width;
    }
    if (height * numerator > max_height * denominator) {
        numerator = max_height;
        denominator = height;
    }
    auto scaled = [&](uint32_t size) {
        return std::max(1u, static_cast<uint32_t>((size * numerator + denominator / 2) / denominator));
    };
    return { scaled(width), scaled(height) };
}

void Set_Graphics_Caps(GraphicsCaps caps)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_settings.caps = caps;
    g_gen.fetch_add(1, std::memory_order_release);
}

void Set_Lighting_Default(LightingQuality quality)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_default_quality = quality;
    if (!g_gi_set) {
        g_settings.lighting_gi = quality;
    }
    if (!g_shadows_set) {
        g_settings.lighting_shadows = quality;
    }
    g_gen.fetch_add(1, std::memory_order_release);
}

LightingQuality Default_Lighting_Quality()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_default_quality;
}

void reset_hud_layout(RenderSettings& s)
{
    s.hud_scale = s.hud_minimap_scale = s.hud_party_scale = 1.0f;
    s.hud_minimap_dx = s.hud_minimap_dy = s.hud_party_dx = s.hud_party_dy = 0.0f;
}

void load()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    RenderSettings s;
    s.lighting_gi = s.lighting_shadows = g_default_quality;
    g_gi_set = g_shadows_set = false;

    if (std::ifstream f(settings_path()); f.is_open()) {
        bool shadows_off = false;
        bool extended = false;
        bool has_distance = false;
        std::string line;
        while (std::getline(f, line)) {
            line = trim(line);
            if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[') continue;
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
            if (k == "shadow_mode") {
                shadows_off = v == "3";
                continue;
            }
            if (k == "extended_fields") {
                extended = v == "1" || v == "true" || v == "on";
                continue;
            }
            has_distance |= k == "field_distance";
            g_gi_set |= k == "lighting_gi";
            g_shadows_set |= k == "lighting_shadows";
            visit_fields(s, [&](const char* name, auto& field) {
                if (k != name) return;
                using T = std::decay_t<decltype(field)>;
                if constexpr (std::is_same_v<T, bool>) field = (v == "1" || v == "true" || v == "on");
                else if constexpr (std::is_same_v<T, float>) field = static_cast<float>(std::atof(v.c_str()));
                else field = static_cast<T>(std::atoi(v.c_str()));
            });
        }
        if (extended && !has_distance && s.modern_lighting) {
            s.field_distance = FieldDistance::Extended;
        }
        if (shadows_off) {
            s.lighting_shadows = LightingQuality::Off;
            g_shadows_set = true;
        }
    }

    if (const char* e = std::getenv("IMOQ_WIDESCREEN")) {
        if (*e == '0') s.aspect_mode = AspectMode::Ratio4x3;
        else if (*e && s.aspect_mode == AspectMode::Ratio4x3) s.aspect_mode = AspectMode::FreeAspect;
    }
    if (const char* e = std::getenv("IMOQ_INTERP")) {
        s.interpolation = (*e && *e != '0');
        if (s.interpolation) s.dynamic_timestep = false;
    }
    if (const char* e = std::getenv("IMOQ_DYNAMIC_TIMESTEP")) {
        s.dynamic_timestep = (*e && *e != '0');
        if (s.dynamic_timestep) s.interpolation = false;
    }
    if (const char* e = std::getenv("IMOQ_ANTI_FLICKER")) s.ps2_anti_flicker = (*e && *e != '0');
    if (const char* e = std::getenv("IMOQ_AMBIENT"))
        s.fixed_aspect_backdrop = (*e && *e != '0') ? FixedAspectBackdrop::AmbientMode : FixedAspectBackdrop::BlackBars;
    if (const char* e = std::getenv("IMOQ_UI_SCALE"); e && *e) s.imgui_scale = static_cast<float>(std::atof(e));
    if (const char* e = std::getenv("IMOQ_HUD_SCALE"); e && *e) s.hud_scale = static_cast<float>(std::atof(e));
    if (const char* e = std::getenv("IMOQ_GPU_SCALE"); e && std::atoi(e) > 0) {
        s.resolution_mode = ResolutionMode::Ps2Multiple;
        s.ps2_scale = std::atoi(e);
    }

    sanitize(s);
    g_settings = s;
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
    f << "# Aura graphics and UI settings\n";
    visit_fields(s, [&](const char* name, auto& field) {
        using T = std::decay_t<decltype(field)>;
        if constexpr (std::is_enum_v<T>) f << name << "=" << static_cast<int>(field) << "\n";
        else if constexpr (std::is_same_v<T, bool>) f << name << "=" << (field ? 1 : 0) << "\n";
        else f << name << "=" << field << "\n";
    });
    return f.good();
}

const RenderSettings& get()
{
    thread_local uint64_t t_gen = 0;
    thread_local RenderSettings t_cached;
    uint64_t gen = g_gen.load(std::memory_order_acquire);
    if (t_gen != gen) {
        std::lock_guard<std::mutex> lock(g_mutex);
        t_cached = g_settings;
        const auto& caps = t_cached.caps;
        t_cached.modern_lighting = caps.ModernLighting && g_settings.modern_lighting;
        t_cached.dof_mode = caps.DepthOfField ? g_settings.dof_mode : DofMode::Off;
        t_cached.fixed_aspect_backdrop = caps.Ambient ? g_settings.fixed_aspect_backdrop : FixedAspectBackdrop::BlackBars;
        t_cached.msaa_samples = caps.Samples(t_cached.msaa_samples);
        t_cached.texture_filter = caps.Filter(t_cached.texture_filter);
        t_gen = g_gen.load(std::memory_order_acquire);
    }
    return t_cached;
}

void set(const RenderSettings& in)
{
    RenderSettings s = in;
    sanitize(s);
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        // Preserve saved preferences when the GPU uses a fallback.
        const auto& caps = g_settings.caps;
        s.caps = caps;
        s.modern_lighting = caps.ModernLighting ? s.modern_lighting : g_settings.modern_lighting;
        s.dof_mode = caps.DepthOfField ? s.dof_mode : g_settings.dof_mode;
        s.fixed_aspect_backdrop = caps.Ambient ? s.fixed_aspect_backdrop : g_settings.fixed_aspect_backdrop;
        if (s.msaa_samples == caps.Samples(g_settings.msaa_samples)) {
            s.msaa_samples = g_settings.msaa_samples;
        }
        if (s.texture_filter == caps.Filter(g_settings.texture_filter)) {
            s.texture_filter = g_settings.texture_filter;
        }
        g_settings = s;
        g_gi_set = g_shadows_set = true;
    }
    g_gen.fetch_add(1, std::memory_order_release);
}

uint64_t generation() { return g_gen.load(std::memory_order_acquire); }

HudMetrics get_hud_metrics()
{
    std::lock_guard<std::mutex> lock(g_hud_mutex);
    return g_hud_metrics;
}

} // namespace host::settings

extern "C" {

void imoq_hud_widget_layout(int part, float* out_dx, float* out_dy, float* out_scale, int* out_anchor_edges)
{
    const auto& s = host::settings::get();
    if (out_anchor_edges) *out_anchor_edges = s.hud_anchor_edges ? 1 : 0;
    float dx = (part == 1) ? s.hud_minimap_dx : s.hud_party_dx;
    float dy = (part == 1) ? s.hud_minimap_dy : s.hud_party_dy;
    float sc = (part == 1) ? s.hud_minimap_scale : s.hud_party_scale;
    if (out_dx) *out_dx = dx;
    if (out_dy) *out_dy = dy;
    if (out_scale) *out_scale = std::clamp(s.hud_scale * sc, 0.4f, 1.5f);
}

void imoq_hud_publish_map(int active, float x, float y, float w, float h)
{
    std::lock_guard<std::mutex> lock(host::settings::g_hud_mutex);
    host::settings::g_hud_metrics.map_active = (active != 0);
    if (active && w > 1.0f && h > 1.0f) {
        host::settings::g_hud_metrics.map_x = x;
        host::settings::g_hud_metrics.map_y = y;
        host::settings::g_hud_metrics.map_w = w;
        host::settings::g_hud_metrics.map_h = h;
    }
}

void imoq_hud_publish_party(int count)
{
    std::lock_guard<std::mutex> lock(host::settings::g_hud_mutex);
    host::settings::g_hud_metrics.party_count = std::clamp(count, 1, 3);
}

} // extern "C"
