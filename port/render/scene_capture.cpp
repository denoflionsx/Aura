// Scene capture: turns high-level PC_VkExec* calls and streaming GIF packets into immutable
// RenderFrames backed by virtual identity uploads + 4 MiB swizzled PS2 GS shadow VRAM (gs::detail).
#include "render/scene_capture.h"

#include "host/settings.h"
#include "include/pc_timestep.h"
#include "include/pc_vk_render.h"
#include "ps2/gs_internal.h"
#include "ps2/memory.h"
#include "ps2/tex_dump.h"
#include "ps2/tex_replace.h"
#include "ps2/holiday_textures.h"
#include "ps2/timestep.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>

namespace render {

namespace {

std::atomic<bool> g_vk_active { false };

// (before the published frames: their deleter uses the pool, so it must outlive them)
std::mutex g_pool_mutex;
std::vector<std::unique_ptr<RenderFrame>> g_frame_pool;

std::mutex g_pub_mutex;
std::shared_ptr<const RenderFrame> g_prev_frame, g_curr_frame;
std::chrono::steady_clock::time_point g_prev_time, g_curr_time;
uint64_t g_pub_seq = 0;

std::unique_ptr<RenderFrame> acquire_build_frame()
{
    std::lock_guard<std::mutex> lock(g_pool_mutex);
    if (!g_frame_pool.empty()) {
        auto f = std::move(g_frame_pool.back());
        g_frame_pool.pop_back();
        return f;
    }
    return std::make_unique<RenderFrame>();
}

void recycle_frame(RenderFrame* raw)
{
    ps2::HostAllocScope host_alloc;
    raw->clear();
    std::lock_guard<std::mutex> lock(g_pool_mutex);
    if (g_frame_pool.size() < 4) {
        g_frame_pool.emplace_back(raw);
        return;
    }
    delete raw;
}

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
// UI mods' portraits: between the heads layers' tags (port/game/heads.cpp), each slot's view (its
// camera: set on the game's thread), and when a mod last drew one.
bool g_head_drawing = false;
std::atomic<const void*> g_head_views[4] {};
std::atomic<long long> g_heads_wanted_ms { -1000000 };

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
std::vector<const void*> g_inv_meshes;

// Display lists can keep drawing a released mesh. Evict it again after its last draw.
void Retire_Meshes(RenderFrame& frame)
{
    enum State { Released, Drawn, Pending };
    static std::unordered_map<const void*, State> sRetiring;
    auto& keys = frame.invalidated_meshes;
    if (keys.empty() && sRetiring.empty()) {
        return;
    }
    for (const void* key : keys) {
        sRetiring[key] = Released;
    }
    auto mark_drawn = [](const auto& draws) {
        for (const auto& draw : draws) {
            if (auto found = sRetiring.find(draw.mesh_key); found != sRetiring.end()) {
                found->second = Drawn;
            }
        }
    };
    mark_drawn(frame.static_meshes);
    mark_drawn(frame.skinned_meshes);
    mark_drawn(frame.shadow_volumes);
    for (auto entry = sRetiring.begin(); entry != sRetiring.end();) {
        if (entry->second == Drawn) {
            entry->second = Pending;
            ++entry;
        }
        else {
            if (entry->second == Pending) {
                keys.push_back(entry->first);
            }
            entry = sRetiring.erase(entry);
        }
    }
}

std::atomic<uint32_t> g_tex_inv_epoch { 1 };
std::mutex g_tex_inv_mutex;
std::vector<std::pair<const void*, uint32_t>> g_tex_inv_queue;
std::unordered_map<const void*, uint32_t> g_tex_dirty_epoch;
uint32_t g_tex_drained_epoch = 1;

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

// ---- Virtual Identity Upload & Decoded Texture Caches ----

struct VkVUpload;

struct RawSource {
    std::vector<uint8_t> bytes;
    const void* last_data = nullptr;
    uint32_t verified_epoch = 0;
    VkVUpload* last_vup = nullptr;
    uint64_t content_id = 0;
    uint64_t last_use = 0;
    uint32_t texrep_w = 0, texrep_h = 0, texrep_bpp = 0;
    uint64_t texrep_key = 0;
    uint8_t texrep_state = 0; // 0=look it up, 1=no replacement, 2=one that ignores the palette (texrep_rgba_dec)
    std::shared_ptr<const DecodedTexture> texrep_rgba_dec;
};

std::unordered_map<const void*, std::shared_ptr<RawSource>> g_raw_sources;
uint64_t g_raw_source_bytes = 0;
constexpr uint64_t kMaxRawSourceBytes = 64ull << 20;
uint64_t g_next_content_id = 1;
uint64_t g_raw_clock = 0;

struct UploadSlotKey {
    uint64_t bitbltbuf, trxpos, trxreg;
    bool operator==(const UploadSlotKey& o) const { return bitbltbuf == o.bitbltbuf && trxpos == o.trxpos && trxreg == o.trxreg; }
};
struct UploadSlotKeyHash {
    size_t operator()(const UploadSlotKey& k) const
    {
        uint64_t h = (k.bitbltbuf * 0x9e3779b97f4a7c15ull) ^ (k.trxpos * 0xc2b2ae3d27d4eb4full) ^ k.trxreg;
        return static_cast<size_t>(h ^ (h >> 33));
    }
};

struct VkVUpload {
    uint64_t bitbltbuf = 0, trxpos = 0, trxreg = 0;
    uint32_t dbp = 0, dbw = 0, dpsm = 0, w = 0, h = 0;
    std::shared_ptr<RawSource> src;
    std::vector<uint32_t> blocks;
    bool pending = false; // true = lives only in src, not swizzled into g_vram yet
    uint32_t direct_serial = 0;
    uint64_t direct_content_id = 0;
};

std::unordered_map<UploadSlotKey, std::unique_ptr<VkVUpload>, UploadSlotKeyHash> g_vk_vups;
VkVUpload* g_vk_vowner[gs::detail::kBlocks] {};
uint32_t g_vram_block_serial[gs::detail::kBlocks] {};
uint32_t g_tmp_mark[gs::detail::kBlocks] {};
uint32_t g_tmp_gen = 1;
uint32_t g_vram_serial = 1;
uint32_t g_vk_vpending = 0;
uint64_t g_vram_write_gen = 1;

uint32_t next_vram_serial()
{
    uint32_t s = ++g_vram_serial;
    if (s == 0) {
        std::memset(g_vram_block_serial, 0, sizeof(g_vram_block_serial));
        s = ++g_vram_serial;
    }
    return s;
}

void vk_detach(VkVUpload& v)
{
    if (!v.pending) return;
    for (uint32_t b : v.blocks) {
        if (g_vk_vowner[b] == &v) g_vk_vowner[b] = nullptr;
    }
    v.pending = false;
    g_vk_vpending--;
    v.src.reset(); // (read only while pending: kept, it would hold the bytes past evict_raw_sources)
}

// v's blocks now hold content `content_id` in g_vram.
void stamp_direct(VkVUpload& v, uint64_t content_id)
{
    uint32_t ser = next_vram_serial();
    for (uint32_t b : v.blocks) g_vram_block_serial[b] = ser;
    v.direct_serial = ser;
    v.direct_content_id = content_id;
    g_vram_write_gen++;
}

void vk_materialize(VkVUpload& v)
{
    if (!v.pending) return;
    std::shared_ptr<RawSource> src = v.src;
    vk_detach(v);
    if (!src || src->bytes.empty()) return;
    gs::detail::upload_touch(v.bitbltbuf, v.trxpos, v.trxreg);
    gs::detail::upload_apply(v.bitbltbuf, v.trxpos, v.trxreg,
        reinterpret_cast<const uint32_t*>(src->bytes.data()), src->bytes.size() / 4);
    stamp_direct(v, src->content_id);
}

void vk_materialize_rect(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1)
{
    if (!g_vk_vpending) return;
    thread_local std::vector<uint32_t> blocks;
    gs::detail::rect_block_list(psm, bp, bw, x0, y0, x1, y1, blocks);
    for (uint32_t b : blocks) {
        if (VkVUpload* o = g_vk_vowner[b]) vk_materialize(*o);
    }
}

void vk_stamp_rect_serial(uint32_t psm, uint32_t bp, uint32_t bw, int x0, int y0, int x1, int y1)
{
    thread_local std::vector<uint32_t> blocks;
    gs::detail::rect_block_list(psm, bp, bw, x0, y0, x1, y1, blocks);
    uint32_t ser = next_vram_serial();
    for (uint32_t b : blocks) g_vram_block_serial[b] = ser;
    g_vram_write_gen++;
}

void evict_raw_sources()
{
    if (g_raw_source_bytes <= kMaxRawSourceBytes) return;
    std::vector<uint64_t> uses;
    uses.reserve(g_raw_sources.size());
    for (const auto& [k, s] : g_raw_sources) uses.push_back(s->last_use);
    size_t mid = uses.size() / 2;
    std::nth_element(uses.begin(), uses.begin() + mid, uses.end());
    uint64_t cut = uses[mid];
    for (auto it = g_raw_sources.begin(); it != g_raw_sources.end();) {
        if (it->second->last_use < cut) {
            g_raw_source_bytes -= std::min(g_raw_source_bytes, static_cast<uint64_t>(it->second->bytes.size()));
            it = g_raw_sources.erase(it);
        } else {
            ++it;
        }
    }
}

void drain_tex_invalidations()
{
    uint32_t cur = g_tex_inv_epoch.load(std::memory_order_acquire);
    if (cur == g_tex_drained_epoch) return;
    std::vector<std::pair<const void*, uint32_t>> tmp;
    {
        std::lock_guard<std::mutex> lock(g_tex_inv_mutex);
        tmp.swap(g_tex_inv_queue);
        g_tex_drained_epoch = g_tex_inv_epoch.load(std::memory_order_acquire);
    }
    for (const auto& [ptr, ep] : tmp) {
        g_tex_dirty_epoch[ptr] = ep;
    }
    if (g_tex_dirty_epoch.size() > 8192) {
        for (auto it = g_tex_dirty_epoch.begin(); it != g_tex_dirty_epoch.end();) {
            if (g_raw_sources.find(it->first) == g_raw_sources.end()) it = g_tex_dirty_epoch.erase(it);
            else ++it;
        }
    }
}

std::shared_ptr<RawSource> intern_raw_source(const void* key, const void* data, size_t nbytes, uint32_t upload_epoch)
{
    uint64_t now = ++g_raw_clock;
    const void* map_key = key ? key : data;
    auto& slot = g_raw_sources[map_key];
    if (slot && slot->bytes.size() == nbytes) {
        bool same = false; // known unchanged without comparing
        if (key && nbytes > 1024 && upload_epoch != 0 && slot->last_data == data) {
            same = slot->verified_epoch == upload_epoch;
            if (!same) {
                drain_tex_invalidations();
                auto dit = g_tex_dirty_epoch.find(key);
                same = dit == g_tex_dirty_epoch.end() || dit->second <= slot->verified_epoch;
            }
        }
        if (same || std::memcmp(slot->bytes.data(), data, nbytes) == 0) {
            slot->last_data = data;
            slot->verified_epoch = upload_epoch;
            slot->last_use = now;
            return slot;
        }
    }
    if (slot) g_raw_source_bytes -= std::min(g_raw_source_bytes, static_cast<uint64_t>(slot->bytes.size()));
    auto fresh = std::make_shared<RawSource>();
    fresh->bytes.resize(nbytes);
    std::memcpy(fresh->bytes.data(), data, nbytes);
    fresh->last_data = data;
    fresh->verified_epoch = upload_epoch;
    fresh->content_id = ++g_next_content_id;
    fresh->last_use = now;
    slot = fresh;
    g_raw_source_bytes += nbytes;
    evict_raw_sources();
    return fresh;
}

// Decoded texture cache keyed by (content_id, fmt, texa, clut_hash) — survives VRAM ping-pong.
struct ContentCacheKey {
    uint64_t content_id, tex0_fmt, texa, clut_hash;
    bool operator==(const ContentCacheKey& o) const
    {
        return content_id == o.content_id && tex0_fmt == o.tex0_fmt && texa == o.texa && clut_hash == o.clut_hash;
    }
};
struct ContentCacheKeyHash {
    size_t operator()(const ContentCacheKey& k) const
    {
        uint64_t h = (k.content_id * 0x9e3779b97f4a7c15ull) ^ (k.tex0_fmt * 0xbf58476d1ce4e5b9ull)
            ^ (k.texa * 0x94d049bb133111ebull) ^ k.clut_hash;
        return static_cast<size_t>(h ^ (h >> 33));
    }
};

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

std::unordered_map<ContentCacheKey, DecodedCacheEntry, ContentCacheKeyHash> g_content_dec_cache;
std::unordered_map<DecodedCacheKey, DecodedCacheEntry, DecodedCacheKeyHash> g_dec_cache;
// A texture pack replacement's DecodedTexture by its id, while anything still holds it (weak: this
// map pinned the pixels past the texture pack's own budgets before).
std::unordered_map<uint64_t, std::weak_ptr<const DecodedTexture>> g_hd_decoded;
// Bytes of texture pack replacements added to the two decode caches since they were last counted.
size_t g_hd_cached_bytes = 0;
constexpr size_t kHdCacheBudget = 512u << 20;
// Textures drawn with the game's own pixels while their replacement PNG decodes: each with the
// texture pack key it waits for, dropped (and looked up again) once that key is ready.
struct PendingTexture {
    std::shared_ptr<const DecodedTexture> tex;
    uint64_t texrep_key = 0;
};
std::unordered_map<uint64_t, PendingTexture> g_pending_frame_cache;
constexpr size_t kMaxHdEntries = 2048;
constexpr size_t kMaxContentCacheEntries = 2048;
constexpr size_t kMaxDecodedCacheEntries = 1024;
uint64_t g_dec_use_tick = 0;

// The last texture resolved and what it was resolved from (dropped with the pending ones when a replacement
// finishes decoding: PC_VkBeginFrame).
uint64_t g_last_tex0 = 0, g_last_texa = 0, g_last_texclut = 0, g_last_vram_gen = 0, g_last_clut_hash = 0;
std::shared_ptr<const DecodedTexture> g_last_tex;

// DynamicPrim batch-merge state tracking (avoids calling resolve_decoded_texture per sprite/glyph).
uint64_t g_prev_dp_vram_gen = 0, g_prev_dp_clut_hash = 0, g_prev_dp_texa = 0;

uint64_t g_clut_cbp_gen[2] = { ~0ull, ~0ull };
uint32_t g_clut_cbp_addr[2] = { ~0u, ~0u };

// 1-slot last-loaded CLUT cache (the game sets CLD=1 on every material and particle).
bool g_cur_clut_valid = false;
uint64_t g_cur_clut_sig = 0, g_cur_clut_texclut = 0, g_cur_clut_vram_gen = 0, g_cur_clut_pgen = 0, g_cur_clut_hash_after = 0;

template <typename Map>
void evict_lru_map(Map& m, size_t limit)
{
    if (m.size() < limit) return;
    using K = typename Map::key_type;
    std::vector<std::pair<uint64_t, K>> order;
    order.reserve(m.size());
    for (const auto& [k, v] : m) order.push_back({ v.last_use, k });
    size_t evict = order.size() / 4;
    std::nth_element(order.begin(), order.begin() + evict, order.end(),
        [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < evict; i++) m.erase(order[i].second);
}

inline bool is_paletted(uint32_t psm)
{
    using namespace gs::detail;
    return psm == PSMT8 || psm == PSMT4 || psm == PSMT8H || psm == PSMT4HL || psm == PSMT4HH;
}

inline bool is_linear_virtual_psm(uint32_t psm)
{
    using namespace gs::detail;
    return psm == PSMT8 || psm == PSMT4 || psm == PSMCT32 || psm == PSMCT16 || psm == PSMCT16S;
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
    uint64_t sig = hash_rect_pages(psm, tbp, tbw, 0, 0, static_cast<int>(w) - 1, static_cast<int>(h) - 1);
    return has_clut ? ((sig ^ g_clut_hash) * 1099511628211ull) : sig;
}

void safe_clut_load(uint64_t tex0, uint64_t texclut)
{
    using namespace gs::detail;
    uint32_t psm = static_cast<uint32_t>(bits(tex0, 20, 6));
    if (!is_paletted(psm)) return;
    uint32_t cld = static_cast<uint32_t>(bits(tex0, 61, 3));
    if (cld == 0) return;

    uint32_t cbp = static_cast<uint32_t>(bits(tex0, 37, 14));
    uint32_t csm = static_cast<uint32_t>(bits(tex0, 55, 1));
    bool t8 = (psm == PSMT8 || psm == PSMT8H);
    // Signature of everything that affects what clut_load reads and where in g_clut it writes.
    uint64_t sig = (tex0 & (0xFFFFFFull << 37)) | (t8 ? 1ull : 0ull);

    // A load skipped must leave CBP0/CBP1 as it would: CLD=1 does not touch them, CLD=2-5 only when already cbp.
    const bool cbp_kept = cld == 1 || g_clut_cbp_addr[cld & 1] == cbp;

    // Hit: VRAM untouched since the last CLUT load and the same palette parameters.
    if (cbp_kept && g_cur_clut_valid && g_vram_write_gen == g_cur_clut_vram_gen && sig == g_cur_clut_sig
        && (!csm || texclut == g_cur_clut_texclut) && g_clut_hash == g_cur_clut_hash_after) return;

    if (g_vk_vpending != 0) {
        if (csm == 0) {
            uint32_t nblk = t8 ? 4u : 1u;
            for (uint32_t i = 0; i < nblk; i++) {
                if (VkVUpload* o = g_vk_vowner[(cbp + i) % kBlocks]) vk_materialize(*o);
            }
        } else {
            uint32_t cbw = static_cast<uint32_t>(bits(texclut, 0, 6));
            uint32_t cou = static_cast<uint32_t>(bits(texclut, 6, 6)) * 16;
            uint32_t cov = static_cast<uint32_t>(bits(texclut, 12, 10));
            uint32_t n = t8 ? 256u : 16u;
            vk_materialize_rect(PSMCT16, cbp, cbw, static_cast<int>(cou), static_cast<int>(cov),
                static_cast<int>(cou + n - 1), static_cast<int>(cov));
        }
    }

    uint32_t page = (cbp / 32) % kPages;
    uint64_t pgen = g_page_gen[page] | (static_cast<uint64_t>(g_page_gen[(page + 1) % kPages]) << 32);

    if ((cld == 4 || cld == 5) && g_clut_cbp_addr[cld - 4] == cbp && g_clut_cbp_gen[cld - 4] == pgen) {
        return;
    }

    if (cbp_kept && csm == 0 && g_cur_clut_valid && sig == g_cur_clut_sig && pgen == g_cur_clut_pgen
        && g_clut_hash == g_cur_clut_hash_after) {
        g_cur_clut_vram_gen = g_vram_write_gen;
        if (cld == 2 || cld == 3) g_clut_cbp_gen[cld - 2] = pgen;
        return;
    }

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
    g_cur_clut_valid = true;
    g_cur_clut_sig = sig;
    g_cur_clut_texclut = texclut;
    g_cur_clut_vram_gen = g_vram_write_gen;
    g_cur_clut_pgen = pgen;
    g_cur_clut_hash_after = g_clut_hash;
}

std::shared_ptr<const DecodedTexture> make_hd_decoded(uint64_t hd_id, uint32_t nw, uint32_t nh,
    std::shared_ptr<const std::vector<uint32_t>> hd)
{
    if (auto it = g_hd_decoded.find(hd_id); it != g_hd_decoded.end()) {
        if (auto held = it->second.lock()) return held;
    }
    auto dec = std::make_shared<DecodedTexture>();
    dec->width = nw;
    dec->height = nh;
    dec->rgba_shared = std::move(hd);
    dec->content_hash = (hd_id * 0x9e3779b97f4a7c15ull) ^ 0x4844544558000001ull;
    if (g_hd_decoded.size() >= kMaxHdEntries) {
        for (auto it = g_hd_decoded.begin(); it != g_hd_decoded.end();) {
            it = it->second.expired() ? g_hd_decoded.erase(it) : std::next(it);
        }
        if (g_hd_decoded.size() >= kMaxHdEntries) g_hd_decoded.clear();
    }
    g_hd_decoded[hd_id] = dec;
    return dec;
}

// The decode caches limit entries by count, which for texture pack replacements (megabytes each)
// was no limit at all: past kHdCacheBudget the least recently used replacements leave them.
void trim_hd_cached()
{
    struct Hd {
        uint64_t last_use;
        size_t bytes;
        bool content;
        ContentCacheKey ckey;
        DecodedCacheKey dkey;
    };
    std::vector<Hd> hd;
    size_t total = 0;
    auto bytes_of = [](const DecodedTexture& t) { return t.rgba_shared ? t.rgba_shared->size() * 4 : 0; };
    for (const auto& [k, e] : g_content_dec_cache) {
        if (size_t b = e.tex ? bytes_of(*e.tex) : 0) {
            hd.push_back({ e.last_use, b, true, k, {} });
            total += b;
        }
    }
    for (const auto& [k, e] : g_dec_cache) {
        if (size_t b = e.tex ? bytes_of(*e.tex) : 0) {
            hd.push_back({ e.last_use, b, false, {}, k });
            total += b;
        }
    }
    if (total > kHdCacheBudget) {
        std::sort(hd.begin(), hd.end(), [](const Hd& a, const Hd& b) { return a.last_use < b.last_use; });
        for (const Hd& h : hd) {
            if (total <= kHdCacheBudget / 4 * 3) break;
            if (h.content) g_content_dec_cache.erase(h.ckey);
            else g_dec_cache.erase(h.dkey);
            total -= h.bytes;
        }
    }
    g_hd_cached_bytes = total;
}

void note_cached(const std::shared_ptr<const DecodedTexture>& t)
{
    if (t && t->rgba_shared) {
        g_hd_cached_bytes += t->rgba_shared->size() * 4;
        if (g_hd_cached_bytes > kHdCacheBudget) trim_hd_cached();
    }
}

void decode_linear_pixels(uint32_t psm, uint32_t stride, uint32_t w, uint32_t h, const uint8_t* src,
    const uint32_t* palette, uint64_t texa, uint32_t* out)
{
    using namespace gs::detail;
    if (psm == PSMT8) {
        if (stride == w) {
            size_t n = static_cast<size_t>(w) * h;
            for (size_t i = 0; i < n; i++) out[i] = palette[src[i]];
        } else {
            for (uint32_t y = 0; y < h; y++) {
                const uint8_t* row = src + static_cast<size_t>(y) * stride;
                uint32_t* dst = out + static_cast<size_t>(y) * w;
                for (uint32_t x = 0; x < w; x++) dst[x] = palette[row[x]];
            }
        }
        return;
    }
    if (psm == PSMT4) {
        for (uint32_t y = 0; y < h; y++) {
            size_t row_nib = static_cast<size_t>(y) * stride;
            uint32_t* dst = out + static_cast<size_t>(y) * w;
            if ((row_nib & 1u) == 0 && (w & 1u) == 0) {
                const uint8_t* row = src + (row_nib >> 1);
                for (uint32_t x = 0; x < w; x += 2) {
                    uint8_t b = row[x >> 1];
                    dst[x] = palette[b & 0xFu];
                    dst[x + 1] = palette[b >> 4];
                }
            } else {
                for (uint32_t x = 0; x < w; x++) {
                    size_t nib = row_nib + x;
                    dst[x] = palette[(src[nib >> 1] >> ((nib & 1u) * 4)) & 0xFu];
                }
            }
        }
        return;
    }
    if (psm == PSMCT32) {
        const uint32_t* s32 = reinterpret_cast<const uint32_t*>(src);
        if (stride == w) {
            std::memcpy(out, s32, static_cast<size_t>(w) * h * 4);
        } else {
            for (uint32_t y = 0; y < h; y++) std::memcpy(out + static_cast<size_t>(y) * w, s32 + static_cast<size_t>(y) * stride, static_cast<size_t>(w) * 4);
        }
        return;
    }
    const uint16_t* s16 = reinterpret_cast<const uint16_t*>(src);
    for (uint32_t y = 0; y < h; y++) {
        const uint16_t* row = s16 + static_cast<size_t>(y) * stride;
        uint32_t* dst = out + static_cast<size_t>(y) * w;
        for (uint32_t x = 0; x < w; x++) dst[x] = expand16(row[x], texa);
    }
}

std::shared_ptr<const DecodedTexture> resolve_decoded_texture(uint64_t tex0, uint64_t texa, uint64_t texclut, bool load_clut)
{
    using namespace gs::detail;
    uint32_t psm = static_cast<uint32_t>(bits(tex0, 20, 6));
    bool pal = is_paletted(psm);

    auto last_hit = [&] {
        return g_last_tex && tex0 == g_last_tex0 && texa == g_last_texa && g_vram_write_gen == g_last_vram_gen
            && (!pal || g_clut_hash == g_last_clut_hash);
    };
    if (last_hit() && !(pal && load_clut && texclut != g_last_texclut)) return g_last_tex;
    if (load_clut && pal) {
        safe_clut_load(tex0, texclut);
        if (last_hit()) { g_last_texclut = texclut; return g_last_tex; }
    }

    uint32_t tbp = static_cast<uint32_t>(bits(tex0, 0, 14));
    uint32_t tbw = static_cast<uint32_t>(bits(tex0, 14, 6));
    uint32_t w = 1u << std::min<uint32_t>(static_cast<uint32_t>(bits(tex0, 26, 4)), 10);
    uint32_t h = 1u << std::min<uint32_t>(static_cast<uint32_t>(bits(tex0, 30, 4)), 10);

    auto remember_last = [&](const std::shared_ptr<const DecodedTexture>& t) -> const std::shared_ptr<const DecodedTexture>& {
        g_last_tex0 = tex0; g_last_texa = texa; g_last_texclut = texclut;
        g_last_vram_gen = g_vram_write_gen; g_last_clut_hash = g_clut_hash;
        g_last_tex = t;
        return t;
    };

    // Fast path: the texture is covered by a virtual identity upload (no swizzle; cached by content).
    VkVUpload* vu = (g_vk_vpending != 0) ? g_vk_vowner[tbp % kBlocks] : nullptr;
    if (vu && vu->pending && vu->trxpos == 0 && vu->dpsm == psm && vu->dbp == tbp && vu->dbw == tbw
        && vu->w >= w && vu->h >= h && vu->src) {
        size_t need_bytes = (static_cast<size_t>(vu->w) * (h - 1) + w) * static_cast<size_t>(transfer_bpp(psm));
        need_bytes = (need_bytes + 7) / 8;
        if (need_bytes <= vu->src->bytes.size()) {
            RawSource& rs = *vu->src;
            constexpr uint64_t kFmtMask = (0x3FFFull << 20) | (0xFull << 51) | (0x1Full << 56);
            ContentCacheKey ckey { rs.content_id, tex0 & kFmtMask, texa, pal ? g_clut_hash : 0ull };
            auto keep = [&](const std::shared_ptr<const DecodedTexture>& t) -> const std::shared_ptr<const DecodedTexture>& {
                evict_lru_map(g_content_dec_cache, kMaxContentCacheEntries);
                g_content_dec_cache.emplace(ckey, DecodedCacheEntry { t, g_dec_use_tick });
                note_cached(t);
                return remember_last(t);
            };
            g_dec_use_tick++;
            if (auto it = g_content_dec_cache.find(ckey); it != g_content_dec_cache.end()) {
                it->second.last_use = g_dec_use_tick;
                return remember_last(it->second.tex);
            }

            uint64_t pkey = ContentCacheKeyHash {}(ckey);
            if (auto pit = g_pending_frame_cache.find(pkey); pit != g_pending_frame_cache.end()) {
                return remember_last(pit->second.tex);
            }

            uint32_t palette[256] {};
            if (pal) texture_palette(tex0, texa, palette);

            bool pending = false;
            uint32_t bpp = (psm == PSMT4) ? 4u : 8u;
            if (pal && gs::texrep::may_replace_size(w, h, bpp)) {
                bool dim_match = (rs.texrep_w == w && rs.texrep_h == h && rs.texrep_bpp == bpp);
                if (dim_match && rs.texrep_state == 2 && rs.texrep_rgba_dec) {
                    // Palette-independent RGBA replacement: no lock, palette hash or re-lookup.
                    return keep(rs.texrep_rgba_dec);
                }
                if (!(dim_match && rs.texrep_state == 1)) {
                    thread_local std::vector<uint8_t> scratch_idx;
                    const uint8_t* idx_ptr = nullptr;
                    bool need_idx = !dim_match || gs::texrep::has_regions_for(w, h, bpp) || gs::holiday::may_paint_size(w, h, bpp);
                    if (need_idx) {
                        if (psm == PSMT8 && vu->w == w) {
                            idx_ptr = rs.bytes.data();
                        } else {
                            scratch_idx.resize(static_cast<size_t>(w) * h);
                            if (psm == PSMT8) {
                                for (uint32_t y = 0; y < h; y++)
                                    std::memcpy(&scratch_idx[static_cast<size_t>(y) * w], &rs.bytes[static_cast<size_t>(y) * vu->w], w);
                            } else {
                                const uint8_t* src = rs.bytes.data();
                                for (uint32_t y = 0; y < h; y++) {
                                    size_t rn = static_cast<size_t>(y) * vu->w;
                                    uint8_t* dst = &scratch_idx[static_cast<size_t>(y) * w];
                                    for (uint32_t x = 0; x < w; x++) {
                                        size_t nib = rn + x;
                                        dst[x] = static_cast<uint8_t>((src[nib >> 1] >> ((nib & 1u) * 4)) & 0xFu);
                                    }
                                }
                            }
                            idx_ptr = scratch_idx.data();
                        }
                    }
                    uint64_t tkey = 0;
                    if (dim_match) {
                        tkey = rs.texrep_key;
                    } else {
                        tkey = gs::texdump::key(bpp, w, h, idx_ptr);
                        rs.texrep_w = w; rs.texrep_h = h; rs.texrep_bpp = bpp;
                        rs.texrep_key = tkey;
                        rs.texrep_state = 0;
                        rs.texrep_rgba_dec.reset();
                    }
                    if (!gs::texrep::may_have_replacement(tkey, w, h, bpp)) {
                        rs.texrep_state = 1;
                    } else {
                        int hd_scale = 1;
                        uint64_t hd_id = 0;
                        bool ignores_pal = false;
                        auto hd = gs::texrep::lookup(tkey, w, h, bpp, idx_ptr, palette, &hd_scale, &hd_id, &pending, &ignores_pal);
                        if (hd && hd_scale >= 1 && hd->size() >= static_cast<size_t>(w * hd_scale) * (h * hd_scale)) {
                            auto dec = make_hd_decoded(hd_id, w * static_cast<uint32_t>(hd_scale), h * static_cast<uint32_t>(hd_scale), std::move(hd));
                            if (ignores_pal) {
                                rs.texrep_state = 2;
                                rs.texrep_rgba_dec = dec;
                            }
                            return keep(dec);
                        } else if (!pending) {
                            rs.texrep_state = 1;
                        }
                    }
                }
            }

            auto dec = std::make_shared<DecodedTexture>();
            dec->width = w;
            dec->height = h;
            dec->rgba.resize(static_cast<size_t>(w) * h * 4);
            decode_linear_pixels(psm, vu->w, w, h, rs.bytes.data(), palette, texa, reinterpret_cast<uint32_t*>(dec->rgba.data()));
            dec->content_hash = hash_rgba(dec->rgba.data(), dec->rgba.size());
            if (pending) {
                g_pending_frame_cache.emplace(pkey, PendingTexture { dec, rs.texrep_key });
                return remember_last(dec);
            }
            return keep(dec);
        }
    }

    // Fallback path: materialize any pending virtual uploads overlapping this texture, then decode from g_vram.
    vk_materialize_rect(psm, tbp, tbw, 0, 0, static_cast<int>(w) - 1, static_cast<int>(h) - 1);

    constexpr uint64_t kTex0Mask = ((1ull << 34) - 1ull) | (((1ull << 24) - 1ull) << 37);
    DecodedCacheKey key { tex0 & kTex0Mask, texa, compute_tex_page_sig(tex0, pal) };

    g_dec_use_tick++;
    if (auto it = g_dec_cache.find(key); it != g_dec_cache.end()) {
        it->second.last_use = g_dec_use_tick;
        return remember_last(it->second.tex);
    }

    uint64_t pkey = DecodedCacheKeyHash {}(key) ^ 0x50454E4400000001ull;
    if (auto pit = g_pending_frame_cache.find(pkey); pit != g_pending_frame_cache.end()) {
        return remember_last(pit->second.tex);
    }

    evict_lru_map(g_dec_cache, kMaxDecodedCacheEntries);

    auto dec = std::make_shared<DecodedTexture>();
    dec->width = w;
    dec->height = h;
    dec->rgba.resize(static_cast<size_t>(w) * h * 4);
    decode_texture(tex0, texa, w, h, reinterpret_cast<uint32_t*>(dec->rgba.data()));

    if (uint32_t bpp = (psm == PSMT4 || psm == PSMT4HL || psm == PSMT4HH) ? 4u : 8u; pal && gs::texrep::may_replace_size(w, h, bpp)) {
        thread_local std::vector<uint8_t> idx;
        idx.resize(static_cast<size_t>(w) * h);
        for (uint32_t y = 0; y < h; y++)
            for (uint32_t x = 0; x < w; x++)
                idx[static_cast<size_t>(y) * w + x] = static_cast<uint8_t>(read_pixel(psm, tbp, tbw, x, y));
        uint32_t palette[256] {};
        texture_palette(tex0, texa, palette);
        int hd_scale = 1;
        uint64_t hd_id = 0;
        bool pending = false;
        uint64_t tkey = gs::texdump::key(bpp, w, h, idx.data());
        auto hd = gs::texrep::lookup(tkey, w, h, bpp, idx.data(), palette, &hd_scale, &hd_id, &pending);
        if (hd && hd_scale >= 1 && hd->size() >= static_cast<size_t>(w * hd_scale) * (h * hd_scale)) {
            auto hdec = make_hd_decoded(hd_id, w * static_cast<uint32_t>(hd_scale), h * static_cast<uint32_t>(hd_scale), std::move(hd));
            g_dec_cache.emplace(key, DecodedCacheEntry { hdec, g_dec_use_tick });
            note_cached(hdec);
            return remember_last(hdec);
        }
        if (pending) {
            dec->content_hash = hash_rgba(dec->rgba.data(), dec->rgba.size());
            g_pending_frame_cache.emplace(pkey, PendingTexture { dec, tkey });
            return remember_last(dec);
        }
    }

    dec->content_hash = hash_rgba(dec->rgba.data(), dec->rgba.size());
    g_dec_cache.emplace(key, DecodedCacheEntry { dec, g_dec_use_tick });
    return remember_last(dec);
}

void record_camera(RenderFrame& f, const void* cam_id, const float wv[4][4], const float vs[4][4])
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
    if (g_head_drawing) {
        draw_kick = false; // (a portrait's: only its meshes go to the heads picture, nothing to the screen)
    }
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
        const bool is_map = g_map_drawing && g_map_scissor_set, textured = tme && !fb_samp;
        DynamicPrimCmd* prev = (!f.commands.empty() && f.commands.back().kind == CommandKind::DynamicPrim)
            ? &f.dynamic_prims[f.commands.back().index] : nullptr;
        const bool same_state = prev && prev->is_lines == is_lines && prev->mat.fb_sample == fb_samp && prev->mat.tex0 == tex0
            && prev->mat.tex1 == g_gs.tex1[ctx] && prev->mat.clamp == g_gs.clamp[ctx]
            && prev->mat.alpha == g_gs.alpha[ctx] && prev->mat.test == g_gs.test[ctx]
            && prev->mat.zbuf == g_gs.zbuf[ctx] && prev->mat.prim == eff_prim
            && std::memcmp(&prev->scissor, &g_gs.scissor[ctx], sizeof(ScissorRect)) == 0 && prev->map == is_map
            && prev->first_vert + prev->vert_count == f.ui_verts.size();
        // Nothing a texture is decoded from has changed since the previous prim: the same one, unresolved.
        if (same_state && (!textured || (g_vram_write_gen == g_prev_dp_vram_gen
                && gs::detail::g_clut_hash == g_prev_dp_clut_hash && g_gs.texa == g_prev_dp_texa))) return *prev;
        std::shared_ptr<const DecodedTexture> dec = textured ? resolve_decoded_texture(tex0, g_gs.texa, g_gs.texclut, false) : nullptr;
        g_prev_dp_vram_gen = g_vram_write_gen;
        g_prev_dp_clut_hash = gs::detail::g_clut_hash;
        g_prev_dp_texa = g_gs.texa;
        if (same_state && prev->mat.decoded_tex == dec) return *prev;
        DynamicPrimCmd d;
        d.first_vert = static_cast<uint32_t>(f.ui_verts.size());
        d.is_lines = is_lines;
        bool z_test = ((g_gs.test[ctx] >> 16) & 1u) != 0 && (((g_gs.test[ctx] >> 17) & 3u) != 1u);
        d.is_2d = fst || !z_test;
        d.mat = { tex0, g_gs.tex1[ctx], g_gs.clamp[ctx], g_gs.alpha[ctx], g_gs.test[ctx], g_gs.zbuf[ctx],
                  eff_prim, 1.0f, { 0, 0 }, fb_samp, std::move(dec) };
        d.scissor = g_gs.scissor[ctx];
        if (is_map) {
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
void want_heads() { g_heads_wanted_ms.store(steady_ms(), std::memory_order_relaxed); }
std::mutex g_heads_save_mutex;
std::string g_heads_save;
std::string take_heads_save()
{
    std::lock_guard<std::mutex> lock(g_heads_save_mutex);
    return std::exchange(g_heads_save, std::string());
}
bool heads_wanted() { return steady_ms() - g_heads_wanted_ms.load(std::memory_order_relaxed) < 1000; }
int8_t head_slot_of(const void* camera_id)
{
    if (!g_head_drawing) {
        return -1;
    }
    for (int i = 0; i < 4; i++) {
        if (g_head_views[i].load(std::memory_order_relaxed) == camera_id) {
            return static_cast<int8_t>(i);
        }
    }
    return -1;
}
bool vk_active() { return g_vk_active.load(std::memory_order_acquire); }

namespace {
std::atomic<int64_t> g_hold_since_ms { -1 }; // hold_picture: when it began, or -1
std::atomic<int> g_hold_frames { 0 };            // the game's frames finished since (PC_VkEndFrame)
std::atomic<bool> g_hold_until_drawn { false }; // let go at the first frame that draws a scene
int g_hold_frames_left;                          // (PC_VkEndFrame's: frames to wait for it at most)
void (*g_hold_let_go)(int static_meshes);        // told when it lets go (the game's room timing)
// A hold lets go by itself after this many of the game's frames (they run unpaced meanwhile: a
// door change takes about 10) or this long, in case a change ends some other way.
constexpr int kHoldMaxFrames = 90;
constexpr int64_t kHoldMaxMs = 3000;
constexpr size_t kSceneMeshes = 16; // a frame drawing this many static meshes draws a room
constexpr int kHoldUntilDrawnFrames = 10;
} // namespace

void hold_picture(bool on)
{
    g_hold_until_drawn.store(false, std::memory_order_release);
    if (on && !vk_active()) {
        return; // (other renderers have no picture to hold: their fade as ever)
    }
    g_hold_frames.store(0, std::memory_order_relaxed);
    g_hold_since_ms.store(on ? steady_ms() : -1, std::memory_order_release);
}

void hold_picture_until_drawn(void (*let_go)(int static_meshes))
{
    if (g_hold_since_ms.load(std::memory_order_acquire) >= 0) {
        g_hold_let_go = let_go;
        g_hold_frames_left = kHoldUntilDrawnFrames;
        g_hold_until_drawn.store(true, std::memory_order_release);
    }
}
bool picture_held()
{
    const int64_t since = g_hold_since_ms.load(std::memory_order_acquire);
    return since >= 0 && g_hold_frames.load(std::memory_order_relaxed) < kHoldMaxFrames
        && steady_ms() - since < kHoldMaxMs;
}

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

void capture_tex_upload(const void* key, const void* data, uint32_t qwc, uint64_t bitbltbuf, uint64_t trxpos, uint64_t trxreg, uint32_t upload_epoch)
{
    using namespace gs::detail;
    ps2::HostAllocScope host_alloc;
    g_gs.bitbltbuf = bitbltbuf;
    g_gs.trxpos = trxpos;
    g_gs.trxreg = trxreg;

    size_t nbytes = static_cast<size_t>(qwc) * 16;
    uint32_t w = static_cast<uint32_t>(bits(trxreg, 0, 12));
    uint32_t h = static_cast<uint32_t>(bits(trxreg, 32, 12));
    if (!data || nbytes == 0 || w == 0 || h == 0) return;

    auto src = intern_raw_source(key, data, nbytes, upload_epoch);

    // The slot this source went to last time, when it is this one, saves the map lookup.
    VkVUpload* vp = src->last_vup;
    if (!vp || vp->bitbltbuf != bitbltbuf || vp->trxpos != trxpos || vp->trxreg != trxreg) {
        auto& slot = g_vk_vups[UploadSlotKey { bitbltbuf, trxpos, trxreg }];
        if (!slot) {
            uint32_t dbp = static_cast<uint32_t>(bits(bitbltbuf, 32, 14));
            uint32_t dbw = static_cast<uint32_t>(bits(bitbltbuf, 48, 6));
            uint32_t dpsm = static_cast<uint32_t>(bits(bitbltbuf, 56, 6));
            uint32_t dx = static_cast<uint32_t>(bits(trxpos, 32, 11));
            uint32_t dy = static_cast<uint32_t>(bits(trxpos, 48, 11));
            slot = std::make_unique<VkVUpload>();
            slot->bitbltbuf = bitbltbuf; slot->trxpos = trxpos; slot->trxreg = trxreg;
            slot->dbp = dbp; slot->dbw = dbw; slot->dpsm = dpsm; slot->w = w; slot->h = h;
            rect_block_list(dpsm, dbp, dbw, static_cast<int>(dx), static_cast<int>(dy),
                static_cast<int>(dx + w - 1), static_cast<int>(dy + h - 1), slot->blocks);
        }
        vp = slot.get();
    }
    VkVUpload& v = *vp;
    src->last_vup = &v;

    // Fast path 1: already virtually holding the exact same content at these blocks.
    if (v.pending && v.src && v.src->content_id == src->content_id) return;

    // Fast path 2: already materialized in g_vram with the exact same content and untouched since.
    if (!v.pending && v.direct_serial != 0 && v.direct_content_id == src->content_id && !v.blocks.empty()) {
        bool untouched = true;
        for (uint32_t b : v.blocks) {
            if (g_vram_block_serial[b] != v.direct_serial || g_vk_vowner[b] != nullptr) { untouched = false; break; }
        }
        if (untouched) return;
    }

    // Resolve any pending virtual uploads whose blocks overlap this upload.
    if (g_vk_vpending != 0) {
        uint32_t gen = ++g_tmp_gen;
        if (gen == 0) { std::memset(g_tmp_mark, 0, sizeof(g_tmp_mark)); gen = ++g_tmp_gen; }
        for (uint32_t b : v.blocks) g_tmp_mark[b] = gen;

        thread_local std::vector<VkVUpload*> overlaps;
        overlaps.clear();
        for (uint32_t b : v.blocks) {
            VkVUpload* o = g_vk_vowner[b];
            if (o && o != &v && std::find(overlaps.begin(), overlaps.end(), o) == overlaps.end()) overlaps.push_back(o);
        }
        for (VkVUpload* o : overlaps) {
            bool fully_covered = true;
            for (uint32_t ob : o->blocks) {
                if (g_tmp_mark[ob] != gen) { fully_covered = false; break; }
            }
            if (fully_covered) vk_detach(*o);
            else vk_materialize(*o);
        }
    }

    // Big standard-PSM textures stay virtual (never swizzled into g_vram); small CLUTs/partial rects go direct.
    if (trxpos == 0 && nbytes > 1024 && is_linear_virtual_psm(v.dpsm)) {
        v.src = std::move(src);
        if (!v.pending) {
            v.pending = true;
            g_vk_vpending++;
        }
        for (uint32_t b : v.blocks) g_vk_vowner[b] = &v;
        v.direct_serial = 0;
        g_vram_write_gen++;
        return;
    }

    vk_detach(v);
    transfer_start(bitbltbuf, trxpos, trxreg, 0);
    transfer_data(reinterpret_cast<const uint32_t*>(src->bytes.data()), nbytes / 4);
    stamp_direct(v, src->content_id);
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
    case 0x53: {
        using namespace gs::detail;
        uint32_t dir = static_cast<uint32_t>(v & 3u);
        int w = static_cast<int>(bits(g_gs.trxreg, 0, 12)), h = static_cast<int>(bits(g_gs.trxreg, 32, 12));
        uint32_t dbp = static_cast<uint32_t>(bits(g_gs.bitbltbuf, 32, 14)), dbw = static_cast<uint32_t>(bits(g_gs.bitbltbuf, 48, 6));
        uint32_t dpsm = static_cast<uint32_t>(bits(g_gs.bitbltbuf, 56, 6));
        int dx = static_cast<int>(bits(g_gs.trxpos, 32, 11)), dy = static_cast<int>(bits(g_gs.trxpos, 48, 11));
        const bool writes = w && h && (dir == 0 || dir == 2); // host -> local, local -> local
        if (writes && dir == 2) {
            int sx = static_cast<int>(bits(g_gs.trxpos, 0, 11)), sy = static_cast<int>(bits(g_gs.trxpos, 16, 11));
            vk_materialize_rect(static_cast<uint32_t>(bits(g_gs.bitbltbuf, 24, 6)), static_cast<uint32_t>(bits(g_gs.bitbltbuf, 0, 14)),
                static_cast<uint32_t>(bits(g_gs.bitbltbuf, 16, 6)), sx, sy, sx + w - 1, sy + h - 1);
        }
        if (writes) vk_materialize_rect(dpsm, dbp, dbw, dx, dy, dx + w - 1, dy + h - 1);
        transfer_start(g_gs.bitbltbuf, g_gs.trxpos, g_gs.trxreg, dir);
        if (writes) vk_stamp_rect_serial(dpsm, dbp, dbw, dx, dy, dx + w - 1, dy + h - 1);
        break;
    }
    case 0x54: { uint32_t w[2] = { static_cast<uint32_t>(v), static_cast<uint32_t>(v >> 32) }; gs::detail::transfer_data(w, 2); g_vram_write_gen++; break; }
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
int PC_VkHeadsWanted(void) { return render::vk_active() && render::heads_wanted() ? 1 : 0; }
void PC_VkSaveHeads(const char* path)
{
    std::lock_guard<std::mutex> lock(render::g_heads_save_mutex);
    render::g_heads_save = path;
}
void PC_VkHeadTag(void* begin) { render::g_head_drawing = begin != nullptr; }
void PC_VkSetHeadView(int slot, const void* view)
{
    if (slot >= 0 && slot < 4) {
        render::g_head_views[slot].store(view, std::memory_order_relaxed);
    }
}
void PC_VkSetMapLayer(unsigned long long scissor, int offscreen)
{
    render::g_map_scissor_set = scissor != 0;
    render::g_map_offscreen = scissor != 0 && offscreen;
    render::g_map_scissor = { static_cast<int32_t>(scissor & 0x7FFu), static_cast<int32_t>((scissor >> 32) & 0x7FFu),
        static_cast<int32_t>(((scissor >> 16) & 0x7FFu) + 1), static_cast<int32_t>(((scissor >> 48) & 0x7FFu) + 1) }; // (as SCISSOR_1)
}
int PC_VkPadFrustumCull(void)
{
    return (render::vk_active() && !ps2::timestep_dynamic_enabled() && host::settings::get().interpolation) ? 1 : 0;
}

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
    if (!render::g_build_frame) render::g_build_frame = render::acquire_build_frame();
    auto& f = *render::g_build_frame;
    f.clear();
    static uint64_t s_last_texrep_gen = 0;
    if (uint64_t gen = gs::texrep::ready_generation(); gen != s_last_texrep_gen) {
        s_last_texrep_gen = gen;
        // Only the textures whose own replacement is ready are looked up again (clearing them all
        // on every finished PNG decoded the rest again, about K*K/2 times for K waiting).
        auto& pend = render::g_pending_frame_cache;
        if (!pend.empty()) {
            std::unordered_map<uint64_t, bool> ready; // (asked once per key: ready() forgets the wait)
            for (const auto& [k, p] : pend) {
                ready.emplace(p.texrep_key, false);
            }
            bool any = false;
            for (auto& [key, r] : ready) {
                r = gs::texrep::ready(key);
                any = any || r;
            }
            if (any) {
                for (auto it = pend.begin(); it != pend.end();) {
                    it = ready[it->second.texrep_key] ? pend.erase(it) : std::next(it);
                }
                render::g_last_tex.reset();
            }
        }
    }
    f.screen_w = screenW > 0 ? screenW : 512;
    f.screen_h = screenH > 0 ? screenH : 448;
    f.clear_rgba = clearRgba;
    // ccSystem::Ctrl has already stepped the timestep on: this frame's tick is the count before that.
    f.tick_id = PC_FixedTickCount() - static_cast<unsigned int>(PC_FixedTicks());
    if (render::g_gs.xyoffset[0] == 0) {
        render::g_gs.xyoffset[0] = (static_cast<uint64_t>((2048 - f.screen_w / 2) << 4))
            | (static_cast<uint64_t>((2048 - f.screen_h / 2) << 4) << 32);
        render::g_gs.scissor[0] = { 0, 0, f.screen_w, f.screen_h };
    }
    render::g_in_frame = true;
}

void PC_VkHoldPicture(int on)
{
    render::hold_picture(on != 0);
}

void PC_VkHoldPictureUntilDrawn(void (*let_go)(int static_meshes))
{
    render::hold_picture_until_drawn(let_go);
}

void PC_VkEndFrame(void)
{
    ps2::HostAllocScope host_alloc;
    if (!render::g_in_frame || !render::g_build_frame) return;
    render::g_in_frame = false;
    render::g_build_frame->map_offscreen = render::g_map_offscreen;
    render::g_head_drawing = false; // (a tag left open: never past the frame)

    auto now = std::chrono::steady_clock::now();
    std::shared_ptr<render::RenderFrame> finished(render::g_build_frame.release(), render::recycle_frame);
    {
        std::lock_guard<std::mutex> lock(render::g_inv_mutex);
        finished->invalidated_meshes.swap(render::g_inv_meshes);
    }
    render::Retire_Meshes(*finished);
    // A held picture let go once the game draws its scene again (hold_picture_until_drawn): a room
    // comes a frame or two after the fade-in that ends its change, the first frames only Kite.
    if (render::picture_held()) {
        render::g_hold_frames++;
    }
    if (render::g_hold_until_drawn.load(std::memory_order_acquire)
        && (finished->static_meshes.size() >= render::kSceneMeshes || --render::g_hold_frames_left <= 0)) {
        render::hold_picture(false);
        if (render::g_hold_let_go) {
            render::g_hold_let_go(static_cast<int>(finished->static_meshes.size()));
        }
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
    cmd.head = render::head_slot_of(cmd.camera_id);
    f.has_heads = f.has_heads || cmd.head >= 0;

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
    cmd.head = render::head_slot_of(cmd.camera_id);
    f.has_heads = f.has_heads || cmd.head >= 0;

    uint32_t idx = static_cast<uint32_t>(f.skinned_meshes.size());
    f.skinned_meshes.push_back(std::move(cmd));
    f.commands.push_back({ render::CommandKind::SkinnedMesh, idx });
}

void PC_VkExecShadowVolume(void* raw)
{
    ps2::HostAllocScope host_alloc;
    if (!render::g_in_frame || !render::g_build_frame || !raw) return;
    const auto& in = *static_cast<const PcVkShadowVolume*>(raw);
    if (render::g_head_drawing) {
        return; // (a portrait's shadow: none)
    }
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
    render::g_inv_meshes.push_back(key);
}

void PC_VkInvalidateTex(const void* key)
{
    if (!key || !render::vk_active()) return;
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(render::g_tex_inv_mutex);
    uint32_t ep = render::g_tex_inv_epoch.fetch_add(1, std::memory_order_acq_rel) + 1;
    if (ep == 0) ep = render::g_tex_inv_epoch.fetch_add(1, std::memory_order_acq_rel) + 1;
    render::g_tex_inv_queue.emplace_back(key, ep);
}

unsigned int PC_VkTexEpoch(void)
{
    return render::g_tex_inv_epoch.load(std::memory_order_relaxed);
}

} // extern "C"
