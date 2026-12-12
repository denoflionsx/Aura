#include "assets/elf.h"

#include <cstddef>
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace assets {

namespace {

uint16_t r16(const std::vector<uint8_t>& d, size_t at)
{
    if (at + 2 > d.size()) {
        throw std::runtime_error("ELF: read past the end");
    }
    return static_cast<uint16_t>(d[at] | d[at + 1] << 8);
}

uint32_t r32(const std::vector<uint8_t>& d, size_t at)
{
    if (at + 4 > d.size()) {
        throw std::runtime_error("ELF: read past the end");
    }
    return static_cast<uint32_t>(d[at] | d[at + 1] << 8 | d[at + 2] << 16 | static_cast<uint32_t>(d[at + 3]) << 24);
}

} // namespace

bool Elf::load(std::vector<uint8_t> image)
{
    m_image = std::move(image);
    const auto& d = m_image;
    if (d.size() < 52 || std::memcmp(d.data(), "\x7f" "ELF", 4) != 0 || d[4] != 1 || d[5] != 1) {
        return false;
    }
    uint32_t phoff = r32(d, 28), shoff = r32(d, 32);
    uint16_t phentsize = r16(d, 42), phnum = r16(d, 44), shentsize = r16(d, 46), shnum = r16(d, 48), shstrndx = r16(d, 50);
    for (unsigned i = 0; i < phnum; i++) {
        size_t p = phoff + static_cast<size_t>(i) * phentsize;
        if (r32(d, p) == 1) { // PT_LOAD
            m_segments.push_back({ r32(d, p + 8), r32(d, p + 4), r32(d, p + 16) });
        }
    }
    struct Section {
        uint32_t name, type, offset, size, link, entsize;
    };
    std::vector<Section> sections;
    for (unsigned i = 0; i < shnum; i++) {
        size_t s = shoff + static_cast<size_t>(i) * shentsize;
        sections.push_back({ r32(d, s), r32(d, s + 4), r32(d, s + 16), r32(d, s + 20), r32(d, s + 24), r32(d, s + 36) });
    }
    auto section_name = [&](const Section& s) {
        const Section& strtab = sections.at(shstrndx);
        size_t at = strtab.offset + s.name;
        std::string n;
        while (at < d.size() && d[at]) {
            n += static_cast<char>(d[at++]);
        }
        return n;
    };
    for (const Section& s : sections) {
        if (section_name(s) != ".symtab") {
            continue;
        }
        const Section& strtab = sections.at(s.link);
        size_t entsize = s.entsize ? s.entsize : 16;
        for (size_t at = s.offset; at + entsize <= static_cast<size_t>(s.offset) + s.size; at += entsize) {
            ElfSymbol sym;
            size_t n = strtab.offset + r32(d, at);
            while (n < d.size() && d[n]) {
                sym.name += static_cast<char>(d[n++]);
            }
            sym.value = r32(d, at + 4);
            sym.size = r32(d, at + 8);
            sym.type = d.at(at + 12) & 15;
            m_symbols.push_back(sym);
        }
    }
    for (size_t i = m_symbols.size(); i-- > 0;) {
        m_by_name[m_symbols[i].name] = i; // (the first of a name wins: built from the end)
    }
    for (const ElfSymbol& s : m_symbols) {
        if (s.type == 1) {
            m_objects.push_back(s);
        }
    }
    std::stable_sort(m_objects.begin(), m_objects.end(), [](const ElfSymbol& a, const ElfSymbol& b) { return a.value < b.value; });
    return true;
}

std::vector<uint8_t> Elf::read(uint32_t address, uint32_t size) const
{
    for (const Segment& s : m_segments) {
        if (address >= s.vaddr && address < s.vaddr + s.size) {
            size_t from = s.offset + (address - s.vaddr);
            size_t to = std::min<size_t>(from + size, static_cast<size_t>(s.offset) + s.size);
            to = std::min(to, m_image.size());
            return std::vector<uint8_t>(m_image.begin() + static_cast<std::ptrdiff_t>(from), m_image.begin() + static_cast<std::ptrdiff_t>(to));
        }
    }
    throw std::runtime_error("address not in a loaded segment");
}

const ElfSymbol& Elf::symbol(const std::string& name) const
{
    auto it = m_by_name.find(name);
    if (it == m_by_name.end()) {
        throw std::runtime_error("no symbol " + name);
    }
    return m_symbols[it->second];
}

std::vector<uint8_t> Elf::symbol_bytes(const std::string& name) const
{
    const ElfSymbol& s = symbol(name);
    return read(s.value, s.size);
}

std::string Elf::string(uint32_t address, uint32_t size) const
{
    std::vector<uint8_t> b = read(address, size);
    size_t z = std::find(b.begin(), b.end(), 0) - b.begin();
    return std::string(b.begin(), b.begin() + static_cast<std::ptrdiff_t>(z));
}

std::vector<uint8_t> ElfMemory::read(uint32_t address, uint32_t size) const
{
    constexpr uint32_t base = 0x400800;
    if (image.empty() || address < base || address >= base + image.size()) {
        return elf.read(address, size);
    }
    size_t from = address - base;
    return std::vector<uint8_t>(image.begin() + static_cast<std::ptrdiff_t>(from), image.begin() + static_cast<std::ptrdiff_t>(std::min(image.size(), from + size)));
}

std::string ElfMemory::string(uint32_t address) const
{
    std::vector<uint8_t> b = read(address, 512);
    size_t z = std::find(b.begin(), b.end(), 0) - b.begin();
    return std::string(b.begin(), b.begin() + static_cast<std::ptrdiff_t>(z));
}

std::string sha1_hex(const uint8_t* data, size_t size)
{
    uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    auto rol = [](uint32_t x, int n) { return (x << n) | (x >> (32 - n)); };
    auto block = [&](const uint8_t* p) {
        uint32_t w[80];
        for (int i = 0; i < 16; i++) {
            w[i] = static_cast<uint32_t>(p[i * 4]) << 24 | p[i * 4 + 1] << 16 | p[i * 4 + 2] << 8 | p[i * 4 + 3];
        }
        for (int i = 16; i < 80; i++) {
            w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20) {
                f = (b & c) | (~b & d);
                k = 0x5A827999;
            }
            else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1;
            }
            else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDC;
            }
            else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6;
            }
            uint32_t t = rol(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rol(b, 30);
            b = a;
            a = t;
        }
        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += d;
        h[4] += e;
    };
    size_t full = size / 64;
    for (size_t i = 0; i < full; i++) {
        block(data + i * 64);
    }
    uint8_t tail[128] = {};
    size_t rest = size - full * 64;
    std::memcpy(tail, data + full * 64, rest);
    tail[rest] = 0x80;
    size_t len = rest + 1 + 8 <= 64 ? 64 : 128;
    uint64_t bits = static_cast<uint64_t>(size) * 8;
    for (int i = 0; i < 8; i++) {
        tail[len - 1 - i] = static_cast<uint8_t>(bits >> (8 * i));
    }
    block(tail);
    if (len == 128) {
        block(tail + 64);
    }
    static const char* hx = "0123456789abcdef";
    std::string out;
    for (uint32_t v : h) {
        for (int i = 7; i >= 0; i--) {
            out += hx[(v >> (4 * i)) & 15];
        }
    }
    return out;
}

} // namespace assets
