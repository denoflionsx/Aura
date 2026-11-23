#include "ps2/packet_census.h"

#include "ps2/ps2_log.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace ps2::census {

namespace {

thread_local int t_source = RAW;
std::mutex g_mutex;
struct Count {
    uint64_t packets = 0, qw = 0;
};
std::map<std::string, Count> g_kinds;
uint64_t g_strips[3], g_strip_vertices[3], g_uploads[3], g_frames;

const char* kSource[] = { "game", "record", "program" };

// GS register names by A+D address, for the ones the game writes.
const char* reg_name(uint32_t a)
{
    switch (a) {
    case 0x00: return "PRIM";
    case 0x01: return "RGBAQ";
    case 0x02: return "ST";
    case 0x03: return "UV";
    case 0x04: return "XYZF2";
    case 0x05: return "XYZ2";
    case 0x06: return "TEX0_1";
    case 0x07: return "TEX0_2";
    case 0x08: return "CLAMP_1";
    case 0x09: return "CLAMP_2";
    case 0x0a: return "FOG";
    case 0x0c: return "XYZF3";
    case 0x0d: return "XYZ3";
    case 0x14: return "TEX1_1";
    case 0x15: return "TEX1_2";
    case 0x16: return "TEX2_1";
    case 0x17: return "TEX2_2";
    case 0x18: return "XYOFFSET_1";
    case 0x19: return "XYOFFSET_2";
    case 0x1a: return "PRMODECONT";
    case 0x1b: return "PRMODE";
    case 0x1c: return "TEXCLUT";
    case 0x22: return "SCANMSK";
    case 0x34: return "MIPTBP1_1";
    case 0x35: return "MIPTBP1_2";
    case 0x36: return "MIPTBP2_1";
    case 0x37: return "MIPTBP2_2";
    case 0x3b: return "TEXA";
    case 0x3d: return "FOGCOL";
    case 0x3f: return "TEXFLUSH";
    case 0x40: return "SCISSOR_1";
    case 0x41: return "SCISSOR_2";
    case 0x42: return "ALPHA_1";
    case 0x43: return "ALPHA_2";
    case 0x44: return "DIMX";
    case 0x45: return "DTHE";
    case 0x46: return "COLCLAMP";
    case 0x47: return "TEST_1";
    case 0x48: return "TEST_2";
    case 0x49: return "PABE";
    case 0x4a: return "FBA_1";
    case 0x4b: return "FBA_2";
    case 0x4c: return "FRAME_1";
    case 0x4d: return "FRAME_2";
    case 0x4e: return "ZBUF_1";
    case 0x4f: return "ZBUF_2";
    case 0x50: return "BITBLTBUF";
    case 0x51: return "TRXPOS";
    case 0x52: return "TRXREG";
    case 0x53: return "TRXDIR";
    case 0x54: return "HWREG";
    case 0x60: return "SIGNAL";
    case 0x61: return "FINISH";
    case 0x62: return "LABEL";
    default: return nullptr;
    }
}

const char* kPrim[] = { "point", "line", "linestrip", "tri", "tristrip", "fan", "sprite", "prim7" };

// A path's packet in progress (a transfer may end inside one; the next goes on with it): its
// kind so far, the data left of its current tag, whether that tag ends it.
struct PathState {
    std::string kind;
    size_t left = 0;
    bool eop = false;
    bool open = false;
    int tags = 0;
    uint64_t qw = 0;
    int source = RAW;
    std::vector<std::string> ad; // A+D registers written in the current tag
    size_t ad_left = 0;          // A+D quadwords of the current tag still to read
};
PathState g_paths[4];

void finish(PathState& st)
{
    if (st.open) {
        Count& c = g_kinds[std::string(kSource[st.source]) + " p" + st.kind];
        c.packets++;
        c.qw += st.qw;
    }
    st = PathState {};
}

void end_ad(PathState& st)
{
    if (st.ad.empty()) {
        return;
    }
    std::sort(st.ad.begin(), st.ad.end());
    st.kind += " | A+D";
    for (const std::string& s : st.ad) {
        st.kind += " " + s;
    }
    st.ad.clear();
}

void feed(int path, const uint64_t* q, size_t qwc)
{
    PathState& st = g_paths[path & 3];
    size_t i = 0;
    while (i < qwc) {
        if (st.left) {
            size_t n = std::min(st.left, qwc - i);
            for (size_t k = 0; k < n && st.ad_left; k++, st.ad_left--) {
                uint32_t a = static_cast<uint32_t>(q[(i + k) * 2 + 1] & 0xff);
                const char* nm = reg_name(a);
                char ab[8];
                std::snprintf(ab, sizeof ab, "r%02x", a);
                std::string s = nm ? nm : ab;
                if (std::find(st.ad.begin(), st.ad.end(), s) == st.ad.end()) {
                    st.ad.push_back(s);
                }
            }
            i += n;
            st.left -= n;
            st.qw += n;
            if (!st.left) {
                end_ad(st);
                if (st.eop) {
                    finish(st);
                }
            }
            continue;
        }
        // A tag.
        uint64_t lo = q[i * 2], hi = q[i * 2 + 1];
        i++;
        if (!st.open) {
            st.open = true;
            st.kind = std::to_string(path);
            st.source = t_source;
        }
        st.qw++;
        uint32_t nloop = static_cast<uint32_t>(lo & 0x7fff);
        bool pre = (lo >> 46) & 1;
        uint32_t prim = static_cast<uint32_t>((lo >> 47) & 0x7ff), flg = static_cast<uint32_t>((lo >> 58) & 3);
        uint32_t nreg = static_cast<uint32_t>((lo >> 60) & 15);
        if (!nreg) {
            nreg = 16;
        }
        st.eop = (lo >> 15) & 1;
        if (++st.tags <= 6) {
            if (flg == 2 || flg == 3) {
                st.kind += " | image";
            }
            else if (flg == 0) {
                bool ad_only = true;
                std::string regs;
                for (uint32_t r = 0; r < nreg; r++) {
                    uint32_t d = static_cast<uint32_t>((hi >> (r * 4)) & 15);
                    ad_only = ad_only && d == 0xe;
                    char rb[4];
                    std::snprintf(rb, sizeof rb, "%x", d);
                    regs += rb;
                }
                if (ad_only) {
                    st.ad_left = static_cast<size_t>(nloop) * nreg;
                }
                else {
                    st.kind += " | packed " + regs + (pre ? std::string(" ") + kPrim[prim & 7] : "");
                }
            }
            else {
                st.kind += std::string(" | reglist") + (pre ? std::string(" ") + kPrim[prim & 7] : "");
            }
        }
        else if (st.tags == 7) {
            st.kind += " | ...";
        }
        st.left = flg == 0 ? static_cast<size_t>(nloop) * nreg : flg == 1 ? (static_cast<size_t>(nloop) * nreg + 1) / 2 : nloop;
        if (!st.left) {
            end_ad(st);
            if (st.eop) {
                finish(st);
            }
        }
    }
}

} // namespace

