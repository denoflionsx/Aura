// No VU recompiler (included by vu.cpp in place of vu_jit.inc and vu_aot.inc where there is no
// x86-64 emitter: arm64). VU programs the native executors (render_native.cpp) don't cover run
// interpreted; the ahead-of-time programs go with the recompiler (they hand over to it).

struct JitBlock {
    uint32_t npairs = 0;
};

bool jit_enabled()
{
    return false;
}

JitBlock* jit_block(Vu&, uint32_t)
{
    return nullptr;
}

void jit_run(Vu&, Pipe&, RunState&, JitBlock&)
{
}

struct JitMapEntry {
    const void* code;
    uint32_t pc;
    int stage;
};
std::vector<JitMapEntry> g_jit_map;

using AotFn = bool (*)(Vu& vu, Pipe& pp, uint32_t* exit_pc);

bool aot_enabled()
{
    return false;
}

AotFn aot_lookup(Vu&, uint32_t)
{
    return nullptr;
}

bool aot_generate(Vu&, uint32_t, const std::vector<uint32_t>&, const char*, std::FILE*)
{
    return false; // (tools/vu_bench --aot-gen: an x86-64 build's)
}
