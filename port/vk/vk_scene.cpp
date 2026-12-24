#include "vk/vk_renderer.h"
#include "vk/shaders/lighting_constants.h"

#include "include/pc_vk_render.h"
#include "ps2/timestep.h"
#include "render/color.h"
#include "render/material.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace vk {

namespace {

void Hdr_Clear(uint32_t rgba, float out[4])
{
    render::Unpack_Linear_RGB(rgba, out);
    const float peak = render::Peak(out);
    if (peak > 0.78f) {
        const float excess = peak - 0.78f;
        const float denominator = std::max(0.22f - 0.957854406f * excess, 1e-6f);
        const float scale = std::min(0.78f + 0.22f * excess / denominator, 6.0f) / peak;
        for (int channel = 0; channel < 3; ++channel) {
            out[channel] *= scale;
        }
    }
    out[3] = 1.0f;
}

bool Modulates_Texture(const render::MaterialState& material)
{
    return material.Textured() && !material.fb_sample && ((material.tex0 >> 34) & 7u) == 1u;
}

bool Opaque_Modulate(const render::MaterialState& material, const CachedTexture& texture, uint8_t vertex_alpha, float opacity = 1.0f)
{
    return vertex_alpha == 128 && texture.MinAlpha == 128 && texture.MaxAlpha == 128
        && material.transparency == opacity && material.camera_opacity == 1.0f && Modulates_Texture(material);
}

bool Tests_Modulated_Alpha(const render::MaterialState& material)
{
    const uint32_t comparison = (material.test >> 1) & 7u;
    return (comparison == 5 || comparison == 6) && Modulates_Texture(material);
}

uint32_t Alpha_Threshold(const render::MaterialState& material)
{
    return ((material.test >> 4) & 0xFFu) + (((material.test >> 1) & 7u) == 6);
}

bool Always_Passes_Alpha_Test(uint32_t reference, const CachedTexture& texture, uint8_t vertex_alpha, float transparency)
{
    const float minimum = (texture.MinAlpha - 1) * (vertex_alpha - 1) * transparency;
    return texture.MinAlpha && texture.MinAlpha == texture.MaxAlpha && reference <= 255 && std::isfinite(minimum) && minimum >= reference * 128u;
}

// MODULATE divides by 128. Allow one step per input for filtering and interpolation.
bool May_Pass_Alpha_Test(uint32_t reference, const CachedTexture& texture, uint8_t vertex_alpha, float transparency)
{
    const float alpha = (texture.MaxAlpha + 1u) * (vertex_alpha + 1u) * transparency;
    return !std::isfinite(alpha) || alpha + 64.0f >= reference * 128u;
}

bool May_Pass_Alpha_Test(const render::DynamicPrimCmd& draw, const render::UiVertex* vertices, const CachedTexture& texture)
{
    const auto& material = draw.mat;
    if (!Tests_Modulated_Alpha(material) || texture.MaxAlpha >= 128) {
        return true;
    }

    const auto alpha = Uniform_Alpha(vertices + draw.first_vert, draw.vert_count);
    return !alpha || May_Pass_Alpha_Test(Alpha_Threshold(material), texture, *alpha, 1.0f);
}

MeshBounds Receiver_Bounds(const MeshBounds& local, const render::Mat4& world)
{
    constexpr float padding = 4.0f;
    MeshBounds box {};
    for (int axis = 0; axis < 3; ++axis) {
        box.Low[axis] = world[12 + axis] - padding;
        box.High[axis] = world[12 + axis] + padding;
        for (int column = 0; column < 3; ++column) {
            const float a = world[column * 4 + axis] * local.Low[column];
            const float b = world[column * 4 + axis] * local.High[column];
            box.Low[axis] += std::min(a, b);
            box.High[axis] += std::max(a, b);
        }
    }
    return box;
}

VkRect2D Picture_Scissor(const render::ScissorRect& rect, const render::ScissorRect& frame, int size, int slot = 0)
{
    const float scale_x = static_cast<float>(size) / std::max(1, frame.x1 - frame.x0);
    const float scale_y = static_cast<float>(size) / std::max(1, frame.y1 - frame.y0);
    const int x0 = std::clamp(static_cast<int>((rect.x0 - frame.x0) * scale_x), 0, size);
    const int y0 = std::clamp(static_cast<int>((rect.y0 - frame.y0) * scale_y), 0, size);
    const int x1 = std::clamp(static_cast<int>((rect.x1 - frame.x0) * scale_x + 0.999f), x0, size);
    const int y1 = std::clamp(static_cast<int>((rect.y1 - frame.y0) * scale_y + 0.999f), y0, size);
    return { { slot * size + x0, y0 }, { static_cast<uint32_t>(x1 - x0), static_cast<uint32_t>(y1 - y0) } };
}

// Screen UI can share the composite pass after the last world draw.
size_t World_End(const render::RenderFrame& frame, host::DofMode mode)
{
    const auto* camera = frame.lighting.Camera;
    if (!camera) {
        return 0;
    }
    using Kind = render::CommandKind;
    for (size_t end = frame.commands.size(); end > 0; --end) {
        const auto& draw = frame.commands[end - 1];
        const auto* mesh = frame.Mesh(draw);
        if ((mesh && mesh->head < 0 && mesh->camera_id == camera)
            || (draw.kind == Kind::ShadowVolume && frame.shadow_volumes[draw.index].camera_id == camera)
            || (draw.kind == Kind::PostFx && mode != host::DofMode::Off && frame.post_fx[draw.index].kind == PC_VK_POSTFX_DOF)) {
            return end;
        }
    }
    return 0;
}

} // namespace

Renderer::SceneReads Renderer::Prepare_Meshes(VkCommandBuffer cmd, uint32_t fi, const render::RenderFrame& curr, bool toon)
{
    resolved_static_.assign(curr.static_meshes.size(), nullptr);
    resolved_skinned_.assign(curr.skinned_meshes.size(), nullptr);
    staged_bones_.assign(curr.skinned_meshes.size(), {});
    mesh_tags_.clear();
    for (const auto& tag : curr.lighting.MeshTags) {
        auto& info = mesh_tags_[tag.Mesh];
        if (tag.Flags & MeshFlag::Actor) {
            info.Flags &= 0xffffu;
        }
        info.Flags |= tag.Flags;
        if (tag.HeadBone >= 0) {
            info.HeadBone = tag.HeadBone;
        }
        if (tag.Flags & MeshFlag::HeadLocal) {
            // Eyes, mouth and cheeks share a pivot. Hair and hats change per-mesh bounds.
            static constexpr render::Lighting::Face head { nullptr, { 6.5f, 1.0f, 0.0f }, { 1.0f / 16.0f, 1.0f / 11.0f, 1.0f / 14.0f }, false };
            info.Face = &head;
        }
    }
    for (const auto& face : curr.lighting.Faces) {
        mesh_tags_[face.Mesh].Face = &face;
    }
    auto toon_actor = [&](const render::MeshCmd& mesh, uint32_t tags) {
        if (!toon || mesh.head >= 0 || mesh.camera_id != curr.lighting.Camera) {
            return false;
        }
        if (!(tags & MeshFlag::Actor)) {
            return false;
        }
        const auto& material = mesh.mat;
        if ((tags & (MeshFlag::FaceHead | MeshFlag::Enemy)) == MeshFlag::FaceHead && !(material.decoded_tex && material.decoded_tex->Surface)) {
            return false;
        }
        if (!material.Tests_Depth() || !material.Writes_Depth()) {
            return false;
        }
        const auto state = render::Decode_Draw(material);
        return state.Blend <= 1 && state.WriteDepth;
    };
    SceneReads reads;
    auto prepare_texture = [&](const render::MaterialState& material, bool actor = false) {
        reads.SamplesScene |= material.fb_sample != 0;
        if (material.Textured() && !material.fb_sample) {
            return &assets_.get_texture(cmd, fi, material, actor);
        }
        return &assets_.white_texture();
    };

    static_tex_.resize(curr.static_meshes.size());
    for (size_t index = 0; index < curr.static_meshes.size(); ++index) {
        const auto& mesh = curr.static_meshes[index];
        const auto tags = Mesh_Lighting(mesh.mesh_key).Flags;
        if (!mesh.dynamic_verts) {
            const bool is_foliage = (tags & MeshFlag::Foliage) != 0u;
            resolved_static_[index] = assets_.get_static_mesh(cmd, fi, mesh, is_foliage);
        }
        static_tex_[index] = prepare_texture(mesh.mat, toon_actor(mesh, tags));
        reads.ReadsCurrent |= mesh.mat.fb_sample == 2u;
    }
    skinned_tex_.resize(curr.skinned_meshes.size());
    for (size_t index = 0; index < curr.skinned_meshes.size(); ++index) {
        const auto& mesh = curr.skinned_meshes[index];
        const auto info = Mesh_Lighting(mesh.mesh_key);
        resolved_skinned_[index] = assets_.get_skinned_mesh(cmd, fi, mesh, info.HeadBone);
        skinned_tex_[index] = prepare_texture(mesh.mat, toon_actor(mesh, info.Flags));
    }
    dyn_tex_.resize(curr.dynamic_prims.size());
    for (size_t index = 0; index < curr.dynamic_prims.size(); ++index) {
        const auto& material = curr.dynamic_prims[index].mat;
        dyn_tex_[index] = prepare_texture(material);
        reads.ReadsCurrent |= material.fb_sample == 2u;
    }

    assets_.Finish_Uploads(cmd, fi);
    return reads;
}

struct Renderer::Scene {
    Renderer& renderer;
    VkCommandBuffer command;
    uint32_t frame_index;
    const render::RenderFrame& frame;
    const host::RenderSettings& settings;

    SceneReads reads;
    StagingSlice dyn_vbo, ui_vbo;
    VkDescriptorSet lighting = VK_NULL_HANDLE, plain = VK_NULL_HANDLE;
    uint32_t lighting_features = 0;
    bool extended = false, toon = false, grass_pending = false;
    bool shadows_accumulated = false, drew_actor_stencil = false;
    int batch_shadow_alpha = 0;
    size_t primed = 0, primed_actors = 0, ui_start = 0;
    uint32_t draws = 0, static_draws = 0, skinned_draws = 0, shadow_draws = 0, ui_draws = 0;