bool on()
{
    static const bool v = std::getenv("IMOQ_PACKET_CENSUS") != nullptr; // IMOQ_PACKET_CENSUS=1: what the GS gets that isn't a record, logged at exit
    return v;
}

Scope::Scope(Source s)
    : was_(t_source)
{
    t_source = s;
}

Scope::~Scope()
{
    t_source = was_;
}

void packet(int path, const void* data, size_t qwc)
{
    if (!on() || !qwc) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    feed(path, static_cast<const uint64_t*>(data), qwc);
}

void path_end(int path)
{
    if (!on()) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_paths[path & 3] = PathState {}; // (a packet left open is dropped, as the GS does)
}

void strip(size_t vertices)
{
    if (!on()) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_strips[t_source]++;
    g_strip_vertices[t_source] += vertices;
}

void upload()
{
    if (!on()) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_uploads[t_source]++;
}

void frame()
{
    if (on()) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_frames++;
    }
}

void report()
{
    if (!on()) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    double f = g_frames ? static_cast<double>(g_frames) : 1.0;
    ps2_log("[census] %llu buffer swaps; per swap:", static_cast<unsigned long long>(g_frames));
    for (int s = 0; s < 3; s++) {
        if (g_strips[s] || g_uploads[s]) {
            ps2_log("[census]   %s: %.1f strips drawn directly (%.0f vertices), %.1f uploads by identity", kSource[s], g_strips[s] / f, g_strip_vertices[s] / f, g_uploads[s] / f);
        }
    }
    std::vector<std::pair<uint64_t, std::string>> v;
    for (const auto& [k, c] : g_kinds) {
        v.push_back({ c.qw, k });
    }
    std::sort(v.rbegin(), v.rend());
    for (const auto& [qw, k] : v) {
        const Count& c = g_kinds[k];
        ps2_log("[census]   %8.1f packets %9.1f qw  %s", c.packets / f, qw / f, k.c_str());
    }
}

} // namespace ps2::census
