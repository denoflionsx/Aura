// Scene capture: turns high-level PC_VkExec* calls and streaming GIF packets into immutable
// RenderFrames backed by virtual identity uploads + 4 MiB swizzled PS2 GS shadow VRAM (gs::detail).
#include "render/scene_capture.h"
#include "render/color.h"
#include "render/draw_flags.h"
#include "render/geometry.h"
#include "render/grass.h"
#include "render/mesh_decode.h"

#include "host/settings.h"
#include "include/pc_artwork.h"
#include "include/pc_language.h"
#include "include/pc_timestep.h"
#include "include/pc_vk_render.h"
#include "ps2/cdvd.h"
#include "ps2/dynlib.h"
#include "ps2/gs_internal.h"
#include "ps2/memory.h"
#include "ps2/ps2.h"
#include "ps2/png.h"
#include "ps2/tex_dump.h"
#include "ps2/tex_replace.h"
#include "ps2/holiday_textures.h"
#include "ps2/timestep.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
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
Lighting sLighting;
std::shared_ptr<SceneGeometry> sGeometry;
size_t sRangeIndex = 0;
// Field pieces keep the same mesh when the world wraps.
std::shared_ptr<const SceneGeometry> sPriorGeometry;
std::unordered_multimap<const void*, size_t> sPriorRanges;

// Published frames retain their geometry. Copy only the matching prefix when a draw changes.
void Resize_Geometry()
{
    auto next = std::make_shared<SceneGeometry>();
    sPriorGeometry = sGeometry;
    sPriorRanges.clear();
    if (sGeometry) {
        // Leave room for an incoming row of field tiles.
        const auto vertices = sGeometry->Vertices.size();
        const auto ranges = sGeometry->Ranges.size();
        next->Vertices.reserve(vertices + vertices / 4);
        next->Ranges.reserve(ranges + ranges / 8);
        for (size_t index = sRangeIndex; index < sGeometry->Ranges.size(); ++index) {
            const auto& range = sGeometry->Ranges[index];
            sPriorRanges.emplace(range.MeshKey, index);
        }
    }
    if (sRangeIndex) {
        const auto& last = sGeometry->Ranges[sRangeIndex - 1];
        next->Ranges.assign(sGeometry->Ranges.begin(), sGeometry->Ranges.begin() + sRangeIndex);
        next->Vertices.assign(sGeometry->Vertices.begin(), sGeometry->Vertices.begin() + last.FirstVert + last.VertCount);
    }
    sGeometry = std::move(next);
}

bool sKeepLighting = false;
bool sToon = false;
bool sDust = false;
int sGrassDensity = 0;
bool sPlantBorder = false;
SceneGeometry sBorder;

float Transform_Axis(const float world[4][4], const short* point, float scale, int axis)
{
    return scale * (world[0][axis] * point[0] + world[1][axis] * point[1] + world[2][axis] * point[2]);
}

#ifdef IMOQ_VULKAN
decltype(Lighting::Steps) sSteps {};
uint32_t sNextStep = 0;

struct GrassTriangle {
    uint32_t First;
    unsigned Index;
};

struct GrassJob {
    std::vector<GrassTriangle> Triangles;
    std::vector<GrassPatch> Patches;
    SceneGeometry* Geometry = nullptr;
    size_t Range = 0;
    PcVkGround Ground[2] {};
    const unsigned char* Colors = nullptr;
};

enum class TerrainPass { None, Field, Room };
TerrainPass sTerrainPass = TerrainPass::None;
std::vector<std::pair<const unsigned*, uint64_t>> sFieldPalettes;
std::vector<GrassJob> sGrassJobs;
std::vector<GrassClearing> sClearings;
uint64_t sClearingHash = 0;
std::unordered_map<const void*, SurfaceRange> sGrassBorder;

void Find_Grass_Patches(GrassJob& job, const float world[4][4], float scale)
{
    const auto& ground = job.Ground[0];
    const auto* coordinates = ground.PlantCoordinates;
    for (unsigned start = 0; start + 3 < ground.PlantCount; start += 4) {
        const int bottom = std::min({ coordinates[start * 2 + 1], coordinates[start * 2 + 3], coordinates[start * 2 + 5], coordinates[start * 2 + 7] });
        GrassPatch base {};
        float rise = 0.0f;
        int roots = 0;
        for (unsigned corner = start; corner < start + 4; ++corner) {
            const bool lower = coordinates[corner * 2 + 1] == bottom;
            const auto* point = ground.PlantVertices + corner * 3;
            rise += (lower ? -1.0f : 1.0f) * point[2] * scale * 0.5f;
            if (lower) {
                ++roots;
                for (int axis = 0; axis < 3; ++axis) {
                    base[axis] += 0.5f * (world[3][axis] + Transform_Axis(world, point, scale, axis));
                }
            }
        }
        if (roots == 2 && rise > 20.0f) {
            job.Patches.push_back(base);
        }
    }
}

void Plant_Range(const GrassJob& job, SurfaceRange& range)
{
    const auto* ground = job.Ground;
    std::vector<GrassClearing> nearby;
    const float span = sLighting.FieldSpan;
    if (span > 0.0f && ground->FieldChips) {
        for (const auto& clearing : sClearings) {
            const float dx = std::remainder(clearing.X - range.World[12], span);
            const float dy = std::remainder(clearing.Y - range.World[13], span);
            const float reach = clearing.Radius + 1400.0f;
            if (dx * dx + dy * dy < reach * reach) {
                nearby.push_back({ range.World[12] + dx, range.World[13] + dy, clearing.Radius });
            }
        }
    }
    GrassBatch grass;
    GrassLayer layers[] { GrassLayer(ground[0]), GrassLayer(ground[1]) };
    for (const auto& triangle : job.Triangles) {
        const bool cover = ground[1].Pixels && ground[1].Quadrant == static_cast<int>(triangle.Index / 6);
        layers[cover].Plant(grass.Roots, &job.Geometry->Vertices[triangle.First], triangle.Index, job.Colors, sGrassDensity, job.Patches, nearby);
    }
    if (!grass.Roots.empty()) {
        grass.Group();
        grass.Origin[0] = range.World[12];
        grass.Origin[1] = range.World[13];
        // Match the replacement texture's mean squared RGB when a pack changes the palette.
        const auto& surface = ground[0];
        for (unsigned y = 0; y < 16; ++y) {
            for (unsigned x = 0; x < 16; ++x) {
                const int index = surface.Pixels[(y * surface.Height / 16) * surface.Width + x * surface.Width / 16];
                const auto color = surface.Palette[PC_PaletteSlot(index)];
                for (int axis = 0; axis < 3; ++axis) {
                    const float channel = static_cast<float>((color >> (axis * 8)) & 255u) / 255.0f;
                    range.GroundRgb[axis] += channel * channel / 256.0f;
                }
            }
        }
        range.Grass = std::make_shared<GrassBatch>(std::move(grass));
    }
}

// Only the game thread submits work. It plants alongside the workers.
class GrassWorkers {
    std::thread workers[5];
    const size_t count = std::clamp<size_t>(std::thread::hardware_concurrency(), 1, std::size(workers) + 1) - 1;
    std::mutex mutex;
    std::condition_variable wake;
    std::condition_variable done;
    std::atomic<size_t> next { 0 };
    size_t active = 0;
    size_t remaining = 0;
    uint64_t generation = 0;
    bool stop = false;

    void Plant()
    {
        for (;;) {
            const size_t index = next.fetch_add(1, std::memory_order_relaxed);
            if (index >= sGrassJobs.size()) {
                return;
            }
            const auto& job = sGrassJobs[index];
            Plant_Range(job, job.Geometry->Ranges[job.Range]);
        }
    }

    void Run(size_t index)
    {
        ps2::HostAllocScope scope;
        std::unique_lock lock(mutex);
        uint64_t seen = 0;
        for (;;) {
            wake.wait(lock, [&] { return stop || generation != seen; });
            if (stop) {
                return;
            }
            seen = generation;
            if (index < active) {
                lock.unlock();
                Plant();
                lock.lock();
                if (--remaining == 0) {
                    done.notify_one();
                }
            }
        }
    }

public:
    GrassWorkers()
    {
        for (size_t index = 0; index < count; ++index) {
            workers[index] = std::thread(&GrassWorkers::Run, this, index);
        }
    }

    ~GrassWorkers()
    {
        {
            std::lock_guard lock(mutex);
            stop = true;
        }
        wake.notify_all();
        for (size_t index = 0; index < count; ++index) {
            workers[index].join();
        }
    }

    void Plant_All()
    {
        next.store(0, std::memory_order_relaxed);
        {
            std::lock_guard lock(mutex);
            active = remaining = std::min(count, sGrassJobs.size() - 1);
            ++generation;
        }
        wake.notify_all();
        Plant();
        std::unique_lock lock(mutex);
        done.wait(lock, [&] { return remaining == 0; });
    }
};
#endif

int sFieldRadius = 0;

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
// Language switches resize label quads in place, including instances off screen.
std::atomic<uint32_t> gQuadRevision { 0 };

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
    uint64_t layout = 0;
    uint64_t texture_key = 0;
    bool may_replace = false;
    std::weak_ptr<const DecodedTexture> replacement;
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

// A linear upload is keyed by content. A VRAM read uses the page generations.
struct TextureKey {
    uint64_t Source, Format, Texa, Palette;

    bool operator==(const TextureKey& other) const
    {
        return Source == other.Source && Format == other.Format && Texa == other.Texa && Palette == other.Palette;
    }
};

struct TextureHash {
    size_t operator()(const TextureKey& key) const
    {
        const uint64_t hash = (key.Source * 0x9e3779b97f4a7c15ull) ^ (key.Format * 0xbf58476d1ce4e5b9ull) ^ (key.Texa * 0x94d049bb133111ebull) ^ key.Palette;
        return static_cast<size_t>(hash ^ (hash >> 33));
    }
};

struct DecodedCacheEntry {
    std::shared_ptr<const DecodedTexture> tex;
    uint64_t last_use = 0;
};

using TextureCache = std::unordered_map<TextureKey, DecodedCacheEntry, TextureHash>;
TextureCache g_content_dec_cache, g_dec_cache;
// Don't pin replacements beyond the cache budget.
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
std::unordered_map<TextureKey, PendingTexture, TextureHash> g_pending_frame_cache;
constexpr size_t kMaxHdEntries = 2048;
constexpr size_t kMaxContentCacheEntries = 2048;
constexpr size_t kMaxDecodedCacheEntries = 1024;
uint64_t g_dec_use_tick = 0;
uint64_t sWorldStart = 0, sWorldEnd = 0;

// The last texture resolved and what it was resolved from (dropped with the pending ones when a replacement
// finishes decoding: PC_VkBeginFrame).
uint64_t g_last_tex0 = 0, g_last_texa = 0, g_last_texclut = 0, g_last_vram_gen = 0, g_last_clut_hash = 0;
std::shared_ptr<const DecodedTexture> g_last_tex;

