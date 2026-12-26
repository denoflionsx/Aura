// Persistent graphics, display, HUD layout, and ImGui settings (imoq_settings.ini).
#pragma once

#include <cstdint>
#include <utility>

namespace host {

enum class ResolutionMode : int { MatchWindow = 0, ScalePercent = 1, Ps2Multiple = 2 };
enum class AspectMode : int { FreeAspect = 0, Ratio16x9 = 1, Ratio4x3 = 2 };
enum class FixedAspectBackdrop : int { AmbientMode = 0, BlackBars = 1 };
enum class UpscaleFilter : int { SharpBilinear = 0, Bilinear = 1, Nearest = 2 };
enum class TextureFilterMode : int { Modern16xAF = 0, Trilinear = 1, Bilinear = 2, ClassicPS2 = 3 };
enum class DofMode : int { Modern = 0, Classic = 1, Off = 2, Painterly = 3 };
enum class FieldDistance : int { Normal, Extended };
enum class ActorShading : int { Standard, Soft, Toon };
enum class LightingQuality : int { Off = 0, Low = 1, Medium = 2, High = 3, Ultra = 4 };

// The ceiling for fixed caps. Monitor refresh follows the display.
constexpr int kMaxFps = 240;
constexpr int kMonitorRefreshFps = -1;
constexpr int kFpsCaps[] = { kMonitorRefreshFps, 30, 60, 90, 120, 144, kMaxFps };

struct GraphicsCaps {
    bool ModernLighting = false;
    bool DepthOfField = false;
    uint32_t SampleCounts = 0; // 1 | 2 | 4, zero outside Vulkan and WebGPU
    bool Anisotropy = false;
    bool Ambient = false;

    int Samples(int requested) const
    {
        while (SampleCounts && requested > 1 && !(SampleCounts & requested)) {
            requested /= 2;
        }
        return requested;
    }

    TextureFilterMode Filter(TextureFilterMode requested) const
    {
        return !Anisotropy && requested == TextureFilterMode::Modern16xAF ? TextureFilterMode::Trilinear : requested;
    }
};

struct RenderSettings {
    ResolutionMode resolution_mode = ResolutionMode::MatchWindow;
    int resolution_percent = 100;
    int ps2_scale = 2;
    AspectMode aspect_mode = AspectMode::FreeAspect;
    FixedAspectBackdrop fixed_aspect_backdrop = FixedAspectBackdrop::AmbientMode;
    float ambient_brightness = 0.45f;
    float ambient_blur = 1.0f;
    UpscaleFilter upscale_filter = UpscaleFilter::SharpBilinear;

    TextureFilterMode texture_filter = TextureFilterMode::Modern16xAF;
    int msaa_samples = 1;
    DofMode dof_mode = DofMode::Modern;
    bool modern_lighting = false;
    ActorShading actor_shading = ActorShading::Soft;
    bool lighting_grass = false;
    FieldDistance field_distance = FieldDistance::Normal;
    int grass_distance = 128;
    int grass_density = 100;
    int grass_width = 100;
    int grass_wind = 100;
    bool lighting_skybox_ambient = true;
    LightingQuality lighting_gi = LightingQuality::High;
    LightingQuality lighting_shadows = LightingQuality::High;
    LightingQuality lighting_fog = LightingQuality::Off;
    LightingQuality lighting_godrays = LightingQuality::Off;
    bool lighting_streaks = true;
    bool lighting_hatching = true;
    bool lighting_dust = true;
    bool lighting_bloom = true;
    bool lighting_delight_vertices = true;
    bool lighting_prebake_cache = true;
    bool ps2_anti_flicker = false;

    bool dynamic_timestep = true;
    bool interpolation = false;
    bool vsync = true;
    int fps_cap = kMaxFps;

    float hud_scale = 1.0f;
    bool hud_anchor_edges = true;
    float hud_minimap_dx = 0.0f, hud_minimap_dy = 0.0f, hud_minimap_scale = 1.0f;
    float hud_party_dx = 0.0f, hud_party_dy = 0.0f, hud_party_scale = 1.0f;

    float imgui_scale = 1.0f;
    bool hud_edit_mode = false; // Runtime-only
    GraphicsCaps caps;
};

namespace settings {

void load();
void Set_Graphics_Caps(GraphicsCaps caps);
void Set_Lighting_Default(LightingQuality quality);
bool save();
// Thread-local snapshot. The next get() may refresh it.
const RenderSettings& get();
void set(const RenderSettings& s);
uint64_t generation();
std::pair<uint32_t, uint32_t> Render_Size(const RenderSettings& settings, uint32_t width, uint32_t height, uint32_t max_width, uint32_t max_height);

LightingQuality Default_Lighting_Quality();
void reset_hud_layout(RenderSettings& s);

struct HudMetrics {
    bool map_active = false;
    float map_x = 340.0f, map_y = 36.0f, map_w = 160.0f, map_h = 160.0f;
    int party_count = 1;
};
HudMetrics get_hud_metrics();

} // namespace settings
} // namespace host
