// The retail executable by symbol (the decomp's tools/assets/executable.py): its loaded segments,
// its symbol table (in table order, by name: the first of a name), its data objects (in address
// order). A 32-bit little-endian ELF, as the disc's SLUS_202.67 is.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace assets {

struct ElfSymbol {
    std::string name;
    uint32_t value = 0, size = 0;
    uint8_t type = 0; // STT_*: 1 object
};

class Elf {
public:
    bool load(std::vector<uint8_t> image); // false if it isn't one
    // `size` bytes at a loaded address (clamped to its segment, as Python's slice); throws when the
    // address isn't in one.
    std::vector<uint8_t> read(uint32_t address, uint32_t size) const;
    const ElfSymbol& symbol(const std::string& name) const; // (throws when missing)
    std::vector<uint8_t> symbol_bytes(const std::string& name) const;
    std::string string(uint32_t address, uint32_t size = 64) const; // Latin-1, up to its NUL
    const std::vector<ElfSymbol>& symbols() const { return m_symbols; }
    const std::vector<ElfSymbol>& objects() const { return m_objects; }

private:
    struct Segment {
        uint32_t vaddr, offset, size;
    };
    std::vector<uint8_t> m_image;
    std::vector<Segment> m_segments;
    std::vector<ElfSymbol> m_symbols, m_objects;
    std::map<std::string, size_t> m_by_name;
};

// Memory (executable.Memory): the executable, or an overlay image (DATA/*.PRG, loaded at 0x400800)
// where its addresses fall.
struct ElfMemory {
    const Elf& elf;
    std::vector<uint8_t> image;
    std::vector<uint8_t> read(uint32_t address, uint32_t size) const;
    std::string string(uint32_t address) const; // the bytes up to the NUL within 512
};

// SHA-1 of bytes, as hex (the tools compare payloads by it).
std::string sha1_hex(const uint8_t* data, size_t size);

} // namespace assets
