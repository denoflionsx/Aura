// VIF0/VIF1: the VU interface units. The DMA controller feeds them a stream of VIF codes
// and data. A command's data may continue in the next DMA transfer (with TTE, the codes
// often sit in a tag and their data in the block it references), so each unit keeps the
// command in progress between calls.
#include "include/pc_render.h"
#include "include/pc_vk_render.h"
#include "ps2/packet_census.h"
#include "ps2/vif.h"

#include "ps2/gs.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/vu.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

namespace ps2::vif {

namespace {

struct Unit {
    int index = 0;
    uint32_t cl = 1, wl = 1;
    uint32_t mode = 0;
    uint32_t mask = 0;
    uint32_t row[4] = {}, col[4] = {};
    // VU1 double buffering
    uint32_t base = 0, ofst = 0, tops = 0, itops = 0;
    bool dbf = false;
    uint32_t mark = 0;

    // Command in progress.
    bool active = false;
    uint32_t code = 0;
    size_t need = 0;
    int skip = 0; // alignment padding before the data
    std::vector<uint32_t> payload; // gathered when the data arrives in pieces
    const uint32_t* data = nullptr; // the command's data when it runs: payload, or the source
    size_t data_words = 0;
    uint32_t pos = 0; // word position within the current quadword
};

Unit g_unit[2];
std::recursive_mutex g_mutex;

vu::Vu& vu_of(const Unit& u)
{
    return u.index ? vu::vu1() : vu::vu0();
}

uint32_t unpack_elements(const Unit& u, uint32_t num)
{
    if (u.wl <= u.cl || u.wl == 0) {
        return num;
    }
    // Fill mode: each WL-quadword block takes CL elements of data.
    return (num / u.wl) * u.cl + std::min(num % u.wl, u.cl);
}

// Widen all four lanes together on SSE4.1 and NEON.
template <typename Component>
void Unpack_V4(uint8_t* destination, const uint8_t* source, uint32_t count)
{
    if constexpr (sizeof(Component) == 4) {
        std::memcpy(destination, source, count * 16);
    }
    else {
        using Packed = Component __attribute__((ext_vector_type(4)));
        using Expanded = uint32_t __attribute__((ext_vector_type(4)));
        for (uint32_t index = 0; index < count; ++index) {
            Packed packed;
            std::memcpy(&packed, source + index * sizeof(Packed), sizeof(Packed));
            Expanded expanded = __builtin_convertvector(packed, Expanded);
            std::memcpy(destination + index * sizeof(Expanded), &expanded, sizeof(Expanded));
        }
    }
}

template <uint32_t VN, uint32_t VL>
void unpack_typed(Unit& u, bool usn, uint32_t addr, uint32_t num)
{
    vu::Vu& vu = vu_of(u);
    constexpr uint32_t comps = VN + 1;
    const uint8_t* src = reinterpret_cast<const uint8_t*>(u.data);
    uint32_t wl = u.wl ? u.wl : 1;
    uint32_t cl = u.cl ? u.cl : 1;
    uint32_t mask_qwc = vu.data_qwc - 1;
    if constexpr (comps == 4) {
        if (wl == cl) {
            auto unpack = Unpack_V4<uint32_t>;
            if constexpr (VL == 1) {
                unpack = usn ? Unpack_V4<uint16_t> : Unpack_V4<int16_t>;
            }
            if constexpr (VL == 2) {
                unpack = usn ? Unpack_V4<uint8_t> : Unpack_V4<int8_t>;
            }
            addr &= mask_qwc;
            uint32_t first = std::min(num, vu.data_qwc - addr);
            unpack(vu.data + addr * 16, src, first);
            if (first < num) {
                unpack(vu.data, src + first * (16 >> VL), num - first);
            }
            return;
        }
    }
    auto load = [&](size_t idx) -> uint32_t {
        if constexpr (VL == 0) {
            uint32_t v;
            std::memcpy(&v, src + idx * 4, 4);
            return v;
        }
        else if constexpr (VL == 1) {
            uint16_t v;
            std::memcpy(&v, src + idx * 2, 2);
            return usn ? v : static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(v)));
        }
        else {
            uint8_t v = src[idx];
            return usn ? v : static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(v)));
        }
    };
    size_t elem = 0;
    for (uint32_t i = 0; i < num; i++) {
        uint32_t k = i % wl;
        uint32_t dst = (wl <= cl) ? addr + (i / wl) * cl + k : addr + i;
        uint32_t* m = reinterpret_cast<uint32_t*>(vu.data + (dst & mask_qwc) * 16);
        if (!(wl <= cl || k < cl)) {
            std::memcpy(m, u.row, 16); // fill-mode quadwords without data take the row
            continue;
        }
        size_t base = elem * comps;
        elem++;
        if constexpr (comps == 1) {
            uint32_t v = load(base);
            m[0] = m[1] = m[2] = m[3] = v;
        }
        else if constexpr (comps == 2) {
            m[0] = m[2] = load(base);
            m[1] = m[3] = load(base + 1);
        }
        else {
            for (uint32_t c = 0; c < comps; c++) {
                m[c] = load(base + c);
            }
        }
    }
}

