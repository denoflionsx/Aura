// Replays a port GS capture (IMOQ_GS_CAPTURE / F9, see port/ps2/gs.cpp capture_vsync) through
// paraLLEl-GS and writes every vsync's scanout as pgs_frame_<n>.ppm. A spike to compare
// paraLLEl-GS against the port's own renderer.
//
//   pgs_replay capture.bin [--ss 1|2|4|8|16] [--from N] [--out dir]
//
// IMOQ_REPLAY_VRAM_AT=N / IMOQ_REPLAY_STOP_REC=N write local memory to pgs_vram.bin, as the
// port's own replay does to replay_vram.bin (docs/building.md), for diffing the renderers.

#include "context.hpp"
#include "device.hpp"
#include "gs_interface.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace Vulkan;
using namespace ParallelGS;

namespace {

// Layout of the capture header (port/ps2/gs.cpp write_state, gs_memory.cpp save_memory_state).
constexpr uint32_t kMagic = 0x31505347;
constexpr size_t kVram = 4u << 20;
constexpr size_t kClut = 1024, kClutHash = 8, kTrx = 64;
constexpr size_t kRegs = 0x100 * 8, kPriv = 0x80 * 8, kPaths = 4 * 32, kQueue = 3 * 40;

enum : uint8_t { CAP_GIF = 1, CAP_PRIV = 2, CAP_PATH_END = 3, CAP_KICK = 4, CAP_VSYNC = 5, CAP_END = 9 };

void set_priv(GSInterface& gs, uint64_t reg, uint64_t value)
{
    auto& p = gs.get_priv_register_state();
    if (reg < 0x40) {
        p.qwords_lo[reg * 2] = value;
    }
    else {
        p.qwords_hi[(reg - 0x40) * 2] = value;
    }
}

bool write_ppm(Device& device, const ScanoutResult& r, const std::string& name)
{
    if (!r.image) {
        return false;
    }
    auto cmd = device.request_command_buffer();
    cmd->image_barrier(*r.image, VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    BufferCreateInfo info = {};
    uint32_t w = r.image->get_width(), h = r.image->get_height();
    info.size = w * h * 4;
    info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    info.domain = BufferDomain::CachedHost;
    BufferHandle buf = device.create_buffer(info);
    cmd->copy_image_to_buffer(*buf, *r.image, 0, {}, { w, h, 1 }, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 });
    cmd->barrier(VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT);
    device.submit(cmd);
    device.wait_idle();
    const uint8_t* px = static_cast<const uint8_t*>(device.map_host_buffer(*buf, MEMORY_ACCESS_READ_BIT));
    std::FILE* f = std::fopen(name.c_str(), "wb");
    if (!f) {
        return false;
    }
    std::fprintf(f, "P6\n%u %u\n255\n", w, h);
    std::vector<uint8_t> row(w * 3);
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            std::memcpy(&row[x * 3], px + (y * w + x) * 4, 3);
        }
        std::fwrite(row.data(), 1, row.size(), f);
    }
    std::fclose(f);
    return true;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s capture.bin [--ss 1|2|4|8|16] [--from N] [--out dir] [--no-dump]\n", argv[0]);
        return 1;
    }
    SuperSampling ss = SuperSampling::X1;
    int from = 0;
    bool dump = true;
    bool sync_each = false;
    std::string out = ".";
    for (int i = 2; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--ss" && i + 1 < argc) {
            ss = SuperSampling(std::atoi(argv[++i]));
        }
        else if (a == "--from" && i + 1 < argc) {
            from = std::atoi(argv[++i]);
        }
        else if (a == "--out" && i + 1 < argc) {
            out = argv[++i];
        }
        else if (a == "--sync") {
            sync_each = true; // wait for the GPU at every vsync: per-vsync times include GPU work
        }
        else if (a == "--no-dump") {
            dump = false;
        }
    }

    std::FILE* f = std::fopen(argv[1], "rb");
    if (!f) {
        std::perror(argv[1]);
        return 1;
    }
    std::fseek(f, 0, SEEK_END);
    std::vector<uint8_t> file(static_cast<size_t>(std::ftell(f)));
    std::fseek(f, 0, SEEK_SET);
    if (std::fread(file.data(), 1, file.size(), f) != file.size()) {
        std::fprintf(stderr, "read failed\n");
        return 1;
    }
    std::fclose(f);
    const size_t header = 4 + kVram + kClut + kClutHash + kTrx + kRegs + kPriv + kPaths + kQueue + 4 + 4;
    uint32_t magic;
    std::memcpy(&magic, file.data(), 4);
    if (file.size() < header || magic != kMagic || file[header] < CAP_GIF || file[header] > CAP_END) {
        std::fprintf(stderr, "%s is not a GS capture (or the header layout changed)\n", argv[1]);
        return 1;
    }
    const uint8_t* vram = file.data() + 4;
    const uint64_t* regs = reinterpret_cast<const uint64_t*>(vram + kVram + kClut + kClutHash + kTrx);
    const uint64_t* priv = regs + 0x100;
    float q;
    std::memcpy(&q, file.data() + header - 4, 4);

    if (!Context::init_loader(nullptr)) {
        std::fprintf(stderr, "no Vulkan loader\n");
        return 1;
    }
    Context ctx;
    Device device;
    if (!ctx.init_instance_and_device(nullptr, 0, nullptr, 0, CONTEXT_CREATION_ENABLE_PUSH_DESCRIPTOR_BIT)) {
        std::fprintf(stderr, "no usable Vulkan device\n");
        return 1;
    }
    device.set_context(ctx);
    device.init_frame_contexts(12); // as gs_stream_replayer: many memory contexts per frame
    std::fprintf(stderr, "device: %s\n", device.get_gpu_properties().deviceName);

    GSInterface gs;
    GSOptions opts = {};
    opts.super_sampling = ss;
    if (!gs.init(&device, opts)) {
        std::fprintf(stderr, "GSInterface init failed\n");
        return 1;
    }

    // Starting state: memory, registers (set directly, as GSDumpParser does), privileged registers.
    std::memcpy(gs.map_vram_write(0, kVram), vram, kVram);
    gs.end_vram_write(0, kVram);
    gs.write_register(RegisterAddr::TEXFLUSH, uint64_t(0));
    {
        // The CLUT buffer has no setter: upload the captured buffer as a 16x16 CT32 CLUT
        // (CSM1 order) into scratch memory, load it with TEX0 CLD=1, then restore memory.
        // Port layout: entry i keeps its low half at [i] and its high half at [i + 256].
        const uint16_t* clut = reinterpret_cast<const uint16_t*>(vram + kVram);
        constexpr uint64_t kScratch = 0x3fe0;
        std::vector<uint64_t> pkt;
        auto tag = [&](uint64_t nloop, uint64_t flg, uint64_t nreg, uint64_t regs) {
            pkt.push_back(nloop | flg << 58 | nreg << 60);
            pkt.push_back(regs);
        };
        auto ad = [&](uint64_t addr, uint64_t v) {
            pkt.push_back(v);
            pkt.push_back(addr);
        };
        tag(4, 0, 1, 0xe);
        ad(0x50, kScratch << 32 | 1ull << 48); // BITBLTBUF: DBP, DBW 1, CT32
        ad(0x51, 0);
        ad(0x52, 16 | 16ull << 32);
        ad(0x53, 0);
        tag(64, 2, 0, 0);
        for (uint32_t t = 0; t < 256; t++) {
            uint32_t e = (t & ~0x18u) | ((t & 0x08u) << 1) | ((t & 0x10u) >> 1);
            uint32_t v = clut[e] | static_cast<uint32_t>(clut[e + 256]) << 16;
            if (t & 1) {
                pkt.back() |= static_cast<uint64_t>(v) << 32;
            }
            else {
                pkt.push_back(v);
            }
        }
        tag(1, 0, 1, 0xe);
        ad(0x06, 0x13ull << 20 | kScratch << 37 | 1ull << 61); // TEX0_1: PSMT8, CBP, CPSM CT32, CSM1, CLD 1
        gs.gif_transfer(3, pkt.data(), pkt.size() * 8);
        gs.flush();
        std::memcpy(gs.map_vram_write(0, kVram), vram, kVram);
        gs.end_vram_write(0, kVram);
        gs.write_register(RegisterAddr::TEXFLUSH, uint64_t(0));
    }
    auto& rs = gs.get_register_state();
    rs.prim.bits = regs[0x00];
    rs.rgbaq.bits = regs[0x01];
    rs.st.bits = regs[0x02];
    rs.uv.bits = regs[0x03];
    rs.fog.bits = regs[0x0a];
    rs.prmodecont.bits = regs[0x1a];
    rs.texclut.bits = regs[0x1c];
    rs.scanmsk.bits = regs[0x22];
    rs.texa.bits = regs[0x3b];
    rs.fogcol.bits = regs[0x3d];
    rs.dimx.bits = regs[0x44];
    rs.dthe.bits = regs[0x45];
    rs.colclamp.bits = regs[0x46];
    rs.pabe.bits = regs[0x49];
    rs.bitbltbuf.bits = regs[0x50];
    rs.trxpos.bits = regs[0x51];
    rs.trxreg.bits = regs[0x52];
    rs.trxdir.bits = regs[0x53];
    for (int i = 0; i < 2; i++) {
        auto& c = rs.ctx[i];
        c.tex0.bits = regs[0x06 + i];
        c.clamp.bits = regs[0x08 + i];
        c.tex1.bits = regs[0x14 + i];
        c.xyoffset.bits = regs[0x18 + i];
        c.miptbl_1_3.bits = regs[0x34 + i];
        c.miptbl_4_6.bits = regs[0x36 + i];
        c.scissor.bits = regs[0x40 + i];
        c.alpha.bits = regs[0x42 + i];
        c.test.bits = regs[0x47 + i];
        c.fba.bits = regs[0x4a + i];
        c.frame.bits = regs[0x4c + i];
        c.zbuf.bits = regs[0x4e + i];
    }
    rs.internal_q = q;
    for (int i = 0; i < 0x0f; i++) {
        set_priv(gs, i, priv[i]);
    }
    if (!priv[0x01]) {
        // The port never keeps SMODE1; paraLLEl-GS needs it for scanout timing. NTSC as
        // sceGsResetGraph sets it.
        SMODE1Bits m = {};
        m.RC = 4;
        m.LC = 32;
        m.T1248 = 1;
        m.CMOD = SMODE1Bits::CMOD_NTSC;
        m.PRST = 1;
        m.SINT = 1;
        m.SPML = 4;
        m.CLKSEL = 1;
        m.NVCK = 1;
        m.SLCK2 = 1;
        m.VCKSEL = 1;
        gs.get_priv_register_state().smode1 = m;
    }
    set_priv(gs, 0x40, priv[0x40]);
    set_priv(gs, 0x41, priv[0x41]);
    for (int p = 0; p < 4; p++) {
        gs.get_gif_path(p) = {};
    }
    gs.clobber_register_state();

    VSyncInfo vs = {};
    vs.dst_layout = VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL;
    vs.dst_stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    vs.dst_access = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    vs.adapt_to_internal_horizontal_resolution = true;
    vs.force_progressive = true;
    vs.anti_blur = true;

    auto t0 = std::chrono::steady_clock::now();
    auto last_vsync = t0;
    std::vector<double> vsync_ms;
    std::vector<size_t> vsync_bytes;
    size_t gif_bytes = 0;
    double dump_ms = 0;
    int frame = 0;
    size_t pos = header;
    long rec_index = 0;
    while (pos + 6 <= file.size()) {
        uint8_t type = file[pos];
        uint8_t path = file[pos + 1];
        uint32_t bytes;
        std::memcpy(&bytes, &file[pos + 2], 4);
        pos += 6;
        if (pos + bytes > file.size()) {
            break;
        }
        const uint8_t* data = &file[pos];
        pos += bytes;
        if (const char* e = std::getenv("IMOQ_REPLAY_STOP_REC"); e && std::atol(e) == rec_index) {
            gs.flush();
            const void* m = gs.map_vram_read(0, kVram);
            if (std::FILE* vf = std::fopen("pgs_vram.bin", "wb")) {
                std::fwrite(m, kVram, 1, vf);
                std::fclose(vf);
            }
            return 0;
        }
        rec_index++;
        switch (type) {
        case CAP_GIF:
            gif_bytes += bytes;
            gs.gif_transfer(path, data, bytes);
            break;
        case CAP_PRIV: {
            uint64_t rec[2];
            std::memcpy(rec, data, 16);
            set_priv(gs, rec[0], rec[1]);
            break;
        }
        case CAP_PATH_END:
            gs.get_gif_path(path & 3) = {};
            break;
        case CAP_KICK:
            gs.get_gif_path(1) = {};
            break;
        case CAP_VSYNC: {
            vs.phase = frame & 1;
            if (const char* e = std::getenv("IMOQ_REPLAY_VRAM_AT"); e && std::atoi(e) == frame) {
                gs.flush();
                const void* m = gs.map_vram_read(0, kVram);
                if (std::FILE* vf = std::fopen("pgs_vram.bin", "wb")) {
                    std::fwrite(m, kVram, 1, vf);
                    std::fclose(vf);
                }
            }
            gs.flush(); // vsync assumes everything pending was flushed (as GSDumpParser does)
            ScanoutResult r = gs.vsync(vs);
            if (dump && frame >= from) {
                auto d0 = std::chrono::steady_clock::now();
                write_ppm(device, r, out + "/pgs_frame_" + std::to_string(frame) + ".ppm");
                dump_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - d0).count();
            }
            if (sync_each) {
                device.wait_idle();
            }
            device.next_frame_context();
            {
                auto now = std::chrono::steady_clock::now();
                vsync_ms.push_back(std::chrono::duration<double, std::milli>(now - last_vsync).count());
                vsync_bytes.push_back(gif_bytes);
                gif_bytes = 0;
                last_vsync = now;
            }
            frame++;
            break;
        }
        default:
            break;
        }
        if (type == CAP_END) {
            break;
        }
    }
    gs.flush();
    device.wait_idle();
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::fprintf(stderr, "replayed %d vsyncs in %.1f ms (%.1f ms of that writing frames)\n", frame, ms, dump_ms);
    // Per vsync: time since the previous one, and the GIF data sent for it.
    std::vector<int> order(vsync_ms.size());
    for (size_t i = 0; i < order.size(); i++) {
        order[i] = static_cast<int>(i);
    }
    std::sort(order.begin(), order.end(), [&](int a, int b) { return vsync_ms[a] > vsync_ms[b]; });
    std::fprintf(stderr, "slowest vsyncs:");
    for (size_t i = 0; i < order.size() && i < 8; i++) {
        std::fprintf(stderr, " #%d %.1f ms (%zu KB)", order[i], vsync_ms[order[i]], vsync_bytes[order[i]] / 1024);
    }
    std::fprintf(stderr, "\n");
    return 0;
}
