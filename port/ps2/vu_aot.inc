// VU1 microprograms compiled ahead of time (included by vu.cpp after vu_jit.inc).
//
// tools/vu_bench --aot-gen writes C++ for a program into port/ps2/vu_aot_generated.inc:
// one function per program, a label per instruction pair, and for each pair the same steps
// as exec_pair with the pair's decoded fields as constants, so the interpreter's own op
// templates fold into straight-line code. A program runs only while the instruction words
// it was generated from are in micro memory (checked once per microcode upload); anything
// it can't follow (an unseen JR target) leaves to the JIT at that pc. IMOQ_VU_AOT=0 turns
// it off.

#define AOT_INLINE __attribute__((always_inline)) inline

// Flag updates the normal way (programs that read the flags).
struct AotRealFlags {
    AOT_INLINE void mac(Vu& vu, Pipe& pp, uint32_t m) { push_flags(vu, pp, true, m, false, 0); }
    AOT_INLINE void clip(Vu& vu, Pipe& pp) { push_flags(vu, pp, false, 0, true, pp.clip_now); }
    AOT_INLINE void materialize(Vu&, Pipe&) {}
};

// MAC updates in a ring of the last four instead of the flag queue. An update pushed out of
// the ring has landed (four later updates took at least four cycles), so it is applied then,
// in order, as settle_flags would. Before anything that may read the flags (a flag
// instruction, a CLIP result, leaving the program) the ring goes into the queue with its
// ready times, and the queue decides from there.
struct AotRingFlags {
    uint32_t m[4];
    uint64_t ready[4];
    int n = 0;
    AOT_INLINE void mac(Vu& vu, Pipe& pp, uint32_t v)
    {
        if (n == 4) {
            uint32_t s = status_from_mac(m[0]);
            vu.mac = m[0];
            vu.status = (vu.status & ~0xfu) | s | (s << 6);
            m[0] = m[1];
            m[1] = m[2];
            m[2] = m[3];
            ready[0] = ready[1];
            ready[1] = ready[2];
            ready[2] = ready[3];
            n = 3;
        }
        m[n] = v;
        ready[n] = pp.cyc + 4;
        n++;
    }
    AOT_INLINE void clip(Vu& vu, Pipe& pp)
    {
        materialize(vu, pp);
        push_flags(vu, pp, false, 0, true, pp.clip_now);
    }
    AOT_INLINE void materialize(Vu& vu, Pipe& pp)
    {
        if (n) {
            materialize_slow(vu, pp);
        }
    }
    void materialize_slow(Vu& vu, Pipe& pp)
    {
        for (int i = 0; i < n; i++) {
            if (pp.nflags == Pipe::kFlagQueue) {
                settle_flags(vu, pp);
            }
            pp.flags[(pp.flags_head + pp.nflags) & (Pipe::kFlagQueue - 1)] = FlagUpdate { ready[i], true, m[i], false, 0 };
            pp.nflags++;
        }
        n = 0;
    }
};

// The steps of exec_pair after the ops ran: writeback, flags, cycle, XGKICK progress.
template <class F> AOT_INLINE void aot_tail(Vu& vu, Pipe& pp, const LowerResult& lr, const UpperResult& ur, uint64_t before, F& fl)
{
    if (lr.vf_write && lr.reg) {
        for (int i = 0; i < 4; i++) {
            if (has(lr.dest, i)) {
                vu.vf[lr.reg].u[i] = lr.value.u[i];
            }
        }
        pp.ready[lr.reg] = pp.cyc + 4;
    }
    if (lr.vi_write && lr.vi_reg) {
        vu.vi[lr.vi_reg] = lr.vi_value;
    }
    if (ur.kind != UpperResult::NONE) {
        Vec* d = ur.kind == UpperResult::ACC ? &vu.acc : &vu.vf[ur.reg];
        int idx = ur.kind == UpperResult::ACC ? kAcc : ur.reg;
        if (idx != 0) {
            uint32_t mac;
            if (ur.raw) {
                for (int i = 0; i < 4; i++) {
                    if (has(ur.dest, i)) {
                        d->u[i] = ur.ru[i];
                    }
                }
                mac = 0;
            }
            else {
                mac = write_fmac(*d, ur.dest, ur.r);
            }
            pp.ready[idx] = pp.cyc + 4;
            if (ur.flags) {
                fl.mac(vu, pp, mac);
            }
        }
        else if (ur.flags) {
            Vec scratch {};
            fl.mac(vu, pp, write_fmac(scratch, ur.dest, ur.r));
        }
    }
    if (ur.clip) {
        fl.clip(vu, pp);
    }
    pp.cyc++;
    g_pairs_run++;
    if (pp.kick_pending) {
        pp.kick_credit += pp.cyc - before;
        if (pp.kick_credit >= 2) {
            uint32_t qwc = static_cast<uint32_t>(pp.kick_credit / 2);
            pp.kick_credit &= 1;
            pp.kick_pending = !gs::gif_kick_step(qwc);
        }
    }
}