    TargetPass active_pass = PassCount;
    VkClearValue scene_clear[2] {};
    bool uber_done = false, restore_color = false;
    bool ui_since_menu_3d = false, heads_pass = false;
    const void* menu_3d_cam = nullptr;
    render::ScissorRect head_frame {};
    int head_slot = 0;
    VkViewport map_vp {};

    // Reuse the last shadow receiver search for adjacent body parts.
    bool static_receivers = true;
    size_t scanned = 0;
    const void* search_camera = nullptr;
    MeshBounds search {};
    uint32_t search_draws = 0;
    float bottom = 0.0f, top = 0.0f;

    struct BindState {
        VkPipeline pipe = VK_NULL_HANDLE;
        VkRect2D sc { { -1, -1 }, { 0, 0 } };
        VkBuffer vbo = VK_NULL_HANDLE;
        VkDeviceSize vbo_off = UINT64_MAX;
        VkDescriptorSet mesh_tex = VK_NULL_HANDLE, ui_tex = VK_NULL_HANDLE, surface = VK_NULL_HANDLE;
        bool depth_test = false;
        bool depth_write = false;
    } bound;

    enum class CutoutPass { None, First, Second, ActorDepth };

    bool Record()
    {
        const auto& commands = frame.commands;
        Prepare();
        for (size_t index = 0; index < commands.size(); ++index) {
            const auto& draw = commands[index];
            using Kind = render::CommandKind;
            switch (draw.kind) {
            case Kind::StaticMesh:
                Static_Run(index, draw);
                break;
            case Kind::SkinnedMesh:
                Skinned_Run(index, draw);
                break;
            case Kind::ShadowVolume:
                Shadow(index, draw);
                break;
            case Kind::DynamicPrim:
                Primitive(index, draw);
                break;
            case Kind::PostFx:
                Effect(index, frame.post_fx[draw.index]);
                break;
            }
        }
        if (lighting && !uber_done) {
            Finish_Hdr(false);
        }
        End_Scene();
        if (lighting && !renderer.caps_.ModernLighting) {
            return false;
        }

        // Avoid a full frame copy unless a recent draw requested feedback.
        if (!renderer.tick_scene_kept_ && renderer.scene_frames_ - renderer.prev_scene_wanted_ < 120) {
            renderer.Copy_Color(command, renderer.scene_color_1x_.image, renderer.tick_scene_color_.image);
            renderer.tick_scene_kept_ = true;
            renderer.kept_tick_id_ = frame.tick_id;
        }
        if (frame.has_heads) {
            Portraits();
        }
        if (frame.has_map && ui_vbo.buffer && render::map_wanted()) {
            Map();
        }
        auto& stats = renderer.stats_;
        stats.render_w = renderer.scene_w_;
        stats.render_h = renderer.scene_h_;
        stats.msaa_samples = static_cast<int>(renderer.scene_samples_);
        stats.draw_calls = draws;
        stats.static_draws = static_draws;
        stats.skinned_draws = skinned_draws;
        stats.shadow_draws = shadow_draws;
        stats.ui_draws = ui_draws;
        stats.cached_static_meshes = renderer.assets_.cached_static_count();
        stats.cached_skinned_meshes = renderer.assets_.cached_skinned_count();
        stats.cached_textures = renderer.assets_.cached_texture_count();
        stats.tex_vram_bytes = renderer.assets_.texture_vram_bytes();
        return true;
    }

    void Prepare()
    {
        renderer.shadow_receivers_.clear();
        extended = frame.lighting.Field[2] > 9600.0f;
        toon = settings.modern_lighting && settings.actor_shading == host::ActorShading::Toon && renderer.caps_.ModernLighting;
        reads = renderer.Prepare_Meshes(command, frame_index, frame, toon);
        dyn_vbo = Upload(frame.dynamic_verts);
        ui_vbo = Upload(frame.ui_verts);
        lighting = renderer.lighting_state_ ? renderer.Prepare_Lighting(command, frame_index, frame, settings) : VK_NULL_HANDLE;
        if (lighting) {
            lighting_features = Lighting_Features(settings, frame.lighting.Is_Field());
            plain = renderer.get_tex_set(frame_index, renderer.assets_.white_texture().view, renderer.assets_.linear_clamp_sampler());
            ui_start = World_End(frame, settings.dof_mode);
            grass_pending = (settings.lighting_grass || settings.lighting_dust) && frame.lighting.Geometry;
            if (grass_pending) {
                renderer.Dispatch_Grass_Cull(command, frame_index, frame, settings);
            }
        }
        const auto scene_pass = lighting ? renderer.scene_hdr_ : renderer.scene_ldr_;
        const auto framebuffer = lighting ? renderer.fb_scene_hdr_ : renderer.fb_scene_;
        if (lighting) {
            Hdr_Clear(frame.clear_rgba, scene_clear[0].color.float32);
        }
        else {
            render::Unpack_RGB(frame.clear_rgba, scene_clear[0].color.float32);
            scene_clear[0].color.float32[3] = 1.0f;
        }
        const auto& pass = renderer.passes_[scene_pass];
        const bool split = lighting || reads.ReadsCurrent || std::any_of(frame.post_fx.begin(), frame.post_fx.end(), [&](const auto& fx) {
            return Breaks_Scene(fx);
        });
        Begin_Pass(scene_pass, split ? pass.Clear : pass.Single, framebuffer, scene_clear);
    }

    template <typename Vertex>
    StagingSlice Upload(const std::vector<Vertex>& vertices)
    {
        if (vertices.empty()) {
            return {};
        }
        const size_t size = vertices.size() * sizeof(Vertex);
        const auto slice = renderer.staging_.alloc(frame_index, size, 16);
        if (slice.mapped) {
            std::memcpy(slice.mapped, vertices.data(), size);
        }
        return slice;
    }

    bool Breaks_Scene(const render::PostFxCmd& fx)
    {
        if (fx.kind == PC_VK_POSTFX_SCENE_COPY) {
            return reads.SamplesScene;
        }
        return fx.kind != PC_VK_POSTFX_SHADOW_END && (fx.kind != PC_VK_POSTFX_DOF || settings.dof_mode != host::DofMode::Off);
    }

    void Bind_Pipeline(VkPipeline p)
    {
        if (bound.pipe != p) {
            vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
            bound.pipe = p;
        }
    }

    bool Bind_Draw(DrawType type, uint8_t blend, bool test, bool write, uint32_t features, TargetPass pass)
    {
        const auto pipe = renderer.Get_Draw_Pipeline(type, blend, test, write, features, pass);
        if (!pipe) {
            return false;
        }
        const bool changed = pipe != bound.pipe;
        Bind_Pipeline(pipe);
        if (renderer.Dynamic_Depth(features, pass)) {
            if (changed || test != bound.depth_test) {
                vkCmdSetDepthTestEnable(command, test);
                bound.depth_test = test;
            }
            if (changed || write != bound.depth_write) {
                vkCmdSetDepthWriteEnable(command, write);
                bound.depth_write = write;
            }
        }
        return true;
    }

    VkRect2D Scene_Scissor(const render::ScissorRect& rect) const
    {
        const auto width = static_cast<int32_t>(renderer.scene_w_);
        const auto height = static_cast<int32_t>(renderer.scene_h_);
        const float scale_x = static_cast<float>(width) / std::max(1, frame.screen_w);
        const float scale_y = static_cast<float>(height) / std::max(1, frame.screen_h);
        const int32_t x0 = std::clamp(static_cast<int32_t>(std::floor(rect.x0 * scale_x)), 0, width);
        const int32_t y0 = std::clamp(static_cast<int32_t>(std::floor(rect.y0 * scale_y)), 0, height);
        const int32_t x1 = std::clamp(static_cast<int32_t>(std::ceil(rect.x1 * scale_x)), x0, width);
        const int32_t y1 = std::clamp(static_cast<int32_t>(std::ceil(rect.y1 * scale_y)), y0, height);
        return { { x0, y0 }, { static_cast<uint32_t>(x1 - x0), static_cast<uint32_t>(y1 - y0) } };
    }

    VkRect2D Effect_Scissor(const render::ScissorRect& rect) const
    {
        return rect.Empty() ? VkRect2D { {}, { renderer.scene_w_, renderer.scene_h_ } } : Scene_Scissor(rect);
    }

    void Set_Scissor(const VkRect2D& sc)
    {
        if (bound.sc.offset.x != sc.offset.x || bound.sc.offset.y != sc.offset.y
            || bound.sc.extent.width != sc.extent.width || bound.sc.extent.height != sc.extent.height) {
            vkCmdSetScissor(command, 0, 1, &sc);
            bound.sc = sc;
        }
    }

    void Bind_Vertices(VkBuffer buf, VkDeviceSize off)
    {
        if (bound.vbo != buf || bound.vbo_off != off) {
            vkCmdBindVertexBuffers(command, 0, 1, &buf, &off);
            bound.vbo = buf;
            bound.vbo_off = off;
        }
    }

