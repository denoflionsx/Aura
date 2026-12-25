// The web build's WebGPU renderer (wgpu_renderer.h). Ported from the native Vulkan renderer
// (port/vk/vk_renderer.cpp and vk_assets.cpp), whose comments explain the passes; what differs here:
// - WebGPU has no push constants: each shader's push block is a uniform at group 1, binding 0
//   (port/vk/shaders/bindings.slang), read from the frame's stream buffer at a dynamic offset.
// - One stream buffer a frame holds everything made per frame (draw uniforms, bones, the dynamic
//   and UI vertices, shadow volumes, push blocks), written once before the frame is submitted.
// - Lifetimes are WebGPU's: a texture or buffer dropped while queued work uses it stays until done.
#include "web/wgpu_renderer.h"
#ifdef IMOQ_UI_MODS
#include "web/web_overlay.h"
#endif

#include "host/settings.h"
#include "include/pc_timestep.h"
#include "ps2/ps2_log.h"
#include "ps2/timestep.h"
#include "render/color.h"
#include "render/interp.h"
#include "render/material.h"
#include "render/post_fx.h"
#include "render/mesh_decode.h"
#include "render/scene_capture.h"

#include <webgpu/webgpu_cpp.h>

#include "wg_shaders.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <map>
#include <unordered_map>
#include <utility>
#include <vector>

extern "C" int imoq_web_register_canvas(void); // (imoq_web_lib.js)

namespace wgr {

namespace {

// The WebGPU mesh uniform layout matches Slang's WGSL output.
struct DrawUniforms {
    render::Mat4 Mvp, LightNormal, LightColor;
    float FogParams[4], FogColor[4], Viewport[4];
    render::MeshMaterial Material;
};
static_assert(sizeof(DrawUniforms) == 288);

constexpr uint32_t kAmbW = 64, kAmbH = 36;
constexpr uint32_t kMapSize = 512, kHeadSize = 256, kHeadSlots = 4; // (UI mods' pictures: vk_renderer.h's)
constexpr uint64_t kMaxTexBytes = 256ull * 1024 * 1024;
constexpr uint32_t kUniformAlign = 256; // (WebGPU's minimum dynamic offset alignment for both kinds)
constexpr uint32_t kBoneWindow = 65536; // bytes of bones a skinned draw sees (1024 matrices)
constexpr uint32_t kPushWindow = 256;
constexpr wgpu::TextureFormat kColor = wgpu::TextureFormat::RGBA8Unorm;
constexpr wgpu::TextureFormat kDepth = wgpu::TextureFormat::Depth24PlusStencil8;

bool blend_state(uint8_t mode, wgpu::BlendState& b)
{
    using O = wgpu::BlendOperation;
    using F = wgpu::BlendFactor;
    switch (mode) {
    case 0: return false;
    case 2: b.color = { O::Add, F::SrcAlpha, F::One }; b.alpha = { O::Add, F::One, F::One }; break;
    case 3: b.color = { O::ReverseSubtract, F::SrcAlpha, F::One }; b.alpha = { O::Add, F::Zero, F::One }; break;
    case 4: b.color = { O::Add, F::One, F::SrcAlpha }; b.alpha = { O::Add, F::One, F::Zero }; break;
    case 5: b.color = { O::Add, F::Zero, F::One }; b.alpha = { O::Add, F::Zero, F::One }; break;
    case 6: b.color = { O::Subtract, F::SrcAlpha, F::SrcAlpha }; b.alpha = { O::Add, F::One, F::Zero }; break;
    default: b.color = { O::Add, F::SrcAlpha, F::OneMinusSrcAlpha }; b.alpha = { O::Add, F::One, F::OneMinusSrcAlpha }; break;
    }
    return true;
}

struct Rect { uint32_t x = 0, y = 0, w = 0, h = 0; bool operator!=(const Rect& o) const { return x != o.x || y != o.y || w != o.w || h != o.h; } };

Rect map_scissor(const render::ScissorRect& sc, int ps2_w, int ps2_h, uint32_t rt_w, uint32_t rt_h)
{
    float sx = static_cast<float>(rt_w) / std::max(1, ps2_w), sy = static_cast<float>(rt_h) / std::max(1, ps2_h);
    int32_t x0 = std::clamp(static_cast<int32_t>(std::floor(sc.x0 * sx)), 0, static_cast<int32_t>(rt_w));
    int32_t y0 = std::clamp(static_cast<int32_t>(std::floor(sc.y0 * sy)), 0, static_cast<int32_t>(rt_h));
    int32_t x1 = std::clamp(static_cast<int32_t>(std::ceil(sc.x1 * sx)), x0, static_cast<int32_t>(rt_w));
    int32_t y1 = std::clamp(static_cast<int32_t>(std::ceil(sc.y1 * sy)), y0, static_cast<int32_t>(rt_h));
    return { static_cast<uint32_t>(x0), static_cast<uint32_t>(y0), static_cast<uint32_t>(x1 - x0), static_cast<uint32_t>(y1 - y0) };
}

Rect fx_scissor(const render::ScissorRect& sc, int ps2_w, int ps2_h, uint32_t rt_w, uint32_t rt_h)
{
    return (sc.x1 > sc.x0 && sc.y1 > sc.y0) ? map_scissor(sc, ps2_w, ps2_h, rt_w, rt_h) : Rect { 0, 0, rt_w, rt_h };
}

struct Target {
    wgpu::Texture tex;
    wgpu::TextureView view;
    uint32_t w = 0, h = 0;
};

struct Tex {
    wgpu::Texture tex;
    wgpu::TextureView view;
    uint32_t w = 0, h = 0;
    uint64_t bytes = 0, last_used = 0;
};

struct StaticMesh {
    wgpu::Buffer vbo;
    uint32_t vertex_count = 0;
    bool uv_unit_u = false, uv_unit_v = false;
    const int16_t* src_vertex = nullptr;
    const int8_t* src_normal = nullptr;
    const uint8_t* src_color = nullptr;
    const uint16_t* src_st = nullptr;
    uint32_t src_vertex_num = 0, src_model_type = 0;
    float src_vertex_scale = 0.0f;
    uint32_t QuadRevision = 0;
};

struct SkinnedMesh {
    wgpu::Buffer inf, vert, ibo;
    uint32_t index_count = 0;
    bool uv_unit_u = false, uv_unit_v = false;
    const void* src_cs_bone_data = nullptr;
    uint32_t src_cs_bone_size = 0, src_vertex_num = 0, src_offset_num = 0, src_bone_flag = 0;
    wgpu::BindGroup group; // (group 0: the frame's stream and these buffers; made again with a new stream)
    uint64_t group_gen = 0;
};

struct ShadowMesh : render::ShadowTopology {
    const void* src_cs_bone_data = nullptr;
    uint32_t src_cs_bone_size = 0, src_normal_count = 0;
};

struct PairHash {
    size_t operator()(const std::pair<const void*, const void*>& k) const
    {
        uint64_t a = reinterpret_cast<uintptr_t>(k.first), b = reinterpret_cast<uintptr_t>(k.second);
        uint64_t h = (a * 0x9e3779b97f4a7c15ull) ^ (b * 0xbf58476d1ce4e5b9ull);
        return static_cast<size_t>(h ^ (h >> 33));
    }
};

struct TextureKey {
    uint64_t hash;
    uint32_t w, h;
    bool operator==(const TextureKey& o) const { return hash == o.hash && w == o.w && h == o.h; }
};
struct TextureKeyHash {
    size_t operator()(const TextureKey& k) const
    {
        uint64_t h = k.hash ^ (static_cast<uint64_t>(k.w) << 32) ^ k.h;
        return static_cast<size_t>(h ^ (h >> 33));
    }
};

// The frame's stream buffer (see the top): allocations into a CPU copy, written in one go.
struct Stream {
    static constexpr size_t kSlack = kBoneWindow; // (a binding window past the last offset stays inside)
    wgpu::Buffer buf;
    size_t cap = 0;
    uint64_t gen = 0;
    bool overflow = false;
    std::vector<uint8_t> cpu;

    // The offset of `bytes` (copied from data unless null), or UINT32_MAX when the frame's buffer is
    // full (the next frame's is larger).
    uint32_t alloc(const void* data, size_t bytes, size_t align)
    {
        size_t off = (cpu.size() + align - 1) & ~(align - 1);
        if (off + bytes + kSlack > cap) {
            overflow = true;
            return UINT32_MAX;
        }
        cpu.resize(off + bytes);
        if (data && bytes) std::memcpy(cpu.data() + off, data, bytes);
        return static_cast<uint32_t>(off);
    }
};

class Renderer {
public:
    bool init(bool canvas_bgra, bool unclipped_depth);
    void frame(uint32_t cw, uint32_t ch, bool fixed_aspect, const uint32_t* pixels, int pw, int ph, float pixels_aspect);
    bool ready() const { return ready_; }

private:
    wgpu::ShaderModule shader(const char* code, const char* name);
    wgpu::BindGroupLayout tex_layout(uint32_t n, bool depth_third);
    wgpu::RenderPipeline make_pipeline(const wgpu::ShaderModule& vs, const char* vs_entry, const wgpu::ShaderModule& fs, const char* fs_entry,
        const wgpu::PipelineLayout& layout, const wgpu::VertexBufferLayout* vb, wgpu::PrimitiveTopology topo,
        wgpu::TextureFormat color, uint8_t blend_mode, bool write_color, const wgpu::DepthStencilState* ds, bool unclipped = false, uint32_t samples = 1);
    void Create_Draw_Pipelines();
    bool ensure_stream();
    bool ensure_scene_targets(uint32_t w, uint32_t h, uint32_t samples);
    void resolve_depth();
    Target make_target(uint32_t w, uint32_t h, wgpu::TextureFormat fmt, wgpu::TextureUsage usage);
    void clear_targets(const std::vector<const Target*>& targets);
    wgpu::BindGroup tex_group(const wgpu::TextureView& view, const wgpu::Sampler& samp);
    wgpu::BindGroup tex_group_n(const wgpu::BindGroupLayout& layout, const wgpu::TextureView* views, const wgpu::Sampler* samps, uint32_t n);
    uint32_t push(const void* data, size_t bytes) { return stream_.alloc(data, bytes, kUniformAlign); }
    void fullscreen(const wgpu::TextureView& target, uint32_t w, uint32_t h, bool load, const wgpu::RenderPipeline& pipe,
        const wgpu::BindGroup& group0, const void* pc, size_t pc_bytes, const Rect* scissor = nullptr);
    void copy_scene_to(const Target& dst);
    void present_pass(const wgpu::TextureView& canvas, uint32_t cw, uint32_t ch, const wgpu::TextureView& src, uint32_t sw, uint32_t sh,
        bool fixed_aspect, float target_aspect, const host::RenderSettings& s);
    void ambient_pass(const wgpu::TextureView& src, const host::RenderSettings& s);
    void dof_pass(const render::DofPush& pc);
    void post_fx_pass(const render::PostFxCmd& fx, int ps2_w, int ps2_h);
    void noise_batch(const render::RenderFrame& curr, size_t first, size_t count);
    void record_scene(const render::FramePair& pair, const host::RenderSettings& s);
    void picture_rect(uint32_t cw, uint32_t ch, bool fixed_aspect, float target_aspect, const host::RenderSettings& s, float out[4]) const;

    const StaticMesh* get_static_mesh(const render::StaticMeshCmd& m);
    SkinnedMesh* get_skinned_mesh(const render::SkinnedMeshCmd& m);
    const ShadowMesh* get_shadow_mesh(const render::ShadowVolumeCmd& s);
    const Tex& get_texture(const render::MaterialState& mat);
    bool upload_texture(const uint8_t* rgba, uint32_t w, uint32_t h, bool mips, Tex& out);
    wgpu::Buffer upload_buffer(const void* data, size_t bytes, wgpu::BufferUsage usage);
    void apply_invalidations(uint64_t frame_id, const std::vector<const void*>& dead);
    void evict_textures();
    wgpu::Sampler sampler(host::TextureFilterMode mode, uint64_t clamp, uint64_t tex1) const;
    wgpu::Sampler ui_sampler(uint64_t clamp, bool nearest) const;

    bool ready_ = false, unclipped_depth_ = false;
    wgpu::Instance instance_;
    wgpu::Device device_;
    wgpu::Queue queue_;
    wgpu::Surface surface_;
    wgpu::TextureFormat canvas_format_ = wgpu::TextureFormat::BGRA8Unorm;
    uint32_t canvas_w_ = 0, canvas_h_ = 0;
    uint64_t frame_counter_ = 0;

