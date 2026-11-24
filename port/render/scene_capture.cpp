// Scene capture: turns high-level PC_VkExec* calls and raw streaming GIF packets into
// immutable RenderFrames, backed by PS2 GS 4 MiB swizzled VRAM (gs::detail) for bit-exact
// texture/CLUT decoding at capture time.
#include "render/scene_capture.h"

#include "host/settings.h"
#include "include/pc_vk_render.h"
#include "ps2/gs_internal.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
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

// Double-buffered publication (written on EE/DMA thread, read on display/Vulkan thread).
std::mutex g_pub_mutex;
std::shared_ptr<const RenderFrame> g_prev_frame;
std::shared_ptr<const RenderFrame> g_curr_frame;
std::chrono::steady_clock::time_point g_prev_time;
std::chrono::steady_clock::time_point g_curr_time;
uint64_t g_pub_seq = 0;

// In-progress frame being assembled on the EE/DMA thread.
std::unique_ptr<RenderFrame> g_build_frame;
bool g_in_frame = false;

// Active screen framebuffer block addresses (from ccSys->fbuffAdrs[0]/[1]).
uint32_t g_screen_fbp0 = 0;
uint32_t g_screen_fbp1 = 0;
bool g_screen_fbps_known = false;

// Pending cache invalidations from game destructor hooks.
std::mutex g_inv_mutex;
std::vector<uint64_t> g_inv_meshes;
std::vector<uint64_t> g_inv_textures;

// Exact GS register & streaming GIF state tracked across calls (including outside active frames!).
struct GsCaptureState {
    uint64_t prim = 0;
    uint64_t prmode = 0;
    uint64_t prmodecont = 1;
    uint64_t tex0[2] = { 0, 0 };
    uint64_t tex1[2] = { 0, 0 };
    uint64_t clamp[2] = { 0, 0 };
    uint64_t alpha[2] = { 0x44, 0x44 };
    uint64_t test[2] = { 0x50000, 0x50000 };
    uint64_t frame[2] = { 0, 0 };
    uint64_t zbuf[2] = { 0, 0 };
    uint64_t xyoffset[2] = { 0, 0 };
    uint64_t texa = 0x8000000000ull; // default TA0=0, AEM=0, TA1=0x80
    uint64_t texclut = 0;
    uint64_t fogcol = 0;
    uint64_t bitbltbuf = 0;
    uint64_t trxpos = 0;
    uint64_t trxreg = 0;
    ScissorRect scissor[2] = { { 0, 0, 512, 448 }, { 0, 0, 512, 448 } };
    uint32_t rgba = 0x80808080u;
    float s = 0.0f, t = 0.0f, q = 1.0f;
    float packed_q = 1.0f;
    uint32_t u16 = 0, v16 = 0;
    uint64_t tex_key_hint = 0;
    uint64_t clut_key_hint = 0;

    // Streaming GIF tag state (handles split header+data calls such as sceGsExecLoadImage!)
    uint32_t gif_nloop = 0;
    uint32_t gif_flg = 0;
    uint32_t gif_nreg = 1;
    uint32_t gif_reg = 0;
    uint64_t gif_regs = 0;
    bool gif_eop = true;

    // Vertex queue for assembling primitives
    struct PendingVtx {
        float x, y, z;
        float u, v;
        uint32_t rgba;
    };
    PendingVtx vq[4] {};
    int vq_count = 0;
} g_gs;

// ---- Capture-time CPU decoded texture cache (backed by gs::detail::g_vram) ----
// Decoding at capture time guarantees 100% accuracy even when the game reuses the exact same
// VRAM TBP address for multiple textures within a single frame, AND keeps the Vulkan thread
// completely lock-free with respect to g_vram.