bool g_unpack_generic_only; // the self-test's reference

bool unpack_fast(Unit& u, uint32_t vn, uint32_t vl, bool usn, uint32_t addr, uint32_t num)
{
    switch (vn * 4 + vl) {
    case 0: unpack_typed<0, 0>(u, usn, addr, num); return true;
    case 1: unpack_typed<0, 1>(u, usn, addr, num); return true;
    case 2: unpack_typed<0, 2>(u, usn, addr, num); return true;
    case 4: unpack_typed<1, 0>(u, usn, addr, num); return true;
    case 5: unpack_typed<1, 1>(u, usn, addr, num); return true;
    case 6: unpack_typed<1, 2>(u, usn, addr, num); return true;
    case 8: unpack_typed<2, 0>(u, usn, addr, num); return true;
    case 9: unpack_typed<2, 1>(u, usn, addr, num); return true;
    case 10: unpack_typed<2, 2>(u, usn, addr, num); return true;
    case 12: unpack_typed<3, 0>(u, usn, addr, num); return true;
    case 13: unpack_typed<3, 1>(u, usn, addr, num); return true;
    case 14: unpack_typed<3, 2>(u, usn, addr, num); return true;
    default: return false;
    }
}

void exec_unpack(Unit& u)
{
    vu::Vu& vu = vu_of(u);
    uint32_t cmd = (u.code >> 24) & 0x7f;
    uint32_t vn = (cmd >> 2) & 3;
    uint32_t vl = cmd & 3;
    bool masked = (cmd >> 4) & 1;
    uint32_t imm = u.code & 0xffff;
    bool usn = (imm >> 14) & 1;
    uint32_t addr = imm & 0x3ff;
    if (u.index == 1 && ((imm >> 15) & 1)) {
        addr += u.tops;
    }
    uint32_t num = (u.code >> 16) & 0xff;
    if (num == 0) {
        num = 256;
    }
    int ebits = static_cast<int>(32u >> vl); // bits per component
    int comps = static_cast<int>(vn) + 1;
    bool v45 = vn == 3 && vl == 3; // V4-5: one 16-bit 5:5:5:1 color per element
    if (!masked && u.mode == 0 && !v45 && u.data_words && !g_unpack_generic_only && unpack_fast(u, vn, vl, usn, addr, num)) {
        return;
    }
    const uint8_t* src = reinterpret_cast<const uint8_t*>(u.data);
    size_t src_bytes = u.data_words * 4;
    size_t bitpos = 0;

    auto read_bits = [&](int nbits) -> uint32_t {
        size_t byte = bitpos / 8;
        uint32_t v = 0;
        int nbytes = nbits / 8;
        for (int i = 0; i < nbytes && byte + i < src_bytes; i++) {
            v |= static_cast<uint32_t>(src[byte + i]) << (8 * i);
        }
        bitpos += static_cast<size_t>(nbits);
        return v;
    };
    auto extend = [&](uint32_t v, int nbits) -> uint32_t {
        if (nbits == 32 || usn) {
            return v;
        }
        uint32_t sign = 1u << (nbits - 1);
        return (v ^ sign) - sign;
    };

    uint32_t wl = u.wl ? u.wl : 1;
    uint32_t cl = u.cl ? u.cl : 1;
    for (uint32_t i = 0; i < num; i++) {
        uint32_t k = i % wl;     // position within the write cycle
        uint32_t dst = (wl <= cl) ? addr + (i / wl) * cl + k : addr + i;
        bool has_data = wl <= cl || k < cl;
        uint32_t v[4] = {};
        bool written[4] = {};
        if (has_data) {
            if (v45) {
                uint32_t c = read_bits(16);
                v[0] = (c & 0x1f) << 3;
                v[1] = ((c >> 5) & 0x1f) << 3;
                v[2] = ((c >> 10) & 0x1f) << 3;
                v[3] = ((c >> 15) & 1) << 7;
                written[0] = written[1] = written[2] = written[3] = true;
            }
            else if (comps == 1) {
                v[0] = v[1] = v[2] = v[3] = extend(read_bits(ebits), ebits);
                written[0] = written[1] = written[2] = written[3] = true;
            }
            else {
                for (int c = 0; c < comps; c++) {
                    v[c] = extend(read_bits(ebits), ebits);
                    written[c] = true;
                }
                if (comps == 2) {
                    // V2 leaves Z/W undefined on hardware; repeat X/Y.
                    v[2] = v[0];
                    v[3] = v[1];
                    written[2] = written[3] = true;
                }
            }
        }
        vu::Vec& m = *reinterpret_cast<vu::Vec*>(vu.data + (dst & (vu.data_qwc - 1)) * 16);
        uint32_t row_index = std::min<uint32_t>(k, 3);
        for (int f = 0; f < 4; f++) {
            uint32_t sel = masked ? (u.mask >> (row_index * 8 + f * 2)) & 3 : 0;
            if (!has_data && sel == 0) {
                sel = 1; // fill-mode quadwords without data take the row
            }
            switch (sel) {
            case 0:
                if (!written[f]) {
                    break;
                }
                if (u.mode == 1) {
                    v[f] += u.row[f];
                }
                else if (u.mode == 2) {
                    v[f] += u.row[f];
                    u.row[f] = v[f];
                }
                m.u[f] = v[f];
                break;
            case 1:
                m.u[f] = u.row[f];
                break;
            case 2:
                m.u[f] = u.col[row_index];
                break;
            default: // write-protected
                break;
            }
        }
    }
}