    void Begin_Pass(TargetPass target, VkRenderPass pass, VkFramebuffer destination, const VkClearValue* clears = nullptr)
    {
        const VkRenderPassBeginInfo info {
            VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, pass, destination, { {}, { renderer.scene_w_, renderer.scene_h_ } }, clears ? 2u : 0u, clears
        };
        const VkViewport viewport { 0, 0, static_cast<float>(renderer.scene_w_), static_cast<float>(renderer.scene_h_), 0, 1 };
        vkCmdBeginRenderPass(command, &info, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdSetViewport(command, 0, 1, &viewport);
        active_pass = target;
    }

    void End_Pass()
    {
        if (active_pass == PassCount) {
            return;
        }
        vkCmdEndRenderPass(command);
        if (active_pass == UberUi) {
            renderer.Transition_Scene_Depth(command, false);
        }
        active_pass = PassCount;
        bound = {};
    }

    void End_Scene()
    {
        Flush_Shadows(batch_shadow_alpha);
        End_Pass();
    }

    VkImageView Copy_Scene(bool hdr)
    {
        const auto& source = hdr ? renderer.scene_hdr_1x_ : renderer.scene_color_1x_;
        const auto& copy = hdr ? renderer.scene_hdr_copy_ : renderer.scene_color_copy_;
        renderer.Copy_Color(command, source.image, copy.image);
        return copy.view;
    }

    void Resume_Scene(bool snapshot, bool clear_depth = false)
    {
        if (!snapshot && !clear_depth && active_pass != PassCount && active_pass != UberUi) {
            return;
        }
        End_Pass();
        const bool hdr = lighting && !uber_done;
        const auto target = hdr ? renderer.scene_hdr_ : renderer.scene_ldr_;
        auto& pass = renderer.passes_[target];
        // Post effects write the resolve image. Only these breaks need to reseed MSAA color.
        const bool restore = restore_color && renderer.scene_depth_1x_.image;
        restore_color = false;
        const auto source = snapshot || restore ? Copy_Scene(hdr) : VK_NULL_HANDLE;
        Begin_Pass(target, clear_depth ? pass.ClearDepth : pass.Load, hdr ? renderer.fb_scene_hdr_ : renderer.fb_scene_, clear_depth ? scene_clear : nullptr);
        if (restore) {
            const VkPipelineDepthStencilStateCreateInfo depth { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
            if (renderer.Create_Fullscreen_Pipeline(SH_RESTORE, renderer.pl_post_, pass.Clear, 0, pass.Restore, 0, pass.Samples, &depth) && Bind_Post_Image(source)) {
                Bind_Pipeline(pass.Restore);
                Set_Scissor({ {}, { renderer.scene_w_, renderer.scene_h_ } });
                vkCmdDraw(command, 3, 1, 0, 0);
            }
        }
    }

    void Begin_Mesh(const void* camera_id, bool snapshot = false)
    {
        if (heads_pass) {
            return;
        }
        const bool preview = uber_done && camera_id && camera_id != frame.lighting.Camera
            && (camera_id != menu_3d_cam || ui_since_menu_3d) && (static_draws || skinned_draws);
        if (preview) {
            menu_3d_cam = camera_id;
            ui_since_menu_3d = false;
        }
        Resume_Scene(snapshot, preview);
    }

    void Flush_Shadows(int alpha, const render::ScissorRect* rect = nullptr)
    {
        if (!shadows_accumulated) {
            return;
        }
        Begin_Mesh(frame.lighting.Camera);
        Set_Scissor(rect ? Effect_Scissor(*rect) : VkRect2D { {}, { renderer.scene_w_, renderer.scene_h_ } });
        Bind_Pipeline(renderer.passes_[active_pass].ShadowComposite);
        const auto tint = render::Shadow_Tint(alpha, renderer.passes_[active_pass].Hdr);
        vkCmdPushConstants(command, renderer.pl_post_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(tint), &tint);
        vkCmdDraw(command, 3, 1, 0, 0);
        shadows_accumulated = false;
        batch_shadow_alpha = 0;
        draws++;
    }

    VkImageView Texture_View(const render::MaterialState& material, const CachedTexture& texture)
    {
        if (material.fb_sample == 3u) {
            renderer.prev_scene_wanted_ = renderer.scene_frames_;
            if (renderer.prev_scene_valid_) {
                return renderer.prev_scene_color_.view;
            }
        }
        if (material.fb_sample) {
            return renderer.passes_[active_pass].Hdr ? renderer.scene_hdr_copy_.view : renderer.scene_color_copy_.view;
        }
        return texture.view;
    }

    static uint32_t Fragment_Features(const render::MaterialState& material, bool alpha_test, bool use_fix, bool sharp_effect = false)
    {
        const bool region = (material.clamp & 0xAu) != 0;
        const bool modulate = Modulates_Texture(material) && !region && !use_fix && (!alpha_test || ((material.test >> 1) & 7u) == 5);
        return (alpha_test ? 0u : DrawFeature::NoTest) | (modulate ? DrawFeature::Modulate : 0u) | (modulate && sharp_effect ? DrawFeature::SharpEffect : 0u);
    }

    struct Geometry {
        const CachedStaticMesh* Rigid = nullptr;
        const CachedSkinnedMesh* Skin = nullptr;
        VkBuffer Vertices = VK_NULL_HANDLE;
        VkDeviceSize Offset = 0;
        uint32_t Count = 0;
        uint8_t Alpha = 128;
        bool UnitU = false, UnitV = false;
        StagingSlice Bones {};
        VkDeviceSize BoneBytes = 0;
        uint32_t Flags = 0;
    };

    static void Set_Head(DrawUniforms& uniforms, const Geometry& geometry, const render::Lighting::Face* face)
    {
        if ((uniforms.LightingTags & (MeshFlag::Actor | MeshFlag::Enemy)) != MeshFlag::Actor) {
            return;
        }
        const float* center;
        const float* inverse;
        if (const auto* skin = geometry.Skin) {
            if ((!face && !skin->HasHeadBounds) || skin->HeadBone < 0 || static_cast<size_t>(skin->HeadBone) >= geometry.BoneBytes / sizeof(render::Mat4)) {
                return;
            }
            center = face ? face->Center : skin->HeadCenter;
            inverse = face ? face->InverseExtent : skin->HeadInvExtent;
            uniforms.ActorCenter[3] = static_cast<float>(skin->HeadBone + 1);
        }
        else {
            // Morphs bypass the mesh cache. Keep the face, eyes and mouth on one pivot.
            if (!(uniforms.LightingTags & MeshFlag::FaceHead) || (!face && !geometry.Rigid)) {
                return;
            }
            center = face ? face->Center : geometry.Rigid->LocalCenter;
            inverse = face ? face->InverseExtent : geometry.Rigid->LocalInvExtent;
            uniforms.ActorCenter[3] = face && face->Upright ? -1.0f : 1.0f;
        }
        for (unsigned axis = 0; axis < 3; ++axis) {
            uniforms.ActorCenter[axis] = center[axis];
            uniforms.LightDir[axis][3] = inverse[axis];
        }
    }

    bool Samples_Hdr(const render::MaterialState& material, TargetPass pass) const
    {
        return renderer.passes_[pass].Hdr && (material.fb_sample == 2u || (material.fb_sample == 3u && !renderer.prev_scene_valid_));
    }

    bool Set_Fog(CameraUniforms& view, const render::MeshCmd& mesh, bool water)
    {
        uint32_t color = mesh.fog_color;
        bool enabled = mesh.mat.Uses_Fog();
        std::copy_n(mesh.fog, 4, view.FogParams);
        if (water && !enabled) {
            enabled = renderer.Get_Scene_Fog(view.FogParams, color);
        }
        render::Unpack_RGB(color, view.FogColor);
        // Cutscenes can leave FGE set with both limits pinned to 255.
        return enabled && (view.FogParams[0] < 255.0f || view.FogParams[1] < 255.0f);
    }

    uint32_t Shade_Mesh(
        DrawUniforms& uniforms, CameraUniforms& view, const render::MeshCmd& mesh, const Geometry& geometry, const render::DrawState& state,
        const MeshLighting& info, bool light_mesh
    )
    {
        const auto& material = mesh.mat;
        const auto& scene = frame.lighting;
        const uint32_t tags = info.Flags;
        const bool backdrop = scene.Is_Backdrop(mesh.mesh_key);
        if (extended && backdrop) {
            // Keep the backdrop behind extended terrain.
            for (int index = 2; index < 16; index += 4) {
                uniforms.Mvp[index] *= 0.0625f;
            }
        }
        const bool scene_depth = light_mesh && material.Tests_Depth() && !backdrop;
        const bool water = material.fb_sample == 1u || (tags & MeshFlag::Water);
        const bool signed_blend = state.Blend == 2 || state.Blend == 3;
        const bool fog = settings.lighting_fog != host::LightingQuality::Off;
        const bool actor = (tags & MeshFlag::Actor) != 0u;
        // Translucent vertex colors already carry the layer's shading and opacity.
        const bool painted_layer = actor && state.Blend == 1 && !(geometry.Flags & (DrawFlag::Lit | DrawFlag::NoVertexColor)) && !(tags & MeshFlag::FaceHead);
        const bool relight = scene_depth && state.WriteDepth && state.Blend <= 1 && !material.fb_sample && !water && !painted_layer && !(tags & MeshFlag::FogOnly)
            && (material.Uses_Fog() || scene.Stream || actor);
        const bool projection = scene.Stream && signed_blend && (tags & MeshFlag::FogOnly);
        const bool fog_only = scene_depth && !projection && !relight && material.fb_sample <= 1u && (water || (material.Uses_Fog() && fog));
        const bool fog_enabled = Set_Fog(view, mesh, fog_only && water);
        if (fog_enabled) {
            uniforms.Material.Flags |= DrawFlag::Fog;
        }
        if (Samples_Hdr(material, active_pass)) {
            uniforms.Material.Flags |= DrawFlag::HdrTexture;
        }
        const bool toon_actor = relight && toon && actor;
        if (scene.Stream && (toon_actor || signed_blend)) {
            uniforms.Material.Flags |= DrawFlag::Staged;
        }
        else if (painted_layer || (actor && (state.Blend == 2 || state.Blend == 4))) {
            uniforms.Material.Flags |= DrawFlag::ActorBlend;
        }
        uint32_t features = Fragment_Features(material, state.TestAlpha, state.Fixed);
        if (!relight && !fog_only) {
            return features;
        }
        uniforms.LightingTags = tags | (fog_only ? MeshFlag::FogOnly : 0u) | (water ? MeshFlag::Water : 0u)
            | ((signed_blend || state.Blend == 6) ? MeshFlag::BlendAdd : 0u);
        Set_Head(uniforms, geometry, info.Face);
        if (fog && fog_enabled) {
            features |= DrawFeature::HeightFog;
        }
        if (fog_only) {
            return (fog_enabled || water || (geometry.Flags & DrawFlag::Lit)) ? features | DrawFeature::Lit | DrawFeature::FogOnly : features;
        }
        const bool scenery = !(geometry.Flags & DrawFlag::Lit) && !(tags & (MeshFlag::Actor | MeshFlag::FaceHead | MeshFlag::Banner));
        features |= toon_actor ? DrawFeature::ToonActor | (lighting_features & DrawFeature::Compact) : lighting_features;
        return features | DrawFeature::Lit | (scenery ? DrawFeature::Scenery : 0u);
    }

    void Bind_Mesh_Textures(VkDescriptorSet texture, VkDescriptorSet surface)
    {
        // Rebinding set 0 after a layout change invalidates the higher sets.
        if (bound.mesh_tex == texture && bound.surface == surface) {
            return;
        }
        VkDescriptorSet textures[] = { texture, lighting, surface };
        const uint32_t count = lighting && (!bound.mesh_tex || bound.surface != surface) ? 3u : 1u;
        vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, renderer.pl_mesh_, 1, count, textures, 0, nullptr);
        bound.surface = surface;
        bound.mesh_tex = texture;
        bound.ui_tex = VK_NULL_HANDLE;
    }

    void Draw_Mesh(
        const render::MeshCmd& mesh, const render::Mat4& world, const render::Mat4& mvp, const render::Mat4& camera,
        const CachedTexture& texture, const Geometry& geometry, CutoutPass cutout
    )
    {
        const auto& material = mesh.mat;
        if (material.camera_opacity < 1.0f / 128.0f) {
            return;
        }
        const auto image = Texture_View(material, texture);
        const auto sampler = material.fb_sample ? renderer.assets_.linear_clamp_sampler()
            : renderer.assets_.get_sampler(settings.texture_filter, render::Texture_Clamp(material, geometry.UnitU, geometry.UnitV), material.tex1);
        const auto texture_set = renderer.get_tex_set(frame_index, image, sampler);
        if (!texture_set) {
            return;
        }
        Set_Scissor(heads_pass ? Picture_Scissor(mesh.scissor, head_frame, renderer.head_size(), head_slot)
                               : Scene_Scissor(mesh.scissor));


        auto state = render::Decode_Draw(material);
        const bool test_depth = material.Tests_Depth();
        uint8_t blend = state.Blend;
        bool draw_first = true;
        if ((cutout == CutoutPass::None || cutout == CutoutPass::ActorDepth) && state.ColorPass && material.camera_opacity == 1.0f && Tests_Modulated_Alpha(material)) {
            const uint32_t reference = Alpha_Threshold(material);
            if (geometry.Alpha && Always_Passes_Alpha_Test(reference, texture, geometry.Alpha, material.transparency)) {
                state.TestAlpha = state.ColorPass = false;
            }
            else {
                draw_first = May_Pass_Alpha_Test(reference, texture, geometry.Alpha ? geometry.Alpha : 255, material.transparency);
            }
        }

        DrawUniforms uniforms {};
        uniforms.Mvp = mvp;
        uniforms.World = world;
        uniforms.LightColor = mesh.light_color;
        render::light_rows(mesh.light_normal, uniforms.LightDir);
        CameraUniforms view {};
        view.ViewProj = camera;
        view.Viewport[0] = static_cast<float>(renderer.scene_w_);
        view.Viewport[1] = static_cast<float>(renderer.scene_h_);
        uniforms.Material = render::Mesh_Parameters(material, state.TestAlpha, state.Fixed);
        uniforms.Material.Flags |= geometry.Flags;
        uniforms.Material.Opacity *= material.camera_opacity;
        uniforms.Material.AlphaReference *= material.camera_opacity;
        if (material.fb_sample || !material.Textured()) {
            uniforms.Material.TextureSize[0] = static_cast<float>(material.fb_sample ? renderer.scene_w_ : texture.width);
            uniforms.Material.TextureSize[1] = static_cast<float>(material.fb_sample ? renderer.scene_h_ : texture.height);
        }
        if (state.Fixed) {
            uniforms.Material.FixedAlpha = state.Alpha;
        }

        MeshLighting info {};
        const bool light_mesh = lighting && !heads_pass && mesh.camera_id == frame.lighting.Camera;
        if (light_mesh) {
            info = renderer.Mesh_Lighting(mesh.mesh_key);
            info.Flags = renderer.Lookup_Mesh_Lighting_Tags(info.Flags, mesh.instance_id, geometry.Skin, &world[12], toon);
            if (frame.lighting.Cloud && frame.lighting.Cloud == mesh.mesh_key) {
                renderer.Set_Cloud_Offset(uniforms, frame.lighting, world);
            }
        }
        uint32_t features = Shade_Mesh(uniforms, view, mesh, geometry, state, info, light_mesh);
        const bool relight = (features & (DrawFeature::Lit | DrawFeature::FogOnly)) == DrawFeature::Lit;
        const bool hdr_active = renderer.passes_[active_pass].Hdr;
        if (relight && blend == 1 && !state.Fixed && !state.TestAlpha && Opaque_Modulate(material, texture, geometry.Alpha)) {
            blend = 0;
        }
        VkDescriptorSet surface = bound.mesh_tex ? bound.surface : plain;
        if ((features & DrawFeature::ToonActor) && texture.Surface.view) {
            uniforms.Material.Flags |= DrawFlag::Surface;
            surface = renderer.get_tex_set(frame_index, texture.Surface.view, sampler);
        }
        if (lighting && !surface) {
            return;
        }

        auto pass = [&](bool write_depth, uint8_t mode) {
            if (!renderer.Bind_Mesh(command, frame_index, uniforms, view, geometry.Skin, geometry.Bones, geometry.BoneBytes)) {
                return;
            }
            Bind_Mesh_Textures(texture_set, surface);
            if (!Bind_Draw(geometry.Skin ? DrawType::SkinnedMesh : DrawType::StaticMesh, mode, test_depth, write_depth, features, active_pass)) {
                return;
            }
            if (hdr_active && (features & DrawFeature::ToonActor) && write_depth) {
                const auto strength = static_cast<uint32_t>(material.camera_opacity * kInkMax + 0.5f);
                vkCmdSetStencilReference(command, VK_STENCIL_FACE_FRONT_AND_BACK, strength << kShadowBits);
                drew_actor_stencil |= strength != 0;
            }
            if (geometry.Skin) {
                vkCmdBindIndexBuffer(command, geometry.Skin->ibo.buffer, 0, VK_INDEX_TYPE_UINT32);
                vkCmdDrawIndexed(command, geometry.Skin->index_count, 1, 0, 0, 0);
            }
            else {
                Bind_Vertices(geometry.Vertices, geometry.Offset);
                vkCmdDraw(command, geometry.Count, 1, 0, 0);
            }
            draws++;
            (geometry.Skin ? skinned_draws : static_draws)++;
        };

        // Solid strands write depth. Only the fringe should blend with layers behind it.
        const auto threshold = Alpha_Threshold(material);
        const bool solid_actor = hdr_active && (features & DrawFeature::ToonActor) && geometry.Skin && state.ColorPass && blend == 1 && (features & DrawFeature::Modulate)
            && material.transparency == 1.0f && material.camera_opacity == 1.0f && threshold >= 96 && threshold <= 128;
        if (cutout == CutoutPass::ActorDepth) {
            if (solid_actor && draw_first) {
                features = DrawFeature::CutoutDepth;
                pass(true, 0);
            }
            return;
        }
        if (hdr_active && relight && (info.Flags & MeshFlag::FadingProp) && blend == 1 && !state.Fixed && (!state.TestAlpha || cutout == CutoutPass::First)) {
            // Square background transmittance to soften the last step to opaque in HDR.
            uniforms.Material.Opacity *= 2.0f - material.transparency;
        }
        if (cutout != CutoutPass::None && material.transparency < 1.0f) {
            if (cutout == CutoutPass::First) {
                uniforms.Material.AlphaReference = 1.0f / 255.0f;
                pass(false, blend);
            }
            else {
                // Keep coverage independent of the prop fade so focus stays stable.
                uniforms.Material.Opacity = 1.0f;
                uniforms.Material.AlphaReference = 0.0f;
                features = DrawFeature::CutoutDepth;
                pass(true, 0);
            }
            return;
        }
        // The field's 112/128 cutout includes 127-alpha bark. Blending it leaks bright HDR backgrounds.
        if (cutout == CutoutPass::First && (info.Flags & MeshFlag::BakedField) && threshold >= 112) {
            blend = 0;
        }
        if (draw_first && cutout != CutoutPass::Second) {
            pass(state.WriteDepth, solid_actor ? 0 : blend);
        }
        if (state.ColorPass && cutout != CutoutPass::First) {
            if (relight && !(info.Flags & MeshFlag::Actor) && (cutout == CutoutPass::None || !(info.Flags & MeshFlag::BakedField))) {
                uniforms.LightingTags |= MeshFlag::SoftFringe;
            }
            uniforms.Material.Flags |= state.Color_Flags();
            pass(false, blend);
        }
    }

    void Draw_Static(const render::DrawCommand& draw, CutoutPass cutout = CutoutPass::None)
    {
        const auto& mesh = frame.static_meshes[draw.index];
        const auto* camera = renderer.ictx_.find_camera_vp(mesh.camera_id);
        if (!camera) {
            return;
        }
        Geometry geometry;
        geometry.Flags = render::Model_Flags(mesh.model_type);
        if (mesh.dynamic_verts) {
            static_receivers = false;
            if (!dyn_vbo.buffer || !mesh.dynamic_vert_count) {
                return;
            }
            geometry.Alpha = (mesh.model_type & 0x201u) ? 128 : 0;
            geometry.Vertices = dyn_vbo.buffer;
            geometry.Offset = dyn_vbo.offset + static_cast<VkDeviceSize>(mesh.dynamic_first_vert) * sizeof(render::StaticVertex);
            geometry.Count = mesh.dynamic_vert_count;
            geometry.UnitU = mesh.dyn_uv_unit_u;
            geometry.UnitV = mesh.dyn_uv_unit_v;
        }
        else {
            const auto* cached = renderer.resolved_static_[draw.index];
            if (!cached || !cached->vertex_count) {
                return;
            }
            geometry.Rigid = cached;
            geometry.Alpha = cached->UniformAlpha;
            geometry.Vertices = cached->vbo.buffer;
            geometry.Count = cached->vertex_count;
            geometry.UnitU = cached->uv_unit_u;
            geometry.UnitV = cached->uv_unit_v;
        }
        const auto world = render::Object_Matrix(renderer.ictx_, renderer.ictx_.prev_static, mesh);
        const auto mvp = render::mul_mat4(*camera, world);
        if (geometry.Rigid && !mesh.mat.fb_sample && Outside_View(mvp, *geometry.Rigid)) {
            return;
        }
        Begin_Mesh(mesh.camera_id, mesh.mat.fb_sample == 2u);
        Draw_Mesh(mesh, world, mvp, *camera, *renderer.static_tex_[draw.index], geometry, cutout);
    }

    void Draw_Skinned(const render::DrawCommand& draw, CutoutPass cutout = CutoutPass::None)
    {
        const auto& mesh = frame.skinned_meshes[draw.index];
        const auto* cached = renderer.resolved_skinned_[draw.index];
        const auto* camera = renderer.ictx_.find_camera_vp(mesh.camera_id);
        if (!cached || !cached->index_count || !camera) {
            return;
        }
        Geometry geometry;
        geometry.Skin = cached;
        geometry.Bones = renderer.Stage_Bones(frame_index, frame, draw.index);
        if (!geometry.Bones.mapped) {
            return;
        }
        geometry.BoneBytes = std::max(mesh.bone_count, 1u) * sizeof(render::Mat4);
        geometry.UnitU = cached->uv_unit_u;
        geometry.UnitV = cached->uv_unit_v;
        geometry.Flags = render::Skin_Flags(mesh.bone_flag);
        Begin_Mesh(mesh.camera_id);
        const auto world = render::Object_Matrix(renderer.ictx_, renderer.ictx_.prev_skinned, mesh);
        Draw_Mesh(mesh, world, render::mul_mat4(*camera, world), *camera, *renderer.skinned_tex_[draw.index], geometry, cutout);
    }

    void Draw_Primitive(const render::DynamicPrimCmd& dp, uint32_t index, bool to_map)
    {
        const CachedTexture* tex = renderer.dyn_tex_[index];
        VkImageView tv = Texture_View(dp.mat, *tex);
        const bool replacement = dp.is_2d && (dp.mat.prim & 0x100u) && dp.mat.decoded_tex && dp.mat.decoded_tex->rgba_shared;
        VkSampler ts = dp.mat.fb_sample ? renderer.assets_.linear_clamp_sampler()
            : renderer.assets_.get_ui_sampler(dp.mat.clamp, settings.upscale_filter == host::UpscaleFilter::Nearest, replacement);
        VkDescriptorSet ui_ds = renderer.get_tex_set(frame_index, tv, ts);
        if (!ui_ds) {
            return;
        }
        if (bound.ui_tex != ui_ds) {
            vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, renderer.pl_ui_, 0, 1, &ui_ds, 0, nullptr);
            bound.ui_tex = ui_ds;
            bound.mesh_tex = VK_NULL_HANDLE;
        }

        const bool z_test = dp.mat.Tests_Depth();
        const auto state = render::Decode_Draw(dp.mat, z_test);
        auto up = render::Ui_Parameters(
            dp.mat, state, dp.mat.fb_sample ? renderer.scene_w_ : tex->width, dp.mat.fb_sample ? renderer.scene_h_ : tex->height,
            to_map ? map_vp.width : static_cast<float>(renderer.scene_w_), to_map ? map_vp.height : static_cast<float>(renderer.scene_h_),
            replacement ? 3 : static_cast<int32_t>(settings.upscale_filter)
        );
        if (!dp.mat.fb_sample && dp.mat.Textured()) {
            // Region coordinates are in the original texture's pixels.
            for (uint32_t axis = 0; axis < 2; ++axis) {
                const uint32_t size = dp.mat.Texture_Size(axis);
                if (((dp.mat.clamp >> (axis * 2)) & 3u) == 2 && up.texSize[axis] > size) {
                    const float scale = up.texSize[axis] / size;
                    up.regionClamp[2 * axis] *= scale;
                    up.regionClamp[2 * axis + 1] *= scale;
                }
            }
        }
        if (Samples_Hdr(dp.mat, active_pass)) {
            up.flags |= DrawFlag::HdrTexture;
        }
        VkRect2D sc = to_map ? Picture_Scissor(dp.scissor, frame.map_rect, kMapSize)
                             : Scene_Scissor(dp.scissor);
        if (!sc.extent.width || !sc.extent.height) {
            return;
        }
        Set_Scissor(sc);
        VkDeviceSize off = ui_vbo.offset + static_cast<VkDeviceSize>(dp.first_vert) * sizeof(render::UiVertex);
        Bind_Vertices(ui_vbo.buffer, off);

        const bool draw_first = !state.ColorPass || May_Pass_Alpha_Test(dp, frame.ui_verts.data(), *tex);
        if (!draw_first) {
            up.flags &= ~DrawFlag::AlphaTest;
        }
        // Only fixed UVs (FST) have sprite bounds.
        const bool sharp_effect = !(dp.mat.prim & 0x100u) && settings.upscale_filter == host::UpscaleFilter::SharpBilinear && tex->width > 1 && tex->height > 1;
        const uint32_t features = Fragment_Features(dp.mat, draw_first && state.TestAlpha, state.Fixed, sharp_effect);
        auto draw_ui = [&](const render::UiPush& p, bool pzw) {
            if (!Bind_Draw(dp.is_lines ? DrawType::UiLines : DrawType::UiTriangles, state.Blend, z_test, pzw, features, active_pass)) {
                return;
            }
            vkCmdPushConstants(command, renderer.pl_ui_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(p), &p);
            vkCmdDraw(command, dp.vert_count, 1, 0, 0);
            if (!to_map) {
                ++draws;
                ++ui_draws;
            }
        };
        if (draw_first) {
            draw_ui(up, state.WriteDepth);
        }
        if (state.ColorPass) {
            up.flags |= state.Color_Flags();
            draw_ui(up, false);
        }
    }

