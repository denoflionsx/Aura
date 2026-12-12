// The GPU renderers' mesh and texture preparation (render/mesh_decode.h).
#include "render/mesh_decode.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace render {

namespace {

inline bool is_adc_skip(int8_t flag_byte)
{
    uint32_t flag = static_cast<uint32_t>(static_cast<int32_t>(flag_byte));
    return ((((flag & 0xFFFFu) + 0x7FFFu) & 0x8000u) != 0);
}

inline uint32_t decode_bone_idx(uint32_t adrs, uint32_t bone_count)
{
    uint32_t idx = (adrs >= 20u) ? ((adrs - 20u) / 4u) : 0u;
    return (bone_count > 0 && idx >= bone_count) ? 0u : idx;
}

inline SkinInfluenceGpu make_influence(const float* pos, uint32_t norm_u32, float weight, uint32_t bone_idx, int8_t& out_adc)
{
    out_adc = static_cast<int8_t>((norm_u32 >> 24) & 0xFFu);
    return {
        pos[0], pos[1], pos[2], weight,
        static_cast<int8_t>(norm_u32 & 0xFFu) / 127.0f,
        static_cast<int8_t>((norm_u32 >> 8) & 0xFFu) / 127.0f,
        static_cast<int8_t>((norm_u32 >> 16) & 0xFFu) / 127.0f,
        bone_idx
    };
}

inline SkinnedVertMetaGpu make_skin_meta(uint32_t first_inf, uint32_t inf_count, uint32_t st_raw)
{
    return {
        first_inf, inf_count,
        static_cast<float>(static_cast<uint16_t>(st_raw & 0xFFFFu)) / 4096.0f,
        static_cast<float>(static_cast<uint16_t>(st_raw >> 16)) / 4096.0f,
        0x80808080u, 0u
    };
}

// Parse Decode_Mmat02's csBoneData (mc03b multi-bone or mc03m single-bone) into GPU SSBO arrays.
// All VU1 blocks emit PRE=0 GIFtags, forming one continuous TRISTRIP across block boundaries.
} // namespace

bool parse_skinned_cs_bone_data(const SkinnedMeshCmd& m,
    std::vector<SkinInfluenceGpu>& out_infs, std::vector<SkinnedVertMetaGpu>& out_verts, std::vector<uint32_t>& out_indices)
{
    if (!m.src_cs_bone_data || m.src_cs_bone_size == 0 || m.vertex_num == 0) return false;
    const uint32_t* base = static_cast<const uint32_t*>(m.src_cs_bone_data);
    const uint32_t* end = base + m.src_cs_bone_size * 4;
    std::vector<int8_t> all_adc;
    all_adc.reserve(m.vertex_num);

    if (m.offset_num > 0) { // mc03b multi-bone
        const uint32_t* p = base;
        for (uint32_t parsed = 0; parsed < m.vertex_num && p + 6 < end;) {
            if ((p[4] & 0xFF00FFFFu) != 0x6900C001u) break;
            uint32_t tonum = (p[4] >> 16) & 0xFFu;
            if (tonum == 0) break;

            const uint16_t* inf16 = reinterpret_cast<const uint16_t*>(p + 5);
            const uint32_t* pos_tag = p + 5 + (tonum * 3 + 1) / 2;
            const uint32_t* norm_tag = pos_tag + 1 + tonum * 3;
            const uint32_t* st_block = norm_tag + 1 + tonum;
            if (st_block + 5 >= end) break;
            uint32_t tvnum = (st_block[4] >> 16) & 0xFFu;
            if (st_block + 5 + tvnum > end) break;

            const float* pos_f = reinterpret_cast<const float*>(pos_tag + 1);
            const uint32_t* norm_u32 = norm_tag + 1;
            const uint32_t* st_u32 = st_block + 5;

            for (uint32_t v = 0, inf_i = 0; v < tvnum && inf_i < tonum; v++) {
                uint32_t count = std::min(std::max<uint32_t>(1u, inf16[inf_i * 3 + 2]), tonum - inf_i);
                out_verts.push_back(make_skin_meta(static_cast<uint32_t>(out_infs.size()), count, st_u32[v]));
                int8_t adc = 0;
                for (uint32_t c = 0; c < count; c++, inf_i++) {
                    int8_t na = 0;
                    out_infs.push_back(make_influence(pos_f + inf_i * 3, norm_u32[inf_i],
                        inf16[inf_i * 3] / 4096.0f, decode_bone_idx(inf16[inf_i * 3 + 1], m.bone_count), na));
                    if (c == 0) adc = na;
                }
                all_adc.push_back(adc);
            }
            parsed += tvnum;
            p += tvnum + 13 + (tonum + 1 + ((tonum * 3 + 1) / 2 + 6 + tonum * 3));
        }
    } else { // mc03m single-bone (chunks of up to 82 vertices)
        const uint32_t* p = base + 1;
        for (uint32_t rem = m.vertex_num; rem > 0 && p + 12 < end;) {
            uint32_t k = std::min(rem, 82u);
            uint32_t bone_idx = decode_bone_idx(p[7], m.bone_count);
            const float* pos_f = reinterpret_cast<const float*>(p + 12);
            const uint32_t* norm_u32 = p + 12 + k * 3 + 1;
            const uint32_t* st_u32 = norm_u32 + k + 4;
            if (st_u32 + k > end) break;

            for (uint32_t i = 0; i < k; i++) {
                int8_t adc = 0;
                out_verts.push_back(make_skin_meta(static_cast<uint32_t>(out_infs.size()), 1, st_u32[i]));
                out_infs.push_back(make_influence(pos_f + i * 3, norm_u32[i], 1.0f, bone_idx, adc));
                all_adc.push_back(adc);
            }
            rem -= k;
            p += k + 6 + (k + 1 + (k * 3 + 12));
        }
    }

    for (uint32_t v = 2; v < static_cast<uint32_t>(out_verts.size()); v++) {
        if (is_adc_skip(all_adc[v])) continue;
        out_indices.push_back(v - 2);
        out_indices.push_back(v - 1);
        out_indices.push_back(v);
    }
    return !out_indices.empty();
}

