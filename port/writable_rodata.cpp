// MWCC places string literals in writable data, and the game writes into some of them
// (e.g. WORLD_MAN::RequestCCS patches the digit in "BG_A?.CCS"). Host compilers put
// literals in read-only memory, so at startup the read-only data (not the code) of the module
// holding the game is made writable: today the executable, which does it for itself here; a game
// library would call imoq_make_rodata_writable with an address of its own.
#include <cstdint>
#include <cstdio>

extern "C" void imoq_make_rodata_writable(const void* inside);

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// The read-only data sections of the module (exe or DLL) holding address inside.
extern "C" void imoq_make_rodata_writable(const void* inside)
{
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(inside), &module)) {
        std::fprintf(stderr, "[ps2] no module holds %p\n", inside);
        return;
    }
    auto* base = reinterpret_cast<uint8_t*>(module);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++) {
        DWORD c = sec->Characteristics;
        if ((c & IMAGE_SCN_MEM_READ) && !(c & IMAGE_SCN_MEM_WRITE) && !(c & IMAGE_SCN_MEM_EXECUTE)) {
            DWORD old;
            if (!VirtualProtect(base + sec->VirtualAddress, sec->Misc.VirtualSize, PAGE_READWRITE, &old)) {
                std::fprintf(stderr, "[ps2] could not make section %.8s writable\n", reinterpret_cast<const char*>(sec->Name));
            }
        }
    }
}

#elif defined(__EMSCRIPTEN__)
// The web build: wasm's linear memory has no read-only pages, so there's nothing to do.
extern "C" void imoq_make_rodata_writable(const void*)
{
}

#else
#include <elf.h>
#include <link.h>
#include <sys/mman.h>
#include <unistd.h>

namespace {

// For the loaded object whose segments hold *data (the address to find): its read-only data.
int unprotect(dl_phdr_info* info, size_t, void* data)
{
    uintptr_t want = reinterpret_cast<uintptr_t>(data);
    bool holds = false;
    for (int i = 0; i < info->dlpi_phnum && !holds; i++) {
        const ElfW(Phdr)& ph = info->dlpi_phdr[i];
        uintptr_t start = info->dlpi_addr + ph.p_vaddr;
        holds = ph.p_type == PT_LOAD && want >= start && want < start + ph.p_memsz;
    }
    if (!holds) {
        return 0; // the next object
    }
    uintptr_t page = static_cast<uintptr_t>(sysconf(_SC_PAGESIZE));
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr)& ph = info->dlpi_phdr[i];
        if (ph.p_type == PT_LOAD && (ph.p_flags & PF_R) && !(ph.p_flags & PF_X) && !(ph.p_flags & PF_W)) {
            uintptr_t start = (info->dlpi_addr + ph.p_vaddr) & ~(page - 1);
            uintptr_t end = (info->dlpi_addr + ph.p_vaddr + ph.p_memsz + page - 1) & ~(page - 1);
            if (mprotect(reinterpret_cast<void*>(start), end - start, PROT_READ | PROT_WRITE) != 0) {
                std::fprintf(stderr, "[ps2] could not make read-only data writable\n");
            }
        }
    }
    return 1; // done
}

} // namespace

extern "C" void imoq_make_rodata_writable(const void* inside)
{
    dl_iterate_phdr(unprotect, const_cast<void*>(inside));
}
#endif

// The executable's own, before anything runs.
__attribute__((constructor(102))) static void make_rodata_writable()
{
    imoq_make_rodata_writable(reinterpret_cast<const void*>(&make_rodata_writable));
}