    // Shaders, layouts, the fixed pipelines.
    enum { SH_FULLSCREEN_VS, SH_PRESENT_FS, SH_AMB_DOWN, SH_AMB_BLUR,
        SH_MESH_STATIC_VS, SH_MESH_SKINNED_VS, SH_MESH_FS, SH_UI_VS, SH_UI_FS,
        SH_SHADOW_VOL_VS, SH_SHADOW_VOL_FS, SH_SHADOW_COMP_FS,
        SH_DOF_COC, SH_DOF_BOKEH, SH_DOF_PAINT, SH_DOF_COMP,
        SH_POST_REFLEX, SH_POST_NOISE, SH_POST_INVERT, SH_COUNT };
    wgpu::ShaderModule sh_[SH_COUNT];
    wgpu::BindGroupLayout bgl_mesh_, bgl_tex_[3], bgl_dof_, bgl_push_, bgl_empty_;
    wgpu::BindGroup empty_group_; // (the shadow pipelines' group 0)
    wgpu::PipelineLayout pl_mesh_, pl_ui_, pl_push_, pl_dof_, pl_tex2_;
    // MSAA (4x: WebGPU has 1 or 4): the scene's passes' pipelines at 4 samples; the restore (the
    // picture back into the samples after a pass drew on the resolved picture); the depth's resolve.
    wgpu::RenderPipeline pipe_shadow_vol4_, pipe_shadow_comp4_, pipe_restore4_, pipe_depth_resolve_;
    uint32_t pass_samples_ = 1; // (the open pass's: picks the pipelines)
    wgpu::RenderPipeline pipe_shadow_vol_, pipe_shadow_comp_, pipe_dof_coc_, pipe_dof_bokeh_, pipe_dof_paint_, pipe_dof_comp_,
        pipe_post_reflex_[3], pipe_post_noise_, pipe_post_invert_, pipe_amb_down_, pipe_amb_blur_, pipe_present_;
    struct DrawPipelines {
        wgpu::RenderPipeline Mesh[2], Ui[2];
    };
    DrawPipelines draw_pipelines_[2][7][2][2]; // MSAA, blend, depth test, depth write

    // Samplers and the textures, meshes and bind groups made for them.
    wgpu::Sampler samplers_[4][2][2], linear_clamp_, nearest_clamp_;
    Tex white_;
    wgpu::Buffer dummy_ssbo_;
    std::unordered_map<TextureKey, Tex, TextureKeyHash> textures_;
    uint64_t tex_bytes_ = 0;
    std::unordered_map<const void*, StaticMesh> static_meshes_;
    std::unordered_map<const void*, SkinnedMesh> skinned_meshes_;
    std::unordered_map<const void*, ShadowMesh> shadow_meshes_;
    uint64_t last_inv_frame_ = 0;
    std::unordered_map<std::pair<const void*, const void*>, wgpu::BindGroup, PairHash> tex_groups_;

    // The frame.
    Stream stream_;
    wgpu::BindGroup static_group_, push_group_; // (on the stream: made again with it)
    wgpu::CommandEncoder enc_;
    wgpu::RenderPassEncoder pass_;

    // Scene targets.
    uint32_t scene_w_ = 0, scene_h_ = 0, max_dimension_ = 0;
    Target scene_color_, scene_copy_, prev_scene_, tick_scene_, depth_, dof_coc_, dof_bokeh_, rgba_up_;
    wgpu::TextureView depth_only_view_; // (the depth DoF reads: depth_'s, or depth_1x_'s with MSAA)
    uint32_t samples_ = 1;
    Target scene_msaa_, depth_1x_;
    wgpu::TextureView depth_ms_view_;
    Target amb_down_, amb_ping_;
    uint64_t scene_frames_ = 0, prev_scene_wanted_ = 0;
    uint32_t seen_tick_id_ = 0, kept_tick_id_ = 0;
    bool prev_scene_valid_ = false, tick_scene_kept_ = false;
    // UI mods' pictures (made at first use): the map's square; the heads' strip of kHeadSlots squares,
    // each slot drawn into head_color_ and copied in (the others keep their last picture).
    Target map_color_, map_depth_, heads_color_, head_color_, head_depth_;
    uint64_t heads_frame_ = 0;
    std::vector<render::UiVertex> map_verts_;