struct DecodedCacheKey {
    uint64_t tex0_sig; // tbp, tbw, psm, tw, th, cbp, cpsm, csm, csa (masked)
    uint64_t texa;
    uint64_t page_sig; // hash of g_page_gen across occupied texel pages + g_clut_hash
    bool operator==(const DecodedCacheKey& o) const
    {
        return tex0_sig == o.tex0_sig && texa == o.texa && page_sig == o.page_sig;
    }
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
uint64_t g_dec_use_tick = 0;
uint64_t g_dec_id_next = 1;
constexpr size_t kMaxDecodedCacheEntries = 512;

uint64_t hash_rgba(const uint8_t* data, size_t len)
{
    // Hash EVERY byte (all 4 RGBA channels!) in fast 64-bit chunks so alpha-mask textures
    // with identical RGB (e.g. solid-white UI text/effects) NEVER collide!
    uint64_t h = 14695981039346656037ull;
    const uint8_t* p = data;
    size_t n8 = len >> 3;
    for (size_t i = 0; i < n8; i++, p += 8) {
        uint64_t v;
        std::memcpy(&v, p, 8);
        h ^= v;
        h *= 1099511628211ull;
    }
    for (size_t i = n8 << 3; i < len; i++) {
        h ^= data[i];
        h *= 1099511628211ull;
    }
    h ^= len;
    h *= 1099511628211ull;
    return h;
}

uint64_t compute_tex_page_sig(uint64_t tex0, bool has_clut)
{
    using namespace gs::detail;
    uint32_t tbp = static_cast<uint32_t>(bits(tex0, 0, 14));
    uint32_t tbw = static_cast<uint32_t>(bits(tex0, 14, 6));
    uint32_t psm = static_cast<uint32_t>(bits(tex0, 20, 6));
    uint32_t tw = std::min<uint32_t>(static_cast<uint32_t>(bits(tex0, 26, 4)), 10);
    uint32_t th = std::min<uint32_t>(static_cast<uint32_t>(bits(tex0, 30, 4)), 10);
    uint32_t w = 1u << tw;
    uint32_t h = 1u << th;

    PageSet pages;
    rect_pages(psm, tbp, tbw, 0, 0, static_cast<int>(w) - 1, static_cast<int>(h) - 1, pages);
    uint64_t sig = 14695981039346656037ull;
    for (uint32_t p = 0; p < kPages; p++) {
        if (pages.test(p)) {
            sig ^= (static_cast<uint64_t>(p) << 32) | g_page_gen[p];
            sig *= 1099511628211ull;
        }
    }
    if (has_clut) {
        sig ^= g_clut_hash;
        sig *= 1099511628211ull;
    }
    return sig;
}

uint64_t g_clut_cbp0_gen = ~0ull;
uint64_t g_clut_cbp1_gen = ~0ull;
uint32_t g_clut_cbp0_addr = ~0u;
uint32_t g_clut_cbp1_addr = ~0u;

void safe_clut_load(uint64_t tex0, uint64_t texclut)
{
    using namespace gs::detail;
    uint32_t psm = static_cast<uint32_t>(bits(tex0, 20, 6));
    bool is_pal = (psm == PSMT8 || psm == PSMT4 || psm == PSMT8H || psm == PSMT4HL || psm == PSMT4HH);
    if (!is_pal) {
        return;
    }
    uint32_t cld = static_cast<uint32_t>(bits(tex0, 61, 3));
    if (cld == 0) {
        return;
    }
    uint32_t cbp = static_cast<uint32_t>(bits(tex0, 37, 14));
    uint32_t page = (cbp / 32) % kPages;
    uint64_t pgen = g_page_gen[page] | (static_cast<uint64_t>(g_page_gen[(page + 1) % kPages]) << 32);

    // If CLD==4/5 (load only when CBP != CBP0/1) but VRAM at CBP was overwritten since last load,
    // promote to CLD=2/3 so gs::detail::clut_load reloads the updated palette cleanly.
    uint64_t eff_tex0 = tex0;
    if (cld == 4 && g_clut_cbp0_addr == cbp && g_clut_cbp0_gen != pgen) {
        eff_tex0 = (tex0 & ~(7ull << 61)) | (2ull << 61);
    }
    else if (cld == 5 && g_clut_cbp1_addr == cbp && g_clut_cbp1_gen != pgen) {
        eff_tex0 = (tex0 & ~(7ull << 61)) | (3ull << 61);
    }

    clut_load(eff_tex0, texclut);

    if (cld == 2 || cld == 4) {
        g_clut_cbp0_addr = cbp;
        g_clut_cbp0_gen = pgen;
    }
    else if (cld == 3 || cld == 5) {
        g_clut_cbp1_addr = cbp;
        g_clut_cbp1_gen = pgen;
    }
}

std::shared_ptr<const DecodedTexture> resolve_decoded_texture(uint64_t tex0, uint64_t texa, uint64_t texclut, bool load_clut)
{
    using namespace gs::detail;
    uint32_t psm = static_cast<uint32_t>(bits(tex0, 20, 6));
    uint32_t tw = std::min<uint32_t>(static_cast<uint32_t>(bits(tex0, 26, 4)), 10);
    uint32_t th = std::min<uint32_t>(static_cast<uint32_t>(bits(tex0, 30, 4)), 10);
    uint32_t w = 1u << tw;
    uint32_t h = 1u << th;

    bool is_pal = (psm == PSMT8 || psm == PSMT4 || psm == PSMT8H || psm == PSMT4HL || psm == PSMT4HH);
    if (load_clut && is_pal) {
        // Ensure CLUT buffer has the palette for this TEX0 (even if CLD==0 in static/skinned hooks,
        // force load if CLD != 0; if CLD == 0 keep current CLUT buffer as PS2 hardware does).
        safe_clut_load(tex0, texclut);
    }

    // Mask out TCC/TFX/CLD bits that don't affect decoded texels (keep tbp, tbw, psm, tw, th, cbp, cpsm, csm, csa)
    constexpr uint64_t kTex0Mask = ((1ull << 34) - 1ull) | (((1ull << 24) - 1ull) << 37);
    uint64_t tex0_sig = tex0 & kTex0Mask;
    uint64_t page_sig = compute_tex_page_sig(tex0, is_pal);
    DecodedCacheKey key { tex0_sig, texa, page_sig };

    g_dec_use_tick++;
    if (auto it = g_dec_cache.find(key); it != g_dec_cache.end()) {
        it->second.last_use = g_dec_use_tick;
        return it->second.tex;
    }

    // Evict oldest quarter if cache exceeds bound
    if (g_dec_cache.size() >= kMaxDecodedCacheEntries) {
        std::vector<std::pair<uint64_t, DecodedCacheKey>> order;
        order.reserve(g_dec_cache.size());
        for (const auto& [k, v] : g_dec_cache) {
            order.push_back({ v.last_use, k });
        }
        std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        size_t evict = order.size() / 4;
        for (size_t i = 0; i < evict; i++) {
            g_dec_cache.erase(order[i].second);
        }
    }

    auto dec = std::make_shared<DecodedTexture>();
    dec->cache_id = g_dec_id_next++;
    dec->width = w;
    dec->height = h;
    dec->rgba.resize(static_cast<size_t>(w) * h * 4);
    decode_texture(tex0, texa, w, h, reinterpret_cast<uint32_t*>(dec->rgba.data()));

    // Check HD texture replacement pack (gs::texrep::lookup) for paletted textures
    if (gs::texrep::active() && (psm == PSMT8 || psm == PSMT4 || psm == PSMT8H || psm == PSMT4HL || psm == PSMT4HH)) {
        uint32_t tbp = static_cast<uint32_t>(bits(tex0, 0, 14));
        uint32_t tbw = static_cast<uint32_t>(bits(tex0, 14, 6));
        uint32_t bpp = (psm == PSMT4 || psm == PSMT4HL || psm == PSMT4HH) ? 4u : 8u;
        std::vector<uint8_t> idx_bytes(static_cast<size_t>(w) * h);
        for (uint32_t y = 0; y < h; y++) {
            for (uint32_t x = 0; x < w; x++) {
                idx_bytes[static_cast<size_t>(y) * w + x] = static_cast<uint8_t>(read_pixel(psm, tbp, tbw, x, y));
            }
        }
        uint32_t pal[256] {};
        texture_palette(tex0, texa, pal);
        uint64_t tkey = gs::texdump::key(bpp, w, h, idx_bytes.data());
        int hd_scale = 1;
        uint64_t hd_id = 0;
        bool pending = false;
        if (auto hd = gs::texrep::lookup(tkey, w, h, bpp, idx_bytes.data(), pal, &hd_scale, &hd_id, &pending)) {
            if (hd_scale >= 1 && hd->size() >= static_cast<size_t>(w * hd_scale) * (h * hd_scale)) {
                uint32_t nw = w * static_cast<uint32_t>(hd_scale);
                uint32_t nh = h * static_cast<uint32_t>(hd_scale);
                dec->width = nw;
                dec->height = nh;
                dec->rgba.resize(static_cast<size_t>(nw) * nh * 4);
                uint32_t* dst = reinterpret_cast<uint32_t*>(dec->rgba.data());
                for (size_t i = 0; i < static_cast<size_t>(nw) * nh; i++) {
                    uint32_t px = (*hd)[i];
                    uint32_t a = ((px >> 24) & 0xFFu) >> 1; // Convert 0..255 HD alpha -> PS2 0..128
                    dst[i] = (px & 0x00FFFFFFu) | (a << 24);
                }
            }
        }
    }

    dec->content_hash = hash_rgba(dec->rgba.data(), dec->rgba.size());
    g_dec_cache.emplace(key, DecodedCacheEntry { dec, g_dec_use_tick });
    return dec;
}

void record_camera(RenderFrame& f, uint64_t cam_id, const float world_view[4][4], const float view_screen[4][4])
{
    for (auto& c : f.cameras) {
        if (c.camera_id == cam_id) {
            std::memcpy(c.world_view.data(), world_view, 64);
            std::memcpy(c.view_screen.data(), view_screen, 64);
            c.screen_w = static_cast<float>(f.screen_w);
            c.screen_h = static_cast<float>(f.screen_h);
            c.valid = true;
            return;
        }
    }
    CameraState cs;
    cs.camera_id = cam_id;
    std::memcpy(cs.world_view.data(), world_view, 64);
    std::memcpy(cs.view_screen.data(), view_screen, 64);
    cs.screen_w = static_cast<float>(f.screen_w);
    cs.screen_h = static_cast<float>(f.screen_h);
    cs.valid = true;
    f.cameras.push_back(cs);
}

void emit_ui_tri(RenderFrame& f, DynamicPrimCmd& cmd,
    const GsCaptureState::PendingVtx& a,
    const GsCaptureState::PendingVtx& b,
    const GsCaptureState::PendingVtx& c,
    const float uv_bounds[4])
{
    f.ui_verts.push_back({ a.x, a.y, a.z, a.u, a.v, a.rgba, uv_bounds[0], uv_bounds[1], uv_bounds[2], uv_bounds[3] });
    f.ui_verts.push_back({ b.x, b.y, b.z, b.u, b.v, b.rgba, uv_bounds[0], uv_bounds[1], uv_bounds[2], uv_bounds[3] });
    f.ui_verts.push_back({ c.x, c.y, c.z, c.u, c.v, c.rgba, uv_bounds[0], uv_bounds[1], uv_bounds[2], uv_bounds[3] });
    cmd.vert_count += 3;
}

void compute_sprite_uv_bounds(bool enable, float tw, float th,
    float u0, float u1, float v0, float v1, float out_bounds[4])
{
    out_bounds[0] = -1e9f;
    out_bounds[1] = -1e9f;
    out_bounds[2] =  1e9f;
    out_bounds[3] =  1e9f;
    if (!enable || tw <= 0.0f || th <= 0.0f) {
        return;
    }
    float umin = std::min(u0, u1);
    float umax = std::max(u0, u1);
    float vmin = std::min(v0, v1);
    float vmax = std::max(v0, v1);
    float half_u = 0.5f / tw;
    float half_v = 0.5f / th;
    if (umin >= 0.0f && umax <= 1.0f) {
        if (umax - umin > 2.0f * half_u) {
            out_bounds[0] = umin + half_u;
            out_bounds[2] = umax - half_u;
        }
        else {
            float mid = 0.5f * (umin + umax);
            out_bounds[0] = mid;
            out_bounds[2] = mid;
        }
    }
    if (vmin >= 0.0f && vmax <= 1.0f) {
        if (vmax - vmin > 2.0f * half_v) {
            out_bounds[1] = vmin + half_v;
            out_bounds[3] = vmax - half_v;
        }
        else {
            float mid = 0.5f * (vmin + vmax);
            out_bounds[1] = mid;
            out_bounds[3] = mid;
        }
    }
}

void kick_gs_vertex(RenderFrame& f, int x16, int y16, uint32_t zval, bool is_xyzf, bool draw_kick)
{
    uint64_t attr = (g_gs.prmodecont & 1u) ? g_gs.prim : g_gs.prmode;
    int ctx = static_cast<int>((attr >> 9) & 1u);

    // Filter out offscreen scratch-buffer renders and RGB-masked passes so they never pollute the main display!
    uint64_t frame_reg = g_gs.frame[ctx];
    uint32_t fbp = static_cast<uint32_t>(frame_reg & 0x1FFu) * 32u;
    uint32_t fbmsk = static_cast<uint32_t>(frame_reg >> 32);
    if ((fbmsk & 0x00FFFFFFu) == 0x00FFFFFFu) {
        return; // RGB color writes completely masked (Z/alpha-only pass)
    }
    if (g_screen_fbps_known && fbp != g_screen_fbp0 && fbp != g_screen_fbp1) {
        return; // Offscreen scratch render target (not main screen)
    }

    float sw = static_cast<float>(std::max(1, f.screen_w));
    float sh = static_cast<float>(std::max(1, f.screen_h));
    int ox = static_cast<int>(g_gs.xyoffset[ctx] & 0xFFFFu);
    int oy = static_cast<int>((g_gs.xyoffset[ctx] >> 32) & 0xFFFFu);
    float px = static_cast<float>(x16 - ox) / 16.0f;
    float py = static_cast<float>(y16 - oy) / 16.0f;

    float ndc_x = (px / sw) * 2.0f - 1.0f;
    float ndc_y = (py / sh) * 2.0f - 1.0f;

    // Normalize Z according to active ZBUF format (PSMZ32 = 32-bit, PSMZ24 = 24-bit, PSMZ16 = 16-bit)
    double z_denom = 4294967296.0;
    if (is_xyzf) {
        z_denom = 16777216.0;
    }
    else {
        uint32_t zpsm = static_cast<uint32_t>((g_gs.zbuf[ctx] >> 24) & 0xFu);
        if (zpsm == 0x1) z_denom = 16777216.0;
        else if (zpsm == 0x2 || zpsm == 0xA) z_denom = 65536.0;
    }
    float ndc_z = std::clamp(static_cast<float>(static_cast<double>(zval) / z_denom), 0.0f, 1.0f);

    uint64_t tex0 = g_gs.tex0[ctx];
    bool fst = ((attr >> 8) & 1u) != 0;
    uint32_t tw_log = std::min<uint32_t>(static_cast<uint32_t>((tex0 >> 26) & 0xFu), 10u);
    uint32_t th_log = std::min<uint32_t>(static_cast<uint32_t>((tex0 >> 30) & 0xFu), 10u);
    float tw = static_cast<float>(1u << tw_log);
    float th = static_cast<float>(1u << th_log);
    float u = fst ? (static_cast<float>(g_gs.u16) / (16.0f * std::max(1.0f, tw)))
                  : (g_gs.q != 0.0f ? g_gs.s / g_gs.q : g_gs.s);
    float v = fst ? (static_cast<float>(g_gs.v16) / (16.0f * std::max(1.0f, th)))
                  : (g_gs.q != 0.0f ? g_gs.t / g_gs.q : g_gs.t);

    GsCaptureState::PendingVtx pv { ndc_x, ndc_y, ndc_z, u, v, g_gs.rgba };
    int ptype = static_cast<int>(g_gs.prim & 7u);
    bool iip = ((attr >> 3) & 1u) != 0;
    bool tme = ((attr >> 4) & 1u) != 0;
    uint32_t effective_prim = static_cast<uint32_t>((g_gs.prim & 7u) | (attr & ~7u));

    auto append_cmd = [&](bool is_lines) -> DynamicPrimCmd& {
        std::shared_ptr<const DecodedTexture> dec_tex;
        if (tme) {
            dec_tex = resolve_decoded_texture(tex0, g_gs.texa, g_gs.texclut, false);
        }
        if (!f.commands.empty() && f.commands.back().kind == CommandKind::DynamicPrim) {
            DynamicPrimCmd& prev = f.dynamic_prims[f.commands.back().index];
            if (prev.is_lines == is_lines
                && prev.mat.decoded_tex == dec_tex
                && prev.mat.tex0 == tex0
                && prev.mat.tex1 == g_gs.tex1[ctx]
                && prev.mat.clamp == g_gs.clamp[ctx]
                && prev.mat.alpha == g_gs.alpha[ctx]
                && prev.mat.test == g_gs.test[ctx]
                && prev.mat.zbuf == g_gs.zbuf[ctx]
                && prev.mat.prim == effective_prim
                && prev.scissor.x0 == g_gs.scissor[ctx].x0 && prev.scissor.y0 == g_gs.scissor[ctx].y0
                && prev.scissor.x1 == g_gs.scissor[ctx].x1 && prev.scissor.y1 == g_gs.scissor[ctx].y1
                && prev.first_vert + prev.vert_count == f.ui_verts.size()) {
                return prev;
            }
        }
        DynamicPrimCmd d;
        d.first_vert = static_cast<uint32_t>(f.ui_verts.size());
        d.vert_count = 0;
        d.is_lines = is_lines;
        bool z_test = ((g_gs.test[ctx] >> 16) & 1u) != 0 && (((g_gs.test[ctx] >> 17) & 3u) != 1u);
        d.is_2d = fst || !z_test;
        d.mat.tex_key = g_gs.tex_key_hint;
        d.mat.clut_key = g_gs.clut_key_hint;
        d.mat.tex0 = tex0;
        d.mat.tex1 = g_gs.tex1[ctx];
        d.mat.clamp = g_gs.clamp[ctx];
        d.mat.alpha = g_gs.alpha[ctx];
        d.mat.test = g_gs.test[ctx];
        d.mat.zbuf = g_gs.zbuf[ctx];
        d.mat.prim = effective_prim;
        d.mat.decoded_tex = std::move(dec_tex);
        d.scissor = g_gs.scissor[ctx];
        uint32_t idx = static_cast<uint32_t>(f.dynamic_prims.size());
        f.dynamic_prims.push_back(std::move(d));
        f.commands.push_back({ CommandKind::DynamicPrim, idx });
        return f.dynamic_prims[idx];
    };

    static constexpr float kUnclampedBounds[4] = { -1e9f, -1e9f, 1e9f, 1e9f };

    switch (ptype) {
    case 6: // SPRITE (axis-aligned quad from 2 vertices)
        if (g_gs.vq_count == 0) {
            g_gs.vq[0] = pv;
            g_gs.vq_count = 1;
        }
        else {
            if (draw_kick) {
                auto a = g_gs.vq[0];
                auto b = pv;
                // Sprite uses second vertex's color & Z for entire quad on PS2!
                a.rgba = b.rgba;
                a.z = b.z;
                GsCaptureState::PendingVtx tr { b.x, a.y, b.z, b.u, a.v, b.rgba };
                GsCaptureState::PendingVtx bl { a.x, b.y, b.z, a.u, b.v, b.rgba };
                float bounds[4];
                compute_sprite_uv_bounds(tme && fst, tw, th, a.u, b.u, a.v, b.v, bounds);
                DynamicPrimCmd& cmd = append_cmd(false);
                emit_ui_tri(f, cmd, a, tr, b, bounds);
                emit_ui_tri(f, cmd, a, b, bl, bounds);
            }
            g_gs.vq_count = 0;
        }
        break;
    case 3: // TRIANGLE
        g_gs.vq[g_gs.vq_count++] = pv;
        if (g_gs.vq_count == 3) {
            if (draw_kick) {
                auto v0 = g_gs.vq[0], v1 = g_gs.vq[1], v2 = g_gs.vq[2];
                if (!iip) { v0.rgba = v1.rgba = v2.rgba; }
                float bounds[4];
                compute_sprite_uv_bounds(tme && fst, tw, th,
                    std::min({ v0.u, v1.u, v2.u }), std::max({ v0.u, v1.u, v2.u }),
                    std::min({ v0.v, v1.v, v2.v }), std::max({ v0.v, v1.v, v2.v }), bounds);
                DynamicPrimCmd& cmd = append_cmd(false);
                emit_ui_tri(f, cmd, v0, v1, v2, bounds);
            }
            g_gs.vq_count = 0;
        }
        break;
    case 4: // TRISTRIP
        if (g_gs.vq_count < 2) {
            g_gs.vq[g_gs.vq_count++] = pv;
        }
        else {
            if (draw_kick) {
                auto v0 = g_gs.vq[0], v1 = g_gs.vq[1], v2 = pv;
                if (!iip) { v0.rgba = v1.rgba = v2.rgba; }
                float bounds[4];
                compute_sprite_uv_bounds(tme && fst, tw, th,
                    std::min({ v0.u, v1.u, v2.u }), std::max({ v0.u, v1.u, v2.u }),
                    std::min({ v0.v, v1.v, v2.v }), std::max({ v0.v, v1.v, v2.v }), bounds);
                DynamicPrimCmd& cmd = append_cmd(false);
                emit_ui_tri(f, cmd, v0, v1, v2, bounds);
            }
            g_gs.vq[0] = g_gs.vq[1];
            g_gs.vq[1] = pv;
        }
        break;
    case 5: // TRIFAN
        if (g_gs.vq_count < 2) {
            g_gs.vq[g_gs.vq_count++] = pv;
        }
        else {
            if (draw_kick) {
                auto v0 = g_gs.vq[0], v1 = g_gs.vq[1], v2 = pv;
                if (!iip) { v0.rgba = v1.rgba = v2.rgba; }
                float bounds[4];
                compute_sprite_uv_bounds(tme && fst, tw, th,
                    std::min({ v0.u, v1.u, v2.u }), std::max({ v0.u, v1.u, v2.u }),
                    std::min({ v0.v, v1.v, v2.v }), std::max({ v0.v, v1.v, v2.v }), bounds);
                DynamicPrimCmd& cmd = append_cmd(false);
                emit_ui_tri(f, cmd, v0, v1, v2, bounds);
            }
            g_gs.vq[1] = pv;
        }
        break;
    case 1: // LINE
        g_gs.vq[g_gs.vq_count++] = pv;
        if (g_gs.vq_count == 2) {
            if (draw_kick) {
                auto v0 = g_gs.vq[0], v1 = g_gs.vq[1];
                if (!iip) { v0.rgba = v1.rgba; }
                DynamicPrimCmd& cmd = append_cmd(true);
                f.ui_verts.push_back({ v0.x, v0.y, v0.z, v0.u, v0.v, v0.rgba, kUnclampedBounds[0], kUnclampedBounds[1], kUnclampedBounds[2], kUnclampedBounds[3] });
                f.ui_verts.push_back({ v1.x, v1.y, v1.z, v1.u, v1.v, v1.rgba, kUnclampedBounds[0], kUnclampedBounds[1], kUnclampedBounds[2], kUnclampedBounds[3] });
                cmd.vert_count += 2;
            }
            g_gs.vq_count = 0;
        }
        break;
    case 2: // LINESTRIP
        if (g_gs.vq_count == 0) {
            g_gs.vq[0] = pv;
            g_gs.vq_count = 1;
        }
        else {
            if (draw_kick) {
                auto v0 = g_gs.vq[0], v1 = pv;
                if (!iip) { v0.rgba = v1.rgba; }
                DynamicPrimCmd& cmd = append_cmd(true);
                f.ui_verts.push_back({ v0.x, v0.y, v0.z, v0.u, v0.v, v0.rgba, kUnclampedBounds[0], kUnclampedBounds[1], kUnclampedBounds[2], kUnclampedBounds[3] });
                f.ui_verts.push_back({ v1.x, v1.y, v1.z, v1.u, v1.v, v1.rgba, kUnclampedBounds[0], kUnclampedBounds[1], kUnclampedBounds[2], kUnclampedBounds[3] });
                cmd.vert_count += 2;
            }
            g_gs.vq[0] = pv;
        }
        break;
    default:
        break;
    }
}

inline bool is_adc_skip(int8_t flag_byte)
{
    uint32_t flag = static_cast<uint32_t>(static_cast<int32_t>(flag_byte));
    return ((((flag & 0xFFFFu) + 0x7FFFu) & 0x8000u) != 0);
}

} // namespace

