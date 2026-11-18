// Replays captured VU1 program runs (IMOQ_VU_CAPTURE, see port/ps2/vu.cpp) through the VU
// interpreter on its own: times it, and checks results against a reference so changes to
// the interpreter can be verified. Each run's result is a hash of the final VU state and
// of the quadwords XGKICK sent, in the order and at the times the GIF read them.
//
//   vu_bench capture.bin [--iters N] [--write ref.txt | --check ref.txt]
#include <cmath>
#include <algorithm>
#include <map>
#include "ps2/vu.h"
#include "profile.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern "C" int g_swap_count;
int g_swap_count;

extern "C" void ps2_log(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(stderr, fmt, ap);
    va_end(ap);
    std::fputc('\n', stderr);
}

extern "C" void ps2_unimplemented(const char* name)
{
    std::fprintf(stderr, "unimplemented: %s\n", name);
}

namespace {

uint64_t g_hash;

void mix(const void* p, size_t n)
{
    // 8 bytes at a time (sizes here are multiples of 4; a 4-byte tail is mixed alone).
    const uint8_t* b = static_cast<const uint8_t*>(p);
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        uint64_t v;
        std::memcpy(&v, b + i, 8);
        g_hash = (g_hash ^ v) * 0x9e3779b97f4a7c15ull;
        g_hash ^= g_hash >> 29;
    }
    for (; i < n; i++) {
        g_hash = (g_hash ^ b[i]) * 0x100000001b3ull;
    }
}

// A PATH1 packet being read: enough of the GIF tag format to know where it ends.
struct Kick {
    const uint64_t* mem = nullptr;
    uint32_t qwc = 0, addr = 0, sent = 0;
    uint32_t left = 0; // quadwords left in the current tag
    bool eop = false, active = false;
    // VU_FIND_STQ: the current tag's PACKED registers, to find ST values.
    uint32_t flg = 0, nreg = 0, reg_i = 0;
    uint64_t regs = 0;
} g_kick;

// VU_FIND_STQ=1: reports texture coordinates far outside the texture (|S/Q| or |T/Q| > 50)
// that a run sends, with the run and its program; with VU_FIND_Q=q, those with that Q instead.
bool g_find_stq = std::getenv("VU_FIND_STQ") != nullptr;
size_t g_run_index;
uint32_t g_run_pc;
int g_found;

float as_float(uint32_t u)
{
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}

} // namespace