bool parse_shadow_cs_bone_data(const ShadowVolumeCmd& s, ShadowTopology& out)
{
    if (!s.src_cs_bone_data || s.src_cs_bone_size < 16 || s.normal_count == 0) return false;
    const uint8_t* ptr = static_cast<const uint8_t*>(s.src_cs_bone_data);
    const uint8_t* end = ptr + s.src_cs_bone_size;
    if (ptr + 16 + s.normal_count * 16 > end) return false;
    ptr += 16;

    out.normals.resize(s.normal_count);
    for (uint32_t i = 0; i < s.normal_count; i++, ptr += 16) {
        const float* n = reinterpret_cast<const float*>(ptr);
        out.normals[i] = { n[0], n[1], n[2] };
    }
    if (ptr + 48 > end) return false;
    ptr += 48;

    constexpr float kScale = 1.0f / 4096.0f;
    auto norm_idx = [&](uint16_t raw) -> uint32_t {
        uint32_t id = (raw >= 0x212u) ? (raw - 0x212u) : 0u;
        return id < s.normal_count ? id : 0u;
    };

    // Face batches
    while (ptr + 32 <= end) {
        const uint32_t* vif = reinterpret_cast<const uint32_t*>(ptr);
        uint32_t unum = vif[2] & 0x7FFFu;
        if (vif[1] != 0x6C01C000u || unum == 0 || unum > 24) break;
        ptr += 32;
        if (ptr + unum * 24 + 16 > end) break;
        for (uint32_t j = 0; j < unum; j++, ptr += 24) {
            const int16_t* v = reinterpret_cast<const int16_t*>(ptr);
            out.faces.push_back({
                { { v[0] * kScale, v[1] * kScale, v[2] * kScale },
                  { v[4] * kScale, v[5] * kScale, v[6] * kScale },
                  { v[8] * kScale, v[9] * kScale, v[10] * kScale } },
                norm_idx(static_cast<uint16_t>(v[3]))
            });
        }
        ptr += 16;
    }

    if (ptr + 16 > end) return !out.faces.empty();
    ptr += 16;

    // Edge batches
    while (ptr + 32 <= end) {
        const uint32_t* vif = reinterpret_cast<const uint32_t*>(ptr);
        uint32_t unum = vif[2] & 0x7FFFu;
        if (vif[1] != 0x6C01C000u || unum == 0 || unum > 24) break;
        ptr += 32;
        if (ptr + unum * 16 + 16 > end) break;
        for (uint32_t j = 0; j < unum; j++, ptr += 16) {
            const int16_t* v = reinterpret_cast<const int16_t*>(ptr);
            out.edges.push_back({
                { { v[0] * kScale, v[1] * kScale, v[2] * kScale },
                  { v[4] * kScale, v[5] * kScale, v[6] * kScale } },
                norm_idx(static_cast<uint16_t>(v[3])), norm_idx(static_cast<uint16_t>(v[7]))
            });
        }
        ptr += 16;
    }
    return !out.faces.empty() || !out.edges.empty();
}