// Interlocks before a pair: the cycle waits for the sources that may still be in flight.
AOT_INLINE void aot_wait(Pipe& pp, uint64_t t)
{
    pp.cyc = t;
}

// A generated program: runs from its entry; returns true after the E bit's delay slot
// (*exit_pc = where the program stopped), false when it leaves early at *exit_pc.
using AotFn = bool (*)(Vu& vu, Pipe& pp, uint32_t* exit_pc);

struct AotProgram {
    const char* name;
    uint32_t entry;
    const uint32_t* words; // pc, lower, upper per pair it was generated from
    size_t npairs;
    AotFn fn;
};

#include "ps2/vu_aot_generated.inc"

// Programs whose words are in micro memory, by entry: validated once per micro_gen.
struct AotCache {
    uint32_t gen = 0; // micro_gen + 1 when filled
    AotFn by_entry[2048] = {};
};
AotCache g_aot;

bool aot_enabled()
{
    static const bool on = [] {
        const char* e = std::getenv("IMOQ_VU_AOT");
        return !(e && *e == '0');
    }();
    return on;
}

AotFn aot_lookup(Vu& vu, uint32_t pc)
{
    if (g_aot.gen != vu.micro_gen + 1) {
        g_aot.gen = vu.micro_gen + 1;
        std::memset(g_aot.by_entry, 0, sizeof(g_aot.by_entry));
        for (const AotProgram& p : kAotPrograms) {
            if (!p.fn) {
                continue;
            }
            bool same = true;
            for (size_t i = 0; i < p.npairs && same; i++) {
                uint32_t w[2];
                std::memcpy(w, vu.micro + (p.words[i * 3] & (vu.micro_size - 1)), 8);
                same = w[0] == p.words[i * 3 + 1] && w[1] == p.words[i * 3 + 2];
            }
            if (same) {
                g_aot.by_entry[(p.entry >> 3) & 2047] = p.fn;
            }
            static const bool dbg = std::getenv("IMOQ_AOT_DEBUG") != nullptr;
            if (dbg) {
                ps2_log("[aot] %s at 0x%x: %s (micro_gen %u)", p.name, p.entry, same ? "present" : "absent", vu.micro_gen);
            }
        }
    }
    return g_aot.by_entry[(pc >> 3) & 2047];
}

// ---- Generator (tools/vu_bench --aot-gen) ----

uint32_t aot_branch_kind(uint32_t lower) // 0 none, 1 static target, 2 register target
{
    if (lower & 0x80000000u) {
        return 0;
    }
    switch (lower >> 25) {
    case 0x20: case 0x21: case 0x28: case 0x29: case 0x2c: case 0x2d: case 0x2e: case 0x2f:
        return 1;
    case 0x24: case 0x25:
        return 2;
    default:
        return 0;
    }
}

uint32_t aot_static_target(uint32_t lower, uint32_t pc, uint32_t mask)
{
    int32_t imm = static_cast<int32_t>(lower << 21) >> 21; // 11-bit signed, in pairs
    return (pc + 8 + static_cast<uint32_t>(imm) * 8) & mask;
}

bool aot_reads_flags(uint32_t lower, bool ibit)
{
    uint32_t op = lower >> 25;
    return !ibit && !(lower & 0x80000000u) && op >= 0x10 && op <= 0x1c;
}

