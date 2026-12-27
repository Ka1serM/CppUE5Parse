#include "CppUE5Parse/Crypto/Blake2b.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>

namespace ue5parse {

namespace {

constexpr std::size_t blockSize = 128;
constexpr std::size_t digestSize = 32;
constexpr std::size_t roundCount = 12;

using Words = std::array<std::uint64_t, 8>;
using Message = std::array<std::uint64_t, 16>;

constexpr Words initialValues = {0x6A09E667F3BCC908, 0xBB67AE8584CAA73B, 0x3C6EF372FE94F82B, 0xA54FF53A5F1D36F1,
                                 0x510E527FADE682D1, 0x9B05688C2B3E6C1F, 0x1F83D9ABFB41BD6B, 0x5BE0CD19137E2179};

constexpr std::array<std::array<std::uint8_t, 16>, 10> schedules = {{
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
    {14, 10, 4, 8, 9, 15, 13, 6, 1, 12, 0, 2, 11, 7, 5, 3},
    {11, 8, 12, 0, 5, 2, 15, 13, 10, 14, 3, 6, 7, 1, 9, 4},
    {7, 9, 3, 1, 13, 12, 11, 14, 2, 6, 5, 10, 4, 0, 15, 8},
    {9, 0, 5, 7, 2, 4, 10, 15, 14, 1, 11, 12, 6, 8, 3, 13},
    {2, 12, 6, 10, 0, 11, 8, 3, 4, 13, 7, 5, 15, 14, 1, 9},
    {12, 5, 1, 15, 14, 13, 4, 10, 0, 7, 6, 3, 9, 2, 8, 11},
    {13, 11, 7, 14, 12, 1, 3, 9, 5, 0, 15, 4, 8, 6, 2, 10},
    {6, 15, 14, 9, 11, 3, 0, 8, 12, 2, 13, 7, 1, 4, 10, 5},
    {10, 2, 8, 4, 7, 6, 1, 5, 15, 11, 9, 14, 3, 12, 13, 0},
}};

void mix(Message& v, std::size_t a, std::size_t b, std::size_t c, std::size_t d, std::uint64_t x, std::uint64_t y) {
    v[a] += v[b] + x;
    v[d] = std::rotr(v[d] ^ v[a], 32);
    v[c] += v[d];
    v[b] = std::rotr(v[b] ^ v[c], 24);
    v[a] += v[b] + y;
    v[d] = std::rotr(v[d] ^ v[a], 16);
    v[c] += v[d];
    v[b] = std::rotr(v[b] ^ v[c], 63);
}

void compress(Words& state, const Message& m, std::uint64_t byteCount, bool last) {
    Message v;
    std::ranges::copy(state, v.begin());
    std::ranges::copy(initialValues, v.begin() + 8);
    v[12] ^= byteCount;
    if (last)
        v[14] = ~v[14];
    for (std::size_t round = 0; round < roundCount; round++) {
        const auto& s = schedules[round % schedules.size()];
        mix(v, 0, 4, 8, 12, m[s[0]], m[s[1]]);
        mix(v, 1, 5, 9, 13, m[s[2]], m[s[3]]);
        mix(v, 2, 6, 10, 14, m[s[4]], m[s[5]]);
        mix(v, 3, 7, 11, 15, m[s[6]], m[s[7]]);
        mix(v, 0, 5, 10, 15, m[s[8]], m[s[9]]);
        mix(v, 1, 6, 11, 12, m[s[10]], m[s[11]]);
        mix(v, 2, 7, 8, 13, m[s[12]], m[s[13]]);
        mix(v, 3, 4, 9, 14, m[s[14]], m[s[15]]);
    }
    for (std::size_t i = 0; i < state.size(); i++)
        state[i] ^= v[i] ^ v[i + 8];
}

}

std::array<std::byte, 32> hashBlake2b256(std::span<const std::byte> data) {
    Words state = initialValues;
    state[0] ^= 0x01010000 ^ digestSize;
    std::uint64_t byteCount = 0;
    Message message;
    while (data.size() > blockSize) {
        std::memcpy(message.data(), data.data(), blockSize);
        byteCount += blockSize;
        compress(state, message, byteCount, false);
        data = data.subspan(blockSize);
    }
    message = {};
    std::ranges::copy(data, std::as_writable_bytes(std::span(message)).begin());
    compress(state, message, byteCount + data.size(), true);
    std::array<std::byte, digestSize> digest;
    std::memcpy(digest.data(), state.data(), digest.size());
    return digest;
}

}
