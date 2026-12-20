#include "host/sha256.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <vector>

namespace host {

void Sha256::block(const uint8_t* b)
{
    static const uint32_t K[64] = { 0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
        0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
        0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138,
        0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624,
        0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f,
        0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
    auto rotr = [](uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
    uint32_t w[64];
    for (int t = 0; t < 16; t++) {
        w[t] = (uint32_t)b[t * 4] << 24 | (uint32_t)b[t * 4 + 1] << 16 | (uint32_t)b[t * 4 + 2] << 8 | b[t * 4 + 3];
    }
    for (int t = 16; t < 64; t++) {
        uint32_t s0 = rotr(w[t - 15], 7) ^ rotr(w[t - 15], 18) ^ (w[t - 15] >> 3), s1 = rotr(w[t - 2], 17) ^ rotr(w[t - 2], 19) ^ (w[t - 2] >> 10);
        w[t] = w[t - 16] + s0 + w[t - 7] + s1;
    }
    uint32_t v[8];
    std::memcpy(v, m_h, sizeof v);
    for (int t = 0; t < 64; t++) {
        uint32_t s1 = rotr(v[4], 6) ^ rotr(v[4], 11) ^ rotr(v[4], 25), ch = (v[4] & v[5]) ^ (~v[4] & v[6]);
        uint32_t t1 = v[7] + s1 + ch + K[t] + w[t];
        uint32_t s0 = rotr(v[0], 2) ^ rotr(v[0], 13) ^ rotr(v[0], 22), maj = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
        std::memmove(v + 1, v, 7 * sizeof v[0]);
        v[4] += t1;
        v[0] = t1 + s0 + maj;
    }
    for (int k = 0; k < 8; k++) {
        m_h[k] += v[k];
    }
}

void Sha256::add(const void* data, size_t n)
{
    const uint8_t* p = static_cast<const uint8_t*>(data);
    m_size += n;
    while (n) {
        if (!m_n && n >= 64) {
            block(p);
            p += 64;
            n -= 64;
            continue;
        }
        size_t take = std::min(n, sizeof m_left - m_n);
        std::memcpy(m_left + m_n, p, take);
        m_n += take;
        p += take;
        n -= take;
        if (m_n == 64) {
            block(m_left);
            m_n = 0;
        }
    }
}

std::string Sha256::hex()
{
    const uint64_t bits = m_size * 8;
    const uint8_t one = 0x80, zero = 0;
    add(&one, 1);
    while (m_n != 56) {
        add(&zero, 1);
    }
    uint8_t len[8];
    for (int k = 0; k < 8; k++) {
        len[k] = static_cast<uint8_t>(bits >> (56 - k * 8));
    }
    add(len, 8);
    static const char digits[] = "0123456789abcdef";
    std::string out;
    for (uint32_t h : m_h) {
        for (int k = 28; k >= 0; k -= 4) {
            out += digits[h >> k & 15];
        }
    }
    return out;
}

bool sha256_add_file(Sha256* to, const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    std::vector<char> buffer(1 << 16);
    while (in) {
        in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        to->add(buffer.data(), static_cast<size_t>(in.gcount()));
    }
    return in.eof();
}

} // namespace host