uint64_t g_mscal_count[2][2048]; // per microprogram start (in 8-byte units), for dump_stats
NativeProgram g_native[2048];     // VU1 programs run natively, by start (8-byte units)
uint64_t g_native_runs[2048];     // ... how many of each program's runs were native

void mscal(Unit& u, uint32_t pc, bool cont)
{
    vu::Vu& vu = vu_of(u);
    g_mscal_count[u.index][((cont ? vu.tpc : pc) / 8) & 2047]++;
    if (u.index == 1) {
        vu.top = u.tops;
        vu.itop = u.itops;
        u.dbf = !u.dbf;
        u.tops = u.base + (u.dbf ? u.ofst : 0);
        uint32_t start = cont ? vu.tpc : pc;
        NativeProgram fn = g_native[(start / 8) & 2047];
        census::Scope scope(census::PROGRAM);
        if (fn && fn(start)) {
            g_native_runs[(start / 8) & 2047]++;
            return;
        }
    }
    if (u.index == 1) {
        // A VU1 program still run by the microcode (none in the harness's scenarios: the bone-flag
        // skinned models, mc04, would be): said once each, as it happens, so play finds them.
        static bool said[2048];
        uint32_t at = ((cont ? vu.tpc : pc) / 8) & 2047;
        if (!said[at]) {
            said[at] = true;
            ps2_log("[vif] VU1 program 0x%04x runs on the microcode (no native version)", at * 8);
        }
    }
    vu::run(vu, cont ? vu.tpc : pc);
}

