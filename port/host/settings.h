// Persistent graphics, display, HUD layout, and ImGui settings (imoq_settings.ini).
#pragma once

#include <cstdint>

namespace host {

enum class ResolutionMode : int { MatchWindow = 0, ScalePercent = 1, Ps2Multiple = 2 };
enum class AspectMode : int { FreeAspect = 0, Ratio16x9 = 1, Ratio4x3 = 2 };
enum class FixedAspectBackdrop : int { AmbientMode = 0, BlackBars = 1 };
enum class UpscaleFilter : int { SharpBilinear = 0, Bilinear = 1, Nearest = 2 };
enum class TextureFilterMode : int { Modern16xAF = 0, Trilinear = 1, Bilinear = 2, ClassicPS2 = 3 };
enum class DofMode : int { Modern = 0, Classic = 1, Off = 2 };
enum class ShadowMode : int { FullResSoft = 0, FullResSharp = 1, ClassicLowRes = 2, Off = 3 };

// The most frames a second the game draws, whatever the settings: with v-sync off and no frame
// limit it ran at thousands, two cores and half the GPU for frames no display shows (and, online,
// that much more to send).
constexpr int kMaxFps = 240;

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
    ShadowMode shadow_mode = ShadowMode::FullResSoft;
    bool ps2_anti_flicker = false;

    bool dynamic_timestep = true;
    bool interpolation = false;
    bool vsync = true;
    int fps_cap = 0; // (0: none of the player's own; kMaxFps holds either way)

    float hud_scale = 1.0f;
    bool hud_anchor_edges = true;
    float hud_minimap_dx = 0.0f, hud_minimap_dy = 0.0f, hud_minimap_scale = 1.0f;
    float hud_party_dx = 0.0f, hud_party_dy = 0.0f, hud_party_scale = 1.0f;

    float imgui_scale = 1.0f;
    bool hud_edit_mode = false; // Runtime-only
};

namespace settings {

void load();
bool save();
RenderSettings get();
void set(const RenderSettings& s);
uint64_t generation();

RenderSettings make_modern_preset();
RenderSettings make_classic_preset();
void reset_hud_layout(RenderSettings& s);

struct HudMetrics {
    bool map_active = false;
    float map_x = 340.0f, map_y = 36.0f, map_w = 160.0f, map_h = 160.0f;
    int party_count = 1;
};
HudMetrics get_hud_metrics();

} // namespace settings
} // namespace host