void set_vk_active(bool on)
{
    g_vk_active.store(on, std::memory_order_release);
}

bool vk_active()
{
    return g_vk_active.load(std::memory_order_acquire);
}

FramePair acquire_frame_pair()
{
    std::lock_guard<std::mutex> lock(g_pub_mutex);
    return { g_prev_frame, g_curr_frame, g_prev_time, g_curr_time, g_pub_seq };
}

void drain_invalidations(std::vector<uint64_t>& out_meshes, std::vector<uint64_t>& out_textures)
{
    std::lock_guard<std::mutex> lock(g_inv_mutex);
    out_meshes.swap(g_inv_meshes);
    out_textures.swap(g_inv_textures);
}

void capture_gif_path_end()
{
    g_gs.gif_nloop = 0;
    g_gs.gif_reg = 0;
    g_gs.gif_eop = true;
    g_gs.packed_q = 1.0f;
}

void capture_gs_reg(int addr, uint64_t v)
{
    // Register & VRAM transfer state MUST be tracked unconditionally, even when !g_in_frame
    // (boot uploads, fontInit, sceGsSwapDBuff DrawEnv setup, loading screens)!
    switch (addr) {
    case 0x00: // PRIM
        g_gs.prim = v;
        g_gs.vq_count = 0;
        break;
    case 0x01: // RGBAQ
        g_gs.rgba = static_cast<uint32_t>(v & 0xFFFFFFFFu);
        {
            uint32_t qb = static_cast<uint32_t>(v >> 32);
            std::memcpy(&g_gs.q, &qb, 4);
        }
        break;
    case 0x02: // ST
        {
            uint32_t sb = static_cast<uint32_t>(v & 0xFFFFFFFFu);
            uint32_t tb = static_cast<uint32_t>(v >> 32);
            std::memcpy(&g_gs.s, &sb, 4);
            std::memcpy(&g_gs.t, &tb, 4);
        }
        break;
    case 0x03: // UV
        g_gs.u16 = static_cast<uint32_t>(v & 0x3FFFu);
        g_gs.v16 = static_cast<uint32_t>((v >> 16) & 0x3FFFu);
        break;
    case 0x04: // XYZF2
    case 0x05: // XYZ2
        if (g_in_frame && g_build_frame) {
            int x16 = static_cast<int>(v & 0xFFFFu);
            int y16 = static_cast<int>((v >> 16) & 0xFFFFu);
            uint32_t zval = (addr == 0x04) ? static_cast<uint32_t>((v >> 32) & 0xFFFFFFu)
                                           : static_cast<uint32_t>(v >> 32);
            kick_gs_vertex(*g_build_frame, x16, y16, zval, addr == 0x04, true);
        }
        break;
    case 0x0C: // XYZF3 (ADC no kick)
    case 0x0D: // XYZ3
        if (g_in_frame && g_build_frame) {
            int x16 = static_cast<int>(v & 0xFFFFu);
            int y16 = static_cast<int>((v >> 16) & 0xFFFFu);
            uint32_t zval = (addr == 0x0C) ? static_cast<uint32_t>((v >> 32) & 0xFFFFFFu)
                                           : static_cast<uint32_t>(v >> 32);
            kick_gs_vertex(*g_build_frame, x16, y16, zval, addr == 0x0C, false);
        }
        break;
    case 0x06: // TEX0_1
    case 0x07: // TEX0_2
        g_gs.tex0[addr - 0x06] = v;
        safe_clut_load(v, g_gs.texclut);
        break;
    case 0x08: // CLAMP_1
    case 0x09: // CLAMP_2
        g_gs.clamp[addr - 0x08] = v;
        break;
    case 0x14: // TEX1_1
    case 0x15: // TEX1_2
        g_gs.tex1[addr - 0x14] = v;
        break;
    case 0x16: // TEX2_1 (updates PSM, CBP, CPSM, CSM, CSA, CLD in TEX0 and loads CLUT)
    case 0x17: // TEX2_2
        {
            int c = addr - 0x16;
            constexpr uint64_t kTex2Mask = (0x3Full << 20) | (0x7FFFFFFull << 37);
            g_gs.tex0[c] = (g_gs.tex0[c] & ~kTex2Mask) | (v & kTex2Mask);
            safe_clut_load(g_gs.tex0[c], g_gs.texclut);
        }
        break;
    case 0x18: // XYOFFSET_1
    case 0x19: // XYOFFSET_2
        g_gs.xyoffset[addr - 0x18] = v;
        break;
    case 0x1A: // PRMODECONT
        g_gs.prmodecont = v;
        break;
    case 0x1B: // PRMODE
        g_gs.prmode = v;
        break;
    case 0x1C: // TEXCLUT
        g_gs.texclut = v;
        break;
    case 0x3B: // TEXA
        g_gs.texa = v;
        break;
    case 0x3D: // FOGCOL
        g_gs.fogcol = v;
        break;
    case 0x40: // SCISSOR_1
    case 0x41: // SCISSOR_2
        {
            int c = addr - 0x40;
            g_gs.scissor[c].x0 = static_cast<int32_t>(v & 0x7FFu);
            g_gs.scissor[c].x1 = static_cast<int32_t>(((v >> 16) & 0x7FFu) + 1);
            g_gs.scissor[c].y0 = static_cast<int32_t>((v >> 32) & 0x7FFu);
            g_gs.scissor[c].y1 = static_cast<int32_t>(((v >> 48) & 0x7FFu) + 1);
        }
        break;
    case 0x42: // ALPHA_1
    case 0x43: // ALPHA_2
        g_gs.alpha[addr - 0x42] = v;
        break;
    case 0x47: // TEST_1
    case 0x48: // TEST_2
        g_gs.test[addr - 0x47] = v;
        break;
    case 0x4C: // FRAME_1
    case 0x4D: // FRAME_2
        g_gs.frame[addr - 0x4C] = v;
        break;
    case 0x4E: // ZBUF_1
    case 0x4F: // ZBUF_2
        g_gs.zbuf[addr - 0x4E] = v;
        break;
    case 0x50: // BITBLTBUF
        g_gs.bitbltbuf = v;
        break;
    case 0x51: // TRXPOS
        g_gs.trxpos = v;
        break;
    case 0x52: // TRXREG
        g_gs.trxreg = v;
        break;
    case 0x53: // TRXDIR
        gs::detail::transfer_start(g_gs.bitbltbuf, g_gs.trxpos, g_gs.trxreg, static_cast<uint32_t>(v & 3u));
        break;
    case 0x54: // HWREG
        {
            uint32_t words[2] = { static_cast<uint32_t>(v & 0xFFFFFFFFu), static_cast<uint32_t>(v >> 32) };
            gs::detail::transfer_data(words, 2);
        }
        break;
    default:
        break;
    }
}