    // A receiver must precede the caster and use the same camera.
    void Collect_Receivers(size_t position, const void* camera)
    {
        search_camera = camera;
        for (; scanned < position; ++scanned) {
            const auto& draw = frame.commands[scanned];
            if (draw.kind != render::CommandKind::StaticMesh) {
                continue;
            }
            const auto& mesh = frame.static_meshes[draw.index];
            if (mesh.camera_id != camera) {
                static_receivers = false;
                return;
            }
            if (const auto* cached = renderer.resolved_static_[draw.index]) {
                const auto matrix = render::Object_Matrix(renderer.ictx_, renderer.ictx_.prev_static, mesh);
                for (const auto& box : cached->Bounds) {
                    renderer.shadow_receivers_.push_back(Receiver_Bounds(box, matrix));
                }
            }
        }
    }

    void Trim_Shadow(size_t position, const render::ShadowVolumeCmd& shadow, const render::Mat4& world, const render::Mat4& mvp, const CachedShadowMesh& caster)
    {
        if (!static_receivers || !static_draws || skinned_draws || ui_draws || (scanned && search_camera != shadow.camera_id)) {
            return;
        }
        auto transform = [&](const render::Mat4& matrix, int axis, float x, float y, float z) {
            return shadow.vertex_scale * (matrix[axis] * x + matrix[axis + 4] * y + matrix[axis + 8] * z);
        };
        auto offset = [&](const render::Mat4& matrix, int axis) {
            return transform(matrix, axis, shadow.shadow_vector[0], shadow.shadow_vector[1], shadow.shadow_vector[2]);
        };
        // Distant volumes cover too few pixels to repay the search.
        const float drop = -offset(world, 2);
        if (!(drop > 0.0f) || mvp[15] > 3.0f * drop) {
            return;
        }

        MeshBounds volume { {}, {} }; // Include the caster pivot.
        const float far_clip = mvp[14] + std::min(0.0f, offset(mvp, 2));
        for (const auto& [x, y, z] : caster.Points) {
            if (far_clip + transform(mvp, 2, x, y, z) <= 0.0f) {
                return;
            }
            for (int axis = 0; axis < 3; ++axis) {
                const float point = transform(world, axis, x, y, z);
                volume.Low[axis] = std::min(volume.Low[axis], point);
                volume.High[axis] = std::max(volume.High[axis], point);
            }
        }

        // Nearby body parts can reuse the same receiver heights.
        bool reuse = search_draws == static_draws;
        for (int axis = 0; axis < 3; ++axis) {
            const float length = offset(world, axis);
            volume.Low[axis] += world[12 + axis] + std::min(length, 0.0f);
            volume.High[axis] += world[12 + axis] + std::max(length, 0.0f);
            reuse &= search.Low[axis] <= volume.Low[axis] && volume.High[axis] <= search.High[axis];
        }
        if (!reuse) {
            Collect_Receivers(position, shadow.camera_id);
            if (!static_receivers) {
                return;
            }
            search_draws = static_draws;
            const float margin = drop < 1024.0f ? 192.0f : 0.0f;
            for (int axis = 0; axis < 3; ++axis) {
                search.Low[axis] = volume.Low[axis] - margin;
                search.High[axis] = volume.High[axis] + margin;
            }
            bottom = search.High[2];
            top = search.Low[2];
            for (const auto& box : renderer.shadow_receivers_) {
                if (box.High[0] < search.Low[0] || box.Low[0] > search.High[0]
                    || box.High[1] < search.Low[1] || box.Low[1] > search.High[1]
                    || box.High[2] < search.Low[2] || box.Low[2] > search.High[2]) {
                    continue;
                }
                bottom = std::min(bottom, box.Low[2]);
                top = std::max(top, box.High[2]);
            }
        }

        // Move a cap along the light rays only if the entire cap clears the receivers.
        const float near_min = volume.Low[2] + drop, far_max = volume.High[2] - drop;
        const bool trim_near = near_min > top && far_max < top;
        const bool trim_far = far_max < bottom && near_min > bottom;
        if (bottom > top || (!trim_near && !trim_far)) {
            return;
        }
        for (auto& vertex : renderer.shadow_verts_) {
            if (vertex.extrude ? trim_far : trim_near) {
                const float height = world[14] + transform(world, 2, vertex.px, vertex.py, vertex.pz);
                vertex.extrude = (height - (vertex.extrude ? bottom : top)) / drop;
            }
        }
    }

