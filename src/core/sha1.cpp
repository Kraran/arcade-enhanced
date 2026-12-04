#include "sha1.h"

#include <array>
#include <cstdio>
#include <vector>

namespace ae {

namespace {

uint32_t rol(uint32_t v, int n) { return (v << n) | (v >> (32 - n)); }

void process_block(const uint8_t* p, std::array<uint32_t, 5>& hs) {
    uint32_t w[80];
    for (int i = 0; i < 16; ++i)
        w[i] = uint32_t(p[i * 4]) << 24 | uint32_t(p[i * 4 + 1]) << 16 |
               uint32_t(p[i * 4 + 2]) << 8 | uint32_t(p[i * 4 + 3]);
    for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

    uint32_t a = hs[0], b = hs[1], c = hs[2], d = hs[3], e = hs[4];
    for (int i = 0; i < 80; ++i) {
        uint32_t f, k;
        if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
        else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
        else { f = b ^ c ^ d; k = 0xCA62C1D6; }
        uint32_t t = rol(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    hs[0] += a; hs[1] += b; hs[2] += c; hs[3] += d; hs[4] += e;
}

} // namespace

std::string sha1_hex(const uint8_t* data, size_t size) {
    std::array<uint32_t, 5> hs = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};

    size_t full = size / 64 * 64;
    for (size_t i = 0; i < full; i += 64) process_block(data + i, hs);

    std::vector<uint8_t> tail(data + full, data + size);
    tail.push_back(0x80);
    while (tail.size() % 64 != 56) tail.push_back(0);
    uint64_t bits = uint64_t(size) * 8;
    for (int i = 7; i >= 0; --i) tail.push_back(uint8_t(bits >> (i * 8)));
    for (size_t i = 0; i < tail.size(); i += 64) process_block(tail.data() + i, hs);

    char out[41];
    for (int i = 0; i < 5; ++i) std::snprintf(out + i * 8, 9, "%08x", hs[i]);
    return std::string(out, 40);
}

} // namespace ae