    render::InterpContext ictx_;
    std::vector<render::Mat4> interp_bones_;
    std::vector<render::ShadowVolumeVertex> shadow_verts_;
    std::vector<uint8_t> mip_scratch_;
    unsigned errors_logged_ = 0;
};

Renderer g_renderer;
std::atomic<uint32_t> g_rect_bits[4] { 0, 0, 0x3F800000u, 0x3F800000u }; // (last_picture_rect, as float bits)
// UI mods' pictures, for the game's thread: the map drawn by the last frame; the heads' frame count
// and the count when each slot was last drawn (as vk_renderer.h's).
std::atomic<bool> g_map_drawn { false };
std::atomic<unsigned long long> g_heads_frame { 0 }, g_head_drawn[kHeadSlots] {};

void store_rect(const float r[4])
{
    for (int i = 0; i < 4; i++) {
        uint32_t b;
        std::memcpy(&b, &r[i], 4);
        g_rect_bits[i].store(b, std::memory_order_relaxed);
    }
}

wgpu::ShaderModule Renderer::shader(const char* code, const char* name)
{
    wgpu::ShaderSourceWGSL wgsl;
    wgsl.code = code;
    wgpu::ShaderModuleDescriptor d;
    d.nextInChain = &wgsl;
    d.label = name;
    return device_.CreateShaderModule(&d);
}

// n textures (texture 2i, its sampler 2i + 1: bindings.slang); depth_third: the third is the depth
// buffer (depth of field), read unfiltered.
wgpu::BindGroupLayout Renderer::tex_layout(uint32_t n, bool depth_third)
{
    wgpu::BindGroupLayoutEntry e[6] {};
    for (uint32_t i = 0; i < n; i++) {
        bool depth = depth_third && i == 1;
        e[i * 2].binding = i * 2;
        e[i * 2].visibility = wgpu::ShaderStage::Fragment;
        e[i * 2].texture.sampleType = depth ? wgpu::TextureSampleType::UnfilterableFloat : wgpu::TextureSampleType::Float;
        e[i * 2].texture.viewDimension = wgpu::TextureViewDimension::e2D;
        e[i * 2 + 1].binding = i * 2 + 1;
        e[i * 2 + 1].visibility = wgpu::ShaderStage::Fragment;
        e[i * 2 + 1].sampler.type = depth ? wgpu::SamplerBindingType::NonFiltering : wgpu::SamplerBindingType::Filtering;
    }
    wgpu::BindGroupLayoutDescriptor d;
    d.entryCount = n * 2;
    d.entries = e;
    return device_.CreateBindGroupLayout(&d);
}

wgpu::RenderPipeline Renderer::make_pipeline(const wgpu::ShaderModule& vs, const char* vs_entry, const wgpu::ShaderModule& fs, const char* fs_entry,
    const wgpu::PipelineLayout& layout, const wgpu::VertexBufferLayout* vb, wgpu::PrimitiveTopology topo,
    wgpu::TextureFormat color, uint8_t blend_mode, bool write_color, const wgpu::DepthStencilState* ds, bool unclipped, uint32_t samples)
{
    wgpu::BlendState blend;
    bool blended = blend_state(blend_mode, blend);
    wgpu::ColorTargetState ct;
    ct.format = color;
    ct.blend = blended ? &blend : nullptr;
    ct.writeMask = write_color ? wgpu::ColorWriteMask::All : wgpu::ColorWriteMask::None;
    wgpu::FragmentState fst;
    fst.module = fs;
    fst.entryPoint = fs_entry;
    fst.targetCount = 1;
    fst.targets = &ct;
    wgpu::RenderPipelineDescriptor pd;
    pd.layout = layout;
    pd.vertex.module = vs;
    pd.vertex.entryPoint = vs_entry;
    pd.vertex.bufferCount = vb ? 1 : 0;
    pd.vertex.buffers = vb;
    pd.primitive.topology = topo;
    pd.primitive.frontFace = wgpu::FrontFace::CCW;
    pd.primitive.cullMode = wgpu::CullMode::None;
    pd.primitive.unclippedDepth = unclipped;
    pd.depthStencil = ds;
    pd.multisample.count = samples;
    pd.fragment = &fst;
    return device_.CreateRenderPipeline(&pd);
}

wgpu::DepthStencilState scene_depth(bool test, bool write)
{
    wgpu::DepthStencilState ds;
    ds.format = kDepth;
    ds.depthWriteEnabled = write ? wgpu::OptionalBool::True : wgpu::OptionalBool::False;
    ds.depthCompare = test ? wgpu::CompareFunction::GreaterEqual : wgpu::CompareFunction::Always; // (reverse Z)
    ds.stencilFront = { wgpu::CompareFunction::Always, wgpu::StencilOperation::Keep, wgpu::StencilOperation::Keep, wgpu::StencilOperation::Keep };
    ds.stencilBack = ds.stencilFront;
    return ds;
}

void Renderer::Create_Draw_Pipelines()
{
    wgpu::VertexAttribute mesh_attributes[4] = {
        { nullptr, wgpu::VertexFormat::Float32x3, 0, 0 }, { nullptr, wgpu::VertexFormat::Float32x3, 12, 1 },
        { nullptr, wgpu::VertexFormat::Unorm8x4, 24, 2 }, { nullptr, wgpu::VertexFormat::Float32x2, 28, 3 },
    };
    wgpu::VertexBufferLayout mesh;
    mesh.stepMode = wgpu::VertexStepMode::Vertex;
    mesh.arrayStride = sizeof(render::StaticVertex);
    mesh.attributeCount = 4;
    mesh.attributes = mesh_attributes;

    // WGSL input locations are checked by embed_wgsl.py.
    wgpu::VertexAttribute ui_attributes[4] = {
        { nullptr, wgpu::VertexFormat::Float32x3, 0, 0 }, { nullptr, wgpu::VertexFormat::Float32x2, 12, 2 },
        { nullptr, wgpu::VertexFormat::Unorm8x4, 20, 3 }, { nullptr, wgpu::VertexFormat::Float32x4, 24, 1 },
    };
    wgpu::VertexBufferLayout ui;
    ui.stepMode = wgpu::VertexStepMode::Vertex;
    ui.arrayStride = sizeof(render::UiVertex);
    ui.attributeCount = 4;
    ui.attributes = ui_attributes;

    for (uint32_t samples : { 1u, 4u }) {
        for (uint8_t blend = 0; blend < 7; ++blend) {
            for (bool test : { false, true }) {
                for (bool write : { false, true }) {
                    const auto depth = scene_depth(test, write);
                    auto& pipelines = draw_pipelines_[samples > 1][blend][test][write];
                    for (bool skinned : { false, true }) {
                        pipelines.Mesh[skinned] = make_pipeline(
                            sh_[skinned ? SH_MESH_SKINNED_VS : SH_MESH_STATIC_VS], skinned ? "vs_skinned" : "vs_static",
                            sh_[SH_MESH_FS], "fs_main", pl_mesh_, skinned ? nullptr : &mesh, wgpu::PrimitiveTopology::TriangleList,
                            kColor, blend, true, &depth, false, samples
                        );
                    }
                    if (test || !write) {
                        for (bool lines : { false, true }) {
                            pipelines.Ui[lines] = make_pipeline(
                                sh_[SH_UI_VS], "vs_main", sh_[SH_UI_FS], "fs_main", pl_ui_, &ui,
                                lines ? wgpu::PrimitiveTopology::LineList : wgpu::PrimitiveTopology::TriangleList,
                                kColor, blend, true, &depth, false, samples
                            );
                        }
                    }
                }
            }
        }
    }
}

bool Renderer::init(bool canvas_bgra, bool unclipped_depth)
{
    WGPUDevice raw = emscripten_webgpu_get_device();
    if (!raw) {
        ps2_log("[webgpu] no device");
        return false;
    }
    device_ = wgpu::Device::Acquire(raw);
    wgpu::Limits limits;
    if (!device_.GetLimits(&limits)) {
        return false;
    }
    max_dimension_ = limits.maxTextureDimension2D;
    queue_ = device_.GetQueue();
    instance_ = wgpu::CreateInstance(nullptr);
    if (!imoq_web_register_canvas()) {
        ps2_log("[webgpu] no canvas");
        return false;
    }
    wgpu::EmscriptenSurfaceSourceCanvasHTMLSelector canvas;
    canvas.selector = "#imoq";
    wgpu::SurfaceDescriptor sd;
    sd.nextInChain = &canvas;
    surface_ = instance_.CreateSurface(&sd);
    if (!surface_) {
        ps2_log("[webgpu] no canvas");
        return false;
    }
    canvas_format_ = canvas_bgra ? wgpu::TextureFormat::BGRA8Unorm : wgpu::TextureFormat::RGBA8Unorm;
    unclipped_depth_ = unclipped_depth;

    struct { int id; const char* code; const char* name; } shaders[] = {
        { SH_FULLSCREEN_VS, kWg_fullscreen_vs_main, "fullscreen_vs" }, { SH_PRESENT_FS, kWg_present_fs_main, "present_fs" },
        { SH_AMB_DOWN, kWg_ambient_fs_downsample, "ambient_down" },
        { SH_AMB_BLUR, kWg_ambient_fs_blur, "ambient_blur" },
        { SH_MESH_STATIC_VS, kWg_mesh_vs_static, "mesh_static" }, { SH_MESH_SKINNED_VS, kWg_mesh_vs_skinned, "mesh_skinned" },
        { SH_MESH_FS, kWg_mesh_fs_main, "mesh_fs" }, { SH_UI_VS, kWg_ui_vs_main, "ui_vs" }, { SH_UI_FS, kWg_ui_fs_main, "ui_fs" },
        { SH_SHADOW_VOL_VS, kWg_shadow_vs_volume, "shadow_volume_vs" }, { SH_SHADOW_VOL_FS, kWg_shadow_fs_volume, "shadow_volume_fs" },
        { SH_SHADOW_COMP_FS, kWg_post_fx_fs_shadow, "shadow_composite_fs" },
        { SH_DOF_COC, kWg_dof_fs_coc_down, "dof_coc" },
        { SH_DOF_PAINT, kWg_dof_fs_paint, "dof_paint" },
        { SH_DOF_BOKEH, kWg_dof_fs_bokeh, "dof_bokeh" }, { SH_DOF_COMP, kWg_dof_fs_composite, "dof_composite" },
        { SH_POST_REFLEX, kWg_post_fx_fs_reflex, "post_reflex" },
        { SH_POST_NOISE, kWg_post_fx_fs_noise, "post_noise" }, { SH_POST_INVERT, kWg_post_fx_fs_invert, "post_invert" },
    };
    for (const auto& s : shaders) sh_[s.id] = shader(s.code, s.name);

    // Layouts: the mesh's group 0 (draw uniforms and bones at dynamic offsets into the stream, the
    // skinned mesh's influences and vertices), texture groups, and the push group (group 1).
    {
        wgpu::BindGroupLayoutEntry e[4] {};
        for (uint32_t i = 0; i < 4; i++) {
            e[i].binding = i;
            e[i].visibility = wgpu::ShaderStage::Vertex | (i == 0 ? wgpu::ShaderStage::Fragment : wgpu::ShaderStage::None);
            e[i].buffer.type = i == 0 ? wgpu::BufferBindingType::Uniform : wgpu::BufferBindingType::ReadOnlyStorage;
            e[i].buffer.hasDynamicOffset = i < 2;
        }
        e[0].buffer.minBindingSize = sizeof(DrawUniforms);
        wgpu::BindGroupLayoutDescriptor d;
        d.entryCount = 4;
        d.entries = e;
        bgl_mesh_ = device_.CreateBindGroupLayout(&d);
    }
    for (uint32_t n = 1; n <= 3; n++) bgl_tex_[n - 1] = tex_layout(n, false);
    bgl_dof_ = tex_layout(3, true);
    {
        wgpu::BindGroupLayoutEntry e {};
        e.binding = 0;
        e.visibility = wgpu::ShaderStage::Vertex | wgpu::ShaderStage::Fragment;
        e.buffer.type = wgpu::BufferBindingType::Uniform;
        e.buffer.hasDynamicOffset = true;
        wgpu::BindGroupLayoutDescriptor d;
        d.entryCount = 1;
        d.entries = &e;
        bgl_push_ = device_.CreateBindGroupLayout(&d);
        wgpu::BindGroupLayoutDescriptor none;
        bgl_empty_ = device_.CreateBindGroupLayout(&none);
    }
    auto layout = [&](std::initializer_list<wgpu::BindGroupLayout> groups) {
        std::vector<wgpu::BindGroupLayout> g(groups);
        wgpu::PipelineLayoutDescriptor d;
        d.bindGroupLayoutCount = g.size();
        d.bindGroupLayouts = g.data();
        return device_.CreatePipelineLayout(&d);
    };
    pl_mesh_ = layout({ bgl_mesh_, bgl_tex_[0] });
    pl_ui_ = layout({ bgl_tex_[0], bgl_push_ }); // (the UI's and the post effects')
    pl_push_ = layout({ bgl_empty_, bgl_push_ });
    pl_dof_ = layout({ bgl_dof_, bgl_push_ });
    pl_tex2_ = layout({ bgl_tex_[1], bgl_push_ });
    {
        wgpu::BindGroupDescriptor d;
        d.layout = bgl_empty_;
        empty_group_ = device_.CreateBindGroup(&d);
    }

    // Fixed pipelines.
    {
        // Shadow volumes: Carmack's reverse with reverse Z (LESS: behind the scene's surface). The
        // count's sign follows the winding, which the composite's test (not zero) doesn't mind.
        wgpu::VertexAttribute attrs[2] = { { nullptr, wgpu::VertexFormat::Float32x3, 0, 0 }, { nullptr, wgpu::VertexFormat::Float32, 12, 1 } };
        wgpu::VertexBufferLayout vb;
        vb.stepMode = wgpu::VertexStepMode::Vertex;
        vb.arrayStride = sizeof(render::ShadowVolumeVertex);
        vb.attributeCount = 2;
        vb.attributes = attrs;
        wgpu::DepthStencilState ds;
        ds.format = kDepth;
        ds.depthWriteEnabled = wgpu::OptionalBool::False;
        ds.depthCompare = wgpu::CompareFunction::Less;
        ds.stencilFront = { wgpu::CompareFunction::Always, wgpu::StencilOperation::Keep, wgpu::StencilOperation::DecrementWrap, wgpu::StencilOperation::Keep };
        ds.stencilBack = { wgpu::CompareFunction::Always, wgpu::StencilOperation::Keep, wgpu::StencilOperation::IncrementWrap, wgpu::StencilOperation::Keep };
        pipe_shadow_vol_ = make_pipeline(sh_[SH_SHADOW_VOL_VS], "vs_volume", sh_[SH_SHADOW_VOL_FS], "fs_volume", pl_push_, &vb,
            wgpu::PrimitiveTopology::TriangleList, kColor, 0, false, &ds, unclipped_depth_);
        pipe_shadow_vol4_ = make_pipeline(sh_[SH_SHADOW_VOL_VS], "vs_volume", sh_[SH_SHADOW_VOL_FS], "fs_volume", pl_push_, &vb,
            wgpu::PrimitiveTopology::TriangleList, kColor, 0, false, &ds, unclipped_depth_, 4);

        wgpu::DepthStencilState cds;
        cds.format = kDepth;
        cds.depthWriteEnabled = wgpu::OptionalBool::False;
        cds.depthCompare = wgpu::CompareFunction::Always;
        cds.stencilFront = { wgpu::CompareFunction::NotEqual, wgpu::StencilOperation::Zero, wgpu::StencilOperation::Zero, wgpu::StencilOperation::Zero };
        cds.stencilBack = cds.stencilFront;
        pipe_shadow_comp_ = make_pipeline(sh_[SH_FULLSCREEN_VS], "vs_main", sh_[SH_SHADOW_COMP_FS], "fs_shadow", pl_push_, nullptr,
            wgpu::PrimitiveTopology::TriangleList, kColor, 1, true, &cds);
        pipe_shadow_comp4_ = make_pipeline(sh_[SH_FULLSCREEN_VS], "vs_main", sh_[SH_SHADOW_COMP_FS], "fs_shadow", pl_push_, nullptr,
            wgpu::PrimitiveTopology::TriangleList, kColor, 1, true, &cds, false, 4);
        // (the restore: the reflex shader as a plain copy; the scene's depth attachment is there, unused)
        wgpu::DepthStencilState rds = scene_depth(false, false);
        pipe_restore4_ = make_pipeline(sh_[SH_FULLSCREEN_VS], "vs_main", sh_[SH_POST_REFLEX], "fs_reflex", pl_ui_, nullptr,
            wgpu::PrimitiveTopology::TriangleList, kColor, 0, true, &rds, false, 4);
    }
    auto fs_pipe = [&](int fs, const char* fs_entry, const wgpu::PipelineLayout& pl, uint8_t blend, wgpu::TextureFormat fmt = kColor) {
        return make_pipeline(sh_[SH_FULLSCREEN_VS], "vs_main", sh_[fs], fs_entry, pl, nullptr, wgpu::PrimitiveTopology::TriangleList, fmt, blend, true, nullptr);
    };
    Create_Draw_Pipelines();
    pipe_dof_coc_ = fs_pipe(SH_DOF_COC, "fs_coc_down", pl_dof_, 0);
    pipe_dof_bokeh_ = fs_pipe(SH_DOF_BOKEH, "fs_bokeh", pl_dof_, 0);
    pipe_dof_paint_ = fs_pipe(SH_DOF_PAINT, "fs_paint", pl_dof_, 1);
    pipe_dof_comp_ = fs_pipe(SH_DOF_COMP, "fs_composite", pl_dof_, 0);
    for (int i = 0; i < 3; i++) pipe_post_reflex_[i] = fs_pipe(SH_POST_REFLEX, "fs_reflex", pl_ui_, static_cast<uint8_t>(i + 1));
    pipe_post_noise_ = fs_pipe(SH_POST_NOISE, "fs_noise", pl_ui_, 1);
    pipe_post_invert_ = fs_pipe(SH_POST_INVERT, "fs_invert", pl_ui_, 1);
    pipe_amb_down_ = fs_pipe(SH_AMB_DOWN, "fs_downsample", pl_ui_, 0);
    pipe_amb_blur_ = fs_pipe(SH_AMB_BLUR, "fs_blur", pl_ui_, 0);
    pipe_present_ = fs_pipe(SH_PRESENT_FS, "fs_main", pl_tex2_, 0, canvas_format_);
    {
        // WebGPU resolves only color. Keep the nearest depth for DoF.
        static const char* kCode = R"(
@group(0) @binding(0) var d: texture_depth_multisampled_2d;
@vertex fn vs_main(@builtin(vertex_index) i: u32) -> @builtin(position) vec4f {
    let p = vec2f(f32((i << 1u) & 2u), f32(i & 2u));
    return vec4f(p * 2.0 - 1.0, 0.0, 1.0);
}
@fragment fn fs_main(@builtin(position) p: vec4f) -> @builtin(frag_depth) f32 {
    let pixel = vec2i(p.xy);
    return max(max(textureLoad(d, pixel, 0), textureLoad(d, pixel, 1)),
               max(textureLoad(d, pixel, 2), textureLoad(d, pixel, 3)));
}
)";
        wgpu::ShaderModule m = shader(kCode, "depth_resolve");
        wgpu::DepthStencilState ds;
        ds.format = kDepth;
        ds.depthWriteEnabled = wgpu::OptionalBool::True;
        ds.depthCompare = wgpu::CompareFunction::Always;
        wgpu::FragmentState fst;
        fst.module = m;
        fst.entryPoint = "fs_main";
        fst.targetCount = 0;
        wgpu::RenderPipelineDescriptor pd;
        pd.vertex.module = m;
        pd.vertex.entryPoint = "vs_main";
        pd.primitive.topology = wgpu::PrimitiveTopology::TriangleList;
        pd.depthStencil = &ds;
        pd.fragment = &fst;
        pipe_depth_resolve_ = device_.CreateRenderPipeline(&pd);
    }

    // Samplers: [16x AF, trilinear, bilinear, nearest][clamp u][clamp v], as vk_assets.cpp's.
    for (int f = 0; f < 4; f++) {
        for (int u = 0; u < 2; u++) {
            for (int v = 0; v < 2; v++) {
                wgpu::SamplerDescriptor d;
                d.magFilter = d.minFilter = (f == 3) ? wgpu::FilterMode::Nearest : wgpu::FilterMode::Linear;
                d.mipmapFilter = (f < 2) ? wgpu::MipmapFilterMode::Linear : wgpu::MipmapFilterMode::Nearest;
                d.addressModeU = u ? wgpu::AddressMode::ClampToEdge : wgpu::AddressMode::Repeat;
                d.addressModeV = v ? wgpu::AddressMode::ClampToEdge : wgpu::AddressMode::Repeat;
                d.addressModeW = wgpu::AddressMode::ClampToEdge;
                d.maxAnisotropy = (f == 0) ? 16 : 1;
                d.lodMaxClamp = (f < 2) ? 32.0f : 0.0f;
                samplers_[f][u][v] = device_.CreateSampler(&d);
            }
        }
    }
    {
        wgpu::SamplerDescriptor d;
        d.addressModeU = d.addressModeV = d.addressModeW = wgpu::AddressMode::ClampToEdge;
        linear_clamp_ = samplers_[1][1][1];
        d.magFilter = d.minFilter = wgpu::FilterMode::Nearest;
        d.mipmapFilter = wgpu::MipmapFilterMode::Nearest;
        nearest_clamp_ = device_.CreateSampler(&d);
    }

