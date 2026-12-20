// SHA-256, for what's downloaded and for knowing a mod's files.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace host {

class Sha256 {
public:
    void add(const void* data, size_t n);
    std::string hex(); // (the end: nothing is added after)

private:
    void block(const uint8_t* b);
    uint32_t m_h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    uint8_t m_left[64];
    size_t m_n = 0;
    uint64_t m_size = 0;
};

// A file's bytes added; false when it doesn't read.
bool sha256_add_file(Sha256* to, const std::filesystem::path& file);

} // namespace host