// DynamicPrim batch-merge state tracking (avoids calling resolve_decoded_texture per sprite/glyph).
uint64_t g_prev_dp_vram_gen = 0, g_prev_dp_clut_hash = 0, g_prev_dp_texa = 0;
bool sPreviousFont = false;

uint64_t g_clut_cbp_gen[2] = { ~0ull, ~0ull };
uint32_t g_clut_cbp_addr[2] = { ~0u, ~0u };

// 1-slot last-loaded CLUT cache (the game sets CLD=1 on every material and particle).
bool g_cur_clut_valid = false;
uint64_t g_cur_clut_sig = 0, g_cur_clut_texclut = 0, g_cur_clut_vram_gen = 0, g_cur_clut_pgen = 0, g_cur_clut_hash_after = 0;

void Evict_Textures(TextureCache& cache, size_t limit)
{
    if (cache.size() < limit) {
        return;
    }
    std::vector<std::pair<uint64_t, TextureCache::iterator>> order;
    order.reserve(cache.size());
    for (auto entry = cache.begin(); entry != cache.end(); ++entry) {
        order.emplace_back(entry->second.last_use, entry);
    }
    const auto end = order.begin() + order.size() / 4;
    std::nth_element(order.begin(), end, order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (auto item = order.begin(); item != end; ++item) {
        cache.erase(item->second);
    }
}

void Refresh_Pending_Textures()
{
    static uint64_t generation = 0;
    const auto ready = gs::texrep::ready_generation();
    if (ready == generation) {
        return;
    }
    generation = ready;
    if (g_pending_frame_cache.empty()) {
        return;
    }
    std::unordered_map<uint64_t, bool> checked;
    for (auto it = g_pending_frame_cache.begin(); it != g_pending_frame_cache.end();) {
        const auto key = it->second.texrep_key;
        auto [entry, inserted] = checked.try_emplace(key);
        if (inserted) {
            entry->second = gs::texrep::ready(key);
        }
        if (entry->second) {
            if (g_last_tex == it->second.tex) {
                g_last_tex.reset();
            }
            it = g_pending_frame_cache.erase(it);
        }
        else {
            ++it;
        }
    }
}

inline bool is_linear_virtual_psm(uint32_t psm)
{
    using namespace gs::detail;
    return psm == PSMT8 || psm == PSMT4 || psm == PSMCT32 || psm == PSMCT16 || psm == PSMCT16S;
}

inline float bits_to_f32(uint32_t u)
{
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}

uint64_t Content_Hash(const void* data, size_t size)
{
    return (Hash_Bytes(kHashSeed, data, size) ^ size) * 1099511628211ull;
}

void safe_clut_load(uint64_t tex0, uint64_t texclut)
{
    using namespace gs::detail;
    const auto depth = Palette_Depth(bits(tex0, 20, 6));
    const auto cld = bits(tex0, 61, 3);
    if (!depth || !cld) {
        return;
    }
    uint32_t cbp = static_cast<uint32_t>(bits(tex0, 37, 14));
    uint32_t csm = static_cast<uint32_t>(bits(tex0, 55, 1));
    const bool t8 = depth == 8;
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

std::shared_ptr<const DecodedTexture> Decode_Replacement(uint32_t width, uint32_t height, gs::texrep::Replacement&& image)
{
    if (auto it = g_hd_decoded.find(image.Id); it != g_hd_decoded.end()) {
        if (auto held = it->second.lock()) {
            return held;
        }
    }
    auto dec = std::make_shared<DecodedTexture>();
    dec->width = width * image.Scale;
    dec->height = height * image.Scale;
    dec->rgba_shared = std::move(image.Pixels);
    dec->Toon = std::move(image.Toon);
    dec->Surface = std::move(image.Surface);
    dec->content_hash = gs::texrep::Content_Hash(image.Id);
    if (g_hd_decoded.size() >= kMaxHdEntries) {
        for (auto it = g_hd_decoded.begin(); it != g_hd_decoded.end();) {
            it = it->second.expired() ? g_hd_decoded.erase(it) : std::next(it);
        }
        if (g_hd_decoded.size() >= kMaxHdEntries) {
            g_hd_decoded.clear();
        }
    }
    g_hd_decoded[image.Id] = dec;
    return dec;
}

size_t Replacement_Bytes(const DecodedTexture& texture)
{
    return texture.rgba_shared->size() * 4 + (texture.Toon ? texture.Toon->size() : 0)
        + (texture.Surface ? texture.Surface->Pixels.size() * 4 : 0);
}

// Many VRAM and palette keys can share one decoded texture.
void trim_hd_cached()
{
    using Image = const DecodedTexture*;
    std::unordered_map<Image, uint64_t> used;
    auto collect = [&](const auto& cache) {
        for (const auto& [key, entry] : cache) {
            if (entry.tex && entry.tex->rgba_shared) {
                auto& last = used[entry.tex.get()];
                last = std::max(last, entry.last_use);
            }
        }
    };
    collect(g_content_dec_cache);
    collect(g_dec_cache);

    // During a cutscene prefer the gameplay view we'll return to.
    std::vector<std::pair<Image, uint64_t>> order(used.begin(), used.end());
    for (auto& [image, time] : order) {
        if (g_build_frame->lighting.Stream && time >= sWorldStart && time <= sWorldEnd) {
            time += g_dec_use_tick;
        }
    }
    std::sort(order.begin(), order.end(), [](const auto& left, const auto& right) { return left.second > right.second; });
    size_t total = 0;
    for (const auto& [image, time] : order) {
        const size_t size = Replacement_Bytes(*image);
        if (total + size <= kHdCacheBudget * 3 / 4) {
            total += size;
        }
        else {
            used.erase(image);
        }
    }
    auto discard = [&](auto& cache) {
        for (auto entry = cache.begin(); entry != cache.end();) {
            const auto& texture = entry->second.tex;
            entry = texture && texture->rgba_shared && !used.count(texture.get()) ? cache.erase(entry) : std::next(entry);
        }
    };
    discard(g_content_dec_cache);
    discard(g_dec_cache);
    g_hd_cached_bytes = total;
}

bool Needs_Toon(const void* mesh)
{
    if (!mesh || !sToon) {
        return false;
    }
    for (const auto& tag : g_build_frame->lighting.MeshTags) {
        if (tag.Mesh == mesh && (tag.Flags & MeshFlag::Actor)) {
            // A rigid portrait, blink strip or separate mouth never needs a second palette.
            return (tag.Flags & (MeshFlag::FaceHead | MeshFlag::Enemy)) != MeshFlag::FaceHead || (tag.Flags >> 16);
        }
    }
    return false;
}

VkVUpload* Linear_Upload(uint32_t psm, uint32_t tbp, uint32_t tbw, uint32_t width, uint32_t height)
{
    using namespace gs::detail;
    auto* upload = g_vk_vpending ? g_vk_vowner[tbp % kBlocks] : nullptr;
    if (!upload || !upload->pending || upload->trxpos || upload->dpsm != psm || upload->dbp != tbp || upload->dbw != tbw || !upload->src) {
        return nullptr;
    }
    if (upload->w < width || upload->h < height) {
        return nullptr;
    }
    const size_t pixels = static_cast<size_t>(upload->w) * (height - 1) + width;
    return (pixels * transfer_bpp(psm) + 7) / 8 <= upload->src->bytes.size() ? upload : nullptr;
}

std::shared_ptr<const DecodedTexture> resolve_decoded_texture(uint64_t tex0, uint64_t texa, uint64_t texclut, bool load_clut, const void* mesh = nullptr)
{
    using namespace gs::detail;
    const auto psm = static_cast<uint32_t>(bits(tex0, 20, 6));
    const auto depth = Palette_Depth(psm);
    const bool paletted = depth != 0;
    auto last_hit = [&] {
        return g_last_tex && tex0 == g_last_tex0 && texa == g_last_texa && g_vram_write_gen == g_last_vram_gen && (!paletted || g_clut_hash == g_last_clut_hash);
    };
    const bool reload = paletted && load_clut;
    if ((!reload || texclut == g_last_texclut) && last_hit()) {
        return g_last_tex;
    }
    if (reload) {
        safe_clut_load(tex0, texclut);
        if (last_hit()) {
            g_last_texclut = texclut;
            return g_last_tex;
        }
    }

    const auto tbp = static_cast<uint32_t>(bits(tex0, 0, 14));
    const auto tbw = static_cast<uint32_t>(bits(tex0, 14, 6));
    const auto width = 1u << std::min<uint32_t>(bits(tex0, 26, 4), 10);
    const auto height = 1u << std::min<uint32_t>(bits(tex0, 30, 4), 10);
    auto* upload = Linear_Upload(psm, tbp, tbw, width, height);
    auto* source = upload ? upload->src.get() : nullptr;
    // In a linear upload the row stride replaces the GS base address and buffer width.
    constexpr uint64_t kLinear = 1ull << 63;
    const uint64_t layout = (tex0 & (0x3fffull << 20)) | (source ? kLinear | upload->w : bits(tex0, 0, 20));
    const auto clut = source ? (0xfull << 51) | (0x1full << 56) : (0xffffffull << 37);
    TextureKey key { 0, layout | (tex0 & clut), texa, paletted ? g_clut_hash : 0ull };
    if (source) {
        key.Source = source->content_id;
    }
    else {
        vk_materialize_rect(psm, tbp, tbw, 0, 0, width - 1, height - 1);
        key.Source = hash_rect_pages(psm, tbp, tbw, 0, 0, width - 1, height - 1);
    }

    g_last_tex0 = tex0;
    g_last_texa = texa;
    g_last_texclut = texclut;
    g_last_vram_gen = g_vram_write_gen;
    g_last_clut_hash = g_clut_hash;
    auto& cache = source ? g_content_dec_cache : g_dec_cache;
    ++g_dec_use_tick;
    if (auto hit = cache.find(key); hit != cache.end()) {
        hit->second.last_use = g_dec_use_tick;
        return g_last_tex = hit->second.tex;
    }
    if (!g_pending_frame_cache.empty()) {
        if (auto pending = g_pending_frame_cache.find(key); pending != g_pending_frame_cache.end()) {
            return g_last_tex = pending->second.tex;
        }
    }

    auto keep = [&](const std::shared_ptr<const DecodedTexture>& texture) {
        Evict_Textures(cache, source ? kMaxContentCacheEntries : kMaxDecodedCacheEntries);
        cache.emplace(key, DecodedCacheEntry{ texture, g_dec_use_tick });
        if (texture->rgba_shared) {
            g_hd_cached_bytes += Replacement_Bytes(*texture);
            if (g_hd_cached_bytes > kHdCacheBudget) {
                trim_hd_cached();
            }
        }
        return g_last_tex = texture;
    };
    const bool dumping = paletted && gs::texdump::enabled();
    const bool known = source && source->layout == layout;
    const bool check_pack = paletted && (known ? source->may_replace : gs::texrep::may_replace_size(width, height, depth));
    if (known && check_pack && !dumping) {
        if (auto decoded = source->replacement.lock()) {
            return keep(decoded);
        }
    }

    uint32_t palette[256];
    if (paletted) {
        texture_palette(tex0, texa, palette);
    }
    const uint8_t* indices = nullptr;
    gs::texrep::Replacement image;
    if (dumping || check_pack) {
        if (!known || dumping || gs::texrep::has_regions_for(width, height, depth) || gs::holiday::may_paint_size(width, height, depth)) {
            indices = Read_Indices(tex0, width, height, source ? source->bytes.data() : nullptr, upload ? upload->w : 0);
        }
        const auto texture = known ? source->texture_key : gs::texdump::key(depth, width, height, indices);
        if (dumping) {
            gs::texdump::note(texture, tex0, width, height, indices, palette);
        }
        const bool candidate = known ? source->may_replace : gs::texrep::may_have_replacement(texture, width, height, depth);
        if (source && !known) {
            source->layout = layout;
            source->texture_key = texture;
            source->may_replace = candidate;
            source->replacement.reset();
        }
        if (candidate) {
            image = gs::texrep::lookup(texture, width, height, depth, indices, palette, Needs_Toon(mesh));
            if (image.Pixels) {
                const bool reusable = image.IgnoresPalette;
                auto decoded = Decode_Replacement(width, height, std::move(image));
                if (source && reusable) {
                    source->replacement = decoded;
                }
                return keep(decoded);
            }
        }
    }

    auto decoded = std::make_shared<DecodedTexture>();
    decoded->width = width;
    decoded->height = height;
    decoded->rgba.resize(width * height * 4);
    auto* pixels = reinterpret_cast<uint32_t*>(decoded->rgba.data());
    if (indices) {
        Decode_Linear(PSMT8, width, width, height, indices, palette, texa, pixels);
    }
    else if (source) {
        Decode_Linear(psm, upload->w, width, height, source->bytes.data(), palette, texa, pixels);
    }
    else {
        decode_texture_with(tex0, texa, width, height, palette, pixels);
    }
    decoded->content_hash = Content_Hash(decoded->rgba.data(), decoded->rgba.size());
    if (image.Pending) {
        g_pending_frame_cache.emplace(key, PendingTexture{ decoded, image.Id });
        return g_last_tex = std::move(decoded);
    }
    return keep(decoded);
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

std::shared_ptr<const DecodedTexture> Load_Font(const char* path, uint32_t width, uint32_t height)
{
    ps2::HostAllocScope host;
    ps2::PngImage image;
    if (!gs::texrep::Load_Atlas(path, width, height, image)) {
        return {};
    }
    auto font = std::make_shared<DecodedTexture>();
    font->width = image.Width;
    font->height = image.Height;
    font->content_hash = Content_Hash(image.Pixels.data(), image.Pixels.size() * sizeof(uint32_t));
    font->rgba_shared = std::make_shared<std::vector<uint32_t>>(std::move(image.Pixels));
    return font;
}

constexpr int kFontRows = 22;
constexpr int kExtended = 16 * kFontRows;
constexpr int kGlyphsPerPage = 32 * 16;
constexpr int kGlyphPages = 16;
std::shared_ptr<const DecodedTexture> sFonts[3 + kGlyphPages];
std::unordered_map<unsigned, int> sGlyphs;

std::vector<unsigned> Read_Glyphs(const std::string& path)
{
    std::vector<uint8_t> bytes;
    std::vector<unsigned> glyphs;
    if (!ps2::cdvd_read_file(path, &bytes)) {
        return {};
    }
    bytes.push_back(0);
    auto* text = reinterpret_cast<const char*>(bytes.data());
    const auto* end = text + bytes.size() - 1;
    while (text < end) {
        if (*text == '\r' || *text == '\n') {
            ++text;
            continue;
        }
        const int length = PC_Utf8Length(text);
        if (!length || glyphs.size() >= kGlyphPages * kGlyphsPerPage) {
            return {};
        }
        const unsigned code = PC_Codepoint(text, length);
        text += length;
        if (glyphs.empty() && code == 0xfeff) {
            continue;
        }
        if (!glyphs.empty() && glyphs.back() >= code) {
            return {};
        }
        glyphs.push_back(code);
    }
    return glyphs;
}

template<class Emit>
void Emit_Text(const PcFontRun& text, PendingVtx a, PendingVtx b, float height, Emit emit)
{
    const int left = std::lround(a.u * 128);
    const int right = std::lround(b.u * 128);
    const int top = std::lround(a.v * height);
    const int bottom = std::lround(b.v * height);
    if (left == right || top == bottom) {
        return;
    }
    const int width = text.Height == 16 ? 10 : 14;
    const float dx = (b.x - a.x) / (right - left);
    const float dy = (b.y - a.y) / (top - bottom);
    for (int index = 0; index < text.Count; ++index) {
        const auto& cell = text.Cells[index];
        const int start = std::max<int>(left, cell.Left);
        const int end = std::min<int>(right, cell.Left + cell.Width);
        const int high = std::min<int>(top, cell.Top);
        const int low = std::max<int>(bottom, cell.Top - text.Height);
        if (!cell.Index || start >= end || high <= low) {
            continue;
        }
        const bool extended = cell.Index >= kExtended;
        const int page = extended ? 3 + (cell.Index - kExtended) / kGlyphsPerPage : (text.Height == 16 ? 1 : 2);
        const int glyph = extended ? (cell.Index - kExtended) % kGlyphsPerPage : cell.Index;
        const int columns = extended ? 32 : 16;
        const int rows = extended ? 16 : kFontRows;
        const int step_x = extended ? 22 : width;
        const int step_y = extended ? 22 : text.Height + 2;
        const float scale_x = extended && text.Height == 16 ? 10.0f / 7 : 1;
        const float scale_y = extended && text.Height == 16 ? 20.0f / 16 : 1;
        const int u = glyph % columns * step_x + 1;
        const int v = glyph / columns * step_y + 1;
        auto vertex = [&](int x, int y) {
            return PendingVtx {
                a.x + dx * (x - left), a.y + dy * (top - y), b.z,
                (u + (cell.Start + x - cell.Left) * scale_x) / (columns * step_x),
                (v + (cell.Top - y) * scale_y) / (rows * step_y), b.rgba
            };
        };
        emit(vertex(start, high), vertex(end, low), page);
    }
}

void kick_gs_vertex(RenderFrame& f, int x16, int y16, uint32_t zval, bool is_xyzf, bool draw_kick, const PcFontRun* text = nullptr)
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

    const bool glyphs = text && tme && fst && !fb_samp && ptype == 6 &&
        (text->Height ? tw == 128 && text->Count : tw == 256 && th == 256 && sFonts[0]);
    auto append_cmd = [&](bool is_lines, int page = 0) -> DynamicPrimCmd& {
        const bool is_map = g_map_drawing && g_map_scissor_set, textured = tme && !fb_samp;
        DynamicPrimCmd* prev = (!f.commands.empty() && f.commands.back().kind == CommandKind::DynamicPrim)
            ? &f.dynamic_prims[f.commands.back().index] : nullptr;
        const bool same_state = prev && prev->is_lines == is_lines && prev->mat.fb_sample == fb_samp && prev->mat.tex0 == tex0
            && prev->mat.tex1 == g_gs.tex1[ctx] && prev->mat.clamp == g_gs.clamp[ctx]
            && prev->mat.alpha == g_gs.alpha[ctx] && prev->mat.test == g_gs.test[ctx]
            && prev->mat.zbuf == g_gs.zbuf[ctx] && prev->mat.prim == eff_prim
            && prev->scissor == g_gs.scissor[ctx] && prev->map == is_map
            && prev->first_vert + prev->vert_count == f.ui_verts.size();
        // Nothing a texture is decoded from has changed since the previous prim: the same one, unresolved.
        if (same_state && !glyphs && !sPreviousFont && (!textured || (g_vram_write_gen == g_prev_dp_vram_gen
                && gs::detail::g_clut_hash == g_prev_dp_clut_hash && g_gs.texa == g_prev_dp_texa))) return *prev;
        std::shared_ptr<const DecodedTexture> dec;
        if (textured && (!glyphs || gs::texdump::enabled())) {
            dec = resolve_decoded_texture(tex0, g_gs.texa, g_gs.texclut, false);
        }
        if (glyphs) {
            dec = sFonts[page];
        }
        sPreviousFont = glyphs;
        g_prev_dp_vram_gen = g_vram_write_gen;
        g_prev_dp_clut_hash = gs::detail::g_clut_hash;
        g_prev_dp_texa = g_gs.texa;
        if (same_state && prev->mat.decoded_tex == dec) return *prev;
        DynamicPrimCmd d;
        d.first_vert = static_cast<uint32_t>(f.ui_verts.size());
        d.is_lines = is_lines;
        d.mat = { tex0, g_gs.tex1[ctx], g_gs.clamp[ctx], g_gs.alpha[ctx], g_gs.test[ctx], g_gs.zbuf[ctx],
                  eff_prim, 1.0f, { 0, 0 }, 1.0f, fb_samp, std::move(dec) };
        d.is_2d = fst || !d.mat.Tests_Depth();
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
                DynamicPrimCmd* cmd = nullptr;
                int current_page = -1;
                auto quad = [&](PendingVtx first, PendingVtx last, int page = 0) {
                    if (page != current_page) {
                        cmd = &append_cmd(false, page);
                        current_page = page;
                    }
                    PendingVtx tr { last.x, first.y, last.z, last.u, first.v, last.rgba };
                    PendingVtx bl { first.x, last.y, last.z, first.u, last.v, last.rgba };
                    const auto* sheet = glyphs ? cmd->mat.decoded_tex.get() : nullptr;
                    float bounds[4];
                    compute_sprite_uv_bounds(tme && fst, sheet ? sheet->width : tw, sheet ? sheet->height : th, first.u, last.u, first.v, last.v, bounds);
                    push_v(*cmd, first, bounds);
                    push_v(*cmd, tr, bounds);
                    push_v(*cmd, last, bounds);
                    push_v(*cmd, first, bounds);
                    push_v(*cmd, last, bounds);
                    push_v(*cmd, bl, bounds);
                };
                if (glyphs && text->Height) {
                    Emit_Text(*text, a, b, th, quad);
                }
                else {
                    quad(a, b);
                }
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

inline ScissorRect to_scissor(const unsigned int sc[4])
{
    return { static_cast<int32_t>(sc[0]), static_cast<int32_t>(sc[1]),
             static_cast<int32_t>(sc[2]), static_cast<int32_t>(sc[3]) };
}

} // namespace

void Load_Fonts(bool custom)
{
    sGlyphs.clear();
    std::fill(std::begin(sFonts), std::end(sFonts), nullptr);
    if (!vk_active()) {
        return;
    }
    // XASC shares VRAM with the dynamic glyphs. Load both before drawing any menus.
    sFonts[0] = Load_Font("textures/xasc00.png", 256, 256);
    if (custom) {
        return;
    }
    sFonts[1] = Load_Font("textures/ef8x16.png", 16 * 10, kFontRows * 18);
    if (!sFonts[1]) {
        return;
    }
    auto files = ps2::cdvd_mod_paths("textures/glyphs-");
    files.insert(files.begin(), "textures/glyphs.txt");
    std::vector<std::string> pages;
    std::vector<unsigned> codes;
    for (const auto& file : files) {
        if (file.compare(file.size() - 4, 4, ".txt") != 0) {
            continue;
        }
        const auto glyphs = Read_Glyphs(file);
        if (glyphs.empty() || glyphs.size() > (kGlyphPages - pages.size()) * kGlyphsPerPage) {
            continue;
        }
        codes.resize(pages.size() * kGlyphsPerPage);
        codes.insert(codes.end(), glyphs.begin(), glyphs.end());
        for (size_t index = 0; index * kGlyphsPerPage < glyphs.size(); ++index) {
            pages.push_back(file.substr(0, file.size() - 4) + std::to_string(index) + ".png");
        }
    }
    std::vector<std::thread> workers;
    const size_t count = std::min<size_t>(4, pages.size());
    for (size_t first = 0; first < count; ++first) {
        workers.emplace_back([&, first] {
            for (size_t index = first; index < pages.size(); index += count) {
                sFonts[3 + index] = Load_Font(pages[index].c_str(), 32 * 22, 16 * 22);
            }
        });
    }
    sFonts[2] = Load_Font("textures/ef12x20.png", 16 * 14, kFontRows * 22);
    for (auto& worker : workers) {
        worker.join();
    }
    sGlyphs.reserve(codes.size());
    for (size_t index = 0; index < codes.size(); ++index) {
        if (codes[index] && sFonts[3 + index / kGlyphsPerPage]) {
            sGlyphs.try_emplace(codes[index], kExtended + static_cast<int>(index));
        }
    }
}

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

template <typename Mesh>
static void Capture_Mesh(RenderFrame& frame, MeshCmd& mesh, const Mesh& source, bool water)
{
    record_camera(frame, source.cameraId, source.worldView, source.viewScreen);
    mesh.instance_id = source.instanceId;
    mesh.camera_id = source.cameraId;
    mesh.mesh_key = source.meshKey;
    mesh.vertex_num = source.vertexNum;
    std::memcpy(mesh.local_world.data(), source.localWorld, sizeof(Mat4));
    std::memcpy(mesh.light_normal.data(), source.lightNormal, sizeof(Mat4));
    std::memcpy(mesh.light_color.data(), source.lightColor, sizeof(Mat4));
    std::copy_n(source.fog, 4, mesh.fog);
    mesh.fog_color = source.fogColor;
    mesh.scissor = to_scissor(source.scissor);
    mesh.head = head_slot_of(mesh.camera_id);
    frame.has_heads |= mesh.head >= 0;

    auto& material = mesh.mat;
    material.tex0 = source.tex0;
    material.tex1 = source.tex1;
    material.clamp = source.clamp;
    material.alpha = source.alpha;
    material.test = source.test;
    material.zbuf = source.zbuf;
    material.prim = source.prim;
    material.transparency = source.transparency;
    material.camera_opacity = source.cameraOpacity;
    std::copy_n(source.uvOffset, 2, material.uv_offset);
    if (water) {
        material.fb_sample = 1;
    }
    else if (source.prim & 0x10u) {
        material.fb_sample = detect_fb_sample(source.tex0);
        if (source.tex0 && !material.fb_sample) {
            material.decoded_tex = resolve_decoded_texture(source.tex0, g_gs.texa, g_gs.texclut, true, source.meshKey);
        }
    }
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

// Project the dome strip along the sun. Extend the UVs of the triangle over the field origin.
bool Lighting::Project_Cloud(const StaticMeshCmd& mesh)
{
    if (!mesh.src_vertex || !mesh.src_normal || !mesh.src_st || Direction[2] <= 1e-5f) {
        return false;
    }
    const auto& world = mesh.local_world;
    const float scale = mesh.vertex_scale / 4096.0f;
    const float slope_x = Direction[0] / Direction[2];
    const float slope_y = Direction[1] / Direction[2];
    struct Point {
        float X, Y, Z;
    } strip[3];
    for (uint32_t index = 0; index < mesh.vertex_num; ++index) {
        const auto* vertex = mesh.src_vertex + index * 3;
        auto transform = [&](int axis) {
            return scale * (world[axis] * vertex[0] + world[axis + 4] * vertex[1] + world[axis + 8] * vertex[2]);
        };
        const float height = world[14] + transform(2) - FloorZ;
        strip[index % 3] = { transform(0) - height * slope_x, transform(1) - height * slope_y, height };
        if (index < 2 || Skip_Triangle(mesh.src_normal[index * 4 + 3])) {
            continue;
        }
        const auto& a = strip[(index - 2) % 3];
        const auto& b = strip[(index - 1) % 3];
        const auto& c = strip[index % 3];
        const float area_a = b.X * c.Y - b.Y * c.X;
        const float area_b = c.X * a.Y - c.Y * a.X;
        const float area_c = a.X * b.Y - a.Y * b.X;
        const float area = area_a + area_b + area_c;
        if (std::abs(area) < 1e-5f || area_a * area < 0 || area_b * area < 0 || area_c * area < 0 || (a.Z * area_a + b.Z * area_b + c.Z * area_c) * area <= 0) {
            continue;
        }
        for (int axis = 0; axis < 2; ++axis) {
            const auto* uv = mesh.src_st + (index - 2) * 2 + axis;
            const float inverse = 1.0f / (256.0f * area);
            auto& row = CloudProjection[axis];
            row[0] = ((uv[2] - uv[0]) * (c.Y - a.Y) - (uv[4] - uv[0]) * (b.Y - a.Y)) * inverse;
            row[1] = ((uv[4] - uv[0]) * (b.X - a.X) - (uv[2] - uv[0]) * (c.X - a.X)) * inverse;
            if (FieldSpan > 0.0f) {
                row[0] = std::round(row[0] * FieldSpan) / FieldSpan;
                row[1] = std::round(row[1] * FieldSpan) / FieldSpan;
            }
            row[2] = -row[0] * slope_x - row[1] * slope_y;
            const float center = (uv[0] * area_a + uv[2] * area_b + uv[4] * area_c) * inverse;
            row[3] = center - row[0] * CloudOrigin[0] - row[1] * CloudOrigin[1] - row[2] * FloorZ;
        }
        return true;
    }
    return false;
}

// Spring spirits use Cs + Cd * As. An interleaved strip can blend the back over half the face.
static void Order_Shell(const PcVkStaticMesh& mesh, StaticVertex* vertices, uint32_t count)
{
    const auto& world = mesh.localWorld;
    const auto& view = mesh.worldView;
    float offset[3], eye[3];
    for (int axis = 0; axis < 3; ++axis) {
        offset[axis] = -Dot3(view[axis], view[3]) - world[3][axis];
    }
    for (int axis = 0; axis < 3; ++axis) {
        eye[axis] = Dot3(world[axis], offset) / std::max(Dot3(world[axis], world[axis]), 1e-12f);
    }

    auto* back = vertices;
    for (auto* face = vertices; face < vertices + count; face += 3) {
        const auto& a = face[0];
        const auto& b = face[1];
        const auto& c = face[2];
        const float x = (b.py - a.py) * (c.pz - a.pz) - (b.pz - a.pz) * (c.py - a.py);
        const float y = (b.pz - a.pz) * (c.px - a.px) - (b.px - a.px) * (c.pz - a.pz);
        const float z = (b.px - a.px) * (c.py - a.py) - (b.py - a.py) * (c.px - a.px);
        const float winding = x * (a.nx + b.nx + c.nx) + y * (a.ny + b.ny + c.ny) + z * (a.nz + b.nz + c.nz);
        const float facing = x * (eye[0] - a.px) + y * (eye[1] - a.py) + z * (eye[2] - a.pz);
        if (winding * facing < 0.0f) {
            if (face != back) {
                std::swap_ranges(face, face + 3, back);
            }
            back += 3;
        }
    }
}

bool build_static_tris(const int16_t* vertex, const int8_t* normal, const uint8_t* color,
    const uint16_t* st, uint32_t vertex_num, uint32_t model_type, float vertex_scale,
    std::vector<StaticVertex>& out, bool& uv_unit_u, bool& uv_unit_v,
    std::vector<int8_t>* out_tri_signs)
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
    uint32_t strip_tri = 0u;
    for (uint32_t i = 2; i < vertex_num; i++) {
        if (Skip_Triangle(normal[i * 4 + 3])) {
            strip_tri = 0u;
            continue;
        }
        StaticVertex v0 = make_vert(i - 2), v1 = make_vert(i - 1), v2 = make_vert(i);
        if (has_st) {
            min_u = std::min({ min_u, v0.u, v1.u, v2.u }); max_u = std::max({ max_u, v0.u, v1.u, v2.u });
            min_v = std::min({ min_v, v0.v, v1.v, v2.v }); max_v = std::max({ max_v, v0.v, v1.v, v2.v });
        }
        out.push_back(v0); out.push_back(v1); out.push_back(v2);
        if (out_tri_signs) {
            out_tri_signs->push_back((strip_tri & 1u) ? -1 : 1);
        }
        ++strip_tri;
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

void capture_gif_packet(const void* data, size_t qwc, const PcFontRun* text)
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
                        static_cast<int>((d0 >> 32) & 0xFFFFu), z, is_f, kick, text);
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

// Towns and dungeons often supply fog but no depth-of-field commands.
static void Add_Fog_Dof(RenderFrame& frame)
{
    if (std::any_of(frame.post_fx.begin(), frame.post_fx.end(), [](const PostFxCmd& effect) { return effect.kind == PC_VK_POSTFX_DOF; })) {
        return;
    }
    for (const auto& mesh : frame.static_meshes) {
        if (mesh.head >= 0 || !mesh.mat.Uses_Fog() || mesh.mat.fb_sample || (frame.lighting.Camera && frame.lighting.Camera != mesh.camera_id)) {
            continue;
        }
        const auto* camera = frame.find_camera(mesh.camera_id);
        const auto* fog = mesh.fog;
        if (!camera || camera->view_screen[11] != 1.0f || !(camera->view_screen[14] > 0.0f) || !(fog[3] < 0.0f && fog[1] > fog[0])) {
            continue;
        }
        const float start = (fog[1] - fog[2]) / fog[3];
        const float end = (fog[0] - fog[2]) / fog[3];
        if (!std::isfinite(start) || !(end > 0.0f && end < 30000.0f)) {
            continue;
        }
        PostFxCmd effect {};
        effect.kind = PC_VK_POSTFX_DOF;
        effect.color = 0x80808080;
        effect.z_pos = std::max(2200.0f, start * 0.85f);
        effect.fog_end = std::max(effect.z_pos + 600.0f, start + 0.78f * (end - start));
        effect.proj_a = camera->view_screen[10] / 268435456.0f;
        effect.proj_b = camera->view_screen[14] / 268435456.0f;
        auto insert = frame.commands.end();
        for (auto command = frame.commands.end(); command != frame.commands.begin();) {
            const auto& draw = *--command;
            if ((draw.kind == CommandKind::StaticMesh && frame.static_meshes[draw.index].head < 0) ||
                (draw.kind == CommandKind::SkinnedMesh && frame.skinned_meshes[draw.index].head < 0)) {
                break;
            }
            if ((draw.kind == CommandKind::DynamicPrim && frame.dynamic_prims[draw.index].is_2d) ||
                (draw.kind == CommandKind::PostFx && frame.post_fx[draw.index].kind != PC_VK_POSTFX_SHADOW_END)) {
                insert = command;
            }
        }
        frame.commands.insert(insert, { CommandKind::PostFx, static_cast<uint32_t>(frame.post_fx.size()) });
        frame.post_fx.push_back(effect);
        return;
    }
}

namespace {

void Compute_Palette_Tint(const unsigned int* palette, unsigned int entries, float tint[3])
{
    tint[0] = tint[1] = tint[2] = 0.65f;
    if (!palette || !entries) {
        return;
    }
    uint32_t sum[3] = {}, weight = 0;
    const unsigned count = std::min(entries, 256u);
    for (unsigned index = 0; index < count; ++index) {
        const uint32_t color = palette[index];
        const uint32_t alpha = color >> 24;
        weight += alpha;
        for (int axis = 0; axis < 3; ++axis) {
            sum[axis] += alpha * ((color >> (8 * axis)) & 255u);
        }
    }
    if (weight) {
        for (int axis = 0; axis < 3; ++axis) {
            tint[axis] = static_cast<float>(sum[axis]) / (255.0f * static_cast<float>(weight));
        }
    }
}

uint64_t Palette_Hash(const unsigned* colors, unsigned count)
{
#ifdef IMOQ_VULKAN
    // Field models share palettes within each draw pass.
    if (sTerrainPass == TerrainPass::Field && count == 256) {
        for (const auto& [palette, hash] : sFieldPalettes) {
            if (palette == colors) {
                return hash;
            }
        }
        const auto hash = Content_Hash(colors, count * sizeof(*colors));
        sFieldPalettes.push_back({ colors, hash });
        return hash;
    }
#endif
    return Content_Hash(colors, count * sizeof(*colors));
}

uint64_t Surface_Signature(const short* vertices, const signed char* normals, const unsigned char* colors, unsigned count, float scale,
    const unsigned* palette, unsigned entries, const PcVkGround* ground)
{
    uint64_t hash = Content_Hash(vertices, count * 6u);
    auto mix = [&](uint64_t value) {
        hash = (hash ^ value) * 1099511628211ull;
    };
    auto bytes = [&](const void* data, size_t size) {
        mix(Content_Hash(data, size));
    };
    bytes(normals, count * 4u);
    bytes(colors, count * 4u);
    mix(Palette_Hash(palette, palette ? std::min(entries, 256u) : 0u));
    bytes(&scale, sizeof(scale));
    if (ground) {
        mix(sGrassDensity);
#ifdef IMOQ_VULKAN
        if (sTerrainPass == TerrainPass::Field) {
            mix(sClearingHash);
        }
#endif
        bytes(ground->Coordinates, count * 4u);
        for (int index = 0; index < 2; ++index) {
            const auto& layer = ground[index];
            if (layer.Pixels) {
                // Texture storage is shared by all chips using this atlas.
                mix(reinterpret_cast<uintptr_t>(layer.Pixels));
                bytes(layer.Name, std::strlen(layer.Name));
                mix(layer.Width);
                mix(layer.Height);
                mix(layer.Hacked);
                mix(layer.Quadrant);
                mix(layer.FieldChips);
                mix(layer.FieldSeed);
                mix(layer.Tree);
                mix(layer.Spring);
                if (layer.Palette != palette) {
                    mix(Palette_Hash(layer.Palette, 256));
                }
            }
        }
        if (ground->PlantCount) {
            bytes(ground->PlantVertices, ground->PlantCount * 6u);
            bytes(ground->PlantCoordinates, ground->PlantCount * 4u);
        }
    }
    return hash;
}

bool Same_Light_Transform(const Mat4& previous, const float world[4][4], float scale)
{
    if (!std::memcmp(previous.data(), world, sizeof(Mat4))) {
        return true;
    }
    // Bound displacement from the baked pose. Vertices are signed 4.12.
    for (int axis = 0; axis < 3; ++axis) {
        float drift = std::abs(previous[12 + axis] - world[3][axis]);
        for (int basis = 0; basis < 3; ++basis) {
            drift += std::abs(previous[4 * basis + axis] - world[basis][axis]) * (8.0f * std::abs(scale));
        }
        if (!(drift < 0.5f)) {
            return false;
        }
    }
    return true;
}

uint32_t Surface_Albedo(const unsigned char* colors, const float tint[3])
{
    float vcol[3];
    for (int axis = 0; axis < 3; ++axis) {
        vcol[axis] = std::min(1.0f, static_cast<float>(colors[axis]) / 128.0f);
    }
    const float luma = Luminance(vcol);
    // Preserve painted black and hue.
    const float black_keep = std::clamp((luma - 0.015f) / 0.035f, 0.0f, 1.0f);
    const float chroma_scale = luma > 1e-4f ? std::pow(luma, 0.20f) * 0.96f * black_keep / luma : 0.0f;

    uint32_t albedo = 0;
    for (int axis = 0; axis < 3; ++axis) {
        const float bounce = std::clamp(tint[axis] * std::min(1.25f, vcol[axis] * chroma_scale), 0.0f, 1.0f);
        albedo |= static_cast<uint32_t>(bounce * 255.0f + 0.5f) << (axis * 8);
    }
    return albedo;
}

bool Matches_Surface(const SurfaceRange& prior, const SurfaceRange& range)
{
    if (prior.Signature != range.Signature) {
        return false;
    }
    if (prior.World == range.World) {
        return true;
    }
    if (sLighting.FieldSpan <= 0.0f) {
        return false;
    }
    // At a field seam all static models shift by one map width.
    Mat4 wrapped = prior.World;
    for (int axis : { 12, 13 }) {
        if (std::abs(std::remainder(wrapped[axis] - range.World[axis], sLighting.FieldSpan)) < 0.01f) {
            wrapped[axis] = range.World[axis];
        }
    }
    return wrapped == range.World;
}

bool Reuse_Surface(const SurfaceRange& range)
{
    auto& surfaces = sGeometry->Vertices;
    const auto [begin, end] = sPriorRanges.equal_range(range.MeshKey);
    for (auto found = begin; found != end; ++found) {
        const auto& prior = sPriorGeometry->Ranges[found->second];
        if (!Matches_Surface(prior, range)) {
            continue;
        }
        const auto start = sPriorGeometry->Vertices.begin() + prior.FirstVert;
        surfaces.insert(surfaces.end(), start, start + prior.VertCount);
        auto& reused = sGeometry->Ranges.emplace_back(prior);
        reused.FirstVert = range.FirstVert;
        reused.World = range.World;
        for (int axis : { 0, 1 }) {
            const float shift = range.World[12 + axis] - prior.World[12 + axis];
            if (shift == 0.0f) {
                continue;
            }
            reused.Bounds[axis] += shift;
            reused.Min[axis] += shift;
            reused.Max[axis] += shift;
            for (size_t index = range.FirstVert; index < surfaces.size(); ++index) {
                surfaces[index].Position[axis] += shift;
            }
        }
        sPriorRanges.erase(found);
        return true;
    }
    return false;
}

bool Surface_Normals(SurfaceVertex (&triangle)[3], float& slope)
{
    float face[3];
    Face_Normal(face, triangle[0].Position, triangle[1].Position, triangle[2].Position);
    if (!Normalize(face, 1e-4f)) {
        return false;
    }
    float average[3];
    for (int axis = 0; axis < 3; ++axis) {
        average[axis] = triangle[0].Normal[axis] + triangle[1].Normal[axis] + triangle[2].Normal[axis];
    }
    const float alignment = Dot3(face, average);
    if (alignment < 0.0f) {
        for (float& axis : face) {
            axis = -axis;
        }
    }
    // Slopes sometimes have placeholder up normals.
    const float length = Length3(average);
    if (length < 1e-3f || (std::abs(average[2] / length) > 0.998f && std::abs(alignment / length) < 0.985f)) {
        for (auto& corner : triangle) {
            std::copy_n(face, 3, corner.Normal);
        }
    }
    slope = face[2];
    return true;
}

void Surface_Bounds(SurfaceRange& range, const SurfaceVertex* vertices)
{
    auto& low = range.Min;
    auto& high = range.Max;
    std::copy_n(vertices[0].Position, 3, low);
    std::copy_n(low, 3, high);
    for (uint32_t index = 1; index < range.VertCount; ++index) {
        Expand_Bounds(low, high, vertices[index].Position);
    }
    for (int axis = 0; axis < 3; ++axis) {
        range.Bounds[axis] = (low[axis] + high[axis]) * 0.5f;
        range.Bounds[3] += (high[axis] - low[axis]) * (high[axis] - low[axis]);
    }
    range.Bounds[3] = std::sqrt(range.Bounds[3]) * 0.5f;
}

} // namespace

} // namespace render

extern "C" {

int PC_VkActive(void) { return render::vk_active() ? 1 : 0; }

int PC_VkFont(void)
{
    return render::sFonts[1] && render::sFonts[2];
}

int PC_VkGlyph(unsigned code)
{
    if (code >= 0xA0 && code < 0x180) {
        return 112 + code - 0xA0;
    }
    constexpr char32_t punctuation[] = U"\u2010\u2011\u2013\u2014\u2018\u2019\u201a\u201c\u201d\u201e\u2022\u2026\u20ac\u2122\u2039\u203a";
    for (int index = 0; punctuation[index]; ++index) {
        if (code == punctuation[index]) {
            return 336 + index;
        }
    }
    const auto entry = render::sGlyphs.find(code);
    return entry == render::sGlyphs.end() ? -1 : entry->second;
}

int PC_VkWorldDof(void)
{
    const auto& settings = host::settings::get();
    const bool rim = settings.modern_lighting && settings.actor_shading == host::ActorShading::Toon;
    return render::vk_active() && (settings.dof_mode == host::DofMode::Modern || settings.dof_mode == host::DofMode::Painterly || rim);
}

int PC_FieldRadius(void)
{
    return render::sFieldRadius;
}

int PC_VkGrassStep(const float* position, float ground, float angle, float speed, unsigned int surface)
{
#ifdef IMOQ_VULKAN
    using namespace render;
    if (sDust && sGeometry && speed >= 1.0f) {
        auto& step = sSteps[sNextStep++ % sSteps.size()];
        step = { { position[0], position[1], ground }, static_cast<float>(PC_FixedTickCount()) + PC_TickPhase(), angle, std::min(speed / 27.5f, 1.0f), surface };
        if (sGrassDensity) {
            step.Grass = sGeometry->Grass_At(step.Position);
        }
        return 1;
    }
#endif
    return 0;
}

void PC_VkBeginField(float span, int weather, int type)
{
    render::sLighting.FieldType = type;
    render::sLighting.FieldSpan = span;
    render::sLighting.Rain = weather == 3 ? 1.0f : weather == 2 ? 0.55f : 0.0f;
#ifdef IMOQ_VULKAN
    render::sFieldPalettes.clear();
    render::sClearings.clear();
    render::sClearingHash = 0;
    render::sTerrainPass = render::TerrainPass::Field;
#endif
}

void PC_VkGrassCanopy(const float world[4][4], float scale, const short* vertices, unsigned int count)
{
    ps2::HostAllocScope host;
    // Animated crowns are pairs of back-to-back quads.
    for (unsigned int index = 0; index + 7 < count; index += 8) {
        auto& center = render::sLighting.Branches.emplace_back();
        for (int axis = 0; axis < 3; ++axis) {
            const auto* point = vertices + 3 * index + axis;
            const float mean = (point[0] + point[3] + point[6] + point[9]) * (scale / 16384.0f);
            for (int channel = 0; channel < 3; ++channel) {
                center[channel] += mean * world[axis][channel];
            }
            center[axis] += world[3][axis];
        }
    }
}

void PC_VkGrassSpring(const void* mesh, unsigned int seed)
{
    render::sLighting.Spring = mesh;
    render::sLighting.SpringSeed = seed;
}

void PC_VkGrassClearing(const float* center, float radius)
{
#ifdef IMOQ_VULKAN
    ps2::HostAllocScope host;
    auto& clearing = render::sClearings.emplace_back(render::GrassClearing { center[0], center[1], radius });
    render::sClearingHash = (render::sClearingHash ^ render::Content_Hash(&clearing, sizeof(clearing))) * 1099511628211ull;
#endif
}

void PC_VkBeginRoom(void)
{
#ifdef IMOQ_VULKAN
    render::sTerrainPass = render::TerrainPass::Room;
#endif
}

int PC_VkGrassBorder(int column, int row, int edge, float size)
{
#ifdef IMOQ_VULKAN
    using namespace render;
    if (!sGrassDensity || edge <= 0 || sLighting.FieldSpan <= 2 * edge * size) {
        return edge;
    }
    if (sPriorGeometry || !sGrassJobs.empty()) {
        ps2::HostAllocScope host;
        // Keep the perimeter, including the outgoing edge on a reversal.
        const float length = sLighting.FieldSpan;
        for (auto tile = sGrassBorder.begin(); tile != sGrassBorder.end();) {
            const auto& world = tile->second.World;
            const float x = std::remainder(world[12] - (column + 0.5f) * size, length);
            const float y = std::remainder(world[13] - (row + 0.5f) * size, length);
            if (std::max(std::abs(x), std::abs(y)) != edge * size) {
                tile = sGrassBorder.erase(tile);
            }
            else {
                ++tile;
            }
        }
        return edge;
    }
    static uint32_t sNext;
    sPlantBorder = true;
    return static_cast<int>(sNext++ % (2 * edge)) - edge;
#else
    return edge;
#endif
}

void PC_VkEndTerrain(void)
{
#ifdef IMOQ_VULKAN
    using namespace render;
    sPlantBorder = false;
    sTerrainPass = TerrainPass::None;
    ps2::HostAllocScope host;
    // Finish before the game reuses the captured mesh and palette data.
    if (sGrassJobs.size() == 1) {
        const auto& job = sGrassJobs.front();
        Plant_Range(job, job.Geometry->Ranges[job.Range]);
    }
    else if (!sGrassJobs.empty()) {
        static GrassWorkers workers;
        workers.Plant_All();
    }
    for (auto& range : sBorder.Ranges) {
        sGrassBorder.insert_or_assign(range.MeshKey, std::move(range));
    }
    sBorder.Ranges.clear();
    sBorder.Vertices.clear();
    sGrassJobs.clear();
#endif
}

int PC_VkFieldBounds(float x, float y, float chip_size)
{
    auto& field = render::sLighting.Field;
    field[0] = x;
    field[1] = y;
    field[2] = render::sFieldRadius * chip_size;
    field[3] = 1.0f / std::max(chip_size, field[2] - chip_size * 0.707107f);
    const int grass = render::sGrassDensity ? static_cast<int>(std::ceil(host::settings::get().grass_distance * 100.0f / chip_size)) + 1 : 0;
    return std::min(render::sFieldRadius, std::max(8, grass));
}

int PC_VkLighting(int stream)
{
#ifdef IMOQ_VULKAN
    const auto& pending = render::sLighting;
    const auto& settings = host::settings::get();
    const bool active = render::vk_active();
    const bool modern = active && settings.modern_lighting;
    render::sFieldRadius = active && settings.field_distance == host::FieldDistance::Extended ? 13 : modern ? 6 : 0;
    render::sToon = modern && settings.actor_shading == host::ActorShading::Toon;
    render::sGrassDensity = modern && settings.lighting_grass ? settings.grass_density : 0;
    render::sDust = modern && settings.lighting_dust;
    if (!modern) {
        return 0;
    }
    return stream ? !ps2::movie_active() : !(pending.Camera && pending.Stream) && !ps2::fixed_aspect_now();
#else
    return 0;
#endif
}

void PC_VkDiscardSurfaces(void)
{
    render::sLighting.Clear();
    render::sRangeIndex = 0;
    render::sKeepLighting = false;
}

void PC_VkKeepLighting(void)
{
    render::sKeepLighting = true;
}

void PC_VkLightBackdrop(const void* mesh)
{
    ps2::HostAllocScope host_alloc;
    render::sLighting.Backdrops.push_back(mesh);
}

void PC_VkLightCloud(const void* mesh, float height, const float* origin, float scroll)
{
    auto& scene = render::sLighting;
    if (height > scene.CloudHeight) {
        scene.CloudHeight = height;
        std::copy_n(origin, 2, scene.CloudOrigin);
        scene.CloudScroll = scroll;
        scene.Cloud = mesh;
    }
}

void PC_VkGrassWind(float height, float x, float y)
{
    auto& scene = render::sLighting;
    if (height > scene.WindHeight) {
        const float length = std::sqrt(x * x + y * y);
        scene.WindDirection = { x / length, y / length };
        scene.WindHeight = height;
    }
}

void PC_VkLightMeshTag(const void* mesh, unsigned int flags, int head_bone)
{
    if (!mesh || !flags) {
        return;
    }
    ps2::HostAllocScope host_alloc;
    render::sLighting.MeshTags.push_back({ mesh, flags, head_bone });
}

void PC_VkUprightFace(const void* mesh, const float bounds[2][4])
{
    ps2::HostAllocScope host_alloc;
    auto& face = render::sLighting.Faces.emplace_back();
    face.Mesh = mesh;
    face.Upright = true;
    for (int axis = 0; axis < 3; ++axis) {
        face.Center[axis] = 0.5f * (bounds[1][axis] + bounds[0][axis]);
        face.InverseExtent[axis] = 1.0f / std::max(0.5f * (bounds[1][axis] - bounds[0][axis]), 1.0f);
    }
}

void PC_VkLightDynamicCaster(const void* mesh_key, const float world[4][4])
{
    if (!mesh_key || !world) {
        return;
    }
    ps2::HostAllocScope host_alloc;
    render::Mat4 matrix {};
    std::memcpy(matrix.data(), world, sizeof(matrix));
    render::sLighting.DynamicCasters.push_back({ mesh_key, matrix });
}

int PC_VkGrassEnabled(void)
{
    return render::sGrassDensity != 0;
}

int PC_VkDustEnabled(void)
{
    return render::sDust;
}

static float Grass_Radius(float width)
{
    return std::clamp(width + 44.0f, 64.0f, 205.0f);
}

void PC_VkLightPlayer(const float* position, float width)
{
    std::copy_n(position, 3, render::sLighting.Player);
    render::sLighting.Player[3] = Grass_Radius(width);
}

void PC_VkGrassActor(const float* position, float width)
{
    ps2::HostAllocScope host;
    render::sLighting.GrassActors.push_back({ position, { position[0], position[1], position[2], Grass_Radius(width) } });
}

void PC_VkLightSurface(const void* mesh_key, const float world[4][4], float scale, const short* vertices, const signed char* normals,
                       const unsigned char* colors, unsigned int count, const unsigned int* palette, unsigned int entries,
                       const PcVkGround* ground)
{
    ps2::HostAllocScope host_alloc;
    using namespace render;
    if (sPlantBorder && (!ground || !ground->FieldChips)) {
        return;
    }
    const uint64_t hash = Surface_Signature(vertices, normals, colors, count, scale, palette, entries, ground);
    if (!sPlantBorder && sGeometry && sRangeIndex < sGeometry->Ranges.size()) {
        const auto& previous = sGeometry->Ranges[sRangeIndex];
        if (previous.MeshKey == mesh_key && previous.Signature == hash && Same_Light_Transform(previous.World, world, scale)) {
            ++sRangeIndex;
            return;
        }
    }
    if (!sPlantBorder && (!sGeometry || sGeometry.use_count() > 1 || sRangeIndex != sGeometry->Ranges.size())) {
        Resize_Geometry();
    }
    auto& geometry = sPlantBorder ? sBorder : *sGeometry;
    auto& surfaces = geometry.Vertices;
    const uint32_t first_vert = static_cast<uint32_t>(surfaces.size());
    SurfaceRange range { mesh_key, first_vert, 0, {}, hash, {} };
    std::memcpy(range.World.data(), world, sizeof(range.World));
    if (!sPlantBorder && Reuse_Surface(range)) {
        ++sRangeIndex;
        return;
    }
#ifdef IMOQ_VULKAN
    if (ground && ground->FieldChips) {
        if (auto previous = sGrassBorder.find(mesh_key); previous != sGrassBorder.end() && Matches_Surface(previous->second, range)) {
            if (sPlantBorder) {
                return;
            }
            range.Grass = previous->second.Grass;
            std::copy_n(previous->second.GroundRgb, 3, range.GroundRgb);
            sGrassBorder.erase(previous);
        }
    }
    GrassJob job;
    const bool plant = ground && !range.Grass && (Grass_Surface(ground[0]) || (ground[1].Pixels && Grass_Surface(ground[1])));
#endif
    float tint[3];
    Compute_Palette_Tint(palette, entries, tint);

    float basis_scale[3];
    for (int axis = 0; axis < 3; ++axis) {
        const float length_sq = Dot3(world[axis], world[axis]);
        basis_scale[axis] = length_sq > 1e-8f ? 1.0f / length_sq : 1.0f;
    }
    scale /= 4096.0f;
    SurfaceVertex strip[3];
    for (unsigned index = 0; index < count; ++index) {
        const short* point = vertices + index * 3;
        const signed char* raw_normal = normals + index * 4;
        auto& vertex = strip[index % 3];

        for (int axis = 0; axis < 3; ++axis) {
            vertex.Position[axis] = world[3][axis] + Transform_Axis(world, point, scale, axis);
            vertex.Normal[axis] = world[0][axis] * (raw_normal[0] * basis_scale[0]) +
                                  world[1][axis] * (raw_normal[1] * basis_scale[1]) +
                                  world[2][axis] * (raw_normal[2] * basis_scale[2]);
        }
        Normalize_Or_Up(vertex.Normal);
        vertex.Albedo = Surface_Albedo(colors + 4 * index, tint);

        if (index < 2 || Skip_Triangle(raw_normal[3]) || colors[4 * index + 3] < 96) {
            continue;
        }

        SurfaceVertex triangle[3] = { strip[(index - 2) % 3], strip[(index - 1) % 3], vertex };
        if (index & 1u) {
            std::swap(triangle[1], triangle[2]);
        }

        float slope;
        if (!Surface_Normals(triangle, slope)) {
            continue;
        }

#ifdef IMOQ_VULKAN
        if (plant && slope > 0.72f) {
            job.Triangles.push_back({ static_cast<uint32_t>(surfaces.size()), index });
        }
#endif
        surfaces.insert(surfaces.end(), triangle, triangle + 3);
    }
    range.VertCount = static_cast<uint32_t>(surfaces.size()) - first_vert;
#ifdef IMOQ_VULKAN
    if (!job.Triangles.empty()) {
        job.Geometry = &geometry;
        job.Range = geometry.Ranges.size();
        job.Ground[0] = ground[0];
        job.Ground[1] = ground[1];
        job.Colors = colors;
        Find_Grass_Patches(job, world, scale);
        if (sTerrainPass != TerrainPass::None) {
            sGrassJobs.push_back(std::move(job));
        }
        else {
            Plant_Range(job, range);
        }
    }
    if (sPlantBorder) {
        geometry.Ranges.push_back(range);
        return;
    }
#endif
    if (range.VertCount) {
        Surface_Bounds(range, surfaces.data() + first_vert);
    }
    sGeometry->Ranges.push_back(range);
    ++sRangeIndex;
}

void PC_VkLightSkySample(const float world[4][4], float scale, const short* vertices, const unsigned char* colors,
                         unsigned int count, const unsigned int* palette, unsigned int entries)
{
    if (!vertices || !count) {
        return;
    }
    float tint[3];
    render::Compute_Palette_Tint(palette, entries, tint);
    scale /= 4096.0f;

    // Project the sky dome into first-order spherical harmonics.
    auto& sky = render::sLighting.Sky;
    const unsigned stride = std::max(1u, count / 48u);
    for (unsigned index = 0; index < count; index += stride) {
        const short* point = vertices + index * 3;
        float dir[3];
        for (int axis = 0; axis < 3; ++axis) {
            dir[axis] = render::Transform_Axis(world, point, scale, axis);
        }
        if (!render::Normalize(dir, 1.0f)) {
            continue;
        }

        float rgb[3];
        for (int channel = 0; channel < 3; ++channel) {
            const float vc = colors ? std::min(1.0f, static_cast<float>(colors[4 * index + channel]) / 128.0f) : 1.0f;
            const float srgb = std::clamp(tint[channel] * vc, 0.0f, 1.0f);
            rgb[channel] = srgb * srgb;
        }

        const float up_weight = std::clamp(dir[2] + 0.35f, 0.05f, 1.0f);
        sky.ShR[0] += rgb[0] * up_weight;
        sky.ShR[1] += rgb[0] * dir[0] * up_weight;
        sky.ShR[2] += rgb[0] * dir[1] * up_weight;
        sky.ShR[3] += rgb[0] * dir[2] * up_weight;
        sky.ShG[0] += rgb[1] * up_weight;
        sky.ShG[1] += rgb[1] * dir[0] * up_weight;
        sky.ShG[2] += rgb[1] * dir[1] * up_weight;
        sky.ShG[3] += rgb[1] * dir[2] * up_weight;
        sky.ShB[0] += rgb[2] * up_weight;
        sky.ShB[1] += rgb[2] * dir[0] * up_weight;
        sky.ShB[2] += rgb[2] * dir[1] * up_weight;
        sky.ShB[3] += rgb[2] * dir[2] * up_weight;
        sky.Weight += up_weight;

        const float zenith_w = std::max(0.0f, dir[2]) * std::max(0.0f, dir[2]);
        if (zenith_w > 0.01f) {
            for (int channel = 0; channel < 3; ++channel) {
                sky.Zenith[channel] += rgb[channel] * zenith_w;
            }
            sky.ZenithWeight += zenith_w;
        }
        const float horizon_w = std::exp(-8.0f * dir[2] * dir[2]);
        if (horizon_w > 0.01f) {
            for (int channel = 0; channel < 3; ++channel) {
                sky.Horizon[channel] += rgb[channel] * horizon_w;
            }
            sky.HorizonWeight += horizon_w;
        }
        // Bin the sky by direction for shaft color.
        const float az_norm = (std::atan2(dir[1], dir[0]) + 3.14159265f) * (8.0f / 6.2831853f);
        const int az_bin = static_cast<int>(std::floor(az_norm)) & 7;
        const int el_bin = dir[2] > 0.35f ? 1 : 0;
        const int dir_bin = el_bin * 8 + az_bin;
        for (int channel = 0; channel < 3; ++channel) {
            sky.DirRgb[dir_bin][channel] += rgb[channel] * up_weight;
        }
        sky.DirWeight[dir_bin] += up_weight;
    }
}

void PC_VkLightDoor(int slot, const float center[3], const float half_extent[3], float openness)
{
    if (slot < 0 || slot >= 4) {
        return;
    }
    auto& door = render::sLighting.Doors[slot];
    std::copy_n(center, 3, door.Center);
    std::copy_n(half_extent, 3, door.HalfExtent);
    door.Openness = std::clamp(openness, 0.0f, 1.0f);
    door.Active = true;
}

static void Save_Auto_Dyn();

void PC_VkLightEnvironment(const void* camera, const float* ambient, const float* direction, const float* sun,
                           const float* fill_direction, const float* fill_color, const float* center,
                           float spacing, float floor_z, float shelter, int stream, unsigned long long scene_key)
{
    auto& lighting = render::sLighting;
    lighting.Camera = camera;
    lighting.SceneKey = scene_key;
    std::copy_n(ambient, 3, lighting.Ambient);
    std::copy_n(direction, 3, lighting.Direction);
    std::copy_n(sun, 3, lighting.Sun);
    if (fill_direction && fill_color) {
        std::copy_n(fill_direction, 3, lighting.FillDirection);
        std::copy_n(fill_color, 3, lighting.FillColor);
    }
    std::copy_n(center, 3, lighting.Center);
    lighting.Spacing = spacing;
    lighting.FloorZ = floor_z;
    lighting.Shelter = shelter;
    lighting.Stream = stream != 0;
    Save_Auto_Dyn();
}

} // extern "C"

std::filesystem::path render::Lighting_Cache_Directory()
{
    return std::filesystem::u8path(ps2::exe_dir()) / "cache" / "lighting_v1";
}

static bool Lighting_Cache_File(std::string_view name)
{
    const auto key = [](std::string_view part) { return part.find_first_not_of("0123456789abcdef") == std::string_view::npos; };
    if (name.size() == 20 && name.substr(16) == ".dyn") {
        return key(name.substr(0, 16));
    }
    return name.size() == 41 && name[16] == '_' && name[33] == '_' && name.substr(38) == ".gi"
        && key(name.substr(0, 16)) && key(name.substr(17, 16)) && name.substr(34, 4).find_first_not_of("0123456789") == std::string_view::npos;
}

static void Trim_Lighting_Cache(const std::filesystem::path& directory, size_t written)
{
    namespace fs = std::filesystem;
    // Charge small files a minimum so both bytes and file count are bounded.
    constexpr uint64_t budget = 512u << 20;
    constexpr uint64_t minimum = budget / 1024;
    static std::mutex mutex;
    static uint64_t remaining = 0;
    std::lock_guard<std::mutex> lock(mutex);
    const auto charge = std::max<uint64_t>(written, minimum);
    if (remaining >= charge) {
        remaining -= charge;
        return;
    }

    struct File {
        fs::path Path;
        fs::file_time_type Time;
        uint64_t Size;
    };
    std::vector<File> files;
    uint64_t used = 0;
    std::error_code error;
    for (fs::directory_iterator entry(directory, error), end; !error && entry != end; entry.increment(error)) {
        if (!Lighting_Cache_File(entry->path().filename().u8string()) || !fs::is_regular_file(entry->symlink_status(error))) {
            continue;
        }
        const auto size = std::max<uint64_t>(entry->file_size(error), minimum);
        if (error) {
            continue;
        }
        const auto time = entry->last_write_time(error);
        if (!error) {
            files.push_back({ entry->path(), time, size });
            used += size;
        }
    }
    if (used > budget) {
        std::sort(files.begin(), files.end(), [](const File& a, const File& b) { return a.Time < b.Time; });
        for (const auto& file : files) {
            if (fs::remove(file.Path, error)) {
                used -= file.Size;
            }
            if (used <= budget * 7 / 8) {
                break;
            }
        }
    }
    remaining = budget - std::min(used, budget);
}

void render::Write_Lighting_Cache(const std::filesystem::path& path, const void* header, size_t header_bytes, const void* data, size_t bytes)
{
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    auto temporary = path;
    temporary += ".tmp";
    std::ofstream out(temporary, std::ios::binary);
    if (!out) {
        return;
    }
    out.write(static_cast<const char*>(header), static_cast<std::streamsize>(header_bytes));
    if (bytes) {
        out.write(static_cast<const char*>(data), static_cast<std::streamsize>(bytes));
    }
    out.close();
    if (out) {
        std::filesystem::rename(temporary, path, error);
    }
    if (!out || error) {
        std::filesystem::remove(temporary, error);
    }
    else {
        Trim_Lighting_Cache(path.parent_path(), header_bytes + bytes);
    }
}

namespace {

constexpr uint32_t kAutoDynMagic = 0x4E594449u; // "IDYN"
constexpr uint32_t kAutoDynVersion = 1u;

struct AutoDynHeader {
    uint32_t Magic;
    uint32_t Version;
    uint64_t SceneKey;
    uint32_t Count;
    uint32_t Reserved;
};
static_assert(sizeof(AutoDynHeader) == 24);

struct AutoDynSceneEntry {
    std::unordered_set<uint64_t> Props;
    bool LoadedFromDisk = false;
};

std::mutex g_auto_dyn_mutex;
std::unordered_map<uint64_t, AutoDynSceneEntry> g_auto_dyn_scenes;
std::unordered_set<uint64_t> sDirtyPropScenes;

std::filesystem::path Auto_Dyn_Cache_Path(uint64_t scene_key)
{
    char name[48];
    std::snprintf(name, sizeof(name), "%016llx.dyn", static_cast<unsigned long long>(scene_key));
    return render::Lighting_Cache_Directory() / name;
}

std::unordered_set<uint64_t>& Load_Auto_Dyn_Locked(uint64_t scene_key)
{
    auto& entry = g_auto_dyn_scenes[scene_key];
    if (entry.LoadedFromDisk || !host::settings::get().lighting_prebake_cache) {
        return entry.Props;
    }
    entry.LoadedFromDisk = true;
    const auto path = Auto_Dyn_Cache_Path(scene_key);
    std::ifstream in(path, std::ios::binary);
    AutoDynHeader hdr {};
    if (!in.read(reinterpret_cast<char*>(&hdr), sizeof(hdr))) {
        return entry.Props;
    }
    if (hdr.Magic != kAutoDynMagic || hdr.Version != kAutoDynVersion || hdr.SceneKey != scene_key || hdr.Count > 4096u) {
        return entry.Props;
    }
    std::vector<uint64_t> entries(hdr.Count);
    if (hdr.Count > 0u && in.read(reinterpret_cast<char*>(entries.data()), static_cast<std::streamsize>(entries.size() * sizeof(uint64_t)))) {
        entry.Props.insert(entries.begin(), entries.end());
    }
    return entry.Props;
}

} // namespace

extern "C" {

int PC_VkAutoDynIsKnown(unsigned long long scene_key, unsigned long long prop_hash)
{
    if (!scene_key || !prop_hash) {
        return 0;
    }
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_auto_dyn_mutex);
    return Load_Auto_Dyn_Locked(scene_key).count(prop_hash) != 0;
}

void PC_VkAutoDynRecord(unsigned long long scene_key, unsigned long long prop_hash)
{
    if (!scene_key || !prop_hash) {
        return;
    }
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_auto_dyn_mutex);
    if (Load_Auto_Dyn_Locked(scene_key).insert(prop_hash).second && host::settings::get().lighting_prebake_cache) {
        sDirtyPropScenes.insert(scene_key);
    }
}

static void Save_Auto_Dyn_Locked(uint64_t scene_key)
{
    const auto& set = g_auto_dyn_scenes.at(scene_key).Props;
    std::vector<uint64_t> sorted(set.begin(), set.end());
    std::sort(sorted.begin(), sorted.end());
    const AutoDynHeader hdr { kAutoDynMagic, kAutoDynVersion, scene_key, static_cast<uint32_t>(sorted.size()), 0u };
    render::Write_Lighting_Cache(Auto_Dyn_Cache_Path(scene_key), &hdr, sizeof(hdr), sorted.data(), sorted.size() * sizeof(uint64_t));
}

static void Save_Auto_Dyn()
{
    ps2::HostAllocScope host_alloc;
    std::lock_guard<std::mutex> lock(g_auto_dyn_mutex);
    for (uint64_t key : sDirtyPropScenes) {
        Save_Auto_Dyn_Locked(key);
    }
    sDirtyPropScenes.clear();
}

int PC_VkLight(const float* position, const float* color, float intensity, float start, float end)
{
    if (!(intensity > 1e-4f) || (color[0] <= 0.0f && color[1] <= 0.0f && color[2] <= 0.0f)) {
        return 0;
    }
    ps2::HostAllocScope host_alloc;
    render::sLighting.Lights.push_back({
        { position[0], position[1], position[2], end },
        { color[0] * intensity, color[1] * intensity, color[2] * intensity, start }, {}, {}
    });
    return 1;
}

void PC_VkLightCone(const float* direction, int type, float inner, float outer)
{
    if (render::sLighting.Lights.empty()) {
        return;
    }
    auto& light = render::sLighting.Lights.back();
    std::copy_n(direction, 3, light.Axis);
    light.Axis[3] = static_cast<float>(type);
    light.Cone[0] = inner;
    light.Cone[1] = outer;
}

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
    if (!render::vk_active()) {
        return;
    }
    if (!render::g_build_frame) render::g_build_frame = render::acquire_build_frame();
    auto& f = *render::g_build_frame;
    f.clear();
    if (render::sKeepLighting) {
        std::shared_ptr<const render::RenderFrame> prev;
        {
            std::lock_guard<std::mutex> lock(render::g_pub_mutex);
            prev = render::g_curr_frame;
        }
        if (prev && prev->lighting.Camera) {
            f.lighting = prev->lighting;
        }
        render::sLighting.Clear();
        render::sKeepLighting = false;
    }
    else {
        std::swap(f.lighting, render::sLighting);
        if (render::sRangeIndex) {
            if (render::sRangeIndex != render::sGeometry->Ranges.size()) {
                render::Resize_Geometry();
            }
            f.lighting.Geometry = render::sGeometry;
        }
        else if (!f.lighting.Camera) {
            render::sGeometry.reset();
        }
    }
#ifdef IMOQ_VULKAN
    static uint64_t sStepScene;
    const bool scene_changed = sStepScene != f.lighting.SceneKey;
    if (scene_changed || (render::sNextStep && !render::sDust)) {
        render::sSteps = {};
        render::sNextStep = 0;
        sStepScene = f.lighting.SceneKey;
    }
    if (render::sNextStep) {
        f.lighting.Steps = render::sSteps;
    }
    if (scene_changed || !render::sGrassDensity || !f.lighting.Is_Field()) {
        render::sGrassBorder.clear();
    }
    else if (render::sPriorGeometry) {
        // Keep the outgoing row in case the player crosses back.
        for (const auto& entry : render::sPriorRanges) {
            const auto& range = render::sPriorGeometry->Ranges[entry.second];
            if (range.Grass) {
                render::sGrassBorder.insert_or_assign(entry.first, range);
            }
        }
    }
#endif
    render::sRangeIndex = 0;
    if (render::sPriorGeometry) {
        render::sPriorGeometry.reset();
        render::sPriorRanges.clear();
    }
    render::Refresh_Pending_Textures();
    f.screen_w = screenW > 0 ? screenW : 512;
    f.screen_h = screenH > 0 ? screenH : 448;
    f.clear_rgba = clearRgba;
    // ccSystem::Ctrl has already stepped the timestep on: this frame's tick is the count before that.
    f.tick_id = PC_FixedTickCount() - static_cast<unsigned int>(PC_FixedTicks());
    f.lighting.WindTime = static_cast<float>(PC_FixedTickCount()) + PC_TickPhase();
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
    static uint64_t sPreviousEnd = 0;
    if (!finished->lighting.Stream && finished->lighting.Camera && finished->static_meshes.size() >= render::kSceneMeshes) {
        render::sWorldStart = sPreviousEnd + 1;
        render::sWorldEnd = render::g_dec_use_tick;
    }
    sPreviousEnd = render::g_dec_use_tick;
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
    if (host::settings::get().dof_mode == host::DofMode::Painterly && !ps2::movie_active()) {
        render::Add_Fog_Dof(*finished);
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
    if (!render::g_in_frame || !render::g_build_frame || !raw) {
        return;
    }
    const auto& in = *static_cast<const PcVkStaticMesh*>(raw);
    auto& f = *render::g_build_frame;
    render::StaticMeshCmd cmd;
    render::Capture_Mesh(f, cmd, in, in.isWaterRefract != 0);
    cmd.vertex_scale = in.vertexScale;
    cmd.model_type = in.modelType;
    if (in.vertexNum == 4 || in.vertexNum == 8) {
        cmd.QuadRevision = render::gQuadRevision.load(std::memory_order_relaxed);
    }
    const bool shell = in.modelType == 1 && (in.prim & 0x40u) && (in.alpha & 0xffu) == 0x09u;
    cmd.dynamic_verts = in.dynamicVerts != 0 || shell;
    cmd.src_vertex = in.vertex; cmd.src_normal = in.normal; cmd.src_color = in.color; cmd.src_st = in.st;
    if (cmd.mesh_key && cmd.mesh_key == f.lighting.Cloud && !f.lighting.Project_Cloud(cmd)) {
        f.lighting.Cloud = nullptr;
    }

    if (cmd.dynamic_verts) {
        cmd.dynamic_first_vert = static_cast<uint32_t>(f.dynamic_verts.size());
        const bool bake_normals = (in.modelType & 1u) == 0u;
        std::vector<int8_t> tri_signs;
        render::build_static_tris(in.vertex, in.normal, in.color, in.st, in.vertexNum, in.modelType,
            in.vertexScale, f.dynamic_verts, cmd.dyn_uv_unit_u, cmd.dyn_uv_unit_v, bake_normals ? &tri_signs : nullptr);
        cmd.dynamic_vert_count = static_cast<uint32_t>(f.dynamic_verts.size()) - cmd.dynamic_first_vert;
#ifdef IMOQ_VULKAN
        if (cmd.mesh_key && cmd.mesh_key == f.lighting.Spring && cmd.camera_id == f.lighting.Camera && cmd.dynamic_vert_count) {
            f.lighting.Float_Leaves(cmd, f.dynamic_verts.data() + cmd.dynamic_first_vert);
        }
#endif
        if (shell && cmd.dynamic_vert_count) {
            render::Order_Shell(in, f.dynamic_verts.data() + cmd.dynamic_first_vert, cmd.dynamic_vert_count);
        }
        if (bake_normals && cmd.dynamic_vert_count >= 3u) {
            render::Bake_Static_Mesh_Normals(f.dynamic_verts.data() + cmd.dynamic_first_vert, cmd.dynamic_vert_count, tri_signs.data(), false, false);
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
    const auto& in = *static_cast<const PcVkSkinnedMesh*>(raw);
    auto& f = *render::g_build_frame;
    render::SkinnedMeshCmd cmd;
    render::Capture_Mesh(f, cmd, in, false);
    cmd.offset_num = in.offsetNum;
    cmd.bone_flag = in.boneFlag;
    cmd.bone_count = std::min(in.boneCount, 64u);
    cmd.bone_first = static_cast<uint32_t>(f.bone_pool.size());
    f.bone_pool.resize(cmd.bone_first + cmd.bone_count);
    if (cmd.bone_count) {
        std::memcpy(&f.bone_pool[cmd.bone_first], in.boneMatrices, cmd.bone_count * sizeof(render::Mat4));
    }
    // Animated opacity can fall one epsilon short of 1, defeating opaque depth passes.
    if (std::abs(cmd.mat.transparency - 1.0f) <= std::numeric_limits<float>::epsilon()) {
        cmd.mat.transparency = 1.0f;
    }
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

void PC_VkInvalidateQuads(void)
{
    render::gQuadRevision.fetch_add(1, std::memory_order_relaxed);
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

void PC_VkWaitForSurfaces(void)
{
    if (render::vk_active()) {
        gs::texrep::Wait_For_Surfaces();
    }
}

void PC_VkPreloadSurface(unsigned int width, unsigned int height, unsigned int bits, const void* pixels, const void* palette)
{
    if (render::vk_active()) {
        gs::texrep::Preload_Surface(width, height, bits, static_cast<const uint8_t*>(pixels), static_cast<const uint32_t*>(palette));
    }
}

unsigned int PC_VkTexEpoch(void)
{
    return render::g_tex_inv_epoch.load(std::memory_order_relaxed);
}

} // extern "C"