    const uint8_t white_px[4] = { 0x80, 0x80, 0x80, 0x80 };
    upload_texture(white_px, 1, 1, false, white_);
    const uint8_t zeros[64] = {};
    dummy_ssbo_ = upload_buffer(zeros, sizeof zeros, wgpu::BufferUsage::Storage);

    // The ambient backdrop's targets (black to start).
    const wgpu::TextureUsage amb_usage = wgpu::TextureUsage::RenderAttachment | wgpu::TextureUsage::TextureBinding;
    for (Target* t : { &amb_down_, &amb_ping_ }) *t = make_target(kAmbW, kAmbH, kColor, amb_usage);
    enc_ = device_.CreateCommandEncoder();
    clear_targets({ &amb_down_, &amb_ping_ });
    wgpu::CommandBuffer cb = enc_.Finish();
    queue_.Submit(1, &cb);
    enc_ = nullptr;

    ready_ = static_cast<bool>(pipe_present_) && static_cast<bool>(white_.view);
    ps2_log("[webgpu] renderer ready (canvas %s%s)", canvas_bgra ? "bgra8unorm" : "rgba8unorm",
        unclipped_depth_ ? ", unclipped shadow volumes" : "");
    return ready_;
}

Target Renderer::make_target(uint32_t w, uint32_t h, wgpu::TextureFormat fmt, wgpu::TextureUsage usage)
{
    Target t;
    wgpu::TextureDescriptor d;
    d.usage = usage;
    d.dimension = wgpu::TextureDimension::e2D;
    d.size = { w, h, 1 };
    d.format = fmt;
    d.mipLevelCount = 1;
    d.sampleCount = 1;
    t.tex = device_.CreateTexture(&d);
    t.view = t.tex.CreateView();
    t.w = w;
    t.h = h;
    return t;
}

void Renderer::clear_targets(const std::vector<const Target*>& targets)
{
    for (const Target* t : targets) {
        wgpu::RenderPassColorAttachment ca;
        ca.view = t->view;
        ca.loadOp = wgpu::LoadOp::Clear;
        ca.storeOp = wgpu::StoreOp::Store;
        ca.clearValue = { 0, 0, 0, 1 };
        wgpu::RenderPassDescriptor rp;
        rp.colorAttachmentCount = 1;
        rp.colorAttachments = &ca;
        enc_.BeginRenderPass(&rp).End();
    }
}

bool Renderer::ensure_stream()
{
    if (stream_.buf && !stream_.overflow) return true;
    size_t cap = stream_.cap ? stream_.cap * 2 : 8u * 1024 * 1024;
    if (stream_.overflow) ps2_log("[webgpu] frame buffer grown to %zu MB", cap >> 20);
    stream_.overflow = false;
    wgpu::BufferDescriptor d;
    d.usage = wgpu::BufferUsage::Vertex | wgpu::BufferUsage::Uniform | wgpu::BufferUsage::Storage | wgpu::BufferUsage::CopyDst;
    d.size = cap;
    stream_.buf = device_.CreateBuffer(&d);
    if (!stream_.buf) return false;
    stream_.cap = cap;
    stream_.gen++;
    stream_.cpu.reserve(cap);

    wgpu::BindGroupEntry e[4] {};
    e[0].binding = 0; e[0].buffer = stream_.buf; e[0].offset = 0; e[0].size = sizeof(DrawUniforms);
    e[1].binding = 1; e[1].buffer = stream_.buf; e[1].offset = 0; e[1].size = kBoneWindow;
    e[2].binding = 2; e[2].buffer = dummy_ssbo_; e[2].offset = 0; e[2].size = 64;
    e[3].binding = 3; e[3].buffer = dummy_ssbo_; e[3].offset = 0; e[3].size = 64;
    wgpu::BindGroupDescriptor d0;
    d0.layout = bgl_mesh_;
    d0.entryCount = 4;
    d0.entries = e;
    static_group_ = device_.CreateBindGroup(&d0);

    wgpu::BindGroupEntry pe {};
    pe.binding = 0; pe.buffer = stream_.buf; pe.offset = 0; pe.size = kPushWindow;
    wgpu::BindGroupDescriptor pd;
    pd.layout = bgl_push_;
    pd.entryCount = 1;
    pd.entries = &pe;
    push_group_ = device_.CreateBindGroup(&pd);
    return true;
}

bool Renderer::ensure_scene_targets(uint32_t w, uint32_t h, uint32_t samples)
{
    if (w == 0 || h == 0) return false;
    const auto [hw, hh] = render::Dof_Target_Size(w, h);
    if (scene_w_ == w && scene_h_ == h && samples_ == samples && scene_color_.tex) return true;
    samples_ = samples;
    tex_groups_.clear(); // (groups of the old targets' views)
    scene_w_ = w;
    scene_h_ = h;
    using U = wgpu::TextureUsage;
    const U col = U::RenderAttachment | U::TextureBinding | U::CopySrc | U::CopyDst;
    scene_color_ = make_target(w, h, kColor, col);
    scene_copy_ = make_target(w, h, kColor, col);
    prev_scene_ = make_target(w, h, kColor, col);
    tick_scene_ = make_target(w, h, kColor, col);
    wgpu::TextureViewDescriptor dv;
    dv.aspect = wgpu::TextureAspect::DepthOnly;
    if (samples > 1) {
        // The scene draws into samples (scene_msaa_, depth_), resolved into scene_color_ at each pass's end.
        auto ms = [&](wgpu::TextureFormat fmt, wgpu::TextureUsage usage) {
            Target t;
            wgpu::TextureDescriptor d;
            d.usage = usage;
            d.size = { w, h, 1 };
            d.format = fmt;
            d.sampleCount = samples;
            t.tex = device_.CreateTexture(&d);
            t.view = t.tex.CreateView();
            t.w = w;
            t.h = h;
            return t;
        };
        scene_msaa_ = ms(kColor, U::RenderAttachment);
        depth_ = ms(kDepth, U::RenderAttachment | U::TextureBinding);
        depth_ms_view_ = depth_.tex.CreateView(&dv);
        depth_1x_ = make_target(w, h, kDepth, U::RenderAttachment | U::TextureBinding);
        depth_only_view_ = depth_1x_.tex.CreateView(&dv);
    }
    else {
        scene_msaa_ = {};
        depth_1x_ = {};
        depth_ms_view_ = nullptr;
        depth_ = make_target(w, h, kDepth, U::RenderAttachment | U::TextureBinding);
        depth_only_view_ = depth_.tex.CreateView(&dv);
    }
    dof_coc_ = make_target(hw, hh, kColor, U::RenderAttachment | U::TextureBinding);
    dof_bokeh_ = make_target(hw, hh, kColor, U::RenderAttachment | U::TextureBinding);
    clear_targets({ &scene_copy_, &prev_scene_, &tick_scene_ });
    prev_scene_valid_ = tick_scene_kept_ = false;
    return true;
}

wgpu::BindGroup Renderer::tex_group_n(const wgpu::BindGroupLayout& layout, const wgpu::TextureView* views, const wgpu::Sampler* samps, uint32_t n)
{
    wgpu::BindGroupEntry e[6] {};
    for (uint32_t i = 0; i < n; i++) {
        e[i * 2].binding = i * 2;
        e[i * 2].textureView = views[i];
        e[i * 2 + 1].binding = i * 2 + 1;
        e[i * 2 + 1].sampler = samps[i];
    }
    wgpu::BindGroupDescriptor d;
    d.layout = layout;
    d.entryCount = n * 2;
    d.entries = e;
    return device_.CreateBindGroup(&d);
}

wgpu::BindGroup Renderer::tex_group(const wgpu::TextureView& view, const wgpu::Sampler& samp)
{
    std::pair<const void*, const void*> key { view.Get(), samp.Get() };
    if (auto it = tex_groups_.find(key); it != tex_groups_.end()) return it->second;
    wgpu::BindGroup g = tex_group_n(bgl_tex_[0], &view, &samp, 1);
    if (tex_groups_.size() < 8000) tex_groups_.emplace(key, g);
    return g;
}

wgpu::Sampler Renderer::sampler(host::TextureFilterMode mode, uint64_t clamp, uint64_t tex1) const
{
    return samplers_[render::Sampler_Filter(mode, tex1)][render::Uses_Clamp(clamp)][render::Uses_Clamp(clamp >> 2)];
}

wgpu::Sampler Renderer::ui_sampler(uint64_t clamp, bool nearest) const
{
    return samplers_[nearest ? 3 : 2][render::Uses_Clamp(clamp)][render::Uses_Clamp(clamp >> 2)];
}

wgpu::Buffer Renderer::upload_buffer(const void* data, size_t bytes, wgpu::BufferUsage usage)
{
    if (!data || !bytes) return nullptr;
    wgpu::BufferDescriptor d;
    d.usage = usage | wgpu::BufferUsage::CopyDst;
    d.size = (bytes + 3) & ~size_t(3);
    wgpu::Buffer b = device_.CreateBuffer(&d);
    if (bytes & 3) {
        std::vector<uint8_t> padded(d.size, 0);
        std::memcpy(padded.data(), data, bytes);
        queue_.WriteBuffer(b, 0, padded.data(), d.size);
    } else {
        queue_.WriteBuffer(b, 0, data, bytes);
    }
    return b;
}

bool Renderer::upload_texture(const uint8_t* rgba, uint32_t w, uint32_t h, bool mips, Tex& out)
{
    if (!rgba || !w || !h) return false;
    const render::MipChain chain(w, h, mips);
    if (chain.Count > 1) {
        chain.Build(rgba, mip_scratch_);
        rgba = mip_scratch_.data();
    }
    wgpu::TextureDescriptor d;
    d.usage = wgpu::TextureUsage::TextureBinding | wgpu::TextureUsage::CopyDst;
    d.dimension = wgpu::TextureDimension::e2D;
    d.size = { w, h, 1 };
    d.format = kColor;
    d.mipLevelCount = chain.Count;
    out.tex = device_.CreateTexture(&d);
    if (!out.tex) return false;
    for (uint32_t index = 0; index < chain.Count; ++index) {
        const auto [width, height, offset] = chain.Levels[index];
        wgpu::TexelCopyTextureInfo destination;
        destination.texture = out.tex;
        destination.mipLevel = index;
        wgpu::TexelCopyBufferLayout layout;
        layout.offset = 0;
        layout.bytesPerRow = width * 4;
        layout.rowsPerImage = height;
        const wgpu::Extent3D size { width, height, 1 };
        queue_.WriteTexture(&destination, rgba + offset, static_cast<size_t>(width) * height * 4, &layout, &size);
    }
    out.view = out.tex.CreateView();
    out.w = w;
    out.h = h;
    out.bytes = chain.Bytes;
    out.last_used = frame_counter_;
    return true;
}

const Tex& Renderer::get_texture(const render::MaterialState& mat)
{
    if (!mat.decoded_tex || mat.decoded_tex->empty() || !mat.decoded_tex->width || !mat.decoded_tex->height) return white_;
    const auto& dec = *mat.decoded_tex;
    TextureKey key { dec.content_hash, dec.width, dec.height };
    if (auto it = textures_.find(key); it != textures_.end()) {
        it->second.last_used = frame_counter_;
        return it->second;
    }
    Tex t;
    if (!upload_texture(dec.pixels(), dec.width, dec.height, true, t)) return white_;
    tex_bytes_ += t.bytes;
    return textures_.emplace(key, std::move(t)).first->second;
}

void Renderer::evict_textures()
{
    if (tex_bytes_ <= kMaxTexBytes) return;
    std::vector<std::pair<uint64_t, TextureKey>> order;
    for (const auto& [k, t] : textures_) if (t.last_used + 4 < frame_counter_) order.push_back({ t.last_used, k });
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [_, key] : order) {
        if (tex_bytes_ <= (kMaxTexBytes * 3) / 4) break;
        auto it = textures_.find(key);
        if (it == textures_.end()) continue;
        tex_bytes_ -= std::min(tex_bytes_, it->second.bytes);
        const void* view = it->second.view.Get();
        for (auto g = tex_groups_.begin(); g != tex_groups_.end();) g = (g->first.first == view) ? tex_groups_.erase(g) : std::next(g);
        textures_.erase(it);
    }
}

void Renderer::apply_invalidations(uint64_t frame_id, const std::vector<const void*>& dead)
{
    if (frame_id == 0 || frame_id == last_inv_frame_) return;
    last_inv_frame_ = frame_id;
    for (const void* k : dead) {
        static_meshes_.erase(k);
        skinned_meshes_.erase(k);
        shadow_meshes_.erase(k);
    }
}

