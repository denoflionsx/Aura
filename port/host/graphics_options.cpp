#include "host/graphics_options.h"

#include "host/artwork.h"
#include "host/config_file.h"
#include "host/host.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <iterator>
#include <type_traits>
#include <utility>

namespace host::settings {

std::string GraphicsRow::Text(const RenderSettings& settings) const
{
    const int value = Read(settings);
    if (!Names.empty()) {
        if (value >= 0 && value < static_cast<int>(Names.size())) {
            return PC_LocGameText(Names[value]);
        }
        return Kind == Preset ? TRG("options.custom", "Custom") : std::to_string(settings.fps_cap);
    }
    if (Kind == Percent || Kind == RenderScale) {
        return std::to_string(value) + "%";
    }
    char text[24];
    std::snprintf(text, sizeof(text), Kind == Offset ? "%+.2f" : "x%.2f", value * 0.01);
    return text;
}

int GraphicsRow::Next(const RenderSettings& settings, int value, int direction) const
{
    if (Names.empty()) {
        return std::clamp(value + direction * Step, Min, Max);
    }
    const int count = static_cast<int>(Names.size());
    int next = value >= count && direction > 0 ? -1 : value;
    for (int index = 0; index < count; ++index) {
        next = (next + direction + count) % count;
        if (Allows(settings, next)) {
            return next;
        }
    }
    return value;
}

namespace {

using Names = std::vector<PC_LocText>;
using Row = GraphicsRow;
using Rows = std::initializer_list<Row>;
const Names kToggle = { TRGN("options.off", "Off"), TRGN("options.on", "On") };
const Names kQuality = {
    TRGN("options.off", "Off"), TRGN("options.low", "Low"), TRGN("options.medium", "Medium"), TRGN("options.high", "High"), TRGN("options.ultra", "Ultra")
};

template <auto Field>
Row Choice(PC_LocText label, Names names, PC_LocText hint = {}, Row::Condition blocked = nullptr, Row::ChoiceTest available = nullptr)
{
    using Value = std::decay_t<decltype(RenderSettings{}.*Field)>;
    return {
        label, std::is_same_v<Value, bool> ? Row::Toggle : Row::Choice,
        [](const RenderSettings& settings) { return static_cast<int>(settings.*Field); },
        [](RenderSettings& settings, int value) { settings.*Field = static_cast<Value>(value); },
        std::move(names), hint, blocked, available
    };
}

template <float RenderSettings::*Field>
Row Scale(PC_LocText label, PC_LocText hint, int low = 40, int high = 150, Row::Type kind = Row::Scale, Row::Condition blocked = nullptr)
{
    return {
        label, low < 0 ? Row::Offset : kind,
        [](const RenderSettings& settings) { return static_cast<int>(std::round(settings.*Field * 100)); },
        [](RenderSettings& settings, int value) { settings.*Field = value / 100.0f; },
        {}, hint, blocked, nullptr, low, high, low < 0 ? 1 : 5
    };
}

const char* Unavailable()
{
    return TRG("options.unavailable", "Unavailable on this renderer or GPU.");
}

template <auto Feature>
const char* Requires(const RenderSettings& settings)
{
    return settings.caps.*Feature ? nullptr : Unavailable();
}

constexpr auto Needs_Gpu = Requires<&GraphicsCaps::SampleCounts>;

const char* Needs_Ambient(const RenderSettings& settings)
{
    if (!settings.caps.Ambient) {
        return Unavailable();
    }
    return settings.fixed_aspect_backdrop == FixedAspectBackdrop::AmbientMode ? nullptr : TRG("options.needs_ambient", "Select Ambient for letterbox style.");
}

const Row kRenderScale = {
    TRGN("options.render_scale", "Render scale"), Row::RenderScale,
    [](const RenderSettings& settings) { return settings.resolution_percent; },
    [](RenderSettings& settings, int value) { settings.resolution_percent = value; },
    {}, TRGN("options.scale_hint", "Higher scales use more GPU memory."),
    [](const RenderSettings& settings) {
        if (!settings.caps.SampleCounts) {
            return Unavailable();
        }
        return settings.resolution_mode == ResolutionMode::MatchWindow ? TRG("options.scale_disabled", "Select a scaled resolution first.") : nullptr;
    }, nullptr, 50, 200, 5
};

const Row kPs2Scale = {
    TRGN("options.ps2_scale", "PS2 multiplier"), Row::Choice,
    [](const RenderSettings& settings) { return settings.ps2_scale - 1; },
    [](RenderSettings& settings, int value) { settings.ps2_scale = value + 1; },
    { PC_LOC_AS_IS("x1"), PC_LOC_AS_IS("x2"), PC_LOC_AS_IS("x3"), PC_LOC_AS_IS("x4"), PC_LOC_AS_IS("x5"), PC_LOC_AS_IS("x6"), PC_LOC_AS_IS("x7"), PC_LOC_AS_IS("x8") },
    TRGN("options.multiplier_hint", "Scale the original PS2 resolution."), Needs_Gpu
};

const Row kClassicShadows = {
    TRGN("options.shadows", "Shadows"), Row::Shadows,
    [](const RenderSettings& settings) { return static_cast<int>(settings.lighting_shadows != LightingQuality::Off); },
    [](RenderSettings& settings, int value) { settings.lighting_shadows = value ? Default_Lighting_Quality() : LightingQuality::Off; },
    { TRGN("options.off", "Off"), PC_LOC_AS_IS("PS2") },
    TRGN("options.shadow_hint", "Show the original PS2 shadows."), Needs_Gpu
};

enum Preset { PS2, Faithful, Modern, Stylized, Custom };

template <typename Settings, typename Visit>
void Preset_Fields(Settings& settings, int preset, Visit field)
{
    const bool classic = preset == PS2;
    const bool stylized = preset == Stylized;
    const bool enhanced = preset == Modern || stylized;
    const auto quality = Default_Lighting_Quality();
    const auto& caps = settings.caps;
    field(settings.resolution_mode, classic ? ResolutionMode::Ps2Multiple : ResolutionMode::MatchWindow);
    if (classic) {
        field(settings.ps2_scale, 1);
    }
    field(settings.aspect_mode, classic ? AspectMode::Ratio4x3 : AspectMode::FreeAspect);
    if (caps.Ambient) {
        field(settings.fixed_aspect_backdrop, classic ? FixedAspectBackdrop::BlackBars : FixedAspectBackdrop::AmbientMode);
        field(settings.ambient_brightness, RenderSettings{}.ambient_brightness);
        field(settings.ambient_blur, RenderSettings{}.ambient_blur);
    }
    field(settings.upscale_filter, UpscaleFilter::SharpBilinear);
    field(settings.texture_filter, caps.Filter(classic ? TextureFilterMode::ClassicPS2 : TextureFilterMode::Modern16xAF));
    field(settings.msaa_samples, caps.Samples(enhanced && quality != LightingQuality::Low ? 4 : 1));
    if (caps.DepthOfField) {
        field(settings.dof_mode, classic ? DofMode::Classic : stylized ? DofMode::Painterly : DofMode::Modern);
    }
    field(settings.ps2_anti_flicker, classic);
    field(settings.dynamic_timestep, !classic);
    field(settings.interpolation, false);
    field(settings.lighting_shadows, quality);
#ifdef IMOQ_VULKAN
    const bool lighting = enhanced && caps.ModernLighting;
    field(settings.field_distance, enhanced ? FieldDistance::Extended : FieldDistance::Normal);
    field(settings.modern_lighting, lighting);
    if (lighting) {
        field(settings.actor_shading, stylized ? ActorShading::Toon : ActorShading::Standard);
        field(settings.lighting_gi, quality);
        field(settings.lighting_fog, LightingQuality::Low);
        field(settings.lighting_godrays, quality);
        field(settings.lighting_streaks, stylized);
        field(settings.lighting_hatching, stylized);
        field(settings.lighting_bloom, true);
        field(settings.lighting_grass, true);
        field(settings.lighting_dust, true);
        field(settings.lighting_delight_vertices, true);
    }
#endif
}

int Current_Preset(const RenderSettings& settings)
{
    const bool stylized = settings.caps.DepthOfField ? settings.dof_mode == DofMode::Painterly : settings.modern_lighting && settings.actor_shading == ActorShading::Toon;
#ifdef IMOQ_VULKAN
    const int standard = settings.field_distance == FieldDistance::Extended ? Modern : Faithful;
#else
    const int standard = settings.msaa_samples > 1 ? Modern : Faithful;
#endif
    const int preset = settings.resolution_mode == ResolutionMode::Ps2Multiple ? PS2 : stylized ? Stylized : standard;
    bool matches = true;
    Preset_Fields(settings, preset, [&](auto current, auto target) {
        matches &= current == target;
    });
    return matches ? preset : Custom;
}

void Apply_Preset(RenderSettings& settings, int preset)
{
    Preset_Fields(settings, preset, [](auto& current, auto target) {
        current = target;
    });
    // Legacy startup options override imoq_settings.ini.
    for (const char* key : { "widescreen", "gpu-scale", "anti-flicker", "interp" }) {
        if (!config::get(key).empty()) {
            config::set(key, "");
        }
    }
}

const Rows kDisplay = {
#ifndef __EMSCRIPTEN__
    { TRGN("options.fullscreen", "Fullscreen"), Row::Toggle,
        [](const RenderSettings&) { return static_cast<int>(fullscreen()); },
        [](RenderSettings&, int value) { set_fullscreen(value != 0); }, kToggle, TRGN("options.fullscreen_hint", "Use the entire screen.") },
    { TRGN("options.aspect_ratio", "Aspect ratio"), Row::Aspect,
        [](const RenderSettings& settings) { return static_cast<int>(settings.aspect_mode); },
        [](RenderSettings& settings, int value) {
            settings.aspect_mode = static_cast<AspectMode>(value);
            if (!config::get("widescreen").empty()) {
                config::set("widescreen", "");
            }
        },
        { TRGN("options.fill", "Fill"), PC_LOC_AS_IS("16:9"), PC_LOC_AS_IS("4:3") }, TRGN("options.aspect_hint", "Keep the picture at this ratio.") },
#endif
    Choice<&RenderSettings::fixed_aspect_backdrop>(TRGN("options.letterbox", "Letterbox style"),
        { TRGN("options.ambient", "Ambient"), TRGN("options.bars", "Black bars") }, TRGN("options.letterbox_hint", "Fill unused space around the picture."),
        Requires<&GraphicsCaps::Ambient>),
    Scale<&RenderSettings::ambient_brightness>(TRGN("options.ambient_brightness", "Ambient brightness"),
        TRGN("options.brightness_hint", "Adjust brightness outside the picture."), 5, 100, Row::Percent, Needs_Ambient),
    Scale<&RenderSettings::ambient_blur>(TRGN("options.ambient_blur", "Ambient blur"),
        TRGN("options.blur_hint", "Soften the background around the picture."), 25, 200, Row::Percent, Needs_Ambient),
    Choice<&RenderSettings::resolution_mode>(TRGN("options.resolution_mode", "Resolution mode"),
        { TRGN("options.window", "Match window"), TRGN("options.scaled", "Window scale"), TRGN("options.ps2_scale", "PS2 multiplier") },
        TRGN("options.resolution_hint", "Choose how to size the rendered image."), Needs_Gpu),
    kRenderScale,
    Choice<&RenderSettings::upscale_filter>(TRGN("options.upscale_filter", "Upscale filter"),
        { TRGN("options.sharp_bilinear", "Sharp bilinear"), TRGN("options.bilinear", "Bilinear"), TRGN("options.nearest", "Nearest") },
        TRGN("options.upscale_hint", "Choose how to enlarge the picture and UI."), Needs_Gpu)
};

const Rows kGraphics = {
    { TRGN("options.preset", "Preset"), Row::Preset, Current_Preset, Apply_Preset,
        { PC_LOC_AS_IS("PS2"), TRGN("options.faithful", "Faithful"), TRGN("options.modern", "Modern"), TRGN("options.stylized", "Stylized") },
        TRGN("options.preset_hint", "Set display, graphics, lighting and motion."), Needs_Gpu,
        [](const RenderSettings& settings, int value) { return value != Stylized || settings.caps.ModernLighting || settings.caps.DepthOfField; } },
    Choice<&RenderSettings::texture_filter>(TRGN("options.filter", "Texture filtering"),
        { TRGN("options.anisotropic", "16x anisotropic"), TRGN("options.trilinear", "Trilinear"), TRGN("options.bilinear", "Bilinear"), PC_LOC_AS_IS("PS2") },
        TRGN("options.filter_hint", "Sharpen textures viewed at an angle."), Needs_Gpu,
        [](const RenderSettings& settings, int value) { return value != static_cast<int>(TextureFilterMode::Modern16xAF) || settings.caps.Anisotropy; }),
    { PC_LOC_AS_IS("MSAA"), Row::Choice,
        [](const RenderSettings& settings) { return settings.caps.SampleCounts ? settings.msaa_samples / 2 : 0; },
        [](RenderSettings& settings, int value) { settings.msaa_samples = 1 << value; }, { TRGN("options.off", "Off"), PC_LOC_AS_IS("2x"), PC_LOC_AS_IS("4x") },
        TRGN("options.msaa_hint", "Smooth edges at higher GPU cost."),
        [](const RenderSettings& settings) { return settings.caps.SampleCounts & (2 | 4) ? nullptr : Unavailable(); },
        [](const RenderSettings& settings, int value) { return (settings.caps.SampleCounts & (1u << value)) != 0; } },
    Choice<&RenderSettings::dof_mode>(TRGN("options.depth_of_field", "Depth of field"),
        { TRGN("options.modern_depth_of_field", "Modern"), PC_LOC_AS_IS("PS2"), TRGN("options.off", "Off"), TRGN("options.painterly", "Painterly") },
        TRGN("options.dof_hint", "Blur scenery outside the focus range."), Requires<&GraphicsCaps::DepthOfField>),
    Choice<&RenderSettings::ps2_anti_flicker>(TRGN("options.anti_flicker", "PS2 anti-flicker"), kToggle,
        TRGN("options.flicker_hint", "Soften fine lines like the original PS2."), Needs_Gpu),
    kClassicShadows,
#ifdef IMOQ_VULKAN
    Choice<&RenderSettings::field_distance>(TRGN("options.field_distance", "Field distance"), { PC_LOC_AS_IS("PS2"), TRGN("options.extended", "Extended") },
        TRGN("options.field_hint", "Extended draws fields up to 156 m."), Needs_Gpu),
    { TRGN("options.lighting", "Modern lighting"), Row::Link,
        [](const RenderSettings& settings) { return static_cast<int>(settings.modern_lighting); }, nullptr, kToggle,
        TRGN("options.lighting_link", "Open lighting, grass and dust settings."), Requires<&GraphicsCaps::ModernLighting> },
#endif
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
    { TRGN("options.artwork", "Enhanced artwork"), Row::Link, [](const RenderSettings&) { return 0; }, nullptr, { PC_LOC_AS_IS("") },
        TRGN("options.artwork_hint", "Download HD textures and illustrated models."),
        [](const RenderSettings&) { return artwork::available() ? nullptr : TRG("options.artwork_no_mods", "Not available when the game starts without mods."); },
        nullptr, 0, 0, 1, PC_DT_PAGE_ARTWORK },
#endif
};

#ifdef IMOQ_VULKAN
const char* Needs_Lighting(const RenderSettings& settings)
{
    if (!settings.caps.ModernLighting) {
        return Unavailable();
    }
    return settings.modern_lighting ? nullptr : TRG("options.needs_light", "Turn on modern lighting first.");
}

const Rows kLighting = {
    Choice<&RenderSettings::modern_lighting>(TRGN("options.lighting", "Modern lighting"), kToggle, TRGN("options.light_hint", "Use real-time lighting with Vulkan."),
        Requires<&GraphicsCaps::ModernLighting>),
    Choice<&RenderSettings::actor_shading>(TRGN("options.shading", "Character shading"),
        { TRGN("options.standard", "Standard"), TRGN("options.soft", "Soft"), TRGN("options.toon", "Toon") },
        TRGN("options.shading_hint", "Choose how light shapes characters."), Needs_Lighting),
    Choice<&RenderSettings::lighting_gi>(TRGN("options.gi", "Global illumination"), kQuality,
        TRGN("options.gi_hint", "Bounce light off nearby surfaces."), Needs_Lighting),
    Choice<&RenderSettings::lighting_fog>(TRGN("options.fog", "Fog"), { PC_LOC_AS_IS("PS2"), TRGN("options.height_fog", "Height + scatter") },
        TRGN("options.fog_hint", "Vary haze with height and light."), Needs_Lighting),
    Choice<&RenderSettings::lighting_godrays>(TRGN("options.godrays", "Godrays"), kQuality,
        TRGN("options.rays_hint", "Show shafts of light in the air."), Needs_Lighting),
    Choice<&RenderSettings::lighting_streaks>(TRGN("options.streaks", "Stylized streaks"), kToggle,
        TRGN("options.streak_hint", "Paint light shafts with brush strokes."), [](const RenderSettings& settings) {
            if (settings.modern_lighting && settings.lighting_godrays == LightingQuality::Off) {
                return TRG("options.needs_rays", "Turn on godrays first.");
            }
            return Needs_Lighting(settings);
        }),
    Choice<&RenderSettings::lighting_bloom>(TRGN("options.bloom", "Bloom"), kToggle, TRGN("options.bloom_hint", "Add glow around bright areas."), Needs_Lighting),
    Choice<&RenderSettings::lighting_grass>(TRGN("options.grass", "Grass"), kToggle, TRGN("options.grass_hint", "Add grass and small plants."), Needs_Lighting),
    Choice<&RenderSettings::lighting_dust>(TRGN("options.dust", "Ambient dust"), kToggle,
        TRGN("options.dust_hint", "Show drifting motes and footstep dust."), Needs_Lighting),
    Choice<&RenderSettings::lighting_hatching>(TRGN("options.hatching", "Shadow hatching"), kToggle,
        TRGN("options.hatch_hint", "Shade shadows with fine strokes."), Needs_Lighting),
    Choice<&RenderSettings::lighting_delight_vertices>(TRGN("options.delight", "De-light baked shadows"), kToggle,
        TRGN("options.delight_hint", "Reduce shadows baked into vertex colors."), Needs_Lighting),
    Choice<&RenderSettings::lighting_prebake_cache>(TRGN("options.prebake", "Visibility disk cache"), kToggle,
        TRGN("options.cache_hint", "Reuse prebaked visibility on later visits."), Needs_Lighting)
};
const Row kShadows = Choice<&RenderSettings::lighting_shadows>(TRGN("options.shadows", "Shadows"), kQuality,
    TRGN("options.shadows_hint", "Set the detail of cast shadows."));
#endif

const Rows kMotion = {
#ifndef __EMSCRIPTEN__
    { TRGN("options.frame_limit", "Frame limit"), Row::Choice,
        [](const RenderSettings& settings) {
            const auto cap = std::find(std::begin(kFpsCaps), std::end(kFpsCaps), settings.fps_cap);
            return static_cast<int>(cap - std::begin(kFpsCaps));
        },
        [](RenderSettings& settings, int value) { settings.fps_cap = kFpsCaps[value]; },
        { TRGN("options.monitor_refresh", "Monitor refresh"), PC_LOC_AS_IS("30"), PC_LOC_AS_IS("60"), PC_LOC_AS_IS("90"),
            PC_LOC_AS_IS("120"), PC_LOC_AS_IS("144"), PC_LOC_AS_IS("240") }, TRGN("options.limit_hint", "Limit frames per second.") },
    Choice<&RenderSettings::vsync>(TRGN("options.v_sync", "V-sync"), kToggle, TRGN("options.vsync_hint", "Sync to the display to prevent tearing.")),
#endif
    { TRGN("options.motion", "Motion"), Row::Choice,
        [](const RenderSettings& settings) { return settings.dynamic_timestep ? 1 : settings.interpolation ? 2 : 0; },
        [](RenderSettings& settings, int value) {
            settings.dynamic_timestep = value == 1;
            settings.interpolation = value == 2;
        },
        { PC_LOC_AS_IS("PS2"), TRGN("options.dynamic_timestep", "Dynamic timestep"), TRGN("options.interpolate", "Interpolation") },
        TRGN("options.motion_hint", "Choose how to smooth movement.") }
};

const Rows kHud = {
    Scale<&RenderSettings::hud_scale>(TRGN("options.hud_size", "HUD size"), TRGN("options.hud_size_hint", "Resize the game interface.")),
    Choice<&RenderSettings::hud_anchor_edges>(TRGN("options.anchor", "Anchor to edges"), kToggle, TRGN("options.anchor_hint", "Keep HUD panels near screen edges.")),
    Scale<&RenderSettings::hud_minimap_scale>(TRGN("options.map_size", "Minimap size"), TRGN("options.map_size_hint", "Resize the minimap.")),
    Scale<&RenderSettings::hud_minimap_dx>(TRGN("options.map_x", "Minimap horizontal"), TRGN("options.horizontal_hint", "Move left or right."), -100, 100),
    Scale<&RenderSettings::hud_minimap_dy>(TRGN("options.map_y", "Minimap vertical"), TRGN("options.vertical_hint", "Move up or down."), -100, 100),
    Scale<&RenderSettings::hud_party_scale>(TRGN("options.party_size", "Party size"), TRGN("options.party_size_hint", "Resize party status panels.")),
    Scale<&RenderSettings::hud_party_dx>(TRGN("options.party_x", "Party horizontal"), TRGN("options.horizontal_hint", "Move left or right."), -100, 100),
    Scale<&RenderSettings::hud_party_dy>(TRGN("options.party_y", "Party vertical"), TRGN("options.vertical_hint", "Move up or down."), -100, 100),
#ifndef __EMSCRIPTEN__
    Scale<&RenderSettings::imgui_scale>(TRGN("options.overlay_size", "Overlay size"), TRGN("options.overlay_size_hint", "Resize the toolbar and its windows."), 50, 300),
#endif
};

Rows Graphics_Rows(int page)
{
    switch (page) {
    case PC_DT_PAGE_DISPLAY: return kDisplay;
    case PC_DT_PAGE_GRAPHICS: return kGraphics;
#ifdef IMOQ_VULKAN
    case PC_DT_PAGE_LIGHTING: return kLighting;
#endif
    case PC_DT_PAGE_MOTION: return kMotion;
    case PC_DT_PAGE_HUD: return kHud;
    default: return {};
    }
}

} // namespace

int Graphics_Count(int page)
{
    return static_cast<int>(Graphics_Rows(page).size());
}

const GraphicsRow& Graphics_Option(int page, int index, const RenderSettings& settings)
{
    const auto& row = Graphics_Rows(page).begin()[index];
    if (row.Kind == Row::RenderScale && settings.resolution_mode == ResolutionMode::Ps2Multiple) {
        return kPs2Scale;
    }
#ifdef IMOQ_VULKAN
    if (row.Kind == Row::Shadows && settings.modern_lighting) {
        return kShadows;
    }
#endif
    return row;
}

} // namespace host::settings