namespace gs {

void gif_kick_begin(const void* vu_mem, uint32_t mem_qwc, uint32_t addr)
{
    g_kick = Kick { static_cast<const uint64_t*>(vu_mem), mem_qwc, addr, 0, 0, false, true };
    mix("K", 1);
}

bool gif_kick_step(uint32_t n)
{
    for (uint32_t k = 0; k < n && g_kick.active; k++) {
        if (g_kick.sent >= g_kick.qwc) {
            g_kick.active = false;
            break;
        }
        const uint64_t* q = g_kick.mem + ((g_kick.addr + g_kick.sent) % g_kick.qwc) * 2;
        g_kick.sent++;
        mix(q, 16);
        if (g_kick.left == 0) {
            uint32_t nloop = q[0] & 0x7fff;
            uint32_t flg = (q[0] >> 58) & 3;
            uint32_t nreg = (q[0] >> 60) & 15;
            if (nreg == 0) {
                nreg = 16;
            }
            g_kick.flg = flg;
            g_kick.nreg = nreg;
            g_kick.regs = q[1];
            g_kick.reg_i = 0;
            g_kick.eop = (q[0] >> 15) & 1;
            g_kick.left = flg == 0 ? nloop * nreg : flg == 1 ? (nloop * nreg + 1) / 2 : nloop;
        }
        else {
            g_kick.left--;
            if (g_find_stq && g_kick.flg == 0) {
                uint32_t reg = (g_kick.regs >> (4 * (g_kick.reg_i % g_kick.nreg))) & 15;
                g_kick.reg_i++;
                if (reg == 2) { // ST: S, T, Q
                    float sv = as_float(uint32_t(q[0])), tv = as_float(uint32_t(q[0] >> 32)), qv = as_float(uint32_t(q[1]));
                    static const char* want_q = std::getenv("VU_FIND_Q"); // or: runs sending this Q
                    bool hit = want_q ? std::fabs(qv - (float)std::atof(want_q)) < 1e-6f
                                      : (qv != 0 && (std::fabs(sv / qv) > 50 || std::fabs(tv / qv) > 50));
                    if (hit && g_found++ < 40) {
                        std::printf("run %zu program 0x%04x: S %g T %g Q %g (S/Q %g, T/Q %g)\n", g_run_index, g_run_pc, sv, tv, qv, sv / qv, tv / qv);
                    }
                }
            }
        }
        if (g_kick.left == 0 && g_kick.eop) {
            g_kick.active = false;
        }
    }
    return !g_kick.active;
}

void gif_kick_path1(const void* vu_mem, uint32_t mem_qwc, uint32_t addr)
{
    gif_kick_begin(vu_mem, mem_qwc, addr);
    gif_kick_step(UINT32_MAX);
}

} // namespace gs

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s capture.bin [--iters N] [--write ref.txt | --check ref.txt]\n", argv[0]);
        return 2;
    }
    int iters = 1;
    const char* write_path = nullptr;
    const char* check_path = nullptr;
    const char* aot_out = nullptr;
    std::vector<ps2::vu::AotRequest> aot_reqs; // --aot name:entry[:jr,jr...] (hex)
    for (int i = 2; i + 1 < argc; i += 2) {
        std::string a = argv[i];
        if (a == "--iters") {
            iters = std::atoi(argv[i + 1]);
        }
        else if (a == "--write") {
            write_path = argv[i + 1];
        }
        else if (a == "--check") {
            check_path = argv[i + 1];
        }
        else if (a == "--aot-out") {
            aot_out = argv[i + 1];
        }
        else if (a == "--aot") {
            std::string spec = argv[i + 1];
            ps2::vu::AotRequest r;
            size_t c1 = spec.find(':');
            r.name = spec.substr(0, c1);
            size_t c2 = spec.find(':', c1 + 1);
            r.entry = static_cast<uint32_t>(std::strtoul(spec.substr(c1 + 1, c2 - c1 - 1).c_str(), nullptr, 16));
            if (c2 != std::string::npos) {
                std::string list = spec.substr(c2 + 1);
                for (size_t p = 0; p < list.size();) {
                    size_t q = list.find(',', p);
                    r.jr_targets.push_back(static_cast<uint32_t>(std::strtoul(list.substr(p, q - p).c_str(), nullptr, 16)));
                    p = q == std::string::npos ? list.size() : q + 1;
                }
            }
            aot_reqs.push_back(r);
        }
    }
    std::FILE* f = std::fopen(argv[1], "rb");
    if (!f) {
        std::perror(argv[1]);
        return 1;
    }
    struct Record {
        uint32_t pc;
        std::vector<uint8_t> state;
    };
    std::vector<Record> records;
    for (;;) {
        Record r;
        r.state.resize(sizeof(ps2::vu::Vu));
        if (std::fread(&r.pc, 4, 1, f) != 1 || std::fread(r.state.data(), r.state.size(), 1, f) != 1) {
            break;
        }
        records.push_back(std::move(r));
    }
    std::fclose(f);
    std::fprintf(stderr, "%zu runs\n", records.size());
    if (aot_out) {
        // Generates from the micro memory of the first run of the first program asked for.
        for (const auto& rec : records) {
            if (rec.pc == aot_reqs.at(0).entry) {
                ps2::vu::Vu state;
                std::memcpy(&state, rec.state.data(), sizeof(state));
                bool ok = ps2::vu::aot_generate_file(state, aot_reqs, aot_out);
                std::fprintf(stderr, "aot: wrote %s%s\n", aot_out, ok ? "" : " (with errors)");
                return ok ? 0 : 1;
            }
        }
        std::fprintf(stderr, "aot: no run of 0x%x in the capture\n", aot_reqs.at(0).entry);
        return 1;
    }

    ps2::vu::Vu& vu = ps2::vu::vu1();
    const char* prof = std::getenv("VU_BENCH_PROFILE"); // CPU samples for tools/profile_report.py
    if (prof) {
        profile_start();
    }
    std::vector<uint64_t> hashes(records.size());
    struct ProgStat {
        size_t runs = 0;
        double ms = 0;
        uint64_t pairs = 0;
    };
    std::map<uint32_t, ProgStat> progs; // last iteration
    double best = 1e30;
    for (int it = 0; it < iters; it++) {
        double ms = 0;
        for (size_t i = 0; i < records.size(); i++) {
            std::memcpy(&vu, records[i].state.data(), sizeof(vu));
            g_hash = 0xcbf29ce484222325ull;
            g_run_index = i;
            g_run_pc = records[i].pc;
            uint64_t pairs0 = ps2::vu::g_pairs_run;
            auto t0 = std::chrono::steady_clock::now();
            ps2::vu::run(vu, records[i].pc);
            double run_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            ms += run_ms;
            if (it == iters - 1) {
                ProgStat& ps = progs[records[i].pc];
                ps.runs++;
                ps.ms += run_ms;
                ps.pairs += ps2::vu::g_pairs_run - pairs0;
            }
            mix(vu.vf, sizeof(vu.vf));
            mix(vu.vi, sizeof(vu.vi));
            mix(&vu.acc, sizeof(vu.acc));
            mix(&vu.i_reg, 4);
            mix(&vu.q, 4);
            mix(&vu.p, 4);
            mix(&vu.r, 4);
            mix(&vu.mac, 4);
            mix(&vu.status, 4);
            mix(&vu.clip, 4);
            mix(&vu.tpc, 4);
            mix(vu.data, sizeof(vu.data));
            hashes[i] = g_hash;
        }
        best = ms < best ? ms : best;
    }
    if (prof) {
        profile_stop(prof);
    }
    if (const char* map = std::getenv("VU_JIT_MAP")) {
        ps2::vu::dump_jit_map(map);
    }

    double pairs = static_cast<double>(ps2::vu::g_pairs_run) / iters;
    std::printf("best of %d: %.1f ms for %zu runs (%.2f us/run), %.0f pairs per run, %.1f ns/pair\n", iters, best, records.size(),
        best * 1000.0 / records.size(), pairs / records.size(), best * 1e6 / pairs);
    std::vector<std::pair<uint32_t, ProgStat>> sorted(progs.begin(), progs.end());
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.second.ms > b.second.ms; });
    for (const auto& [pc, ps] : sorted) {
        std::printf("  program 0x%04x: %6zu runs, %8.2f ms, %8.0f pairs/run, %6.1f ns/pair\n", pc, ps.runs, ps.ms, double(ps.pairs) / ps.runs, ps.ms * 1e6 / std::max<uint64_t>(1, ps.pairs));
    }
    if (write_path) {
        std::FILE* o = std::fopen(write_path, "w");
        for (uint64_t h : hashes) {
            std::fprintf(o, "%016llx\n", static_cast<unsigned long long>(h));
        }
        std::fclose(o);
    }
    if (check_path) {
        std::FILE* r = std::fopen(check_path, "r");
        size_t bad = 0, first = SIZE_MAX;
        for (size_t i = 0; i < hashes.size(); i++) {
            unsigned long long h = 0;
            if (std::fscanf(r, "%llx", &h) != 1 || h != hashes[i]) {
                bad++;
                if (first == SIZE_MAX) {
                    first = i;
                }
            }
        }
        std::fclose(r);
        if (bad) {
            std::printf("MISMATCH: %zu runs differ (first: run %zu, program 0x%04x)\n", bad, first, records[first].pc);
            return 1;
        }
        std::printf("all %zu runs match\n", hashes.size());
    }
    return 0;
}