void execute(Unit& u)
{
    uint32_t cmd = (u.code >> 24) & 0x7f;
    uint32_t imm = u.code & 0xffff;
    if (cmd >= 0x60) {
        exec_unpack(u);
        return;
    }
    switch (cmd) {
    case 0x00: // NOP
        break;
    case 0x01: // STCYCL
        u.cl = imm & 0xff;
        u.wl = (imm >> 8) & 0xff;
        break;
    case 0x02: // OFFSET
        u.ofst = imm & 0x3ff;
        u.dbf = false;
        u.tops = u.base;
        break;
    case 0x03: // BASE
        u.base = imm & 0x3ff;
        break;
    case 0x04: // ITOP
        u.itops = imm & 0x3ff;
        break;
    case 0x05: // STMOD
        u.mode = imm & 3;
        break;
    case 0x06: // MSKPATH3
    case 0x10: // FLUSHE
    case 0x11: // FLUSH
    case 0x13: // FLUSHA
        break;
    case 0x07: // MARK
        u.mark = imm;
        break;
    case 0x14: // MSCAL
    case 0x15: // MSCALF
        mscal(u, imm * 8, false);
        break;
    case 0x17: // MSCNT
        mscal(u, 0, true);
        break;
    case 0x20: // STMASK
        u.mask = u.data[0];
        break;
    case 0x30: // STROW
        std::memcpy(u.row, u.data, 16);
        {
            static const bool trace_strow = std::getenv("IMOQ_TRACE_STROW") != nullptr;
            if (trace_strow) {
                ps2_log("[vif%d] STROW %08x %08x %08x %08x (tops %x)", u.index, u.row[0], u.row[1], u.row[2], u.row[3], u.tops);
            }
        }
        break;
    case 0x31: // STCOL
        std::memcpy(u.col, u.data, 16);
        break;
    case 0x4a: { // MPG
        vu::Vu& vu = vu_of(u);
        uint32_t at = (imm * 8) & (vu.micro_size - 1);
        size_t bytes = u.data_words * 4;
        if (at + bytes <= vu.micro_size) {
            if (std::memcmp(vu.micro + at, u.data, bytes) != 0) {
                std::memcpy(vu.micro + at, u.data, bytes);
                vu.micro_gen++;
            }
        }
        else {
            vu.micro_gen++;
            for (size_t i = 0; i < u.data_words; i++) {
                std::memcpy(vu.micro + ((at + i * 4) & (vu.micro_size - 1)), &u.data[i], 4);
            }
        }
        break;
    }
    case 0x50: // DIRECT
    case 0x51: // DIRECTHL
        if (u.index == 1) {
            gs::gif_path(2, u.data, u.data_words / 4);
        }
        break;
    case 0x0f: {
        PcRenderCall call;
        std::memcpy(&call, u.data, sizeof(call));
        census::Scope scope(census::RECORD);
        switch (call.Operation) {
        case PcRenderOp::PostFx:
            PC_VkExecPostFx(call.Argument);
            break;
        case PcRenderOp::ShadowVolume:
            PC_VkExecShadowVolume(call.Argument);
            break;
        case PcRenderOp::VkStaticMesh:
            PC_VkExecStaticMesh(call.Argument);
            break;
        case PcRenderOp::VkSkinnedMesh:
            PC_VkExecSkinnedMesh(call.Argument);
            break;
        case PcRenderOp::StaticMesh:
            PC_RenderStaticMesh(call.Argument);
            break;
        case PcRenderOp::TextureUpload:
            PC_RenderTexUpload(call.Argument);
            break;
        case PcRenderOp::SpriteBatch:
            PC_RenderSpriteBatch(call.Argument);
            break;
        case PcRenderOp::Map:
            PC_VkMapTag(call.Argument);
            break;
        case PcRenderOp::Head:
            PC_VkHeadTag(call.Argument);
            break;
        default:
            PS2_UNIMPLEMENTED("Invalid render operation");
            break;
        }
        break;
    }
    default:
        PS2_UNIMPLEMENTED("VIF command outside the documented set");
        break;
    }
}

// Words of data following a command code, and the padding before them.
void begin(Unit& u, uint32_t code)
{
    // IMOQ_TRACE_VIF=N logs N VIF1 commands (debugging), starting at the Kth MSCAL to
    // program IMOQ_TRACE_VIF_PROG (hex) if set.
    static long trace_left = [] {
        const char* e = std::getenv("IMOQ_TRACE_VIF");
        return e ? std::atol(e) : 0L;
    }();
    static const uint32_t trace_prog = std::getenv("IMOQ_TRACE_VIF_PROG") ? std::strtoul(std::getenv("IMOQ_TRACE_VIF_PROG"), nullptr, 16) : 0xffffffffu;
    static bool armed = trace_prog == 0xffffffffu;
    if (u.index == 1 && !armed && ((code >> 24) & 0x7f) == 0x14 && (code & 0xffff) * 8 == trace_prog) {
        armed = true;
    }
    if (u.index == 1 && armed && trace_left > 0 && ((code >> 24) & 0x7f) != 0) {
        trace_left--;
        ps2_log("[vif1] %08x (cl %u wl %u mode %u mask %08x tops %x)", code, u.cl, u.wl, u.mode, u.mask, u.tops);
    }
    u.code = code;
    u.payload.clear();
    u.need = 0;
    u.skip = 0;
    uint32_t cmd = (code >> 24) & 0x7f;
    uint32_t num = (code >> 16) & 0xff;
    uint32_t imm = code & 0xffff;
    uint32_t next_pos = (u.pos + 1) & 3;
    if (cmd >= 0x60) {
        uint32_t vn = (cmd >> 2) & 3;
        uint32_t vl = cmd & 3;
        uint32_t n = unpack_elements(u, num ? num : 256);
        uint32_t ebits = (vn == 3 && vl == 3) ? 16 : (32u >> vl) * (vn + 1);
        u.need = (static_cast<size_t>(n) * ebits + 31) / 32;
    }
    else {
        switch (cmd) {
        case 0x20:
            u.need = 1;
            break;
        case 0x30:
        case 0x31:
            u.need = 4;
            break;
        case 0x4a:
            u.need = static_cast<size_t>(num ? num : 256) * 2;
            u.skip = static_cast<int>(next_pos & 1); // 64-bit aligned
            break;
        case 0x50:
        case 0x51:
            u.need = static_cast<size_t>(imm ? imm : 65536) * 4;
            u.skip = static_cast<int>((4 - next_pos) & 3); // 128-bit aligned
            break;
        case 0x0f: // PcRenderCall
            u.need = 4;
            u.skip = static_cast<int>((4 - next_pos) & 3);
            break;
        default:
            break;
        }
    }
    if (u.need == 0) {
        u.data = nullptr;
        u.data_words = 0;
        execute(u);
        return;
    }
    u.active = true;
}

} // namespace