    // Let solid scenery behind a cutout finish before blending its fringe.
    bool Scenery_Cutout(uint32_t slot, uint32_t tags)
    {
        const auto& mesh = frame.static_meshes[slot];
        const auto* texture = renderer.static_tex_[slot];
        if (renderer.resolved_static_[slot]->UniformAlpha != 128 || texture->MinAlpha > 1 || texture->MaxAlpha != 128 || ((mesh.mat.test >> 1) & 7u) != 5) {
            return false;
        }
        if (frame.lighting.Is_Field()) {
            return (tags & MeshFlag::BakedField) != 0;
        }
        return !frame.lighting.Stream && !(tags & ~(MeshFlag::Dynamic | MeshFlag::Foliage))
            && mesh.mat.Uses_Fog() && mesh.mat.transparency == 1.0f && mesh.mat.camera_opacity == 1.0f;
    }

    // A fading prop blends once across all its solid parts.
    void Prime_Depth(size_t first, bool fade)
    {
        const auto& start = frame.static_meshes[frame.commands[first].index];
        const auto* camera_id = fade ? start.camera_id : frame.lighting.Camera;
        const auto* camera = renderer.ictx_.find_camera_vp(camera_id);
        const float opacity = fade ? start.mat.transparency : 1.0f;
        for (primed = first; camera && primed < frame.commands.size() && frame.commands[primed].kind == render::CommandKind::StaticMesh; ++primed) {
            const auto slot = frame.commands[primed].index;
            const auto& mesh = frame.static_meshes[slot];
            const auto& mat = mesh.mat;
            const auto* cached = renderer.resolved_static_[slot];
            if (mesh.head >= 0 || mesh.camera_id != camera_id || mat.fb_sample > 1u || !mat.Tests_Depth() || !mat.Writes_Depth()) {
                break;
            }
            const uint32_t tags = renderer.Mesh_Lighting(mesh.mesh_key).Flags;
            const auto state = render::Decode_Draw(mat);
            // Keep depth-writing dissolves in order with the layers they reveal.
            if (frame.lighting.Stream && state.Blend && (state.Blend != 1 || state.Fixed || mat.transparency != 1.0f || mat.camera_opacity != 1.0f
                || !Tests_Modulated_Alpha(mat) || Alpha_Threshold(mat) < 96) && state.WriteDepth) {
                break;
            }
            if (!cached || !cached->vertex_count || !mat.Uses_Fog() || mat.transparency != opacity || (tags & MeshFlag::Water)
                || (fade ? !(tags & MeshFlag::FadingProp) : (tags & MeshFlag::BakedField)) || !Tests_Modulated_Alpha(mat) || state.Blend > 1 || state.Fixed
                || frame.lighting.Is_Backdrop(mesh.mesh_key)) {
                // A cutscene floor can hide multiple layers of water, clouds and smoke.
                if (!fade && frame.lighting.Stream) {
                    continue;
                }
                break;
            }
            if (!Opaque_Modulate(mat, *renderer.static_tex_[slot], cached->UniformAlpha, opacity) || Alpha_Threshold(mat) > 126.0f * opacity) {
                if (frame.lighting.Stream || fade || (state.Blend == 1 && Scenery_Cutout(slot, tags) && state.ColorPass)) {
                    continue;
                }
                break;
            }
            const auto world = render::Object_Matrix(renderer.ictx_, renderer.ictx_.prev_static, mesh);
            const auto mvp = render::mul_mat4(*camera, world);
            if (Outside_View(mvp, *cached)) {
                continue;
            }
            Begin_Mesh(camera_id, false);
            const auto pipeline = renderer.Get_Draw_Pipeline(DrawType::StaticMesh, 0, true, true, DrawFeature::DepthOnly, active_pass);
            if (!pipeline) {
                return;
            }
            Bind_Pipeline(pipeline);
            Set_Scissor(Scene_Scissor(mesh.scissor));
            vkCmdPushConstants(command, renderer.pl_mesh_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(mvp), mvp.data());
            Bind_Vertices(cached->vbo.buffer, 0);
            vkCmdDraw(command, cached->vertex_count, 1, 0, 0);
            ++draws;
        }
    }