void capture_gif_packet(const void* data, size_t qwc, uint64_t tex_key_hint, uint64_t clut_key_hint)
{
    ps2::HostAllocScope host_alloc;
    if (!data || qwc == 0) {
        return;
    }
    g_gs.tex_key_hint = tex_key_hint;
    g_gs.clut_key_hint = clut_key_hint;

    const uint64_t* qw = static_cast<const uint64_t*>(data);
    size_t i = 0;

    while (i < qwc) {
        // Start a new GIF tag if no loops remain
        if (g_gs.gif_nloop == 0) {
            uint64_t lo = qw[i * 2 + 0];
            uint64_t hi = qw[i * 2 + 1];
            i++;

            g_gs.gif_nloop = static_cast<uint32_t>(lo & 0x7FFFu);
            g_gs.gif_eop = ((lo >> 15) & 1u) != 0;
            bool pre = ((lo >> 46) & 1u) != 0;
            uint32_t prim_val = static_cast<uint32_t>((lo >> 47) & 0x7FFu);
            g_gs.gif_flg = static_cast<uint32_t>((lo >> 58) & 3u);
            g_gs.gif_nreg = static_cast<uint32_t>((lo >> 60) & 0xFu);
            if (g_gs.gif_nreg == 0) g_gs.gif_nreg = 16;
            g_gs.gif_regs = hi;
            g_gs.gif_reg = 0;
            g_gs.packed_q = 1.0f;

            if (pre && g_gs.gif_flg != 2 && g_gs.gif_flg != 3) {
                capture_gs_reg(0x00, prim_val);
            }
            continue;
        }

        if (g_gs.gif_flg == 2 || g_gs.gif_flg == 3) {
            // IMAGE mode: feed raw pixel/CLUT data directly into swizzled 4 MiB PS2 GS VRAM!
            size_t avail = std::min(static_cast<size_t>(g_gs.gif_nloop), qwc - i);
            const uint32_t* words = reinterpret_cast<const uint32_t*>(&qw[i * 2]);
            gs::detail::transfer_data(words, avail * 4);
            i += avail;
            g_gs.gif_nloop -= static_cast<uint32_t>(avail);
            continue;
        }

        if (g_gs.gif_flg == 0) {
            // PACKED mode
            uint64_t d0 = qw[i * 2 + 0];
            uint64_t d1 = qw[i * 2 + 1];
            i++;

            uint32_t reg = static_cast<uint32_t>((g_gs.gif_regs >> (g_gs.gif_reg * 4)) & 0xFu);
            switch (reg) {
            case 0x0: // PRIM
                capture_gs_reg(0x00, d0 & 0x7FFu);
                break;
            case 0x1: // RGBAQ (packed: R=0..7, G=32..39, B=64..71, A=96..103; Q comes from packed_q!)
                {
                    uint32_t R = static_cast<uint32_t>(d0 & 0xFFu);
                    uint32_t G = static_cast<uint32_t>((d0 >> 32) & 0xFFu);
                    uint32_t B = static_cast<uint32_t>(d1 & 0xFFu);
                    uint32_t A = static_cast<uint32_t>((d1 >> 32) & 0xFFu);
                    g_gs.rgba = R | (G << 8) | (B << 16) | (A << 24);
                    g_gs.q = g_gs.packed_q;
                }
                break;
            case 0x2: // ST (d0=S|T, d1 lo=packed_q; Q does not take effect until next packed RGBAQ!)
                {
                    uint32_t sb = static_cast<uint32_t>(d0 & 0xFFFFFFFFu);
                    uint32_t tb = static_cast<uint32_t>(d0 >> 32);
                    uint32_t qb = static_cast<uint32_t>(d1 & 0xFFFFFFFFu);
                    std::memcpy(&g_gs.s, &sb, 4);
                    std::memcpy(&g_gs.t, &tb, 4);
                    std::memcpy(&g_gs.packed_q, &qb, 4);
                }
                break;
            case 0x3: // UV
                g_gs.u16 = static_cast<uint32_t>(d0 & 0x3FFFu);
                g_gs.v16 = static_cast<uint32_t>((d0 >> 32) & 0x3FFFu);
                break;
            case 0x4: // XYZF2
            case 0x5: // XYZ2
                if (g_in_frame && g_build_frame) {
                    int x16 = static_cast<int>(d0 & 0xFFFFu);
                    int y16 = static_cast<int>((d0 >> 32) & 0xFFFFu);
                    uint32_t zval = (reg == 0x4) ? static_cast<uint32_t>((d1 >> 4) & 0xFFFFFFu)
                                                 : static_cast<uint32_t>(d1 & 0xFFFFFFFFu);
                    bool adc = ((d1 >> 47) & 1u) != 0;
                    kick_gs_vertex(*g_build_frame, x16, y16, zval, reg == 0x4, !adc);
                }
                break;
            case 0x6: // TEX0_1
            case 0x7: // TEX0_2
                capture_gs_reg(static_cast<int>(reg), d0);
                break;
            case 0x8: // CLAMP_1
            case 0x9: // CLAMP_2
                capture_gs_reg(static_cast<int>(reg), d0);
                break;
            case 0xC: // XYZF3
            case 0xD: // XYZ3
                if (g_in_frame && g_build_frame) {
                    int x16 = static_cast<int>(d0 & 0xFFFFu);
                    int y16 = static_cast<int>((d0 >> 32) & 0xFFFFu);
                    uint32_t zval = (reg == 0xC) ? static_cast<uint32_t>((d1 >> 4) & 0xFFFFFFu)
                                                 : static_cast<uint32_t>(d1 & 0xFFFFFFFFu);
                    kick_gs_vertex(*g_build_frame, x16, y16, zval, reg == 0xC, false);
                }
                break;
            case 0xE: // A+D
                capture_gs_reg(static_cast<int>(d1 & 0xFFu), d0);
                break;
            default:
                break;
            }

            if (++g_gs.gif_reg == g_gs.gif_nreg) {
                g_gs.gif_reg = 0;
                g_gs.gif_nloop--;
            }
        }
        else { // flg == 1: REGLIST (two 64-bit registers per quadword)
            for (int half = 0; half < 2 && g_gs.gif_nloop > 0; half++) {
                uint32_t reg = static_cast<uint32_t>((g_gs.gif_regs >> (g_gs.gif_reg * 4)) & 0xFu);
                uint64_t val = qw[i * 2 + half];
                if (reg != 0xF) {
                    capture_gs_reg(static_cast<int>(reg), val);
                }
                if (++g_gs.gif_reg == g_gs.gif_nreg) {
                    g_gs.gif_reg = 0;
                    g_gs.gif_nloop--;
                }
            }
            i++;
        }
    }
}

} // namespace render