void build_shadow_vertices(const ShadowTopology& mesh, const float light_normal[3], bool flip_winding, std::vector<ShadowVolumeVertex>& out_verts)
{
    thread_local std::vector<uint8_t> facing;
    facing.resize(mesh.normals.size());
    for (size_t i = 0; i < mesh.normals.size(); i++) {
        float d = mesh.normals[i][0] * light_normal[0] + mesh.normals[i][1] * light_normal[1] + mesh.normals[i][2] * light_normal[2];
        facing[i] = (d < 0.0f) ? 1 : 0; // Matches mc_DrawShadow1 (FMAND VI01, 0x80)
    }

    auto emit_tri = [&](ShadowVolumeVertex a, ShadowVolumeVertex b, ShadowVolumeVertex c) {
        out_verts.push_back(a);
        out_verts.push_back(flip_winding ? c : b);
        out_verts.push_back(flip_winding ? b : c);
    };

    for (const auto& f : mesh.faces) {
        float e = facing[f.normal_idx] ? 0.0f : 1.0f;
        emit_tri({ f.v[0][0], f.v[0][1], f.v[0][2], e }, { f.v[1][0], f.v[1][1], f.v[1][2], e }, { f.v[2][0], f.v[2][1], f.v[2][2], e });
    }
    for (const auto& e : mesh.edges) {
        if (facing[e.n0] == facing[e.n1]) continue;
        ShadowVolumeVertex a0 { e.v[0][0], e.v[0][1], e.v[0][2], 0.0f }, b0 { e.v[1][0], e.v[1][1], e.v[1][2], 0.0f };
        ShadowVolumeVertex a1 { e.v[0][0], e.v[0][1], e.v[0][2], 1.0f }, b1 { e.v[1][0], e.v[1][1], e.v[1][2], 1.0f };
        if (facing[e.n0]) { emit_tri(a0, b0, b1); emit_tri(a0, b1, a1); }
        else { emit_tri(b0, a0, a1); emit_tri(b0, a1, b1); }
    }
}

uint32_t mip_level_count(uint32_t w, uint32_t h)
{
    if (w <= 1 && h <= 1) return 1;
    return std::min<uint32_t>(16u, static_cast<uint32_t>(std::floor(std::log2(static_cast<double>(std::max(w, h))))) + 1u);
}

void build_mip_chain(const uint8_t* rgba, uint32_t w, uint32_t h, uint32_t levels, std::vector<uint8_t>& out, MipLevel* descs)
{
    size_t total = 0;
    for (uint32_t i = 0, mw = w, mh = h; i < levels; i++, mw = std::max(1u, mw / 2), mh = std::max(1u, mh / 2)) {
        descs[i] = { mw, mh, total };
        total += static_cast<size_t>(mw) * mh * 4;
    }
    out.resize(total);
    std::memcpy(out.data(), rgba, static_cast<size_t>(w) * h * 4);
    for (uint32_t i = 1; i < levels; i++) {
        uint32_t sw = descs[i - 1].w, sh = descs[i - 1].h, dw = descs[i].w, dh = descs[i].h;
        const uint8_t* sp = out.data() + descs[i - 1].offset;
        uint8_t* dp = out.data() + descs[i].offset;
        for (uint32_t y = 0; y < dh; y++) {
            const uint8_t* r0 = sp + static_cast<size_t>(y * 2) * sw * 4;
            const uint8_t* r1 = sp + static_cast<size_t>(std::min(y * 2 + 1, sh - 1)) * sw * 4;
            uint8_t* dst = dp + static_cast<size_t>(y) * dw * 4;
            for (uint32_t x = 0; x < dw; x++, dst += 4) {
                size_t x0 = static_cast<size_t>(x * 2) * 4;
                size_t x1 = static_cast<size_t>(std::min(x * 2 + 1, sw - 1)) * 4;
                const uint8_t* p0 = r0 + x0;
                const uint8_t* p1 = r0 + x1;
                const uint8_t* p2 = r1 + x0;
                const uint8_t* p3 = r1 + x1;
                uint32_t a0 = p0[3], a1 = p1[3], a2 = p2[3], a3 = p3[3];
                uint32_t a_sum = a0 + a1 + a2 + a3, half = a_sum >> 1;
                const bool flat = a0 == a1 && a0 == a2 && a0 == a3; // (also covers a_sum == 0)
                for (int c = 0; c < 3; c++) {
                    dst[c] = static_cast<uint8_t>(flat ? (uint32_t(p0[c]) + p1[c] + p2[c] + p3[c] + 2) >> 2
                                                       : (p0[c] * a0 + p1[c] * a1 + p2[c] * a2 + p3[c] * a3 + half) / a_sum);
                }
                dst[3] = static_cast<uint8_t>((a_sum + 2) >> 2); // (a0 when flat)
            }
        }
    }
}

} // namespace render
