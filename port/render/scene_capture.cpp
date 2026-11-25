// Scene capture: turns high-level PC_VkExec* calls and streaming GIF packets into immutable
// RenderFrames backed by 4 MiB swizzled PS2 GS shadow VRAM (gs::detail).
#include "render/scene_capture.h"

#include "host/settings.h"
#include "include/pc_vk_render.h"
#include "ps2/gs_internal.h"
#include "ps2/memory.h"
#include "ps2/tex_dump.h"
#include "ps2/tex_replace.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <unordered_map>

namespace render {

namespace {

std::atomic<bool> g_vk_active { false };

std::mutex g_pub_mutex;
std::shared_ptr<const RenderFrame> g_prev_frame, g_curr_frame;
std::chrono::steady_clock::time_point g_prev_time, g_curr_time;
uint64_t g_pub_seq = 0;

std::unique_ptr<RenderFrame> g_build_frame;
bool g_in_frame = false;

uint32_t g_screen_fbp0 = 0, g_screen_fbp1 = 0;
int g_cur_fb_page = 0;
bool g_screen_fbps_known = false;

// UI mods' map picture: the minimap layer's scissor this frame (PC_VkSetMapLayer, the game's
// thread, as it builds the frame the capture then reads), and when a mod last drew the picture.
ScissorRect g_map_scissor {};
bool g_map_scissor_set = false, g_map_offscreen = false;
bool g_map_drawing = false; // between the map layer's begin and end tags
std::atomic<long long> g_map_wanted_ms { -1000000 };

long long steady_ms()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

uint8_t detect_fb_sample(uint64_t tex0)
{
    if (!g_screen_fbps_known) return 0;
    uint32_t tbp = static_cast<uint32_t>(tex0 & 0x3FFFu);
    if (tbp != g_screen_fbp0 && tbp != g_screen_fbp1) return 0;
    uint32_t cur_fbp = g_cur_fb_page ? g_screen_fbp1 : g_screen_fbp0;
    return (tbp == cur_fbp) ? 2u : 3u;
}

std::mutex g_inv_mutex;
std::vector<uint64_t> g_inv_meshes;

struct PendingVtx {
    float x, y, z, u, v;
    uint32_t rgba;
};

struct GsCaptureState {
    uint64_t prim = 0, prmode = 0, prmodecont = 1;
    uint64_t tex0[2] = {}, tex1[2] = {}, clamp[2] = {};
    uint64_t alpha[2] = { 0x44, 0x44 }, test[2] = { 0x50000, 0x50000 };
    uint64_t frame[2] = {}, zbuf[2] = {}, xyoffset[2] = {};
    uint64_t texa = 0x8000000000ull, texclut = 0, fogcol = 0;
    uint64_t bitbltbuf = 0, trxpos = 0, trxreg = 0;
    ScissorRect scissor[2] = { { 0, 0, 512, 448 }, { 0, 0, 512, 448 } };
    uint32_t rgba = 0x80808080u;
    float s = 0, t = 0, q = 1, packed_q = 1;
    uint32_t u16 = 0, v16 = 0;

    // Streaming GIF tag state (survives split header+data calls like sceGsExecLoadImage)
    uint32_t gif_nloop = 0, gif_flg = 0, gif_nreg = 1, gif_reg = 0;
    uint64_t gif_regs = 0;