// ---- C/C++98 Game Bridge Implementation ----

extern "C" {

int PC_VkActive(void)
{
    return render::vk_active() ? 1 : 0;
}

int PC_VkPadFrustumCull(void)
{
    if (!render::vk_active()) {
        return 0;
    }
    return host::settings::get().interpolation ? 1 : 0;
}

void PC_VkSetFrameBuffers(unsigned int fbp0, unsigned int fbp1)
{
    render::g_screen_fbp0 = fbp0;
    render::g_screen_fbp1 = fbp1;
    render::g_screen_fbps_known = true;
}

void PC_VkBeginFrame(int screenW, int screenH, unsigned int clearRgba)
{
    ps2::HostAllocScope host_alloc;
    if (!render::vk_active()) {
        return;
    }
    if (!render::g_build_frame) {
        render::g_build_frame = std::make_unique<render::RenderFrame>();
    }
    render::g_build_frame->clear();
    render::g_build_frame->screen_w = screenW > 0 ? screenW : 512;
    render::g_build_frame->screen_h = screenH > 0 ? screenH : 448;
    render::g_build_frame->clear_rgba = clearRgba;
    // Note: do NOT overwrite g_gs.xyoffset / scissor / frame here if SwapDoubleBuffer already set them!
    // Only seed defaults if xyoffset[0] has never been written yet.
    if (render::g_gs.xyoffset[0] == 0) {
        render::g_gs.xyoffset[0] = (static_cast<uint64_t>((2048 - render::g_build_frame->screen_w / 2) << 4))
            | (static_cast<uint64_t>((2048 - render::g_build_frame->screen_h / 2) << 4) << 32);
        render::g_gs.scissor[0] = { 0, 0, render::g_build_frame->screen_w, render::g_build_frame->screen_h };
    }
    render::g_in_frame = true;
}

void PC_VkEndFrame(void)
{
    ps2::HostAllocScope host_alloc;
    if (!render::g_in_frame || !render::g_build_frame) {
        return;
    }
    render::g_in_frame = false;

    auto now = std::chrono::steady_clock::now();
    std::shared_ptr<render::RenderFrame> finished(render::g_build_frame.release());
    {
        // Attach mesh destructor invalidations atomically to the RenderFrame that replaces them,
        // so the display thread never drains them prematurely while re-rendering the previous frame!
        std::lock_guard<std::mutex> inv_lock(render::g_inv_mutex);
        finished->invalidated_meshes.swap(render::g_inv_meshes);
        render::g_inv_textures.clear();
    }
    {
        std::lock_guard<std::mutex> lock(render::g_pub_mutex);
        finished->frame_id = ++render::g_pub_seq;
        static const uint64_t dump_f = [] {
            const char* e = std::getenv("IMOQ_VK_DUMP_FRAME");
            return e && *e ? std::strtoull(e, nullptr, 10) : 0ull;
        }();
        if (dump_f && finished->frame_id == dump_f) {
            ps2_log("[vk-dump] frame %llu: %zu cmds (%zu static, %zu skinned, %zu shadow, %zu dyn, %zu post)",
                (unsigned long long)finished->frame_id, finished->commands.size(),
                finished->static_meshes.size(), finished->skinned_meshes.size(),
                finished->shadow_volumes.size(), finished->dynamic_prims.size(), finished->post_fx.size());
            for (size_t i = 0; i < finished->static_meshes.size(); i++) {
                const auto& m = finished->static_meshes[i];
                uint32_t w = m.mat.decoded_tex ? m.mat.decoded_tex->width : 0;
                uint32_t h = m.mat.decoded_tex ? m.mat.decoded_tex->height : 0;
                ps2_log("  static[%zu] vnum=%u dyn=%d type=%#x prim=%#x tex0=%#llx(%ux%u) clamp=%#llx alpha=%#llx test=%#llx uvOff=(%.3f,%.3f) lw=(%.1f,%.1f,%.1f) scale=%.3f",
                    i, m.vertex_num, (int)m.dynamic_verts, m.model_type, m.mat.prim,
                    (unsigned long long)m.mat.tex0, w, h, (unsigned long long)m.mat.clamp,
                    (unsigned long long)m.mat.alpha, (unsigned long long)m.mat.test,
                    m.mat.uv_offset[0], m.mat.uv_offset[1],
                    m.local_world[12], m.local_world[13], m.local_world[14], m.vertex_scale);
            }
            for (size_t i = 0; i < finished->skinned_meshes.size(); i++) {
                const auto& sk = finished->skinned_meshes[i];
                uint32_t w = sk.mat.decoded_tex ? sk.mat.decoded_tex->width : 0;
                uint32_t h = sk.mat.decoded_tex ? sk.mat.decoded_tex->height : 0;
                ps2_log("  skinned[%zu] vnum=%u ofs=%u bones=%u bflag=%u tex0=%#llx(%ux%u) clamp=%#llx alpha=%#llx test=%#llx uvOff=(%.3f,%.3f)",
                    i, sk.vertex_num, sk.offset_num, sk.bone_count, sk.bone_flag,
                    (unsigned long long)sk.mat.tex0, w, h, (unsigned long long)sk.mat.clamp,
                    (unsigned long long)sk.mat.alpha, (unsigned long long)sk.mat.test,
                    sk.mat.uv_offset[0], sk.mat.uv_offset[1]);
            }
            for (size_t i = 0; i < finished->dynamic_prims.size(); i++) {
                const auto& d = finished->dynamic_prims[i];
                uint32_t w = d.mat.decoded_tex ? d.mat.decoded_tex->width : 0;
                uint32_t h = d.mat.decoded_tex ? d.mat.decoded_tex->height : 0;
                ps2_log("  dyn[%zu] verts=%u prim=%#x tex0=%#llx(%ux%u) clamp=%#llx alpha=%#llx test=%#llx",
                    i, d.vert_count, d.mat.prim, (unsigned long long)d.mat.tex0, w, h,
                    (unsigned long long)d.mat.clamp, (unsigned long long)d.mat.alpha, (unsigned long long)d.mat.test);
            }
        }
        render::g_prev_frame = std::move(render::g_curr_frame);
        render::g_prev_time = render::g_curr_time;
        render::g_curr_frame = std::move(finished);
        render::g_curr_time = now;
    }
}

void PC_VkExecStaticMesh(void* raw)
{
    ps2::HostAllocScope host_alloc;
    if (!render::g_in_frame || !render::g_build_frame || !raw) {
        return;
    }
    const auto* in = static_cast<const PcVkStaticMesh*>(raw);
    render::RenderFrame& f = *render::g_build_frame;
    f.has_3d = true;
    render::record_camera(f, in->cameraId, in->worldView, in->viewScreen);

    render::StaticMeshCmd cmd;
    cmd.instance_id = in->instanceId;
    cmd.camera_id = in->cameraId;
    cmd.mesh_key = in->meshKey;
    std::memcpy(cmd.local_world.data(), in->localWorld, 64);
    std::memcpy(cmd.light_normal.data(), in->lightNormal, 64);
    std::memcpy(cmd.light_color.data(), in->lightColor, 64);
    std::memcpy(cmd.fog, in->fog, sizeof(cmd.fog));
    cmd.fog_color = in->fogColor;
    cmd.vertex_scale = in->vertexScale;
    cmd.vertex_num = in->vertexNum;
    cmd.model_type = in->modelType;
    cmd.dynamic_verts = in->dynamicVerts != 0;

    cmd.mat.tex_key = in->texKey;
    cmd.mat.clut_key = in->clutKey;
    cmd.mat.tex0 = in->tex0;
    cmd.mat.tex1 = in->tex1;
    cmd.mat.clamp = in->clamp;
    cmd.mat.alpha = in->alpha;
    cmd.mat.test = in->test;
    cmd.mat.zbuf = in->zbuf;
    cmd.mat.prim = in->prim;
    cmd.mat.transparency = in->transparency;
    cmd.mat.uv_offset[0] = in->uvOffset[0];
    cmd.mat.uv_offset[1] = in->uvOffset[1];
    cmd.mat.is_water_refract = in->isWaterRefract != 0;
    if ((in->prim & 0x10u) && !cmd.mat.is_water_refract && in->tex0 != 0) {
        cmd.mat.decoded_tex = render::resolve_decoded_texture(in->tex0, render::g_gs.texa, render::g_gs.texclut, true);
    }
    cmd.scissor = { static_cast<int32_t>(in->scissor[0]), static_cast<int32_t>(in->scissor[1]),
                    static_cast<int32_t>(in->scissor[2]), static_cast<int32_t>(in->scissor[3]) };

    cmd.src_vertex = in->vertex;
    cmd.src_normal = in->normal;
    cmd.src_color = in->color;
    cmd.src_st = in->st;

    // For dynamic meshes (morpher/water/fieldmesh), snapshot converted triangle list into RenderFrame
    // so it stays immutable across threads and frames.
    if (cmd.dynamic_verts && in->vertex && in->normal && in->vertexNum >= 3) {
        cmd.dynamic_first_vert = static_cast<uint32_t>(f.dynamic_verts.size());
        float vscale = in->vertexScale / 4096.0f;
        bool has_col = ((in->modelType & 0x201u) == 0) && in->color != nullptr;
        bool has_st = ((in->modelType & 0x400u) == 0) && in->st != nullptr;

        auto make_vert = [&](uint32_t idx) -> render::StaticVertex {
            render::StaticVertex v {};
            v.px = static_cast<float>(in->vertex[idx * 3 + 0]) * vscale;
            v.py = static_cast<float>(in->vertex[idx * 3 + 1]) * vscale;
            v.pz = static_cast<float>(in->vertex[idx * 3 + 2]) * vscale;
            v.nx = static_cast<float>(in->normal[idx * 4 + 0]) / 127.0f;
            v.ny = static_cast<float>(in->normal[idx * 4 + 1]) / 127.0f;
            v.nz = static_cast<float>(in->normal[idx * 4 + 2]) / 127.0f;
            if (has_col) {
                uint32_t r = in->color[idx * 4 + 0];
                uint32_t g = in->color[idx * 4 + 1];
                uint32_t b = in->color[idx * 4 + 2];
                uint32_t a = in->color[idx * 4 + 3];
                v.rgba = r | (g << 8) | (b << 16) | (a << 24);
            }
            else {
                v.rgba = 0x80808080u;
            }
            if (has_st) {
                // Static mesh ST is unsigned 16-bit divided by 256.0 (ROW.z = 1/16, ITOF12 / (1/16) = / 256.0)!
                v.u = static_cast<float>(in->st[idx * 2 + 0]) / 256.0f;
                v.v = static_cast<float>(in->st[idx * 2 + 1]) / 256.0f;
            }
            return v;
        };

        float min_u = 1e9f, max_u = -1e9f, min_v = 1e9f, max_v = -1e9f;
        for (uint32_t i = 2; i < in->vertexNum; i++) {
            if (render::is_adc_skip(in->normal[i * 4 + 3])) {
                continue;
            }
            render::StaticVertex v0 = make_vert(i - 2);
            render::StaticVertex v1 = make_vert(i - 1);
            render::StaticVertex v2 = make_vert(i);
            if (has_st) {
                min_u = std::min({ min_u, v0.u, v1.u, v2.u });
                max_u = std::max({ max_u, v0.u, v1.u, v2.u });
                min_v = std::min({ min_v, v0.v, v1.v, v2.v });
                max_v = std::max({ max_v, v0.v, v1.v, v2.v });
            }
            f.dynamic_verts.push_back(v0);
            f.dynamic_verts.push_back(v1);
            f.dynamic_verts.push_back(v2);
        }
        cmd.dynamic_vert_count = static_cast<uint32_t>(f.dynamic_verts.size()) - cmd.dynamic_first_vert;
        if (has_st && cmd.dynamic_vert_count > 0) {
            cmd.dyn_uv_unit_u = (min_u >= -1e-4f && max_u <= 1.0f + 1e-4f);
            cmd.dyn_uv_unit_v = (min_v >= -1e-4f && max_v <= 1.0f + 1e-4f);
        }
    }

    uint32_t idx = static_cast<uint32_t>(f.static_meshes.size());
    f.static_meshes.push_back(std::move(cmd));
    f.commands.push_back({ render::CommandKind::StaticMesh, idx });
}

void PC_VkExecSkinnedMesh(void* raw)
{
    ps2::HostAllocScope host_alloc;
    if (!render::g_in_frame || !render::g_build_frame || !raw) {
        return;
    }
    const auto* in = static_cast<const PcVkSkinnedMesh*>(raw);
    render::RenderFrame& f = *render::g_build_frame;
    f.has_3d = true;
    render::record_camera(f, in->cameraId, in->worldView, in->viewScreen);

    render::SkinnedMeshCmd cmd;
    cmd.instance_id = in->instanceId;
    cmd.camera_id = in->cameraId;
    cmd.mesh_key = in->meshKey;
    std::memcpy(cmd.local_world.data(), in->localWorld, 64);
    std::memcpy(cmd.light_normal.data(), in->lightNormal, 64);
    std::memcpy(cmd.light_color.data(), in->lightColor, 64);
    std::memcpy(cmd.fog, in->fog, sizeof(cmd.fog));
    cmd.fog_color = in->fogColor;
    cmd.vertex_num = in->vertexNum;
    cmd.offset_num = in->offsetNum;
    cmd.bone_flag = in->boneFlag;
    cmd.bone_count = std::min(in->boneCount, 64u);
    cmd.bone_first = static_cast<uint32_t>(f.bone_pool.size());
    for (uint32_t b = 0; b < cmd.bone_count; b++) {
        render::Mat4 bm {};
        std::memcpy(bm.data(), in->boneMatrices[b], 64);
        f.bone_pool.push_back(bm);
    }

    cmd.mat.tex_key = in->texKey;
    cmd.mat.clut_key = in->clutKey;
    cmd.mat.tex0 = in->tex0;
    cmd.mat.tex1 = in->tex1;
    cmd.mat.clamp = in->clamp;
    cmd.mat.alpha = in->alpha;
    cmd.mat.test = in->test;
    cmd.mat.zbuf = in->zbuf;
    cmd.mat.prim = in->prim;
    cmd.mat.transparency = in->transparency;
    cmd.mat.uv_offset[0] = in->uvOffset[0];
    cmd.mat.uv_offset[1] = in->uvOffset[1];
    if ((in->prim & 0x10u) && in->tex0 != 0) {
        cmd.mat.decoded_tex = render::resolve_decoded_texture(in->tex0, render::g_gs.texa, render::g_gs.texclut, true);
    }
    cmd.scissor = { static_cast<int32_t>(in->scissor[0]), static_cast<int32_t>(in->scissor[1]),
                    static_cast<int32_t>(in->scissor[2]), static_cast<int32_t>(in->scissor[3]) };
    cmd.src_cs_bone_data = in->csBoneData;
    cmd.src_cs_bone_size = in->csBoneSize;

    uint32_t idx = static_cast<uint32_t>(f.skinned_meshes.size());
    f.skinned_meshes.push_back(std::move(cmd));
    f.commands.push_back({ render::CommandKind::SkinnedMesh, idx });
}

void PC_VkExecShadowVolume(void* raw)
{
    ps2::HostAllocScope host_alloc;
    if (!render::g_in_frame || !render::g_build_frame || !raw) {
        return;
    }
    const auto* in = static_cast<const PcVkShadowVolume*>(raw);
    render::RenderFrame& f = *render::g_build_frame;
    f.has_shadows = true;
    f.max_shadow_alpha = std::max(f.max_shadow_alpha, in->shadowAlpha);
    render::record_camera(f, in->cameraId, in->worldView, in->viewScreen);

    render::ShadowVolumeCmd cmd;
    cmd.instance_id = in->instanceId;
    cmd.camera_id = in->cameraId;
    cmd.mesh_key = in->meshKey;
    std::memcpy(cmd.local_world.data(), in->localWorld, 64);
    std::memcpy(cmd.light_normal, in->lightNormal, 16);
    std::memcpy(cmd.shadow_vector, in->shadowVector, 16);
    cmd.vertex_scale = in->vertexScale;
    cmd.shadow_type = in->shadowType;
    cmd.shadow_alpha = in->shadowAlpha;
    cmd.normal_count = in->normalCount;
    cmd.scissor = { static_cast<int32_t>(in->scissor[0]), static_cast<int32_t>(in->scissor[1]),
                    static_cast<int32_t>(in->scissor[2]), static_cast<int32_t>(in->scissor[3]) };
    cmd.src_cs_bone_data = in->csBoneData;
    cmd.src_cs_bone_size = in->csBoneSize;

    uint32_t idx = static_cast<uint32_t>(f.shadow_volumes.size());
    f.shadow_volumes.push_back(cmd);
    f.commands.push_back({ render::CommandKind::ShadowVolume, idx });
}

void PC_VkExecPostFx(void* raw)
{
    ps2::HostAllocScope host_alloc;
    if (!render::g_in_frame || !render::g_build_frame || !raw) {
        return;
    }
    const auto* in = static_cast<const PcVkPostFx*>(raw);
    render::RenderFrame& f = *render::g_build_frame;

    render::PostFxCmd cmd;
    cmd.kind = in->kind;
    cmd.blend_type = in->blendType;
    cmd.color = in->color;
    cmd.z_pos = in->zPos;
    cmd.cx = in->cx;
    cmd.cy = in->cy;
    cmd.sx = in->sx;
    cmd.sy = in->sy;
    cmd.ox = in->ox;
    cmd.oy = in->oy;
    cmd.roll = in->roll;
    cmd.proj_a = in->projA;
    cmd.proj_b = in->projB;
    cmd.scissor = { static_cast<int32_t>(in->scissor[0]), static_cast<int32_t>(in->scissor[1]),
                    static_cast<int32_t>(in->scissor[2]), static_cast<int32_t>(in->scissor[3]) };

    uint32_t idx = static_cast<uint32_t>(f.post_fx.size());
    f.post_fx.push_back(cmd);
    f.commands.push_back({ render::CommandKind::PostFx, idx });
}

void PC_VkInvalidateMesh(const void* key)
{
    if (!key || !render::vk_active()) {
        return;
    }
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(render::g_inv_mutex);
    render::g_inv_meshes.push_back(reinterpret_cast<uintptr_t>(key));
}

void PC_VkInvalidateTexture(const void* key)
{
    if (!key || !render::vk_active()) {
        return;
    }
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(render::g_inv_mutex);
    render::g_inv_textures.push_back(reinterpret_cast<uintptr_t>(key));
}

void PC_VkNoteTexChunk(const void*, unsigned long long, const void*, int, int, int)
{
    // Handled automatically by swizzled 4 MiB PS2 GS shadow VRAM + capture-time decode cache.
}

void PC_VkNoteClutChunk(const void*, unsigned long long, const void*, int)
{
    // Handled automatically by swizzled 4 MiB PS2 GS shadow VRAM + capture-time decode cache.
}

} // extern "C"