// The registers only (not a command in progress, which a native call never interrupts).
struct UnitRegs {
    uint32_t cl, wl, mode, mask, row[4], col[4], base, ofst, tops, itops;
    bool dbf;
    uint32_t mark;
};
static_assert(sizeof(UnitRegs) <= sizeof(Vif1Saved::bytes));

void vif1_save(Vif1Saved& s)
{
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    const Unit& u = g_unit[1];
    UnitRegs r { u.cl, u.wl, u.mode, u.mask, { u.row[0], u.row[1], u.row[2], u.row[3] }, { u.col[0], u.col[1], u.col[2], u.col[3] }, u.base, u.ofst, u.tops, u.itops, u.dbf, u.mark };
    std::memcpy(s.bytes, &r, sizeof r);
}

void vif1_restore(const Vif1Saved& s)
{
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    Unit& u = g_unit[1];
    UnitRegs r;
    std::memcpy(&r, s.bytes, sizeof r);
    u.cl = r.cl;
    u.wl = r.wl;
    u.mode = r.mode;
    u.mask = r.mask;
    std::memcpy(u.row, r.row, sizeof u.row);
    std::memcpy(u.col, r.col, sizeof u.col);
    u.base = r.base;
    u.ofst = r.ofst;
    u.tops = r.tops;
    u.itops = r.itops;
    u.dbf = r.dbf;
    u.mark = r.mark;
}

void set_native_program(uint32_t pc, NativeProgram fn)
{
    g_native[(pc / 8) & 2047] = fn;
}

uint32_t vif1_tops()
{
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    return g_unit[1].tops;
}

void vif1_program_call(int itops)
{
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    Unit& u = g_unit[1];
    if (itops >= 0) {
        u.itops = static_cast<uint32_t>(itops) & 0x3ff;
    }
    vu::Vu& vu = vu::vu1();
    vu.top = u.tops;
    vu.itop = u.itops;
    u.dbf = !u.dbf;
    u.tops = u.base + (u.dbf ? u.ofst : 0);
}

void vif1_base_offset(uint32_t base, uint32_t ofst)
{
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    Unit& u = g_unit[1];
    u.base = base & 0x3ff;
    u.ofst = ofst & 0x3ff;
    u.dbf = false;
    u.tops = u.base;
}

void vif1_after_native(const Vif1After& a)
{
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    Unit& u = g_unit[1];
    u.cl = a.cl;
    u.wl = a.wl;
    u.mode = a.mode;
    if (a.set_mask) {
        u.mask = a.mask;
    }
    std::memcpy(u.row, a.row, sizeof u.row);
}

BatchScope::BatchScope()
{
    g_mutex.lock();
}

BatchScope::~BatchScope()
{
    g_mutex.unlock();
}

