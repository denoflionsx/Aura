// MWCC places string literals in writable data, and the game writes into some of them
// (e.g. WORLD_MAN::RequestCCS patches the digit in "BG_A?.CCS"). Host compilers put
// literals in read-only memory, so at startup the executable's read-only data (not its
// code) is made writable.
#include <cstdint>
#include <cstdio>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

__attribute__((constructor(102))) static void make_rodata_writable()
{
    auto* base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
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

#else
#include <elf.h>
#include <link.h>
#include <sys/mman.h>
#include <unistd.h>

static int unprotect_main(dl_phdr_info* info, size_t, void*)
{
    // The first object is the executable itself.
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
    return 1; // stop after the executable
}

__attribute__((constructor(102))) static void make_rodata_writable()
{
    dl_iterate_phdr(unprotect_main, nullptr);
}
#endif
