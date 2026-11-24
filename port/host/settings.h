// Persistent graphics, display, HUD layout, and ImGui settings (imoq_settings.ini).
#pragma once

#include <cstdint>

namespace host {

enum class ResolutionMode : int {
    MatchWindow = 0, // Native window pixel resolution (default)
    ScalePercent = 1, // Percentage of window pixel resolution (50% - 200%)
    Ps2Multiple = 2, // Integer multiple of PS2 512x448 (1x = Classic PS2, 2x..8x)
};

enum class AspectMode : int {
    FreeAspect = 0, // Fill window aspect dynamically (default)
    Ratio16x9 = 1,  // 16:9 widescreen
    Ratio4x3 = 2,   // Classic PS2 4:3
};

enum class FixedAspectBackdrop : int {
    AmbientMode = 0, // YouTube-style smooth ambient glow (default)
    BlackBars = 1,   // Classic black pillarbox/letterbox bars
};

enum class UpscaleFilter : int {
    SharpBilinear = 0, // Crisp texel edges without uneven pixel shimmer (default)
    Bilinear = 1,      // Smooth linear interpolation
    Nearest = 2,       // Classic nearest-neighbor
};

enum class TextureFilterMode : int {
    Modern16xAF = 0, // Trilinear + 16x Anisotropic Filtering (default)
    Trilinear = 1,   // Trilinear mipmaps
    Bilinear = 2,    // Bilinear without mipmaps
    ClassicPS2 = 3,  // Original GS TEX1 MMAG/MMIN per-material filtering
};

enum class DofMode : int {
    Modern = 0,  // Fast half-res depth-aware CoC Bokeh / Dual-Kawase DoF (default)
    Classic = 1, // Classic PS2 downsample blur approximation
    Off = 2,     // Disable DoF completely
};

enum class ShadowMode : int {
    FullResSoft = 0,   // Full-resolution stencil shadows with soft edge filter (default)
    FullResSharp = 1,  // Full-resolution crisp stencil shadows
    ClassicLowRes = 2, // Classic PS2 256x256 / 128x128 low-res shadows
    Off = 3,           // Disable shadows
};

struct RenderSettings {
    // Resolution & Display
    ResolutionMode resolution_mode = ResolutionMode::MatchWindow;
    int resolution_percent = 100; // 50..200 when ScalePercent
    int ps2_scale = 2;            // 1..8 when Ps2Multiple
    AspectMode aspect_mode = AspectMode::FreeAspect;
    FixedAspectBackdrop fixed_aspect_backdrop = FixedAspectBackdrop::AmbientMode;
    float ambient_brightness = 0.45f; // 0.1..1.0
    float ambient_blur = 1.0f;        // 0.25..2.0
    UpscaleFilter upscale_filter = UpscaleFilter::SharpBilinear;

    // Quality & Classic Visual Toggles
    TextureFilterMode texture_filter = TextureFilterMode::Modern16xAF;
    int msaa_samples = 4;        // 1, 2, or 4
    DofMode dof_mode = DofMode::Modern;
    ShadowMode shadow_mode = ShadowMode::FullResSoft;
    bool ps2_anti_flicker = false; // Classic PS2 CRTC 1-scanline vertical blend (OFF by default)

    // Pacing & Interpolation
    bool interpolation = true; // Smooth high-FPS camera/transform/skeleton interpolation (default ON)
    bool vsync = true;         // VSync / FIFO pacing (prevents runaway GPU spin)
    int fps_cap = 0;           // 0 = display refresh / vsync, or 30/60/120/144/240

    // HUD & Drag-and-Drop Layout (Minimap & Party Panels)
    float hud_scale = 1.0f;         // Global HUD scale multiplier (0.4..1.5)
    bool hud_anchor_edges = true;   // Anchor minimap & party panels to widescreen edges at 100% scale
    float hud_minimap_dx = 0.0f;    // Normalized offset (-0.5..0.5 of screen width)
    float hud_minimap_dy = 0.0f;    // Normalized offset (-0.5..0.5 of screen height)
    float hud_minimap_scale = 1.0f; // Per-widget scale (0.4..1.5)
    float hud_party_dx = 0.0f;      // Normalized offset (-0.5..0.5 of screen width)
    float hud_party_dy = 0.0f;      // Normalized offset (-0.5..0.5 of screen height)
    float hud_party_scale = 1.0f;   // Per-widget scale (0.4..1.5)

    // Debug Overlay / ImGui
    float imgui_scale = 1.0f; // User multiplier on top of OS DPI scale (0.5..3.0)

    // Runtime-only (not persisted to disk)
    bool hud_edit_mode = false;
};

namespace settings {

// Load from imoq_settings.ini beside executable (plus apply CLI/env overrides).
void load();
// Save persistent fields to imoq_settings.ini.
bool save();

// Thread-safe snapshot copy and update.
RenderSettings get();
void set(const RenderSettings& s);

// Monotonically incremented whenever settings change (lets renderer/overlay detect changes).
uint64_t generation();

// One-click presets.
RenderSettings make_modern_preset();
RenderSettings make_classic_preset();
void reset_hud_layout(RenderSettings& s);

// Live HUD element bounds published by the game thread (in PS2 512x384 / 512x448 coords).
struct HudMetrics {
    bool map_active = false;
    float map_x = 340.0f;
    float map_y = 36.0f;
    float map_w = 160.0f;
    float map_h = 160.0f;
    int party_count = 1;
};
HudMetrics get_hud_metrics();

} // namespace settings

} // namespace host