void feed(int unit, const uint32_t* words, size_t count, uint32_t start_pos)
{
    Unit& u = g_unit[unit & 1];
    u.index = unit & 1;
    u.pos = start_pos & 3;
    size_t i = 0;
    while (i < count) {
        if (u.skip > 0) {
            u.skip--;
            i++;
            u.pos = (u.pos + 1) & 3;
            continue;
        }
        if (!u.active) {
            begin(u, words[i]);
            i++;
            u.pos = (u.pos + 1) & 3;
            continue;
        }
        // The command's data: straight from the source when it is all here (the usual
        // case), else gathered across feeds.
        size_t n = std::min(count - i, u.need - u.payload.size());
        if (u.payload.empty() && n == u.need) {
            u.data = words + i;
            u.data_words = n;
        }
        else {
            u.payload.reserve(u.need);
            u.payload.insert(u.payload.end(), words + i, words + i + n);
            u.data = u.payload.data();
            u.data_words = u.payload.size();
        }
        i += n;
        u.pos = static_cast<uint32_t>((u.pos + n) & 3);
        if (u.data_words == u.need) {
            u.active = false;
            execute(u);
            u.payload.clear();
        }
    }
}

// Compare the fast path against the generic decoder.
int unpack_selftest()
{
    uint32_t seed = 12345;
    auto rnd = [&] {
        seed = seed * 1103515245u + 12345u;
        return seed >> 8;
    };
    int bad = 0;
    for (int iter = 0; iter < 2000; iter++) {
        uint32_t vn = rnd() % 4, vl = rnd() % 3;
        Unit u;
        u.index = iter % 2;
        vu::Vu& vu = vu_of(u);
        u.cl = 1 + rnd() % 4;
        u.wl = 1 + rnd() % 4;
        for (uint32_t& r : u.row) {
            r = rnd();
        }
        bool wrap = iter < 12;
        if (wrap) {
            vn = 3;
            vl = iter / 4;
            u.wl = u.cl;
        }
        uint32_t num = wrap ? 256 : 1 + rnd() % 256;
        bool usn = wrap ? (iter & 2) != 0 : (rnd() & 1) != 0;
        uint32_t address = wrap ? vu.data_qwc - 1 : rnd() % vu.data_qwc;
        uint32_t code = (0x60u | vn << 2 | vl) << 24 | (num & 0xffu) << 16 | (usn ? 0x4000u : 0) | address;
        uint32_t n = unpack_elements(u, num);
        size_t words = (static_cast<size_t>(n) * ((32u >> vl) * (vn + 1)) + 31) / 32;
        std::vector<uint32_t> data(words);
        for (uint32_t& w : data) {
            w = rnd();
        }
        u.code = code;
        u.data = data.data();
        u.data_words = words;
        std::vector<uint8_t> saved(vu.data, vu.data + sizeof(vu.data));
        for (size_t i = 0; i < sizeof(vu.data); i++) {
            vu.data[i] = static_cast<uint8_t>(rnd());
        }
        std::vector<uint8_t> start(vu.data, vu.data + sizeof(vu.data));
        exec_unpack(u);
        std::vector<uint8_t> fast(vu.data, vu.data + sizeof(vu.data));
        std::memcpy(vu.data, start.data(), start.size());
        g_unpack_generic_only = true;
        exec_unpack(u);
        g_unpack_generic_only = false;
        if (std::memcmp(fast.data(), vu.data, fast.size()) != 0) {
            if (bad++ < 5) {
                ps2_log("[vif] selftest mismatch: vn %u vl %u usn %d wl %u cl %u num %u", vn, vl, usn, u.wl, u.cl, num);
            }
        }
        std::memcpy(vu.data, saved.data(), saved.size());
    }
    ps2_log("[vif] unpack selftest: %d mismatches in 2000 cases", bad);
    return bad;
}

void dump_stats()
{
    // IMOQ_DUMP_VU1_MICRO=path writes VU1 micro memory (debugging).
    if (const char* path = std::getenv("IMOQ_DUMP_VU1_MICRO")) {
        if (std::FILE* f = std::fopen(path, "wb")) {
            std::fwrite(ps2::vu::vu1().micro, 1, sizeof(ps2::vu::vu1().micro), f);
            std::fclose(f);
        }
    }
    for (int unit = 0; unit < 2; unit++) {
        for (int i = 0; i < 2048; i++) {
            if (g_mscal_count[unit][i]) {
                uint64_t native = unit == 1 ? g_native_runs[i] : 0;
                ps2_log("[vif] VU%d program 0x%04x: %llu runs (%llu native, %llu by the microcode)", unit, i * 8, static_cast<unsigned long long>(g_mscal_count[unit][i]),
                    static_cast<unsigned long long>(native), static_cast<unsigned long long>(g_mscal_count[unit][i] - std::min(native, g_mscal_count[unit][i])));
            }
        }
    }
}

void reset()
{
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    for (int i = 0; i < 2; i++) {
        g_unit[i] = Unit {};
        g_unit[i].index = i;
    }
}

} // namespace ps2::vif