const StaticMesh* Renderer::get_static_mesh(const render::StaticMeshCmd& m)
{
    if (!m.mesh_key || !m.src_vertex || !m.src_normal || m.vertex_num < 3) {
        return nullptr;
    }
    if (auto it = static_meshes_.find(m.mesh_key); it != static_meshes_.end()) {
        const auto& c = it->second;
        if (c.src_vertex == m.src_vertex && c.src_normal == m.src_normal && c.src_color == m.src_color
            && c.src_st == m.src_st && c.src_vertex_num == m.vertex_num && c.src_model_type == m.model_type
            && c.src_vertex_scale == m.vertex_scale && c.QuadRevision == m.QuadRevision) {
            return &c;
        }
        static_meshes_.erase(it);
    }
    std::vector<render::StaticVertex> tris;
    tris.reserve(static_cast<size_t>(m.vertex_num) * 3);
    StaticMesh c;
    if (!render::build_static_tris(m.src_vertex, m.src_normal, m.src_color, m.src_st, m.vertex_num, m.model_type, m.vertex_scale,
            tris, c.uv_unit_u, c.uv_unit_v) || tris.empty()) {
        return nullptr;
    }
    c.vbo = upload_buffer(tris.data(), tris.size() * sizeof(render::StaticVertex), wgpu::BufferUsage::Vertex);
    c.vertex_count = static_cast<uint32_t>(tris.size());
    c.src_vertex = m.src_vertex; c.src_normal = m.src_normal; c.src_color = m.src_color; c.src_st = m.src_st;
    c.src_vertex_num = m.vertex_num; c.src_model_type = m.model_type; c.src_vertex_scale = m.vertex_scale;
    c.QuadRevision = m.QuadRevision;
    return &static_meshes_.emplace(m.mesh_key, std::move(c)).first->second;
}

SkinnedMesh* Renderer::get_skinned_mesh(const render::SkinnedMeshCmd& m)
{
    if (!m.mesh_key) {
        return nullptr;
    }
    if (auto it = skinned_meshes_.find(m.mesh_key); it != skinned_meshes_.end()) {
        auto& c = it->second;
        if (c.src_cs_bone_data == m.src_cs_bone_data && c.src_cs_bone_size == m.src_cs_bone_size
            && c.src_vertex_num == m.vertex_num && c.src_offset_num == m.offset_num && c.src_bone_flag == m.bone_flag) {
            return &c;
        }
        skinned_meshes_.erase(it);
    }
    std::vector<render::SkinInfluenceGpu> infs;
    std::vector<render::SkinnedVertMetaGpu> verts;
    std::vector<uint32_t> indices;
    if (!render::parse_skinned_cs_bone_data(m, infs, verts, indices)) return nullptr;
    SkinnedMesh c;
    c.inf = upload_buffer(infs.data(), infs.size() * sizeof(render::SkinInfluenceGpu), wgpu::BufferUsage::Storage);
    c.vert = upload_buffer(verts.data(), verts.size() * sizeof(render::SkinnedVertMetaGpu), wgpu::BufferUsage::Storage);
    c.ibo = upload_buffer(indices.data(), indices.size() * sizeof(uint32_t), wgpu::BufferUsage::Index);
    if (!c.inf || !c.vert || !c.ibo) return nullptr;
    c.index_count = static_cast<uint32_t>(indices.size());
    render::Skin_UV_Range(verts, c.uv_unit_u, c.uv_unit_v);
    c.src_cs_bone_data = m.src_cs_bone_data; c.src_cs_bone_size = m.src_cs_bone_size;
    c.src_vertex_num = m.vertex_num; c.src_offset_num = m.offset_num; c.src_bone_flag = m.bone_flag;
    return &skinned_meshes_.emplace(m.mesh_key, std::move(c)).first->second;
}

const ShadowMesh* Renderer::get_shadow_mesh(const render::ShadowVolumeCmd& s)
{
    if (!s.mesh_key) {
        return nullptr;
    }
    if (auto it = shadow_meshes_.find(s.mesh_key); it != shadow_meshes_.end()) {
        const auto& c = it->second;
        if (c.src_cs_bone_data == s.src_cs_bone_data && c.src_cs_bone_size == s.src_cs_bone_size && c.src_normal_count == s.normal_count) return &c;
        shadow_meshes_.erase(it);
    }
    ShadowMesh parsed;
    if (!render::parse_shadow_cs_bone_data(s, parsed)) return nullptr;
    parsed.src_cs_bone_data = s.src_cs_bone_data; parsed.src_cs_bone_size = s.src_cs_bone_size; parsed.src_normal_count = s.normal_count;
    return &shadow_meshes_.emplace(s.mesh_key, std::move(parsed)).first->second;
}

void Renderer::fullscreen(const wgpu::TextureView& target, uint32_t w, uint32_t h, bool load, const wgpu::RenderPipeline& pipe,
    const wgpu::BindGroup& group0, const void* pc, size_t pc_bytes, const Rect* scissor)
{
    uint32_t off = pc ? push(pc, pc_bytes) : 0;
    if (off == UINT32_MAX) return;
    wgpu::RenderPassColorAttachment ca;
    ca.view = target;
    ca.loadOp = load ? wgpu::LoadOp::Load : wgpu::LoadOp::Clear;
    ca.storeOp = wgpu::StoreOp::Store;
    ca.clearValue = { 0, 0, 0, 1 };
    wgpu::RenderPassDescriptor rp;
    rp.colorAttachmentCount = 1;
    rp.colorAttachments = &ca;
    wgpu::RenderPassEncoder p = enc_.BeginRenderPass(&rp);
    p.SetViewport(0, 0, static_cast<float>(w), static_cast<float>(h), 0, 1);
    if (scissor) p.SetScissorRect(scissor->x, scissor->y, scissor->w, scissor->h);
    p.SetPipeline(pipe);
    if (group0) p.SetBindGroup(0, group0);
    if (pc) p.SetBindGroup(1, push_group_, 1, &off);
    p.Draw(3, 1, 0, 0);
    p.End();
}

void Renderer::copy_scene_to(const Target& dst)
{
    wgpu::TexelCopyTextureInfo s, d;
    s.texture = scene_color_.tex;
    d.texture = dst.tex;
    wgpu::Extent3D size { scene_w_, scene_h_, 1 };
    enc_.CopyTextureToTexture(&s, &d, &size);
}

void Renderer::picture_rect(uint32_t cw, uint32_t ch, bool fixed_aspect, float target_aspect, const host::RenderSettings& s, float out[4]) const
{
    if (!cw || !ch) { out[0] = out[1] = 0; out[2] = out[3] = 1; return; }
    float win_a = static_cast<float>(cw) / ch;
    float want_a = std::clamp(win_a, 4.0f / 3.0f, 4.0f); // (the game's own limits: ps2::active_aspect)
    if (fixed_aspect) want_a = (target_aspect > 0.01f) ? target_aspect : (4.0f / 3.0f);
    else if (s.aspect_mode == host::AspectMode::Ratio16x9) want_a = 16.0f / 9.0f;
    else if (s.aspect_mode == host::AspectMode::Ratio4x3) want_a = 4.0f / 3.0f;
    if (std::fabs(win_a - want_a) < 0.005f) { out[0] = out[1] = 0; out[2] = out[3] = 1; return; }
    if (win_a > want_a) { float w = want_a / win_a; out[0] = 0.5f * (1 - w); out[1] = 0; out[2] = w; out[3] = 1; }
    else { float h = win_a / want_a; out[0] = 0; out[1] = 0.5f * (1 - h); out[2] = 1; out[3] = h; }
}

void Renderer::ambient_pass(const wgpu::TextureView& src, const host::RenderSettings& s)
{
    auto step = [&](const Target& dst, const wgpu::RenderPipeline& pipe, const wgpu::TextureView& v0, render::AmbientPush pc) {
        fullscreen(dst.view, kAmbW, kAmbH, false, pipe, tex_group(v0, linear_clamp_), &pc, sizeof pc);
    };
    step(amb_down_, pipe_amb_down_, src, { { 1.0f / kAmbW, 1.0f / kAmbH }, 0.0f, 1.25f });
    for (int i = 0; i < 2; i++) {
        float rad = s.ambient_blur * (i == 0 ? 1.2f : 2.0f);
        step(amb_ping_, pipe_amb_blur_, amb_down_.view, { { 1.0f / kAmbW, 0.0f }, rad, 0.0f });
        step(amb_down_, pipe_amb_blur_, amb_ping_.view, { { 0.0f, 1.0f / kAmbH }, rad, 0.0f });
    }
}

void Renderer::present_pass(const wgpu::TextureView& canvas, uint32_t cw, uint32_t ch, const wgpu::TextureView& src, uint32_t sw, uint32_t sh,
    bool fixed_aspect, float target_aspect, const host::RenderSettings& s)
{
    float rect[4];
    picture_rect(cw, ch, fixed_aspect, target_aspect, s, rect);
    if ((rect[2] < 0.999f || rect[3] < 0.999f) && s.fixed_aspect_backdrop == host::FixedAspectBackdrop::AmbientMode) ambient_pass(src, s);
    render::PresentPush pc { { rect[0], rect[1], rect[2], rect[3] }, { static_cast<float>(sw), static_cast<float>(sh) },
        { cw * rect[2], ch * rect[3] }, static_cast<int32_t>(s.upscale_filter),
        static_cast<int32_t>(s.fixed_aspect_backdrop), s.ps2_anti_flicker ? 1.0f : 0.0f, s.ambient_brightness };
    const wgpu::TextureView views[2] = { src, amb_down_.view };
    const wgpu::Sampler samps[2] = { linear_clamp_, linear_clamp_ };
    fullscreen(canvas, cw, ch, false, pipe_present_, tex_group_n(bgl_tex_[1], views, samps, 2), &pc, sizeof pc);
}

void Renderer::resolve_depth()
{
    wgpu::RenderPassDepthStencilAttachment da;
    da.view = depth_1x_.view;
    da.depthLoadOp = wgpu::LoadOp::Clear;
    da.depthStoreOp = wgpu::StoreOp::Store;
    da.depthClearValue = 0.0f;
    da.stencilLoadOp = wgpu::LoadOp::Clear;
    da.stencilStoreOp = wgpu::StoreOp::Discard;
    wgpu::RenderPassDescriptor rp;
    rp.depthStencilAttachment = &da;
    wgpu::RenderPassEncoder p = enc_.BeginRenderPass(&rp);
    wgpu::BindGroupEntry e {};
    e.binding = 0;
    e.textureView = depth_ms_view_;
    wgpu::BindGroupDescriptor d;
    d.layout = pipe_depth_resolve_.GetBindGroupLayout(0);
    d.entryCount = 1;
    d.entries = &e;
    p.SetPipeline(pipe_depth_resolve_);
    p.SetBindGroup(0, device_.CreateBindGroup(&d));
    p.Draw(3, 1, 0, 0);
    p.End();
}

void Renderer::dof_pass(const render::DofPush& pc)
{
    if (pc.Mode == host::DofMode::Off) {
        return;
    }
    const bool painterly = pc.Mode == host::DofMode::Painterly;
    if (!painterly) {
        copy_scene_to(scene_copy_);
    }
    if (samples_ > 1) resolve_depth();
    uint32_t hw = dof_coc_.w, hh = dof_coc_.h;
    auto pass = [&](const Target& dst, uint32_t w, uint32_t h, const wgpu::RenderPipeline& pipe, const wgpu::TextureView& c0, const wgpu::TextureView& b2, bool load) {
        const wgpu::TextureView views[3] = { c0, depth_only_view_, b2 };
        const wgpu::Sampler samps[3] = { linear_clamp_, nearest_clamp_, linear_clamp_ };
        fullscreen(dst.view, w, h, load, pipe, tex_group_n(bgl_dof_, views, samps, 3), &pc, sizeof pc);
    };
    const auto& source = painterly ? scene_color_.view : scene_copy_.view;
    pass(dof_coc_, hw, hh, pipe_dof_coc_, source, source, false);
    pass(dof_bokeh_, hw, hh, pipe_dof_bokeh_, dof_coc_.view, dof_coc_.view, false);
    pass(scene_color_, scene_w_, scene_h_, painterly ? pipe_dof_paint_ : pipe_dof_comp_, painterly ? dof_bokeh_.view : source, dof_bokeh_.view, true);
}