// Writes the C++ for the program at `entry` in the current micro memory. `jr_targets` are
// the register-jump targets seen at run time (others leave to the JIT).
bool aot_generate(Vu& vu, uint32_t entry, const std::vector<uint32_t>& jr_targets, const char* name, std::FILE* out)
{
    const uint32_t mask = vu.micro_size - 1;
    std::set<uint32_t> reach, targets;
    std::vector<uint32_t> work { entry & mask };
    targets.insert(entry & mask);
    for (uint32_t t : jr_targets) {
        work.push_back(t & mask);
        targets.insert(t & mask);
    }
    bool has_clip = false, reads_flags = false;
    while (!work.empty()) {
        uint32_t pc = work.back();
        work.pop_back();
        for (uint32_t steps = 0; steps < 2048 && !reach.count(pc); steps++) {
            reach.insert(pc);
            const Decoded& d = decoded(vu, pc);
            if (d.up.op == UOp::BAD) {
                std::fprintf(stderr, "aot: bad upper op at 0x%x\n", pc);
                return false;
            }
            has_clip |= d.up.op == UOp::CLIP;
            reads_flags |= aot_reads_flags(d.lower, d.ibit);
            uint32_t next = (pc + 8) & mask;
            uint32_t kind = d.ibit ? 0 : aot_branch_kind(d.lower);
            if (kind || d.ebit) {
                const Decoded& ds = decoded(vu, next);
                if ((!ds.ibit && aot_branch_kind(ds.lower)) || ds.ebit || (kind && d.ebit)) {
                    std::fprintf(stderr, "aot: unusual delay slot at 0x%x\n", next);
                    return false;
                }
                reach.insert(next);
                has_clip |= ds.up.op == UOp::CLIP;
                reads_flags |= aot_reads_flags(ds.lower, ds.ibit);
                if (d.ebit) {
                    break;
                }
                if (kind == 1) {
                    uint32_t t = aot_static_target(d.lower, pc, mask);
                    targets.insert(t);
                    work.push_back(t);
                }
                uint32_t after = (next + 8) & mask;
                // Conditional branches and calls (BAL/JALR return there) continue after the slot.
                if ((d.lower >> 25) != 0x20 && (d.lower >> 25) != 0x24) {
                    targets.insert(after);
                    work.push_back(after);
                }
                break;
            }
            pc = next;
        }
    }
    std::fprintf(out, "// %s: entry 0x%04x, %zu pairs%s%s\n", name, entry, reach.size(), reads_flags ? ", reads flags" : "", has_clip ? ", CLIP" : "");
    std::fprintf(out, "const uint32_t kAotWords_%s[] = {\n", name);
    for (uint32_t pc : reach) {
        const Decoded& d = decoded(vu, pc);
        std::fprintf(out, "    0x%04x, 0x%08x, 0x%08x,\n", pc, d.lower, d.upper);
    }
    std::fprintf(out, "};\n\n");
    std::fprintf(out, "bool aot_%s(Vu& vu, Pipe& pp, uint32_t* exit_pc)\n{\n", name);
    std::fprintf(out, "    AotRingFlags fl;\n");
    std::fprintf(out, "    uint32_t tgt = 0;\n    bool br = false;\n    (void)tgt;\n    (void)br;\n");
    std::fprintf(out, "    goto L_%04x;\n", entry & mask);
    // One pair's code. `bs` tracks this straight-line run's writes to skip settled interlocks.
    auto pair_code = [&](uint32_t pc, BlockState& bs, bool keep_branch) {
        const Decoded& d = decoded(vu, pc);
        std::fprintf(out, "    { // 0x%04x %08x %08x\n", pc, d.upper, d.lower);
        if (aot_reads_flags(d.lower, d.ibit)) {
            std::fprintf(out, "        fl.materialize(vu, pp); // flag instruction\n");
        }
        std::fprintf(out, "        uint64_t before = pp.cyc;\n        uint64_t t = pp.cyc;\n");
        for (int k = 0; k < 4; k++) {
            int r = d.rd[k];
            if (r == kNoReg) {
                continue;
            }
            int lw = bs.last_write[r];
            if (lw < 0 || bs.pair - lw < 4) {
                std::fprintf(out, "        t = std::max(t, pp.ready[%d]);\n", r);
            }
        }
        if (d.waits_q) {
            std::fprintf(out, "        if (pp.q_pending) t = std::max(t, pp.q_ready);\n");
        }
        if (d.waits_p) {
            std::fprintf(out, "        if (pp.p_pending) t = std::max(t, pp.p_ready);\n");
        }
        std::fprintf(out, "        pp.cyc = t;\n        retire(vu, pp);\n        UpperResult ur;\n");
        if (d.up.op != UOp::NOP) {
            std::fprintf(out, "        exec_upper_t<%d, %d>(vu, pp, 0x%08xu, Upper { static_cast<UOp>(%d), static_cast<Src>(%d), %d }, ur);\n",
                static_cast<int>(d.up.op), static_cast<int>(d.up.src), d.upper, static_cast<int>(d.up.op), static_cast<int>(d.up.src), d.up.bc);
        }
        std::fprintf(out, "        LowerResult lr;\n");
        if (d.ibit) {
            std::fprintf(out, "        { uint32_t iw = 0x%08xu; std::memcpy(&vu.i_reg, &iw, 4); }\n", d.lower);
        }
        else if (!lower_is_nop(d)) {
            std::fprintf(out, "        exec_lower(vu, pp, 0x%08xu, 0x%04xu, lr);\n", d.lower, pc);
        }
        std::fprintf(out, "        aot_tail(vu, pp, lr, ur, before, fl);\n");
        if (keep_branch) {
            std::fprintf(out, "        br = lr.branch;\n        tgt = lr.target;\n");
        }
        std::fprintf(out, "    }\n");
        // What this pair wrote, for later interlock skips in the run.
        note_lower_writes(bs, d);
        if (d.up.op != UOp::NOP) {
            if (upper_inline(d.up)) {
                int idx;
                bool fl;
                upper_target(d, &idx, &fl);
                bs.last_write[idx] = bs.pair;
            }
            else {
                bs.last_write[fd_of(d.upper)] = bs.pair;
                bs.last_write[ft_of(d.upper)] = bs.pair;
                bs.last_write[kAcc] = bs.pair;
            }
        }
        bs.pair++;
    };
    auto jump = [&](uint32_t t, const char* indent) {
        if (reach.count(t)) {
            std::fprintf(out, "%sgoto L_%04x;\n", indent, t);
        }
        else {
            std::fprintf(out, "%s{ fl.materialize(vu, pp); *exit_pc = 0x%04xu; return false; }\n", indent, t);
        }
    };
    BlockState bs;
    uint32_t prev = UINT32_MAX;
    for (uint32_t pc : reach) {
        const Decoded& d = decoded(vu, pc);
        if (targets.count(pc) || prev == UINT32_MAX || ((prev + 8) & mask) != pc) {
            bs = BlockState {};
        }
        // A delay slot (or E-bit slot) is emitted inline after its branch, but keeps a label
        // in case something jumps to it directly.
        std::fprintf(out, "L_%04x:\n", pc);
        uint32_t kind = d.ibit ? 0 : aot_branch_kind(d.lower);
        uint32_t next = (pc + 8) & mask;
        if (kind || d.ebit) {
            pair_code(pc, bs, kind != 0);
            BlockState slot = bs;
            if (kind) {
                std::fprintf(out, "    {\n        bool taken = br;\n        uint32_t to = tgt;\n");
                pair_code(next, slot, false);
                std::fprintf(out, "        if (taken) {\n");
                if (kind == 1) {
                    jump(aot_static_target(d.lower, pc, mask), "            ");
                }
                else {
                    std::fprintf(out, "            switch (to) {\n");
                    for (uint32_t t : jr_targets) {
                        std::fprintf(out, "            case 0x%04xu:\n", t & mask);
                        jump(t & mask, "                ");
                    }
                    std::fprintf(out, "            default: fl.materialize(vu, pp); *exit_pc = to; return false;\n            }\n");
                }
                std::fprintf(out, "        }\n");
                uint32_t after = (next + 8) & mask;
                jump(after, "        ");
                std::fprintf(out, "    }\n");
            }
            else { // E bit: its delay slot, then the end
                pair_code(next, slot, false);
                std::fprintf(out, "    fl.materialize(vu, pp);\n    *exit_pc = 0x%04xu;\n    return true;\n", (next + 8) & mask);
            }
        }
        else {
            // A delay slot whose branch precedes it was already emitted inline; reached here
            // only through its label, it falls through like any pair.
            pair_code(pc, bs, false);
            if (!reach.count(next)) {
                jump(next, "    ");
            }
        }
        prev = pc;
    }
    std::fprintf(out, "}\n\n");
    return true;
}