    bool Grass_Ready() const
    {
        return grass_pending && (static_draws || skinned_draws);
    }

    void Flush_Grass()
    {
        if (Grass_Ready()) {
            Begin_Mesh(frame.lighting.Camera, false);
            renderer.Draw_Grass(command, frame_index, frame, settings, active_pass, draws);
            bound = {};
            grass_pending = false;
        }
    }

    static bool Before_Grass(const render::MaterialState& material, const CachedTexture& texture, uint8_t vertex_alpha)
    {
        if (material.fb_sample || !material.Tests_Depth()) {
            return false;
        }
        const auto state = render::Decode_Draw(material);
        return state.WriteDepth && (state.Blend == 0 || (state.Blend == 1 && (state.TestAlpha || Opaque_Modulate(material, texture, vertex_alpha))));
    }

    void Finish_Hdr(bool open_ui_subpass, const render::DofPush* dof = nullptr)
    {
        const bool has_3d = (static_draws > 0 || skinned_draws > 0);
        Flush_Grass();
        End_Scene();

        renderer.transition_color(command, renderer.scene_hdr_1x_.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        renderer.Transition_Scene_Depth(command, true);

        if (dof) {
            renderer.run_dof_pass(command, frame_index, *dof, renderer.scene_hdr_1x_.view, VK_NULL_HANDLE);
        }

        const auto vol = has_3d ? renderer.Run_Lighting_Post_Passes(command, frame_index, settings) : VolOutput {};
        const bool has_bloom = has_3d && settings.lighting_bloom && renderer.run_bloom_pass(command, frame_index);

        // Composite and draw UI in the same tile.
        Begin_Pass(UberUi, renderer.passes_[UberUi].Clear, renderer.fb_uber_ui_);
        renderer.Composite_Scene(command, frame_index, frame, vol, dof, has_bloom, drew_actor_stencil);
        vkCmdNextSubpass(command, VK_SUBPASS_CONTENTS_INLINE);
        uber_done = true;
        restore_color = true;
        bound = {};
        if (!open_ui_subpass) {
            End_Pass();
        }
    }

    void Static_Run(size_t& position, const render::DrawCommand& draw)
    {
        const auto& first = frame.static_meshes[draw.index];
        if (first.head >= 0) {
            return;
        }
        if (!uber_done && position >= primed) {
            if (lighting && !frame.lighting.Is_Field()) {
                Prime_Depth(position, false);
            }
            else if (first.mat.transparency > 0.0f && first.mat.transparency < 1.0f && (renderer.Mesh_Lighting(first.mesh_key).Flags & MeshFlag::FadingProp)) {
                Prime_Depth(position, true);
            }
        }
        const void* run_cam_id = first.camera_id;
        const auto& run_scissor = first.scissor;
        const auto* run_cam = renderer.ictx_.find_camera_vp(run_cam_id);
        const size_t run_limit = lighting && primed > position ? primed : frame.commands.size();
        const bool scene = lighting && run_cam_id == frame.lighting.Camera;
        size_t cutouts = 0;
        renderer.opaque_run_.clear();
        size_t run_end = position;
        while (run_cam && run_end < run_limit && frame.commands[run_end].kind == render::CommandKind::StaticMesh) {
            const uint32_t slot = frame.commands[run_end].index;
            const auto& mesh = frame.static_meshes[slot];
            const auto* cached = renderer.resolved_static_[slot];
            if (mesh.head >= 0 || mesh.dynamic_verts || !cached || !cached->vertex_count || cached->Bounds.empty() || mesh.camera_id != run_cam_id
                || !(mesh.scissor == run_scissor)) {
                break;
            }
            const auto& mat = mesh.mat;
            if (!mat.Tests_Depth() || !mat.Writes_Depth() || mat.fb_sample) {
                break;
            }
            auto state = render::Decode_Draw(mat);
            const auto* tex = renderer.static_tex_[slot];
            if (state.ColorPass && cached->UniformAlpha && Tests_Modulated_Alpha(mat)) {
                const uint32_t reference = Alpha_Threshold(mat);
                if (Always_Passes_Alpha_Test(reference, *tex, cached->UniformAlpha, mat.transparency)) {
                    state.TestAlpha = state.ColorPass = false;
                }
            }
            const uint32_t tags = renderer.Mesh_Lighting(mesh.mesh_key).Flags;
            const bool is_water = (tags & MeshFlag::Water) != 0u;
            const bool is_backdrop = frame.lighting.Is_Backdrop(mesh.mesh_key);
            const bool opaque_blend = state.Blend == 0 || (scene && state.Blend == 1 && !state.Fixed
                && (mat.Uses_Fog() || frame.lighting.Stream || (tags & MeshFlag::Actor)) && Opaque_Modulate(mat, *tex, cached->UniformAlpha));
            if (scene && !is_water && !is_backdrop && state.Blend == 1 && !state.Fixed && Tests_Modulated_Alpha(mat)
                && (position < primed || mat.transparency == 1.0f)) {
                if (state.ColorPass && Scenery_Cutout(slot, tags)) {
                    renderer.opaque_run_.push_back({ run_end++, VK_NULL_HANDLE, 4 });
                    ++cutouts;
                    continue;
                }
                if (position < primed && !state.ColorPass && (tags & MeshFlag::BakedField)) {
                    renderer.opaque_run_.push_back({ run_end++, VK_NULL_HANDLE, 0 });
                    continue;
                }
            }
            if (state.ColorPass || state.TestAlpha || is_water || is_backdrop || !opaque_blend) {
                break;
            }
            const auto world = render::Object_Matrix(renderer.ictx_, renderer.ictx_.prev_static, mesh);
            const auto& c = *run_cam;
            const float rx = c[3] * world[0] + c[7] * world[1] + c[11] * world[2];
            const float ry = c[3] * world[4] + c[7] * world[5] + c[11] * world[6];
            const float rz = c[3] * world[8] + c[7] * world[9] + c[11] * world[10];
            const float rw = c[3] * world[12] + c[7] * world[13] + c[11] * world[14] + c[15];
            float near_w = 1e30f;
            for (const auto& b : cached->Bounds) {
                const float lx = 0.5f * (b.Low[0] + b.High[0]), ly = 0.5f * (b.Low[1] + b.High[1]), lz = 0.5f * (b.Low[2] + b.High[2]);
                const float hx = 0.5f * (b.High[0] - b.Low[0]), hy = 0.5f * (b.High[1] - b.Low[1]), hz = 0.5f * (b.High[2] - b.Low[2]);
                near_w = std::min(near_w, rx * lx + ry * ly + rz * lz + rw - (std::fabs(rx) * hx + std::fabs(ry) * hy + std::fabs(rz) * hz));
            }
            const uint8_t bin = near_w < 700.0f ? 0u : near_w < 1800.0f ? 1u : near_w < 4200.0f ? 2u : 3u;
            renderer.opaque_run_.push_back({ run_end, tex->view, bin });
            ++run_end;
        }
        if (renderer.opaque_run_.size() >= 4 || cutouts) {
            if (run_cam_id != frame.lighting.Camera) {
                Flush_Grass();
            }
            std::stable_sort(renderer.opaque_run_.begin(), renderer.opaque_run_.end(), [](const OpaqueRunItem& a, const OpaqueRunItem& b) {
                return a.bin != b.bin ? a.bin < b.bin : a.tex_view < b.tex_view;
            });
            // Resolve opaque foliage before blending fringes. Fading props blend before writing depth.
            const size_t solids = renderer.opaque_run_.size() - cutouts;
            for (size_t index = 0; index < renderer.opaque_run_.size(); ++index) {
                Draw_Static(frame.commands[renderer.opaque_run_[index].cmd_index], index < solids ? CutoutPass::None : CutoutPass::First);
            }
            for (size_t index = solids; index < renderer.opaque_run_.size(); ++index) {
                Draw_Static(frame.commands[renderer.opaque_run_[index].cmd_index], CutoutPass::Second);
            }
            position = run_end - 1;
        }
        else {
            if (Grass_Ready()) {
                const auto* mesh = renderer.resolved_static_[draw.index];
                const uint8_t alpha = first.dynamic_verts ? ((first.model_type & 0x201u) ? 128u : 0u) : (mesh ? mesh->UniformAlpha : 0u);
                const bool background = frame.lighting.Is_Backdrop(first.mesh_key)
                    || (frame.lighting.Cloud && first.mesh_key == frame.lighting.Cloud);
                if (!scene || (!background && ((renderer.Mesh_Lighting(first.mesh_key).Flags & MeshFlag::Water)
                    || !Before_Grass(first.mat, *renderer.static_tex_[draw.index], alpha)))) {
                    Flush_Grass();
                }
            }
            Draw_Static(draw);
        }
    }

    void Skinned_Run(size_t position, const render::DrawCommand& draw)
    {
        const auto& actor = frame.skinned_meshes[draw.index];
        if (actor.head >= 0) {
            return;
        }
        if (Grass_Ready() && (actor.camera_id != frame.lighting.Camera || !Before_Grass(actor.mat, *renderer.skinned_tex_[draw.index], 128u))) {
            Flush_Grass();
        }
        // Close-ups layer many meshes. Prime solid texels across the run, preserving draw order for fringes.
        if (position >= primed_actors && lighting && toon && frame.lighting.Stream && !uber_done) {
            for (primed_actors = position; primed_actors < frame.commands.size(); ++primed_actors) {
                const auto& next = frame.commands[primed_actors];
                if (next.kind != render::CommandKind::SkinnedMesh) {
                    break;
                }
                const auto& mesh = frame.skinned_meshes[next.index];
                if (mesh.head >= 0 || mesh.camera_id != frame.lighting.Camera || mesh.mat.fb_sample || mesh.mat.transparency != 1.0f || mesh.mat.camera_opacity != 1.0f) {
                    break;
                }
                if (mesh.mat.test & 1u) {
                    Draw_Skinned(next, CutoutPass::ActorDepth);
                }
            }
        }
        Draw_Skinned(draw);
    }

    void Shadow(size_t position, const render::DrawCommand& draw)
    {
        if (settings.lighting_shadows == host::LightingQuality::Off || (lighting && renderer.Lighting_Suppresses_Stencils())) {
            return;
        }
        Flush_Grass();
        auto shadow = frame.shadow_volumes[draw.index];
        const auto* mesh = renderer.assets_.get_shadow_mesh(shadow);
        const auto* camera = renderer.ictx_.find_camera_vp(shadow.camera_id);
        if (!mesh || !camera) {
            return;
        }
        const auto world = render::Object_Matrix(renderer.ictx_, renderer.ictx_.prev_shadow, shadow);
        if (lighting) {
            renderer.Reorient_Stencil_Shadow(frame, world, shadow.light_normal, shadow.shadow_vector, shadow.shadow_alpha);
        }
        renderer.shadow_verts_.clear();
        render::build_shadow_vertices(*mesh, shadow.light_normal, render::Reverses_Winding(world), renderer.shadow_verts_);
        if (renderer.shadow_verts_.empty()) {
            return;
        }

        const auto mvp = render::mul_mat4(*camera, world);
        Trim_Shadow(position, shadow, world, mvp, *mesh);
        const auto vertices = Upload(renderer.shadow_verts_);
        if (!vertices.mapped) {
            return;
        }
        Begin_Mesh(shadow.camera_id);
        Set_Scissor(Scene_Scissor(shadow.scissor));
        auto& pass = renderer.passes_[active_pass];
        if (!renderer.Create_Shadow_Pipelines(pass)) {
            if (pass.Hdr) {
                renderer.Disable(renderer.caps_.ModernLighting, "HDR shadows");
            }
            return;
        }
        Bind_Pipeline(pass.ShadowVolume);
        const auto push = render::Shadow_Parameters(mvp, shadow);
        vkCmdPushConstants(command, renderer.pl_shadow_vol_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);
        Bind_Vertices(vertices.buffer, vertices.offset);
        vkCmdDraw(command, static_cast<uint32_t>(renderer.shadow_verts_.size()), 1, 0, 0);
        shadows_accumulated = true;
        batch_shadow_alpha = std::max(batch_shadow_alpha, shadow.shadow_alpha);
        ++draws;
        ++shadow_draws;
    }

    void Primitive(size_t position, const render::DrawCommand& draw)
    {
        const auto& dp = frame.dynamic_prims[draw.index];
        if (!ui_vbo.buffer || !dp.vert_count || (dp.map && frame.map_offscreen)) {
            return;
        }
        Flush_Grass();
        const bool dp_z_test = dp.mat.Tests_Depth();
        const bool snapshot = dp.mat.fb_sample == 2u;
        if (lighting && !uber_done && dp.is_2d && (static_draws || skinned_draws) && position >= ui_start) {
            Finish_Hdr(!dp_z_test && !snapshot);
        }
        if (uber_done) {
            ui_since_menu_3d |= dp.is_2d;
        }
        else if (shadows_accumulated && dp.is_2d) {
            Flush_Shadows(batch_shadow_alpha);
        }
        if (snapshot || dp_z_test || active_pass != UberUi) {
            Resume_Scene(snapshot);
        }
        Draw_Primitive(dp, draw.index, false);
    }

    void Depth_Of_Field(size_t& position, bool hdr)
    {
        auto build = [&] {
            return render::Build_Dof(frame, position, settings.dof_mode, renderer.scene_w_, renderer.scene_h_);
        };
        auto parameters = build();
        const bool paint = settings.dof_mode == host::DofMode::Painterly;
        const bool second = !paint && render::Next_Effect(frame, position, PC_VK_POSTFX_DOF);
        auto& color = renderer.scene_color_1x_;
        auto& copy = renderer.scene_color_copy_;
        if (!renderer.Ensure_Dof(paint, hdr && !second)) {
            return;
        }
        restore_color = true;
        if (hdr) {
            Finish_Hdr(!second, &parameters);
            if (!second) {
                return;
            }
            Copy_Scene(false);
        }
        else if (paint || second) {
            // Read the resolved image directly. A second layer can reuse the copy target.
            renderer.transition_color(command, color.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            if (paint) {
                renderer.run_dof_pass(command, frame_index, parameters, color.view, renderer.fb_scene_1x_);
                return;
            }
            renderer.transition_color(command, copy.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            renderer.run_dof_pass(command, frame_index, parameters, color.view, renderer.fb_dof_copy_);
            renderer.transition_color(command, copy.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            renderer.transition_color(command, color.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        }
        else {
            Copy_Scene(false);
        }
        if (second) {
            ++position;
            parameters = build();
        }
        renderer.run_dof_pass(command, frame_index, parameters, copy.view, renderer.fb_scene_1x_);
    }

    bool Bind_Post_Image(VkImageView view)
    {
        const VkDescriptorImageInfo image { renderer.assets_.linear_clamp_sampler(), view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        return renderer.Bind_Textures(command, frame_index, renderer.pl_post_, &image, 1);
    }

    void Draw_Post(const VkRect2D& rect, const render::PostPush& push)
    {
        Set_Scissor(rect);
        vkCmdPushConstants(command, renderer.pl_post_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdDraw(command, 3, 1, 0, 0);
    }

    void Noise(size_t& position)
    {
        const size_t first = position;
        while (render::Next_Effect(frame, position, PC_VK_POSTFX_NOISE)) {
            ++position;
        }
        if (!renderer.Create_Fullscreen_Pipeline(SH_POST_NOISE, renderer.pl_post_, renderer.rp_post_1x_blend_, 1, renderer.pipe_post_noise_)
            || !Bind_Post_Image(renderer.scene_color_copy_.view)) {
            return;
        }
        restore_color = true;
        Copy_Scene(false);
        Begin_Pass(Ldr1x, renderer.rp_post_1x_blend_, renderer.fb_scene_1x_);
        Bind_Pipeline(renderer.pipe_post_noise_);
        const auto tick = ps2::timestep_dynamic_enabled() ? frame.tick_id : renderer.frame_counter_;
        for (size_t index = first; index <= position; ++index) {
            const auto& effect = frame.post_fx[frame.commands[index].index];
            const auto rect = Effect_Scissor(effect.scissor);
            if (rect.extent.width && rect.extent.height) {
                Draw_Post(rect, render::Post_Parameters(effect, static_cast<float>(tick & 0xffffu)));
            }
        }
        End_Pass();
    }

    void Color_Effect(const render::PostFxCmd& effect, bool hdr)
    {
        const bool feedback = effect.kind == PC_VK_POSTFX_REFLEX && effect.page;
        if (feedback) {
            renderer.prev_scene_wanted_ = renderer.scene_frames_;
        }
        // A leading reflection can use the previous frame or just tint the clear color.
        const bool previous = feedback && renderer.prev_scene_valid_;
        const bool in_place = hdr && active_pass == renderer.scene_hdr_ && !shadows_accumulated && (previous || !ui_draws);
        if (hdr && !in_place) {
            End_Scene();
        }
        const auto rect = Effect_Scissor(effect.scissor);
        if (!rect.extent.width || !rect.extent.height) {
            return;
        }
        auto push = render::Post_Parameters(effect);
        VkImageView source = renderer.prev_scene_color_.view;
        if (!previous) {
            if (in_place) {
                source = renderer.assets_.white_texture().view;
                for (unsigned channel = 0; channel < 3; ++channel) {
                    push.color[channel] *= ((frame.clear_rgba >> (channel * 8)) & 255u) / 255.0f;
                }
            }
            else {
                source = Copy_Scene(hdr);
            }
        }
        if (!Bind_Post_Image(source)) {
            return;
        }
        if (in_place) {
            auto& pass = renderer.passes_[active_pass];
            const auto blend = render::Reflex_Blend(effect);
            const VkPipelineDepthStencilStateCreateInfo depth { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
            if (!renderer.Create_Fullscreen_Pipeline(SH_POST_REFLEX, renderer.pl_post_, pass.Clear, blend + 1, pass.Reflex[blend], ReflexSrgbToHdr, pass.Samples, &depth)) {
                renderer.Disable(renderer.caps_.ModernLighting, "HDR reflection");
                return;
            }
            Bind_Pipeline(pass.Reflex[blend]);
            Draw_Post(rect, push);
            bound.mesh_tex = bound.ui_tex = VK_NULL_HANDLE;
            return;
        }

        const auto target = hdr ? renderer.rp_bloom_up_ : renderer.rp_post_1x_blend_;
        const bool reflex = effect.kind == PC_VK_POSTFX_REFLEX;
        const auto space = !hdr ? ReflexLdr : previous ? ReflexSrgbToHdr : ReflexHdr;
        const auto blend = reflex ? render::Reflex_Blend(effect) : 0;
        auto& pipeline = reflex ? renderer.pipe_post_reflex_[space][blend] : renderer.pipe_post_invert_;
        if (!renderer.Create_Fullscreen_Pipeline(reflex ? SH_POST_REFLEX : SH_POST_INVERT, renderer.pl_post_, target, blend + 1, pipeline, space)) {
            if (hdr) {
                renderer.Disable(renderer.caps_.ModernLighting, "HDR reflection");
            }
            return;
        }
        restore_color = true;
        renderer.draw_fullscreen(
            command, target, hdr ? renderer.fb_scene_hdr_color_1x_ : renderer.fb_scene_1x_,
            renderer.scene_w_, renderer.scene_h_, pipeline, renderer.pl_post_, &push, sizeof(push), &rect
        );
    }

    void Effect(size_t& position, const render::PostFxCmd& effect)
    {
        if (effect.kind == PC_VK_POSTFX_SHADOW_END) {
            Flush_Shadows(effect.color ? static_cast<int>(effect.color) : batch_shadow_alpha, &effect.scissor);
            return;
        }
        if (!Breaks_Scene(effect)) {
            return;
        }
        Flush_Grass();
        const bool hdr = lighting && !uber_done;
        if (!hdr || effect.kind == PC_VK_POSTFX_SCENE_COPY) {
            End_Scene();
        }
        if (effect.kind == PC_VK_POSTFX_DOF) {
            Depth_Of_Field(position, hdr);
            return;
        }
        if (hdr && effect.kind == PC_VK_POSTFX_SCENE_COPY) {
            Copy_Scene(true);
            return;
        }
        const bool leading = hdr && effect.kind == PC_VK_POSTFX_REFLEX && !static_draws && !skinned_draws;
        if (hdr && !leading) {
            Finish_Hdr(false);
        }
        if (effect.kind == PC_VK_POSTFX_NOISE) {
            Noise(position);
        }
        else if (effect.kind == PC_VK_POSTFX_SCENE_COPY) {
            Copy_Scene(false);
        }
        else {
            Color_Effect(effect, leading);
        }
    }

    void Begin_Picture(const Picture& picture, bool keep = false, VkClearValue background = {})
    {
        const auto& pass = renderer.passes_[renderer.scene_ldr_];
        const VkClearValue clears[2] { background, {} };
        const VkRenderPassBeginInfo info {
            VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr, keep ? pass.Load : pass.Clear, picture.Color.framebuffer,
            { {}, { picture.Color.width, picture.Color.height } }, 2u, clears
        };
        vkCmdBeginRenderPass(command, &info, VK_SUBPASS_CONTENTS_INLINE);
        active_pass = renderer.scene_ldr_;
    }

    VkViewport Picture_Viewport(const render::ScissorRect& rect, int size, int slot = 0) const
    {
        const float scale_x = static_cast<float>(size) / std::max(1, rect.x1 - rect.x0);
        const float scale_y = static_cast<float>(size) / std::max(1, rect.y1 - rect.y0);
        return { slot * size - rect.x0 * scale_x, -rect.y0 * scale_y, frame.screen_w * scale_x, frame.screen_h * scale_y, 0, 1 };
    }

    void Portraits()
    {
        // Only clear the slots the game redraws this frame.
        ++renderer.heads_frame_;
        const auto image = renderer.heads_.Color.image;
        if (renderer.heads_kept_) {
            renderer.transition_color(command, image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        }
        const auto size = renderer.head_size();
        VkClearValue background {};
#if IMOQ_TEST_SWITCHES
        if (size != kHeadSize) {
            background.color = {{ 0.157f, 0.169f, 0.188f, 1 }};
        }
#endif
        Begin_Picture(renderer.heads_, renderer.heads_kept_, background);
        if (renderer.heads_kept_) {
            const VkClearAttachment attachments[] {
                { VK_IMAGE_ASPECT_COLOR_BIT, 0, background }, { VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT, 0, {} }
            };
            VkClearRect areas[kHeadSlots];
            uint32_t count = 0;
            uint32_t mask = 0;
            for (const auto& draw : frame.commands) {
                const auto* mesh = frame.Mesh(draw);
                const int slot = mesh ? mesh->head : -1;
                if (slot >= 0 && slot < static_cast<int>(kHeadSlots) && !(mask & (1u << slot))) {
                    mask |= 1u << slot;
                    areas[count++] = { { { slot * static_cast<int32_t>(size), 0 }, { size, size } }, 0, 1 };
                }
            }
            if (count) {
                vkCmdClearAttachments(command, std::size(attachments), attachments, count, areas);
            }
        }
        heads_pass = true;
        head_slot = -1;
        for (const auto& draw : frame.commands) {
            const auto* mesh = frame.Mesh(draw);
            if (!mesh || mesh->head < 0 || mesh->head >= static_cast<int>(kHeadSlots)) {
                continue;
            }
            const int slot = mesh->head;
            if (mesh->scissor.Empty()) {
                continue;
            }
            if (slot != head_slot || !(head_frame == mesh->scissor)) {
                head_frame = mesh->scissor;
                head_slot = slot;
                const auto viewport = Picture_Viewport(head_frame, size, slot);
                vkCmdSetViewport(command, 0, 1, &viewport);
            }
            if (draw.kind == render::CommandKind::StaticMesh) {
                Draw_Static(draw);
            }
            else {
                Draw_Skinned(draw);
            }
            renderer.head_drawn_[slot] = renderer.heads_frame_;
        }
        heads_pass = false;
        renderer.heads_kept_ = true;
        End_Pass();
        renderer.transition_color(command, image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }

    void Map()
    {
        Begin_Picture(renderer.map_);
        map_vp = Picture_Viewport(frame.map_rect, kMapSize);
        vkCmdSetViewport(command, 0, 1, &map_vp);
        for (const auto& draw : frame.commands) {
            if (draw.kind == render::CommandKind::DynamicPrim) {
                const auto& primitive = frame.dynamic_prims[draw.index];
                if (primitive.map && primitive.vert_count && !primitive.mat.fb_sample) {
                    Draw_Primitive(primitive, draw.index, true);
                }
            }
        }
        End_Pass();
        renderer.transition_color(command, renderer.map_.Color.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        renderer.map_drawn_ = true;
    }
};

void Renderer::record_scene_commands(VkCommandBuffer cmd, uint32_t fi, const render::FramePair& pair, float interp_alpha, const host::RenderSettings& s)
{
    last_cam_valid_ = false;
    last_cam_slice_ = {};
    const render::RenderFrame& curr = *pair.curr;
    assets_.apply_frame_invalidations(curr.frame_id, curr.invalidated_meshes);
    scene_frames_++;
    if (curr.tick_id != seen_tick_id_) {
        seen_tick_id_ = curr.tick_id;
        if (tick_scene_kept_ && kept_tick_id_ != curr.tick_id) {
            std::swap(prev_scene_color_, tick_scene_color_);
            prev_scene_valid_ = true;
            tick_scene_kept_ = false;
        }
        else if (!tick_scene_kept_) {
            prev_scene_valid_ = false;
        }
    }
    map_drawn_ = false;
    render::build_interp_context(pair.prev.get(), curr, interp_alpha, s.interpolation && !ps2::timestep_dynamic_enabled(), ictx_);
    Configure_Lighting(s, curr.lighting.Camera != nullptr);
    Scene scene { *this, cmd, fi, curr, s };
    if (!scene.Record()) {
        // Retain uploads already recorded and redraw this frame without the failed effect.
        Scene { *this, cmd, fi, curr, host::settings::get() }.Record();
    }
}

} // namespace vk