void Renderer::post_fx_pass(const render::PostFxCmd& fx, int ps2_w, int ps2_h)
{
    if (fx.kind == PC_VK_POSTFX_SCENE_COPY) {
        copy_scene_to(scene_copy_);
        return;
    }
    Rect sc = fx_scissor(fx.scissor, ps2_w, ps2_h, scene_w_, scene_h_);
    if (!sc.w || !sc.h) return;
    // SetReflex blends the last tick's picture: the feedback runs once a tick at any frame rate.
    const bool feedback = fx.kind == PC_VK_POSTFX_REFLEX && fx.page != 0;
    if (feedback) {
        prev_scene_wanted_ = scene_frames_;
    }
    const bool use_prev = feedback && prev_scene_valid_;
    if (!use_prev) {
        copy_scene_to(scene_copy_);
    }
    const auto& pipe = fx.kind == PC_VK_POSTFX_REFLEX ? pipe_post_reflex_[render::Reflex_Blend(fx)] : pipe_post_invert_;
    const auto pc = render::Post_Parameters(fx);
    fullscreen(scene_color_.view, scene_w_, scene_h_, true, pipe, tex_group(use_prev ? prev_scene_.view : scene_copy_.view, linear_clamp_), &pc, sizeof pc, &sc);
}

void Renderer::noise_batch(const render::RenderFrame& curr, size_t first, size_t count)
{
    copy_scene_to(scene_copy_);
    wgpu::RenderPassColorAttachment ca;
    ca.view = scene_color_.view;
    ca.loadOp = wgpu::LoadOp::Load;
    ca.storeOp = wgpu::StoreOp::Store;
    wgpu::RenderPassDescriptor rp;
    rp.colorAttachmentCount = 1;
    rp.colorAttachments = &ca;
    wgpu::RenderPassEncoder p = enc_.BeginRenderPass(&rp);
    p.SetViewport(0, 0, static_cast<float>(scene_w_), static_cast<float>(scene_h_), 0, 1);
    p.SetPipeline(pipe_post_noise_);
    p.SetBindGroup(0, tex_group(scene_copy_.view, linear_clamp_));
    // A new noise pattern each tick under the dynamic timestep; each frame drawn with it off.
    const float seed = static_cast<float>((ps2::timestep_dynamic_enabled() ? curr.tick_id : static_cast<uint32_t>(frame_counter_)) & 0xFFFFu);
    for (size_t k = 0; k < count; k++) {
        const auto& fx = curr.post_fx[curr.commands[first + k].index];
        Rect sc = fx_scissor(fx.scissor, curr.screen_w, curr.screen_h, scene_w_, scene_h_);
        if (!sc.w || !sc.h) continue;
        const auto pc = render::Post_Parameters(fx, seed);
        uint32_t off = push(&pc, sizeof pc);
        if (off == UINT32_MAX) break;
        p.SetScissorRect(sc.x, sc.y, sc.w, sc.h);
        p.SetBindGroup(1, push_group_, 1, &off);
        p.Draw(3, 1, 0, 0);
    }
    p.End();
}