    PendingVtx vq[4] {};
    int vq_count = 0;
} g_gs;

struct DecodedCacheKey {
    uint64_t tex0_sig, texa, page_sig;
    bool operator==(const DecodedCacheKey& o) const { return tex0_sig == o.tex0_sig && texa == o.texa && page_sig == o.page_sig; }
};
struct DecodedCacheKeyHash {
    size_t operator()(const DecodedCacheKey& k) const
    {
        uint64_t h = k.tex0_sig ^ (k.texa * 0x9e3779b97f4a7c15ull) ^ (k.page_sig * 0xbf58476d1ce4e5b9ull);
        return static_cast<size_t>(h ^ (h >> 33));
    }
};
struct DecodedCacheEntry {
    std::shared_ptr<const DecodedTexture> tex;
    uint64_t last_use = 0;
};

std::unordered_map<DecodedCacheKey, DecodedCacheEntry, DecodedCacheKeyHash> g_dec_cache;
// Texture packs: each replacement's decoded texture by its id (texrep::lookup: key, palette,
// regions), so a texture the game uploads again (it streams them through shared VRAM, so its
// page signature changes) takes the one already made, instead of copying and hashing a picture
// of up to 16 times the pixels again; dropped together when it grows past kMaxHdEntries.
std::unordered_map<uint64_t, std::shared_ptr<const DecodedTexture>> g_hd_decoded;
constexpr size_t kMaxHdEntries = 1024;
uint64_t g_dec_use_tick = 0;
constexpr size_t kMaxDecodedCacheEntries = 512;

uint64_t g_clut_cbp_gen[2] = { ~0ull, ~0ull };
uint32_t g_clut_cbp_addr[2] = { ~0u, ~0u };

inline bool is_paletted(uint32_t psm)
{
    using namespace gs::detail;
    return psm == PSMT8 || psm == PSMT4 || psm == PSMT8H || psm == PSMT4HL || psm == PSMT4HH;
}

inline bool is_adc_skip(int8_t flag_byte)
{
    uint32_t flag = static_cast<uint32_t>(static_cast<int32_t>(flag_byte));
    return ((((flag & 0xFFFFu) + 0x7FFFu) & 0x8000u) != 0);
}

inline float bits_to_f32(uint32_t u)
{
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}

uint64_t hash_rgba(const uint8_t* data, size_t len)
{
    uint64_t h = 14695981039346656037ull;
    const uint8_t* p = data;
    for (size_t i = 0; i < (len >> 3); i++, p += 8) {
        uint64_t v;
        std::memcpy(&v, p, 8);
        h = (h ^ v) * 1099511628211ull;
    }
    for (size_t i = len & ~size_t(7); i < len; i++) h = (h ^ data[i]) * 1099511628211ull;
    return (h ^ len) * 1099511628211ull;
}

uint64_t compute_tex_page_sig(uint64_t tex0, bool has_clut)
{
    using namespace gs::detail;
    uint32_t tbp = static_cast<uint32_t>(bits(tex0, 0, 14));
    uint32_t tbw = static_cast<uint32_t>(bits(tex0, 14, 6));
    uint32_t psm = static_cast<uint32_t>(bits(tex0, 20, 6));
    uint32_t w = 1u << std::min<uint32_t>(static_cast<uint32_t>(bits(tex0, 26, 4)), 10);
    uint32_t h = 1u << std::min<uint32_t>(static_cast<uint32_t>(bits(tex0, 30, 4)), 10);

    PageSet pages;
    rect_pages(psm, tbp, tbw, 0, 0, static_cast<int>(w) - 1, static_cast<int>(h) - 1, pages);
    uint64_t sig = 14695981039346656037ull;
    for (uint32_t p = 0; p < kPages; p++) {
        if (pages.test(p)) sig = (sig ^ ((static_cast<uint64_t>(p) << 32) | g_page_gen[p])) * 1099511628211ull;
    }
    return has_clut ? ((sig ^ g_clut_hash) * 1099511628211ull) : sig;
}

void safe_clut_load(uint64_t tex0, uint64_t texclut)
{
    using namespace gs::detail;
    if (!is_paletted(static_cast<uint32_t>(bits(tex0, 20, 6)))) return;
    uint32_t cld = static_cast<uint32_t>(bits(tex0, 61, 3));
    if (cld == 0) return;

    uint32_t cbp = static_cast<uint32_t>(bits(tex0, 37, 14));
    uint32_t page = (cbp / 32) % kPages;
    uint64_t pgen = g_page_gen[page] | (static_cast<uint64_t>(g_page_gen[(page + 1) % kPages]) << 32);

    // Promote CLD=4/5 to CLD=2/3 if VRAM at CBP changed since last palette load.
    uint64_t eff = tex0;
    if ((cld == 4 || cld == 5) && g_clut_cbp_addr[cld - 4] == cbp && g_clut_cbp_gen[cld - 4] != pgen) {
        eff = (tex0 & ~(7ull << 61)) | (static_cast<uint64_t>(cld - 2) << 61);
    }
    clut_load(eff, texclut);

    if (cld >= 2 && cld <= 5) {
        int slot = (cld == 2 || cld == 4) ? 0 : 1;
        g_clut_cbp_addr[slot] = cbp;
        g_clut_cbp_gen[slot] = pgen;
    }
}

std::shared_ptr<const DecodedTexture> resolve_decoded_texture(uint64_t tex0, uint64_t texa, uint64_t texclut, bool load_clut)
{
    using namespace gs::detail;
    uint32_t psm = static_cast<uint32_t>(bits(tex0, 20, 6));
    uint32_t w = 1u << std::min<uint32_t>(static_cast<uint32_t>(bits(tex0, 26, 4)), 10);
    uint32_t h = 1u << std::min<uint32_t>(static_cast<uint32_t>(bits(tex0, 30, 4)), 10);
    bool pal = is_paletted(psm);
    if (load_clut && pal) safe_clut_load(tex0, texclut);

    constexpr uint64_t kTex0Mask = ((1ull << 34) - 1ull) | (((1ull << 24) - 1ull) << 37);
    DecodedCacheKey key { tex0 & kTex0Mask, texa, compute_tex_page_sig(tex0, pal) };

    g_dec_use_tick++;
    if (auto it = g_dec_cache.find(key); it != g_dec_cache.end()) {
        it->second.last_use = g_dec_use_tick;
        return it->second.tex;
    }

    if (g_dec_cache.size() >= kMaxDecodedCacheEntries) {
        std::vector<std::pair<uint64_t, DecodedCacheKey>> order;
        order.reserve(g_dec_cache.size());
        for (const auto& [k, v] : g_dec_cache) order.push_back({ v.last_use, k });
        size_t evict = order.size() / 4;
        std::nth_element(order.begin(), order.begin() + evict, order.end(),
            [](const auto& a, const auto& b) { return a.first < b.first; });
        for (size_t i = 0; i < evict; i++) g_dec_cache.erase(order[i].second);
    }

    auto dec = std::make_shared<DecodedTexture>();
    dec->width = w;
    dec->height = h;
    dec->rgba.resize(static_cast<size_t>(w) * h * 4);
    decode_texture(tex0, texa, w, h, reinterpret_cast<uint32_t*>(dec->rgba.data()));

    if (gs::texrep::active() && pal) {
        uint32_t tbp = static_cast<uint32_t>(bits(tex0, 0, 14));
        uint32_t tbw = static_cast<uint32_t>(bits(tex0, 14, 6));
        uint32_t bpp = (psm == PSMT4 || psm == PSMT4HL || psm == PSMT4HH) ? 4u : 8u;
        std::vector<uint8_t> idx(static_cast<size_t>(w) * h);
        for (uint32_t y = 0; y < h; y++)
            for (uint32_t x = 0; x < w; x++)
                idx[static_cast<size_t>(y) * w + x] = static_cast<uint8_t>(read_pixel(psm, tbp, tbw, x, y));
        uint32_t palette[256] {};
        texture_palette(tex0, texa, palette);
        int hd_scale = 1;
        uint64_t hd_id = 0;
        bool pending = false;
        auto hd = gs::texrep::lookup(gs::texdump::key(bpp, w, h, idx.data()), w, h, bpp, idx.data(), palette, &hd_scale, &hd_id, &pending);
        if (hd && hd_scale >= 1 && hd->size() >= static_cast<size_t>(w * hd_scale) * (h * hd_scale)) {
            if (auto it = g_hd_decoded.find(hd_id); it != g_hd_decoded.end()) {
                g_dec_cache.emplace(key, DecodedCacheEntry { it->second, g_dec_use_tick });
                return it->second;
            }
            uint32_t nw = w * static_cast<uint32_t>(hd_scale), nh = h * static_cast<uint32_t>(hd_scale);
            dec->width = nw;
            dec->height = nh;
            dec->rgba.resize(static_cast<size_t>(nw) * nh * 4);
            // (its alpha is the GS's 0-128 already, as decode_texture's: tex_replace.cpp)
            std::memcpy(dec->rgba.data(), hd->data(), static_cast<size_t>(nw) * nh * 4);
            dec->content_hash = hash_rgba(dec->rgba.data(), dec->rgba.size());
            if (g_hd_decoded.size() >= kMaxHdEntries) {
                g_hd_decoded.clear();
            }
            g_hd_decoded.emplace(hd_id, dec);
            g_dec_cache.emplace(key, DecodedCacheEntry { dec, g_dec_use_tick });
            return dec;
        }
        if (pending) {
            // (its PNG is still being decoded: the game's own picture this time, not kept, so the
            // replacement is taken once it's ready)
            dec->content_hash = hash_rgba(dec->rgba.data(), dec->rgba.size());
            return dec;
        }
    }

    dec->content_hash = hash_rgba(dec->rgba.data(), dec->rgba.size());
    g_dec_cache.emplace(key, DecodedCacheEntry { dec, g_dec_use_tick });
    return dec;
}

void record_camera(RenderFrame& f, uint64_t cam_id, const float wv[4][4], const float vs[4][4])
{
    CameraState* cs = nullptr;
    for (auto& c : f.cameras) if (c.camera_id == cam_id) { cs = &c; break; }
    if (!cs) {
        f.cameras.push_back({});
        cs = &f.cameras.back();
        cs->camera_id = cam_id;
    }
    std::memcpy(cs->world_view.data(), wv, 64);
    std::memcpy(cs->view_screen.data(), vs, 64);
    cs->screen_w = static_cast<float>(f.screen_w);
    cs->screen_h = static_cast<float>(f.screen_h);
}

void compute_sprite_uv_bounds(bool enable, float tw, float th, float u0, float u1, float v0, float v1, float out[4])
{
    out[0] = out[1] = -1e9f;
    out[2] = out[3] =  1e9f;
    if (!enable || tw <= 0.0f || th <= 0.0f) return;
    auto inset = [](float a, float b, float sz, float& lo, float& hi) {
        float mn = std::min(a, b), mx = std::max(a, b), half = 0.5f / sz;
        if (mn >= 0.0f && mx <= 1.0f) {
            if (mx - mn > 2.0f * half) { lo = mn + half; hi = mx - half; }
            else { lo = hi = 0.5f * (mn + mx); }
        }
    };
    inset(u0, u1, tw, out[0], out[2]);
    inset(v0, v1, th, out[1], out[3]);
}

void kick_gs_vertex(RenderFrame& f, int x16, int y16, uint32_t zval, bool is_xyzf, bool draw_kick)
{
    uint64_t attr = (g_gs.prmodecont & 1u) ? g_gs.prim : g_gs.prmode;
    int ctx = static_cast<int>((attr >> 9) & 1u);

    uint64_t frame_reg = g_gs.frame[ctx];
    if (((frame_reg >> 32) & 0x00FFFFFFu) == 0x00FFFFFFu) return; // RGB writes masked
    uint32_t fbp = static_cast<uint32_t>(frame_reg & 0x1FFu) * 32u;
    if (g_screen_fbps_known && fbp != g_screen_fbp0 && fbp != g_screen_fbp1) return; // Offscreen target

    float sw = static_cast<float>(std::max(1, f.screen_w));
    float sh = static_cast<float>(std::max(1, f.screen_h));
    int ox = static_cast<int>(g_gs.xyoffset[ctx] & 0xFFFFu);
    int oy = static_cast<int>((g_gs.xyoffset[ctx] >> 32) & 0xFFFFu);
    float ndc_x = (static_cast<float>(x16 - ox) / (16.0f * sw)) * 2.0f - 1.0f;
    float ndc_y = (static_cast<float>(y16 - oy) / (16.0f * sh)) * 2.0f - 1.0f;

    uint32_t zpsm = static_cast<uint32_t>((g_gs.zbuf[ctx] >> 24) & 0xFu);
    double z_denom = (is_xyzf || zpsm == 0x1) ? 16777216.0
                   : (zpsm == 0x2 || zpsm == 0xA) ? 65536.0 : 4294967296.0;
    float ndc_z = std::clamp(static_cast<float>(static_cast<double>(zval) / z_denom), 0.0f, 1.0f);

    uint64_t tex0 = g_gs.tex0[ctx];
    bool tme = ((attr >> 4) & 1u) != 0;
    uint8_t fb_samp = tme ? detect_fb_sample(tex0) : 0u;
    bool fst = ((attr >> 8) & 1u) != 0;
    float tw = static_cast<float>(1u << std::min<uint32_t>(static_cast<uint32_t>((tex0 >> 26) & 0xFu), 10u));
    float th = static_cast<float>(1u << std::min<uint32_t>(static_cast<uint32_t>((tex0 >> 30) & 0xFu), 10u));
    float u = fst ? (static_cast<float>(g_gs.u16) / (16.0f * tw)) : (g_gs.q != 0.0f ? g_gs.s / g_gs.q : g_gs.s);
    float v = fst ? (static_cast<float>(g_gs.v16) / (16.0f * th)) : (g_gs.q != 0.0f ? g_gs.t / g_gs.q : g_gs.t);
    if (fb_samp && fst) { u *= tw / sw; v *= th / sh; }

    PendingVtx pv { ndc_x, ndc_y, ndc_z, u, v, g_gs.rgba };
    int ptype = static_cast<int>(g_gs.prim & 7u);
    bool iip = ((attr >> 3) & 1u) != 0;
    uint32_t eff_prim = static_cast<uint32_t>((g_gs.prim & 7u) | (attr & ~7u));

    auto append_cmd = [&](bool is_lines) -> DynamicPrimCmd& {
        std::shared_ptr<const DecodedTexture> dec = (tme && !fb_samp) ? resolve_decoded_texture(tex0, g_gs.texa, g_gs.texclut, false) : nullptr;
        if (!f.commands.empty() && f.commands.back().kind == CommandKind::DynamicPrim) {
            auto& prev = f.dynamic_prims[f.commands.back().index];
            if (prev.is_lines == is_lines && prev.mat.fb_sample == fb_samp && prev.mat.decoded_tex == dec && prev.mat.tex0 == tex0
                && prev.mat.tex1 == g_gs.tex1[ctx] && prev.mat.clamp == g_gs.clamp[ctx]
                && prev.mat.alpha == g_gs.alpha[ctx] && prev.mat.test == g_gs.test[ctx]
                && prev.mat.zbuf == g_gs.zbuf[ctx] && prev.mat.prim == eff_prim
                && std::memcmp(&prev.scissor, &g_gs.scissor[ctx], sizeof(ScissorRect)) == 0 && prev.map == g_map_drawing
                && prev.first_vert + prev.vert_count == f.ui_verts.size()) {
                return prev;
            }
        }
        DynamicPrimCmd d;
        d.first_vert = static_cast<uint32_t>(f.ui_verts.size());
        d.is_lines = is_lines;
        bool z_test = ((g_gs.test[ctx] >> 16) & 1u) != 0 && (((g_gs.test[ctx] >> 17) & 3u) != 1u);
        d.is_2d = fst || !z_test;
        d.mat = { tex0, g_gs.tex1[ctx], g_gs.clamp[ctx], g_gs.alpha[ctx], g_gs.test[ctx], g_gs.zbuf[ctx],
                  eff_prim, 1.0f, { 0, 0 }, fb_samp, std::move(dec) };
        d.scissor = g_gs.scissor[ctx];
        if (g_map_drawing && g_map_scissor_set) {
            d.map = true; // (between the map layer's tags: syslayer.cpp AddAll)
            f.map_rect = g_map_scissor;
            f.has_map = true;
        }
        uint32_t idx = static_cast<uint32_t>(f.dynamic_prims.size());
        f.dynamic_prims.push_back(std::move(d));
        f.commands.push_back({ CommandKind::DynamicPrim, idx });
        return f.dynamic_prims[idx];
    };

    auto push_v = [&](DynamicPrimCmd& cmd, const PendingVtx& p, const float b[4]) {
        f.ui_verts.push_back({ p.x, p.y, p.z, p.u, p.v, p.rgba, b[0], b[1], b[2], b[3] });
        cmd.vert_count++;
    };
    auto emit_tri = [&](PendingVtx a, PendingVtx b, PendingVtx c) {
        if (!iip) a.rgba = b.rgba = c.rgba;
        float bounds[4];
        compute_sprite_uv_bounds(tme && fst, tw, th,
            std::min({ a.u, b.u, c.u }), std::max({ a.u, b.u, c.u }),
            std::min({ a.v, b.v, c.v }), std::max({ a.v, b.v, c.v }), bounds);
        auto& cmd = append_cmd(false);
        push_v(cmd, a, bounds); push_v(cmd, b, bounds); push_v(cmd, c, bounds);
    };
    auto emit_line = [&](PendingVtx a, PendingVtx b) {
        static constexpr float kUnclamped[4] = { -1e9f, -1e9f, 1e9f, 1e9f };
        if (!iip) a.rgba = b.rgba;
        auto& cmd = append_cmd(true);
        push_v(cmd, a, kUnclamped); push_v(cmd, b, kUnclamped);
    };

    switch (ptype) {
    case 6: // SPRITE
        if (g_gs.vq_count == 0) { g_gs.vq[0] = pv; g_gs.vq_count = 1; }
        else {
            if (draw_kick) {
                PendingVtx a = g_gs.vq[0], b = pv;
                a.rgba = b.rgba; a.z = b.z;
                PendingVtx tr { b.x, a.y, b.z, b.u, a.v, b.rgba };
                PendingVtx bl { a.x, b.y, b.z, a.u, b.v, b.rgba };
                float bounds[4];
                compute_sprite_uv_bounds(tme && fst, tw, th, a.u, b.u, a.v, b.v, bounds);
                auto& cmd = append_cmd(false);
                push_v(cmd, a, bounds); push_v(cmd, tr, bounds); push_v(cmd, b, bounds);
                push_v(cmd, a, bounds); push_v(cmd, b, bounds); push_v(cmd, bl, bounds);
            }
            g_gs.vq_count = 0;
        }
        break;
    case 3: // TRIANGLE
        g_gs.vq[g_gs.vq_count++] = pv;
        if (g_gs.vq_count == 3) { if (draw_kick) emit_tri(g_gs.vq[0], g_gs.vq[1], g_gs.vq[2]); g_gs.vq_count = 0; }
        break;
    case 4: // TRISTRIP
    case 5: // TRIFAN
        if (g_gs.vq_count < 2) g_gs.vq[g_gs.vq_count++] = pv;
        else {
            if (draw_kick) emit_tri(g_gs.vq[0], g_gs.vq[1], pv);
            if (ptype == 4) g_gs.vq[0] = g_gs.vq[1];
            g_gs.vq[1] = pv;
        }
        break;
    case 1: // LINE
    case 2: // LINESTRIP
        if (g_gs.vq_count == 0) { g_gs.vq[0] = pv; g_gs.vq_count = 1; }
        else {
            if (draw_kick) emit_line(g_gs.vq[0], pv);
            g_gs.vq[0] = pv;
            if (ptype == 1) g_gs.vq_count = 0;
        }
        break;
    default: break;
    }
}

template <typename T>
MaterialState fill_mesh_mat(const T& in, bool is_water_refract)
{
    MaterialState m {};
    m.tex0 = in.tex0; m.tex1 = in.tex1; m.clamp = in.clamp;
    m.alpha = in.alpha; m.test = in.test; m.zbuf = in.zbuf;
    m.prim = in.prim; m.transparency = in.transparency;
    m.uv_offset[0] = in.uvOffset[0]; m.uv_offset[1] = in.uvOffset[1];
    m.fb_sample = is_water_refract ? 1u : ((in.prim & 0x10u) ? detect_fb_sample(in.tex0) : 0u);
    if ((in.prim & 0x10u) && m.fb_sample == 0 && in.tex0 != 0) {
        m.decoded_tex = resolve_decoded_texture(in.tex0, g_gs.texa, g_gs.texclut, true);
    }
    return m;
}

inline ScissorRect to_scissor(const unsigned int sc[4])
{
    return { static_cast<int32_t>(sc[0]), static_cast<int32_t>(sc[1]),
             static_cast<int32_t>(sc[2]), static_cast<int32_t>(sc[3]) };
}

} // namespace

void set_vk_active(bool on) { g_vk_active.store(on, std::memory_order_release); }
void want_map() { g_map_wanted_ms.store(steady_ms(), std::memory_order_relaxed); }
bool map_wanted() { return steady_ms() - g_map_wanted_ms.load(std::memory_order_relaxed) < 1000; }
bool vk_active() { return g_vk_active.load(std::memory_order_acquire); }

FramePair acquire_frame_pair()
{
    std::lock_guard<std::mutex> lock(g_pub_mutex);
    return { g_prev_frame, g_curr_frame, g_prev_time, g_curr_time, g_pub_seq };
}

void capture_gif_path_end()
{
    g_gs.gif_nloop = 0;
    g_gs.gif_reg = 0;
    g_gs.packed_q = 1.0f;
}

bool build_static_tris(const int16_t* vertex, const int8_t* normal, const uint8_t* color,
    const uint16_t* st, uint32_t vertex_num, uint32_t model_type, float vertex_scale,
    std::vector<StaticVertex>& out, bool& uv_unit_u, bool& uv_unit_v)
{
    uv_unit_u = uv_unit_v = false;
    if (!vertex || !normal || vertex_num < 3) return false;
    float vscale = vertex_scale / 4096.0f;
    bool has_col = ((model_type & 0x201u) == 0) && color != nullptr;
    bool has_st = ((model_type & 0x400u) == 0) && st != nullptr;

    auto make_vert = [&](uint32_t idx) -> StaticVertex {
        StaticVertex v {};
        v.px = vertex[idx * 3 + 0] * vscale;
        v.py = vertex[idx * 3 + 1] * vscale;
        v.pz = vertex[idx * 3 + 2] * vscale;
        v.nx = normal[idx * 4 + 0] / 127.0f;
        v.ny = normal[idx * 4 + 1] / 127.0f;
        v.nz = normal[idx * 4 + 2] / 127.0f;
        v.rgba = has_col ? (uint32_t(color[idx * 4 + 0]) | (uint32_t(color[idx * 4 + 1]) << 8)
            | (uint32_t(color[idx * 4 + 2]) << 16) | (uint32_t(color[idx * 4 + 3]) << 24)) : 0x80808080u;
        if (has_st) {
            v.u = static_cast<float>(st[idx * 2 + 0]) / 256.0f;
            v.v = static_cast<float>(st[idx * 2 + 1]) / 256.0f;
        }
        return v;
    };

    size_t start = out.size();
    float min_u = 1e9f, max_u = -1e9f, min_v = 1e9f, max_v = -1e9f;
    for (uint32_t i = 2; i < vertex_num; i++) {
        if (is_adc_skip(normal[i * 4 + 3])) continue;
        StaticVertex v0 = make_vert(i - 2), v1 = make_vert(i - 1), v2 = make_vert(i);
        if (has_st) {
            min_u = std::min({ min_u, v0.u, v1.u, v2.u }); max_u = std::max({ max_u, v0.u, v1.u, v2.u });
            min_v = std::min({ min_v, v0.v, v1.v, v2.v }); max_v = std::max({ max_v, v0.v, v1.v, v2.v });
        }
        out.push_back(v0); out.push_back(v1); out.push_back(v2);
    }
    if (out.size() == start) return false;
    if (has_st) {
        uv_unit_u = (min_u >= -1e-4f && max_u <= 1.0f + 1e-4f);
        uv_unit_v = (min_v >= -1e-4f && max_v <= 1.0f + 1e-4f);
    }
    return true;
}

void capture_gs_reg(int addr, uint64_t v)
{
    switch (addr) {
    case 0x00: g_gs.prim = v; g_gs.vq_count = 0; break;
    case 0x01: g_gs.rgba = static_cast<uint32_t>(v); g_gs.q = bits_to_f32(static_cast<uint32_t>(v >> 32)); break;
    case 0x02: g_gs.s = bits_to_f32(static_cast<uint32_t>(v)); g_gs.t = bits_to_f32(static_cast<uint32_t>(v >> 32)); break;
    case 0x03: g_gs.u16 = static_cast<uint32_t>(v & 0x3FFFu); g_gs.v16 = static_cast<uint32_t>((v >> 16) & 0x3FFFu); break;
    case 0x04: case 0x05: case 0x0C: case 0x0D:
        if (g_in_frame && g_build_frame) {
            bool is_f = (addr == 0x04 || addr == 0x0C);
            uint32_t z = is_f ? static_cast<uint32_t>((v >> 32) & 0xFFFFFFu) : static_cast<uint32_t>(v >> 32);
            kick_gs_vertex(*g_build_frame, static_cast<int>(v & 0xFFFFu), static_cast<int>((v >> 16) & 0xFFFFu),
                z, is_f, addr == 0x04 || addr == 0x05);
        }
        break;
    case 0x06: case 0x07: g_gs.tex0[addr - 0x06] = v; safe_clut_load(v, g_gs.texclut); break;
    case 0x08: case 0x09: g_gs.clamp[addr - 0x08] = v; break;
    case 0x14: case 0x15: g_gs.tex1[addr - 0x14] = v; break;
    case 0x16: case 0x17: {
        int c = addr - 0x16;
        constexpr uint64_t kMask = (0x3Full << 20) | (0x7FFFFFFull << 37);
        g_gs.tex0[c] = (g_gs.tex0[c] & ~kMask) | (v & kMask);
        safe_clut_load(g_gs.tex0[c], g_gs.texclut);
        break;
    }
    case 0x18: case 0x19: g_gs.xyoffset[addr - 0x18] = v; break;
    case 0x1A: g_gs.prmodecont = v; break;
    case 0x1B: g_gs.prmode = v; break;
    case 0x1C: g_gs.texclut = v; break;
    case 0x3B: g_gs.texa = v; break;
    case 0x3D: g_gs.fogcol = v; break;
    case 0x40: case 0x41:
        g_gs.scissor[addr - 0x40] = {
            static_cast<int32_t>(v & 0x7FFu), static_cast<int32_t>((v >> 32) & 0x7FFu),
            static_cast<int32_t>(((v >> 16) & 0x7FFu) + 1), static_cast<int32_t>(((v >> 48) & 0x7FFu) + 1)
        };
        break;
    case 0x42: case 0x43: g_gs.alpha[addr - 0x42] = v; break;
    case 0x47: case 0x48: g_gs.test[addr - 0x47] = v; break;
    case 0x4C: case 0x4D: g_gs.frame[addr - 0x4C] = v; break;
    case 0x4E: case 0x4F: g_gs.zbuf[addr - 0x4E] = v; break;
    case 0x50: g_gs.bitbltbuf = v; break;
    case 0x51: g_gs.trxpos = v; break;
    case 0x52: g_gs.trxreg = v; break;
    case 0x53: gs::detail::transfer_start(g_gs.bitbltbuf, g_gs.trxpos, g_gs.trxreg, static_cast<uint32_t>(v & 3u)); break;
    case 0x54: { uint32_t w[2] = { static_cast<uint32_t>(v), static_cast<uint32_t>(v >> 32) }; gs::detail::transfer_data(w, 2); break; }
    default: break;
    }
}

void capture_gif_packet(const void* data, size_t qwc)
{
    ps2::HostAllocScope host_alloc;
    if (!data || qwc == 0) return;

    const uint64_t* qw = static_cast<const uint64_t*>(data);
    for (size_t i = 0; i < qwc;) {
        if (g_gs.gif_nloop == 0) {
            uint64_t lo = qw[i * 2], hi = qw[i * 2 + 1];
            i++;
            g_gs.gif_nloop = static_cast<uint32_t>(lo & 0x7FFFu);
            g_gs.gif_flg = static_cast<uint32_t>((lo >> 58) & 3u);
            g_gs.gif_nreg = static_cast<uint32_t>((lo >> 60) & 0xFu);
            if (g_gs.gif_nreg == 0) g_gs.gif_nreg = 16;
            g_gs.gif_regs = hi;
            g_gs.gif_reg = 0;
            g_gs.packed_q = 1.0f;
            if (((lo >> 46) & 1u) && g_gs.gif_flg < 2) capture_gs_reg(0x00, (lo >> 47) & 0x7FFu);
            continue;
        }
        if (g_gs.gif_flg >= 2) { // IMAGE mode
            size_t n = std::min<size_t>(g_gs.gif_nloop, qwc - i);
            gs::detail::transfer_data(reinterpret_cast<const uint32_t*>(&qw[i * 2]), n * 4);
            i += n;
            g_gs.gif_nloop -= static_cast<uint32_t>(n);
            continue;
        }
        if (g_gs.gif_flg == 0) { // PACKED mode
            uint64_t d0 = qw[i * 2], d1 = qw[i * 2 + 1];
            i++;
            uint32_t reg = static_cast<uint32_t>((g_gs.gif_regs >> (g_gs.gif_reg * 4)) & 0xFu);
            switch (reg) {
            case 0x0: capture_gs_reg(0x00, d0 & 0x7FFu); break;
            case 0x1:
                g_gs.rgba = static_cast<uint32_t>((d0 & 0xFFu) | (((d0 >> 32) & 0xFFu) << 8)
                    | ((d1 & 0xFFu) << 16) | (((d1 >> 32) & 0xFFu) << 24));
                g_gs.q = g_gs.packed_q;
                break;
            case 0x2:
                g_gs.s = bits_to_f32(static_cast<uint32_t>(d0));
                g_gs.t = bits_to_f32(static_cast<uint32_t>(d0 >> 32));
                g_gs.packed_q = bits_to_f32(static_cast<uint32_t>(d1));
                break;
            case 0x3:
                g_gs.u16 = static_cast<uint32_t>(d0 & 0x3FFFu);
                g_gs.v16 = static_cast<uint32_t>((d0 >> 32) & 0x3FFFu);
                break;
            case 0x4: case 0x5: case 0xC: case 0xD:
                if (g_in_frame && g_build_frame) {
                    bool is_f = (reg == 0x4 || reg == 0xC);
                    bool kick = (reg == 0x4 || reg == 0x5) && (((d1 >> 47) & 1u) == 0);
                    uint32_t z = is_f ? static_cast<uint32_t>((d1 >> 4) & 0xFFFFFFu) : static_cast<uint32_t>(d1);
                    kick_gs_vertex(*g_build_frame, static_cast<int>(d0 & 0xFFFFu),
                        static_cast<int>((d0 >> 32) & 0xFFFFu), z, is_f, kick);
                }
                break;
            case 0x6: case 0x7: case 0x8: case 0x9: capture_gs_reg(static_cast<int>(reg), d0); break;
            case 0xE: capture_gs_reg(static_cast<int>(d1 & 0xFFu), d0); break;
            default: break;
            }
            if (++g_gs.gif_reg == g_gs.gif_nreg) { g_gs.gif_reg = 0; g_gs.gif_nloop--; }
        }
        else { // REGLIST
            for (int half = 0; half < 2 && g_gs.gif_nloop > 0; half++) {
                uint32_t reg = static_cast<uint32_t>((g_gs.gif_regs >> (g_gs.gif_reg * 4)) & 0xFu);
                if (reg != 0xF) capture_gs_reg(static_cast<int>(reg), qw[i * 2 + half]);
                if (++g_gs.gif_reg == g_gs.gif_nreg) { g_gs.gif_reg = 0; g_gs.gif_nloop--; }
            }
            i++;
        }
    }
}

} // namespace render