void Renderer::record_scene(const render::FramePair& pair, const host::RenderSettings& s)
{
    const render::RenderFrame& curr = *pair.curr;
    apply_invalidations(curr.frame_id, curr.invalidated_meshes);
    scene_frames_++;
    if (curr.tick_id != seen_tick_id_) {
        seen_tick_id_ = curr.tick_id;
        if (tick_scene_kept_ && kept_tick_id_ != curr.tick_id) {
            std::swap(prev_scene_, tick_scene_);
            tex_groups_.clear(); // (the two targets' views swapped roles)
            prev_scene_valid_ = true;
            tick_scene_kept_ = false;
        }
        else if (!tick_scene_kept_) {
            prev_scene_valid_ = false;
        }
    }
    render::build_interp_context(pair.prev.get(), curr, 1.0f, false, ictx_);

    // Meshes and textures first (their uploads are queue writes, ahead of the frame's commands).
    std::vector<const StaticMesh*> st_mesh(curr.static_meshes.size(), nullptr);
    std::vector<SkinnedMesh*> sk_mesh(curr.skinned_meshes.size(), nullptr);
    std::vector<const Tex*> st_tex(curr.static_meshes.size(), &white_), sk_tex(curr.skinned_meshes.size(), &white_), dyn_tex(curr.dynamic_prims.size(), &white_);
    for (size_t i = 0; i < curr.static_meshes.size(); i++) {
        const auto& m = curr.static_meshes[i];
        if (!m.dynamic_verts) st_mesh[i] = get_static_mesh(m);
        if (m.mat.Textured() && m.mat.fb_sample == 0) st_tex[i] = &get_texture(m.mat);
    }
    for (size_t i = 0; i < curr.skinned_meshes.size(); i++) {
        const auto& m = curr.skinned_meshes[i];
        sk_mesh[i] = get_skinned_mesh(m);
        if (m.mat.Textured() && m.mat.fb_sample == 0) sk_tex[i] = &get_texture(m.mat);
    }
    for (size_t i = 0; i < curr.dynamic_prims.size(); i++) {
        const auto& d = curr.dynamic_prims[i];
        if (d.mat.Textured() && d.mat.fb_sample == 0) dyn_tex[i] = &get_texture(d.mat);
    }

    const uint32_t dyn_off = curr.dynamic_verts.empty() ? UINT32_MAX
        : stream_.alloc(curr.dynamic_verts.data(), curr.dynamic_verts.size() * sizeof(render::StaticVertex), 16);
    const uint32_t ui_off = curr.ui_verts.empty() ? UINT32_MAX
        : stream_.alloc(curr.ui_verts.data(), curr.ui_verts.size() * sizeof(render::UiVertex), 16);

    struct Bound {
        const void* pipe = nullptr;
        Rect sc { UINT32_MAX, 0, 0, 0 };
        uint64_t vbo_off = UINT64_MAX;
        // Groups 0 and 1 as last set (null: set per draw). Group 0 is the mesh's (set each draw, with
        // its offsets), the UI's texture, or the shadows' empty group; group 1 the mesh's texture or
        // the push block (set each draw).
        const void* g0 = nullptr;
        const void* g1 = nullptr;
    } bound;
    bool in_scene = false;
    bool needs_restore = false; // (MSAA: a pass drew on the resolved picture; the samples are behind it)
    auto bind_pipe = [&](const wgpu::RenderPipeline& p) { if (bound.pipe != p.Get()) { pass_.SetPipeline(p); bound.pipe = p.Get(); } };
    auto set_scissor = [&](const Rect& r) { if (bound.sc != r) { pass_.SetScissorRect(r.x, r.y, r.w, r.h); bound.sc = r; } };
    auto bind_stream_vbo = [&](uint64_t off) { if (bound.vbo_off != off) { pass_.SetVertexBuffer(0, stream_.buf, off); bound.vbo_off = off; } };
    auto begin_scene = [&](bool clear) {
        if (in_scene) return;
        bool restore = !clear && needs_restore && samples_ > 1;
        if (restore) copy_scene_to(scene_copy_);
        wgpu::RenderPassColorAttachment ca;
        ca.view = samples_ > 1 ? scene_msaa_.view : scene_color_.view;
        if (samples_ > 1) ca.resolveTarget = scene_color_.view;
        ca.loadOp = clear ? wgpu::LoadOp::Clear : wgpu::LoadOp::Load;
        ca.storeOp = wgpu::StoreOp::Store;
        ca.clearValue = { (curr.clear_rgba & 0xFFu) / 255.0, ((curr.clear_rgba >> 8) & 0xFFu) / 255.0, ((curr.clear_rgba >> 16) & 0xFFu) / 255.0, 1.0 };
        wgpu::RenderPassDepthStencilAttachment da;
        da.view = depth_.view;
        da.depthLoadOp = clear ? wgpu::LoadOp::Clear : wgpu::LoadOp::Load;
        da.depthStoreOp = wgpu::StoreOp::Store;
        da.depthClearValue = 0.0f;
        da.stencilLoadOp = clear ? wgpu::LoadOp::Clear : wgpu::LoadOp::Load;
        da.stencilStoreOp = wgpu::StoreOp::Store;
        da.stencilClearValue = 0;
        wgpu::RenderPassDescriptor rp;
        rp.colorAttachmentCount = 1;
        rp.colorAttachments = &ca;
        rp.depthStencilAttachment = &da;
        pass_ = enc_.BeginRenderPass(&rp);
        pass_.SetViewport(0, 0, static_cast<float>(scene_w_), static_cast<float>(scene_h_), 0, 1);
        pass_samples_ = samples_;
        in_scene = true;
        bound = {};
        if (restore) {
            // (the picture back into the samples: the reflex shader as a copy, as vk_renderer.cpp's)
            render::PostPush pc { { 0.5f, 0.5f, 0.5f, 1.0f }, { 0.5f, 0.5f, 1.0f, 1.0f }, { 0.0f, 1.0f, 0.0f, 0.0f } };
            uint32_t off = push(&pc, sizeof pc);
            if (off != UINT32_MAX) {
                pass_.SetScissorRect(0, 0, scene_w_, scene_h_);
                pass_.SetPipeline(pipe_restore4_);
                pass_.SetBindGroup(0, tex_group(scene_copy_.view, nearest_clamp_));
                pass_.SetBindGroup(1, push_group_, 1, &off);
                pass_.Draw(3, 1, 0, 0);
            }
            needs_restore = false;
        }
    };
    auto end_scene = [&]() { if (in_scene) { pass_.End(); pass_ = nullptr; in_scene = false; bound = {}; } };

    // UI mods' pictures (after the scene): their own passes, where scissors map the screen's
    // rectangle the picture shows (pic_frame) onto the picture, and draws are remapped onto it in
    // clip space (WebGPU's viewports stay inside the target, unlike vk_renderer.cpp's).
    const render::ScissorRect* pic_frame = nullptr;
    uint32_t pic_size = 0;
    float pic_dst[2] = { 0, 0 }; // (the whole screen's size at the picture's scale: the UI's dstSize)
    const render::Mat4* mvp_pre = nullptr;
    uint32_t ui_base = ui_off;
    auto scene_sc = [&](const render::ScissorRect& r) -> Rect {
        if (!pic_frame) return map_scissor(r, curr.screen_w, curr.screen_h, scene_w_, scene_h_);
        const render::ScissorRect& m = *pic_frame;
        const float t = static_cast<float>(pic_size);
        float kx = t / std::max(1, m.x1 - m.x0), ky = t / std::max(1, m.y1 - m.y0);
        int x0 = std::clamp(static_cast<int>((r.x0 - m.x0) * kx), 0, static_cast<int>(pic_size));
        int y0 = std::clamp(static_cast<int>((r.y0 - m.y0) * ky), 0, static_cast<int>(pic_size));
        int x1 = std::clamp(static_cast<int>((r.x1 - m.x0) * kx + 0.999f), x0, static_cast<int>(pic_size));
        int y1 = std::clamp(static_cast<int>((r.y1 - m.y0) * ky + 0.999f), y0, static_cast<int>(pic_size));
        return { static_cast<uint32_t>(x0), static_cast<uint32_t>(y0), static_cast<uint32_t>(x1 - x0), static_cast<uint32_t>(y1 - y0) };
    };
    // Clip space: the screen's rectangle m onto the whole target (x' = sx x + tx w, as y).
    auto pic_remap = [&](const render::ScissorRect& m) {
        float sw = static_cast<float>(std::max(1, curr.screen_w)), sh = static_cast<float>(std::max(1, curr.screen_h));
        float w = static_cast<float>(std::max(1, m.x1 - m.x0)), h = static_cast<float>(std::max(1, m.y1 - m.y0));
        render::Mat4 r {};
        r[0] = sw / w; r[5] = sh / h; r[10] = 1.0f; r[15] = 1.0f;
        r[12] = (sw - 2.0f * m.x0) / w - 1.0f;
        r[13] = (sh - 2.0f * m.y0) / h - 1.0f;
        return r;
    };
    // A picture's pass: cleared colour and depth, the whole target.
    auto begin_pic = [&](const Target& color, const Target& depth) {
        end_scene();
        wgpu::RenderPassColorAttachment ca;
        ca.view = color.view;
        ca.loadOp = wgpu::LoadOp::Clear;
        ca.storeOp = wgpu::StoreOp::Store;
        ca.clearValue = { 0, 0, 0, 0 };
        wgpu::RenderPassDepthStencilAttachment da;
        da.view = depth.view;
        da.depthLoadOp = wgpu::LoadOp::Clear;
        da.depthStoreOp = wgpu::StoreOp::Discard;
        da.depthClearValue = 0.0f;
        da.stencilLoadOp = wgpu::LoadOp::Clear;
        da.stencilStoreOp = wgpu::StoreOp::Discard;
        da.stencilClearValue = 0;
        wgpu::RenderPassDescriptor rp;
        rp.colorAttachmentCount = 1;
        rp.colorAttachments = &ca;
        rp.depthStencilAttachment = &da;
        pass_ = enc_.BeginRenderPass(&rp);
        pass_.SetViewport(0, 0, static_cast<float>(color.w), static_cast<float>(color.h), 0, 1);
        pass_samples_ = 1;
        in_scene = true; // (begin_scene leaves it open; end_scene ends it)
        bound = {};
    };

    begin_scene(true);

    bool shadows_accumulated = false;
    int batch_shadow_alpha = 0;
    auto flush_shadows = [&](int alpha, const render::ScissorRect* opt_sc = nullptr) {
        if (!shadows_accumulated || s.lighting_shadows == host::LightingQuality::Off) {
            return;
        }
        begin_scene(false);
        set_scissor(opt_sc ? fx_scissor(*opt_sc, curr.screen_w, curr.screen_h, scene_w_, scene_h_) : Rect { 0, 0, scene_w_, scene_h_ });
        bind_pipe(pass_samples_ > 1 ? pipe_shadow_comp4_ : pipe_shadow_comp_);
        const auto tint = render::Shadow_Tint(alpha, false);
        uint32_t off = push(&tint, sizeof(tint));
        if (off != UINT32_MAX) {
            if (bound.g0 != empty_group_.Get()) { pass_.SetBindGroup(0, empty_group_); bound.g0 = empty_group_.Get(); }
            pass_.SetBindGroup(1, push_group_, 1, &off);
            bound.g1 = nullptr;
            pass_.Draw(3, 1, 0, 0);
        }
        shadows_accumulated = false;
        batch_shadow_alpha = 0;
    };

    auto draw_3d_mesh = [&](
        SkinnedMesh* skin, uint32_t bone_offset, const render::Mat4& mvp, const render::MeshCmd& mesh,
        const Tex* texture, uint32_t extra_flags, bool unit_u, bool unit_v, auto&& emit_geometry
    ) {
        const auto& mat = mesh.mat;
        const auto state = render::Decode_Draw(mat);
        DrawUniforms uniforms {};
        uniforms.Mvp = mvp;
        uniforms.LightNormal = mesh.light_normal;
        uniforms.LightColor = mesh.light_color;
        std::copy_n(mesh.fog, 4, uniforms.FogParams);
        render::Unpack_RGB(mesh.fog_color, uniforms.FogColor);
        uniforms.FogColor[3] = mat.Uses_Fog() ? 1.0f : 0.0f;
        uniforms.Viewport[0] = static_cast<float>(scene_w_);
        uniforms.Viewport[1] = static_cast<float>(scene_h_);
        auto& material = uniforms.Material;
        material = render::Mesh_Parameters(mat, state.TestAlpha, state.Fixed);
        material.TextureSize[0] = static_cast<float>(mat.fb_sample ? scene_w_ : texture->w);
        material.TextureSize[1] = static_cast<float>(mat.fb_sample ? scene_h_ : texture->h);
        material.FixedAlpha = state.Alpha;
        const uint32_t flags = extra_flags | material.Flags;

        if (mat.fb_sample == 3u) prev_scene_wanted_ = scene_frames_;
        const wgpu::TextureView& tv = (mat.fb_sample == 3u && prev_scene_valid_) ? prev_scene_.view
            : (mat.fb_sample != 0u) ? scene_copy_.view : texture->view;
        wgpu::Sampler ts = (mat.fb_sample != 0u) ? linear_clamp_
            : sampler(s.texture_filter, render::Texture_Clamp(mat, unit_u, unit_v), mat.tex1);
        wgpu::BindGroup tg = tex_group(tv, ts);
        set_scissor(scene_sc(mesh.scissor));

        auto one_pass = [&](uint32_t pflags, bool pzw) {
            material.Flags = pflags;
            uint32_t off = stream_.alloc(&uniforms, sizeof(uniforms), kUniformAlign);
            if (off == UINT32_MAX) return;
            uint32_t offs[2] = { off, skin ? bone_offset : 0u };
            pass_.SetBindGroup(0, skin ? skin->group : static_group_, 2, offs);
            bound.g0 = nullptr;
            if (bound.g1 != tg.Get()) { pass_.SetBindGroup(1, tg); bound.g1 = tg.Get(); }
            bind_pipe(draw_pipelines_[pass_samples_ > 1][state.Blend][mat.Tests_Depth()][pzw].Mesh[skin != nullptr]);
            emit_geometry();
        };
        one_pass(flags, state.WriteDepth);
        if (state.ColorPass) {
            one_pass(flags | state.Color_Flags(), false);
        }
    };

    auto draw_dyn = [&](const render::DynamicPrimCmd& dp, uint32_t index) {
        const Tex* tex = dyn_tex[index];
        if (dp.mat.fb_sample == 3u) prev_scene_wanted_ = scene_frames_;
        const wgpu::TextureView& tv = (dp.mat.fb_sample == 3u && prev_scene_valid_) ? prev_scene_.view
            : (dp.mat.fb_sample != 0u) ? scene_copy_.view : tex->view;
        wgpu::Sampler ts = (dp.mat.fb_sample != 0u) ? linear_clamp_ : ui_sampler(dp.mat.clamp, s.upscale_filter == host::UpscaleFilter::Nearest);
        wgpu::BindGroup tg = tex_group(tv, ts);
        const bool z_test = dp.mat.Tests_Depth();
        const auto state = render::Decode_Draw(dp.mat, z_test);
        auto up = render::Ui_Parameters(
            dp.mat, state, dp.mat.fb_sample ? scene_w_ : tex->w, dp.mat.fb_sample ? scene_h_ : tex->h,
            pic_frame ? pic_dst[0] : static_cast<float>(scene_w_), pic_frame ? pic_dst[1] : static_cast<float>(scene_h_), static_cast<int32_t>(s.upscale_filter)
        );
        Rect sc = scene_sc(dp.scissor);
        if (!sc.w || !sc.h) return;
        set_scissor(sc);
        if (bound.g0 != tg.Get()) { pass_.SetBindGroup(0, tg); bound.g0 = tg.Get(); }
        bind_stream_vbo(ui_base + static_cast<uint64_t>(dp.first_vert) * sizeof(render::UiVertex));
        auto draw_ui = [&](const render::UiPush& p, bool pzw) {
            uint32_t off = push(&p, sizeof p);
            if (off == UINT32_MAX) return;
            bind_pipe(draw_pipelines_[pass_samples_ > 1][state.Blend][z_test][pzw].Ui[dp.is_lines]);
            pass_.SetBindGroup(1, push_group_, 1, &off);
            bound.g1 = nullptr;
            pass_.Draw(dp.vert_count, 1, 0, 0);
        };
        draw_ui(up, state.WriteDepth);
        if (state.ColorPass) {
            up.flags |= state.Color_Flags();
            draw_ui(up, false);
        }
    };

    auto draw_static = [&](const render::StaticMeshCmd& m, size_t index) {
        uint64_t voff = 0; uint32_t vcnt = 0; bool uu = false, uv = false;
        const wgpu::Buffer* vbo = nullptr;
        if (m.dynamic_verts) {
            if (dyn_off == UINT32_MAX || !m.dynamic_vert_count) return;
            vbo = &stream_.buf;
            voff = dyn_off + static_cast<uint64_t>(m.dynamic_first_vert) * sizeof(render::StaticVertex);
            vcnt = m.dynamic_vert_count; uu = m.dyn_uv_unit_u; uv = m.dyn_uv_unit_v;
        } else {
            const StaticMesh* cm = st_mesh[index];
            if (!cm || !cm->vertex_count || !cm->vbo) return;
            vbo = &cm->vbo; vcnt = cm->vertex_count; uu = cm->uv_unit_u; uv = cm->uv_unit_v;
        }
        const render::Mat4* cam_vp = ictx_.find_camera_vp(m.camera_id);
        if (!cam_vp) return;
        if (m.mat.fb_sample == 2u && !pic_frame) { end_scene(); copy_scene_to(scene_copy_); }
        begin_scene(false);
        render::Mat4 mvp = render::mul_mat4(*cam_vp, render::Object_Matrix(ictx_, ictx_.prev_static, m));
        if (mvp_pre) mvp = render::mul_mat4(*mvp_pre, mvp);
        draw_3d_mesh(nullptr, 0, mvp, m, st_tex[index], render::Model_Flags(m.model_type), uu, uv, [&] {
            if (vbo == &stream_.buf) bind_stream_vbo(voff);
            else { pass_.SetVertexBuffer(0, *vbo, 0); bound.vbo_off = UINT64_MAX; }
            pass_.Draw(vcnt, 1, 0, 0);
        });
    };
    auto draw_skinned = [&](const render::SkinnedMeshCmd& sk, size_t index) {
        SkinnedMesh* cm = sk_mesh[index];
        const render::Mat4* cam_vp = ictx_.find_camera_vp(sk.camera_id);
        if (!cm || !cm->index_count || !cam_vp) return;
        static constexpr render::Mat4 kIdentity { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
        const render::Mat4* bones = &kIdentity;
        uint32_t bone_cnt = 1;
        if (sk.bone_count && ictx_.enabled) {
            render::resolve_bones(ictx_, sk, curr, interp_bones_);
            bones = interp_bones_.data();
            bone_cnt = static_cast<uint32_t>(interp_bones_.size());
        } else if (sk.bone_count) {
            bones = &curr.bone_pool[sk.bone_first];
            bone_cnt = sk.bone_count;
        }
        bone_cnt = std::min<uint32_t>(bone_cnt, kBoneWindow / sizeof(render::Mat4));
        uint32_t bone_off = stream_.alloc(bones, static_cast<size_t>(bone_cnt) * sizeof(render::Mat4), kUniformAlign);
        if (bone_off == UINT32_MAX) return;
        if (!cm->group || cm->group_gen != stream_.gen) {
            wgpu::BindGroupEntry e[4] {};
            e[0].binding = 0; e[0].buffer = stream_.buf; e[0].size = sizeof(DrawUniforms);
            e[1].binding = 1; e[1].buffer = stream_.buf; e[1].size = kBoneWindow;
            e[2].binding = 2; e[2].buffer = cm->inf;
            e[3].binding = 3; e[3].buffer = cm->vert;
            wgpu::BindGroupDescriptor d;
            d.layout = bgl_mesh_;
            d.entryCount = 4;
            d.entries = e;
            cm->group = device_.CreateBindGroup(&d);
            cm->group_gen = stream_.gen;
        }
        begin_scene(false);
        render::Mat4 mvp = render::mul_mat4(*cam_vp, render::Object_Matrix(ictx_, ictx_.prev_skinned, sk));
        if (mvp_pre) mvp = render::mul_mat4(*mvp_pre, mvp);
        draw_3d_mesh(cm, bone_off, mvp, sk, sk_tex[index], render::Skin_Flags(sk.bone_flag),
            cm->uv_unit_u, cm->uv_unit_v, [&] {
                pass_.SetIndexBuffer(cm->ibo, wgpu::IndexFormat::Uint32, 0);
                pass_.DrawIndexed(cm->index_count, 1, 0, 0, 0);
            });
    };

    for (size_t cmd_i = 0; cmd_i < curr.commands.size(); cmd_i++) {
        const auto& dc = curr.commands[cmd_i];
        if (dc.kind == render::CommandKind::StaticMesh) {
            const auto& m = curr.static_meshes[dc.index];
            if (m.head >= 0) continue; // (a portrait's: UI mods only)
            draw_static(m, dc.index);
        }
        else if (dc.kind == render::CommandKind::SkinnedMesh) {
            const auto& sk = curr.skinned_meshes[dc.index];
            if (sk.head >= 0) continue;
            draw_skinned(sk, dc.index);
        }
        else if (dc.kind == render::CommandKind::ShadowVolume) {
            if (s.lighting_shadows == host::LightingQuality::Off) {
                continue;
            }
            const auto& sh = curr.shadow_volumes[dc.index];
            const ShadowMesh* sm = get_shadow_mesh(sh);
            const render::Mat4* cam_vp = ictx_.find_camera_vp(sh.camera_id);
            if (!sm || !cam_vp) continue;
            render::Mat4 lw = render::Object_Matrix(ictx_, ictx_.prev_shadow, sh);
            shadow_verts_.clear();
            render::build_shadow_vertices(*sm, sh.light_normal, render::Reverses_Winding(lw), shadow_verts_);
            if (shadow_verts_.empty()) continue;
            uint32_t voff = stream_.alloc(shadow_verts_.data(), shadow_verts_.size() * sizeof(render::ShadowVolumeVertex), 16);
            const auto sp = render::Shadow_Parameters(render::mul_mat4(*cam_vp, lw), sh);
            uint32_t poff = push(&sp, sizeof sp);
            if (voff == UINT32_MAX || poff == UINT32_MAX) continue;
            begin_scene(false);
            set_scissor(map_scissor(sh.scissor, curr.screen_w, curr.screen_h, scene_w_, scene_h_));
            bind_pipe(pass_samples_ > 1 ? pipe_shadow_vol4_ : pipe_shadow_vol_);
            if (bound.g0 != empty_group_.Get()) { pass_.SetBindGroup(0, empty_group_); bound.g0 = empty_group_.Get(); }
            pass_.SetBindGroup(1, push_group_, 1, &poff);
            bound.g1 = nullptr;
            bind_stream_vbo(voff);
            pass_.Draw(static_cast<uint32_t>(shadow_verts_.size()), 1, 0, 0);
            shadows_accumulated = true;
            batch_shadow_alpha = std::max(batch_shadow_alpha, sh.shadow_alpha);
        }
        else if (dc.kind == render::CommandKind::DynamicPrim) {
            const auto& dp = curr.dynamic_prims[dc.index];
            if (ui_off == UINT32_MAX || !dp.vert_count) continue;
            if (dp.map && curr.map_offscreen) continue;
            if (shadows_accumulated && dp.is_2d) flush_shadows(batch_shadow_alpha);
            if (dp.mat.fb_sample == 2u) { end_scene(); copy_scene_to(scene_copy_); }
            begin_scene(false);
            draw_dyn(dp, dc.index);
        }
        else if (dc.kind == render::CommandKind::PostFx) {
            const auto& fx = curr.post_fx[dc.index];
            if (fx.kind == PC_VK_POSTFX_SHADOW_END) {
                flush_shadows(fx.color > 0 ? static_cast<int>(fx.color) : batch_shadow_alpha, &fx.scissor);
                continue;
            }
            if (shadows_accumulated) {
                flush_shadows(batch_shadow_alpha);
            }
            end_scene();
            if (fx.kind == PC_VK_POSTFX_DOF) {
                dof_pass(render::Build_Dof(curr, cmd_i, s.dof_mode, scene_w_, scene_h_));
            }
            else if (fx.kind == PC_VK_POSTFX_NOISE) {
                const size_t first = cmd_i;
                while (render::Next_Effect(curr, cmd_i, PC_VK_POSTFX_NOISE)) {
                    ++cmd_i;
                }
                noise_batch(curr, first, cmd_i - first + 1);
            }
            else {
                post_fx_pass(fx, curr.screen_w, curr.screen_h);
            }
            if (fx.kind != PC_VK_POSTFX_SCENE_COPY && !(fx.kind == PC_VK_POSTFX_DOF && s.dof_mode == host::DofMode::Off)) {
                needs_restore = true;
            }
        }
    }
    if (shadows_accumulated) flush_shadows(batch_shadow_alpha);
    end_scene();

    // UI mods' portraits: the heads layers' meshes, alone, a slot at a time into head_color_ (each
    // slot's draws fill its square: their scissor is the slot's frame on the screen), copied into
    // the strip; slots not drawn now keep their last picture.
    if (curr.has_heads) {
        using U = wgpu::TextureUsage;
        if (!heads_color_.tex) {
            heads_color_ = make_target(kHeadSize * kHeadSlots, kHeadSize, kColor, U::TextureBinding | U::CopyDst);
            head_color_ = make_target(kHeadSize, kHeadSize, kColor, U::RenderAttachment | U::CopySrc);
            head_depth_ = make_target(kHeadSize, kHeadSize, kDepth, U::RenderAttachment);
        }
        heads_frame_++;
        for (uint32_t slot = 0; slot < kHeadSlots; slot++) {
            bool started = false;
            for (const auto& draw : curr.commands) {
                const auto* mesh = curr.Mesh(draw);
                if (!mesh || mesh->head != static_cast<int>(slot) || mesh->scissor.Empty()) {
                    continue;
                }
                if (!started) {
                    begin_pic(head_color_, head_depth_);
                    pic_size = kHeadSize;
                    started = true;
                }
                const auto remap = pic_remap(mesh->scissor);
                pic_frame = &mesh->scissor;
                mvp_pre = &remap;
                if (draw.kind == render::CommandKind::StaticMesh) {
                    draw_static(curr.static_meshes[draw.index], draw.index);
                }
                else {
                    draw_skinned(curr.skinned_meshes[draw.index], draw.index);
                }
                mvp_pre = nullptr;
            }
            if (!started) {
                continue;
            }
            end_scene();
            pic_frame = nullptr;
            wgpu::TexelCopyTextureInfo src, dst;
            src.texture = head_color_.tex;
            dst.texture = heads_color_.tex;
            dst.origin = { slot * kHeadSize, 0, 0 };
            wgpu::Extent3D ext { kHeadSize, kHeadSize, 1 };
            enc_.CopyTextureToTexture(&src, &dst, &ext);
            g_head_drawn[slot].store(heads_frame_, std::memory_order_relaxed);
        }
        g_heads_frame.store(heads_frame_, std::memory_order_relaxed);
    }

    // UI mods' map picture: the map layer's prims again, alone, into their own square (their
    // vertices remapped onto it: a copy of the frame's UI vertices).
    bool map_now = false;
    if (curr.has_map && ui_off != UINT32_MAX && render::map_wanted()) {
        using U = wgpu::TextureUsage;
        if (!map_color_.tex) {
            map_color_ = make_target(kMapSize, kMapSize, kColor, U::RenderAttachment | U::TextureBinding);
            map_depth_ = make_target(kMapSize, kMapSize, kDepth, U::RenderAttachment);
        }
        const render::ScissorRect& m = curr.map_rect;
        render::Mat4 r = pic_remap(m);
        map_verts_.assign(curr.ui_verts.begin(), curr.ui_verts.end());
        for (const auto& dc : curr.commands) {
            if (dc.kind != render::CommandKind::DynamicPrim) continue;
            const auto& dp = curr.dynamic_prims[dc.index];
            if (!dp.map) continue;
            for (uint32_t k = 0; k < dp.vert_count && dp.first_vert + k < map_verts_.size(); k++) {
                render::UiVertex& v = map_verts_[dp.first_vert + k];
                v.x = r[0] * v.x + r[12];
                v.y = r[5] * v.y + r[13];
            }
        }
        uint32_t off = stream_.alloc(map_verts_.data(), map_verts_.size() * sizeof(render::UiVertex), 16);
        if (off != UINT32_MAX) {
            begin_pic(map_color_, map_depth_);
            pic_frame = &m;
            pic_size = kMapSize;
            pic_dst[0] = curr.screen_w * (static_cast<float>(kMapSize) / std::max(1, m.x1 - m.x0));
            pic_dst[1] = curr.screen_h * (static_cast<float>(kMapSize) / std::max(1, m.y1 - m.y0));
            ui_base = off;
            for (const auto& dc : curr.commands) {
                if (dc.kind != render::CommandKind::DynamicPrim) continue;
                const auto& dp = curr.dynamic_prims[dc.index];
                if (dp.map && dp.vert_count && dp.mat.fb_sample == 0) draw_dyn(dp, dc.index);
            }
            end_scene();
            pic_frame = nullptr;
            ui_base = ui_off;
            map_now = true;
        }
    }
    g_map_drawn.store(map_now, std::memory_order_relaxed);

    // (kept only while something samples the last tick's picture, or did in the last couple of seconds)
    if (!tick_scene_kept_ && scene_frames_ - prev_scene_wanted_ < 120) {
        copy_scene_to(tick_scene_);
        tick_scene_kept_ = true;
        kept_tick_id_ = curr.tick_id;
    }
}

void Renderer::frame(uint32_t cw, uint32_t ch, bool fixed_aspect, const uint32_t* pixels, int pw, int ph, float pixels_aspect)
{
    if (!ready_ || !cw || !ch) return;
    if (cw != canvas_w_ || ch != canvas_h_) {
        wgpu::SurfaceConfiguration cfg;
        cfg.device = device_;
        cfg.format = canvas_format_;
        cfg.usage = wgpu::TextureUsage::RenderAttachment;
        cfg.width = cw;
        cfg.height = ch;
        cfg.alphaMode = wgpu::CompositeAlphaMode::Opaque;
        cfg.presentMode = wgpu::PresentMode::Fifo;
        surface_.Configure(&cfg);
        canvas_w_ = cw;
        canvas_h_ = ch;
    }
    render::FramePair pair;
    if (!pixels) {
        pair = render::acquire_frame_pair();
        if (!pair.curr) return; // (nothing drawn yet: the canvas keeps what it has)
    }
    host::RenderSettings s = host::settings::get();
    frame_counter_++;
    evict_textures();
    if (!ensure_stream()) return;
    stream_.cpu.clear();

    wgpu::SurfaceTexture st;
    surface_.GetCurrentTexture(&st);
    if (!st.texture) return;
    wgpu::TextureView canvas = st.texture.CreateView();
    enc_ = device_.CreateCommandEncoder();

    if (pixels) {
        if (rgba_up_.w != static_cast<uint32_t>(pw) || rgba_up_.h != static_cast<uint32_t>(ph)) {
            rgba_up_ = make_target(pw, ph, kColor, wgpu::TextureUsage::TextureBinding | wgpu::TextureUsage::CopyDst);
        }
        wgpu::TexelCopyTextureInfo dst;
        dst.texture = rgba_up_.tex;
        wgpu::TexelCopyBufferLayout layout;
        layout.bytesPerRow = static_cast<uint32_t>(pw) * 4;
        layout.rowsPerImage = static_cast<uint32_t>(ph);
        wgpu::Extent3D size { static_cast<uint32_t>(pw), static_cast<uint32_t>(ph), 1 };
        queue_.WriteTexture(&dst, pixels, static_cast<size_t>(pw) * ph * 4, &layout, &size);
        present_pass(canvas, cw, ch, rgba_up_.view, pw, ph, true, pixels_aspect, s);
        float r[4];
        picture_rect(cw, ch, true, pixels_aspect, s, r);
        store_rect(r);
    } else {
        float rect[4];
        picture_rect(cw, ch, fixed_aspect, 4.0f / 3.0f, s, rect);
        store_rect(rect);
        uint32_t pw2 = static_cast<uint32_t>(std::round(cw * rect[2]));
        uint32_t ph2 = static_cast<uint32_t>(std::round(ch * rect[3]));
        const auto [rw, rh] = host::settings::Render_Size(s, pw2, ph2, max_dimension_, max_dimension_);
        if (!ensure_scene_targets(rw, rh, s.msaa_samples >= 2 ? 4u : 1u)) { enc_ = nullptr; return; }
        record_scene(pair, s);
        present_pass(canvas, cw, ch, scene_color_.view, scene_w_, scene_h_, fixed_aspect, 4.0f / 3.0f, s);
    }

#ifdef IMOQ_UI_MODS
    // UI mods' windows over the picture (web_overlay.cpp: the game's thread's last frame).
    if (webui::has_frame()) {
        wgpu::RenderPassColorAttachment ca;
        ca.view = canvas;
        ca.loadOp = wgpu::LoadOp::Load;
        ca.storeOp = wgpu::StoreOp::Store;
        wgpu::RenderPassDescriptor rp;
        rp.colorAttachmentCount = 1;
        rp.colorAttachments = &ca;
        wgpu::RenderPassEncoder pe = enc_.BeginRenderPass(&rp);
        webui::render(device_.Get(), queue_.Get(), pe.Get(), static_cast<WGPUTextureFormat>(canvas_format_), map_color_.view.Get(), heads_color_.view.Get(), cw, ch);
        pe.End();
    }
#endif
    stream_.cpu.resize((stream_.cpu.size() + 3) & ~size_t(3));
    if (!stream_.cpu.empty()) queue_.WriteBuffer(stream_.buf, 0, stream_.cpu.data(), stream_.cpu.size());
    wgpu::CommandBuffer cb = enc_.Finish();
    queue_.Submit(1, &cb);
    enc_ = nullptr;
}

} // namespace

bool init(bool canvas_bgra, bool unclipped_depth) { return g_renderer.init(canvas_bgra, unclipped_depth); }
bool ready() { return g_renderer.ready(); }

void last_picture_rect(float out[4])
{
    for (int i = 0; i < 4; i++) {
        uint32_t b = g_rect_bits[i].load(std::memory_order_relaxed);
        std::memcpy(&out[i], &b, 4);
    }
}

bool map_drawn() { return g_map_drawn.load(std::memory_order_relaxed); }
unsigned long long heads_frame() { return g_heads_frame.load(std::memory_order_relaxed); }
unsigned long long head_drawn(int slot) { return slot >= 0 && slot < static_cast<int>(kHeadSlots) ? g_head_drawn[slot].load(std::memory_order_relaxed) : 0; }

void frame(uint32_t canvas_w, uint32_t canvas_h, bool fixed_aspect, const uint32_t* pixels, int pixels_w, int pixels_h, float pixels_aspect)
{
    g_renderer.frame(canvas_w, canvas_h, fixed_aspect, pixels, pixels_w, pixels_h, pixels_aspect);
}

} // namespace wgr