extern "C" {

int PC_VkActive(void) { return render::vk_active() ? 1 : 0; }
int PC_VkMapWanted(void) { return render::vk_active() && render::map_wanted() ? 1 : 0; }
void PC_VkMapTag(void* begin) { render::g_map_drawing = begin != nullptr; }
void PC_VkSetMapLayer(unsigned long long scissor, int offscreen)
{
    render::g_map_scissor_set = scissor != 0;
    render::g_map_offscreen = scissor != 0 && offscreen;
    render::g_map_scissor = { static_cast<int32_t>(scissor & 0x7FFu), static_cast<int32_t>((scissor >> 32) & 0x7FFu),
        static_cast<int32_t>(((scissor >> 16) & 0x7FFu) + 1), static_cast<int32_t>(((scissor >> 48) & 0x7FFu) + 1) }; // (as SCISSOR_1)
}
int PC_VkPadFrustumCull(void) { return (render::vk_active() && host::settings::get().interpolation) ? 1 : 0; }

void PC_VkSetFrameBuffers(unsigned int fbp0, unsigned int fbp1, int curPage)
{
    render::g_screen_fbp0 = fbp0;
    render::g_screen_fbp1 = fbp1;
    render::g_cur_fb_page = curPage & 1;
    render::g_screen_fbps_known = true;
}

void PC_VkBeginFrame(int screenW, int screenH, unsigned int clearRgba)
{
    ps2::HostAllocScope host_alloc;
    if (!render::vk_active()) return;
    if (!render::g_build_frame) render::g_build_frame = std::make_unique<render::RenderFrame>();
    auto& f = *render::g_build_frame;
    f.clear();
    f.screen_w = screenW > 0 ? screenW : 512;
    f.screen_h = screenH > 0 ? screenH : 448;
    f.clear_rgba = clearRgba;
    if (render::g_gs.xyoffset[0] == 0) {
        render::g_gs.xyoffset[0] = (static_cast<uint64_t>((2048 - f.screen_w / 2) << 4))
            | (static_cast<uint64_t>((2048 - f.screen_h / 2) << 4) << 32);
        render::g_gs.scissor[0] = { 0, 0, f.screen_w, f.screen_h };
    }
    render::g_in_frame = true;
}

void PC_VkEndFrame(void)
{
    ps2::HostAllocScope host_alloc;
    if (!render::g_in_frame || !render::g_build_frame) return;
    render::g_in_frame = false;
    render::g_build_frame->map_offscreen = render::g_map_offscreen;

    auto now = std::chrono::steady_clock::now();
    std::shared_ptr<render::RenderFrame> finished(render::g_build_frame.release());
    {
        std::lock_guard<std::mutex> lock(render::g_inv_mutex);
        finished->invalidated_meshes.swap(render::g_inv_meshes);
    }
    {
        std::lock_guard<std::mutex> lock(render::g_pub_mutex);
        finished->frame_id = ++render::g_pub_seq;
        render::g_prev_frame = std::move(render::g_curr_frame);
        render::g_prev_time = render::g_curr_time;
        render::g_curr_frame = std::move(finished);
        render::g_curr_time = now;
    }
}

void PC_VkExecStaticMesh(void* raw)
{
    ps2::HostAllocScope host_alloc;
    if (!render::g_in_frame || !render::g_build_frame || !raw) return;
    const auto& in = *static_cast<const PcVkStaticMesh*>(raw);
    auto& f = *render::g_build_frame;
    render::record_camera(f, in.cameraId, in.worldView, in.viewScreen);

    render::StaticMeshCmd cmd;
    cmd.instance_id = in.instanceId; cmd.camera_id = in.cameraId; cmd.mesh_key = in.meshKey;
    std::memcpy(cmd.local_world.data(), in.localWorld, 64);
    std::memcpy(cmd.light_normal.data(), in.lightNormal, 64);
    std::memcpy(cmd.light_color.data(), in.lightColor, 64);
    std::memcpy(cmd.fog, in.fog, 16);
    cmd.fog_color = in.fogColor; cmd.vertex_scale = in.vertexScale;
    cmd.vertex_num = in.vertexNum; cmd.model_type = in.modelType;
    cmd.dynamic_verts = in.dynamicVerts != 0;
    cmd.mat = render::fill_mesh_mat(in, in.isWaterRefract != 0);
    cmd.scissor = render::to_scissor(in.scissor);
    cmd.src_vertex = in.vertex; cmd.src_normal = in.normal; cmd.src_color = in.color; cmd.src_st = in.st;

    if (cmd.dynamic_verts) {
        cmd.dynamic_first_vert = static_cast<uint32_t>(f.dynamic_verts.size());
        render::build_static_tris(in.vertex, in.normal, in.color, in.st, in.vertexNum, in.modelType,
            in.vertexScale, f.dynamic_verts, cmd.dyn_uv_unit_u, cmd.dyn_uv_unit_v);
        cmd.dynamic_vert_count = static_cast<uint32_t>(f.dynamic_verts.size()) - cmd.dynamic_first_vert;
    }

    uint32_t idx = static_cast<uint32_t>(f.static_meshes.size());
    f.static_meshes.push_back(std::move(cmd));
    f.commands.push_back({ render::CommandKind::StaticMesh, idx });
}

void PC_VkExecSkinnedMesh(void* raw)
{
    ps2::HostAllocScope host_alloc;
    if (!render::g_in_frame || !render::g_build_frame || !raw) return;
    const auto& in = *static_cast<const PcVkSkinnedMesh*>(raw);
    auto& f = *render::g_build_frame;
    render::record_camera(f, in.cameraId, in.worldView, in.viewScreen);

    render::SkinnedMeshCmd cmd;
    cmd.instance_id = in.instanceId; cmd.camera_id = in.cameraId; cmd.mesh_key = in.meshKey;
    std::memcpy(cmd.local_world.data(), in.localWorld, 64);
    std::memcpy(cmd.light_normal.data(), in.lightNormal, 64);
    std::memcpy(cmd.light_color.data(), in.lightColor, 64);
    std::memcpy(cmd.fog, in.fog, 16);
    cmd.fog_color = in.fogColor; cmd.vertex_num = in.vertexNum;
    cmd.offset_num = in.offsetNum; cmd.bone_flag = in.boneFlag;
    cmd.bone_count = std::min(in.boneCount, 64u);
    cmd.bone_first = static_cast<uint32_t>(f.bone_pool.size());
    f.bone_pool.resize(cmd.bone_first + cmd.bone_count);
    std::memcpy(&f.bone_pool[cmd.bone_first], in.boneMatrices, cmd.bone_count * sizeof(render::Mat4));
    cmd.mat = render::fill_mesh_mat(in, false);
    cmd.scissor = render::to_scissor(in.scissor);
    cmd.src_cs_bone_data = in.csBoneData; cmd.src_cs_bone_size = in.csBoneSize;

    uint32_t idx = static_cast<uint32_t>(f.skinned_meshes.size());
    f.skinned_meshes.push_back(std::move(cmd));
    f.commands.push_back({ render::CommandKind::SkinnedMesh, idx });
}

void PC_VkExecShadowVolume(void* raw)
{
    ps2::HostAllocScope host_alloc;
    if (!render::g_in_frame || !render::g_build_frame || !raw) return;
    const auto& in = *static_cast<const PcVkShadowVolume*>(raw);
    auto& f = *render::g_build_frame;
    render::record_camera(f, in.cameraId, in.worldView, in.viewScreen);

    render::ShadowVolumeCmd cmd;
    cmd.instance_id = in.instanceId; cmd.camera_id = in.cameraId; cmd.mesh_key = in.meshKey;
    std::memcpy(cmd.local_world.data(), in.localWorld, 64);
    std::memcpy(cmd.light_normal, in.lightNormal, 16);
    std::memcpy(cmd.shadow_vector, in.shadowVector, 16);
    cmd.vertex_scale = in.vertexScale; cmd.shadow_type = in.shadowType;
    cmd.shadow_alpha = in.shadowAlpha; cmd.normal_count = in.normalCount;
    cmd.scissor = render::to_scissor(in.scissor);
    cmd.src_cs_bone_data = in.csBoneData; cmd.src_cs_bone_size = in.csBoneSize;

    uint32_t idx = static_cast<uint32_t>(f.shadow_volumes.size());
    f.shadow_volumes.push_back(cmd);
    f.commands.push_back({ render::CommandKind::ShadowVolume, idx });
}

void PC_VkExecPostFx(void* raw)
{
    ps2::HostAllocScope host_alloc;
    if (!render::g_in_frame || !render::g_build_frame || !raw) return;
    const auto& in = *static_cast<const PcVkPostFx*>(raw);
    auto& f = *render::g_build_frame;

    render::PostFxCmd cmd {
        in.kind, in.blendType, in.page, in.color, in.zPos,
        in.cx, in.cy, in.sx, in.sy, in.ox, in.oy, in.roll, in.projA, in.projB,
        render::to_scissor(in.scissor)
    };
    uint32_t idx = static_cast<uint32_t>(f.post_fx.size());
    f.post_fx.push_back(cmd);
    f.commands.push_back({ render::CommandKind::PostFx, idx });
}

void PC_VkInvalidateMesh(const void* key)
{
    if (!key || !render::vk_active()) return;
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(render::g_inv_mutex);
    render::g_inv_meshes.push_back(reinterpret_cast<uintptr_t>(key));
}

} // extern "C"
