#include "CppUE5Parse/GameTypes/ChasingKaleidoRIDER/CKREncryption.h"

#include <array>
#include <bit>
#include <cstring>

namespace ue5parse {

namespace {

constexpr std::size_t chachaBlockSize = 64;
constexpr int chachaRounds = 12;

void quarterRound(std::array<std::uint32_t, 16>& x, int a, int b, int c, int d) {
    x[a] += x[b];
    x[d] = std::rotl(x[d] ^ x[a], 16);
    x[c] += x[d];
    x[b] = std::rotl(x[b] ^ x[c], 12);
    x[a] += x[b];
    x[d] = std::rotl(x[d] ^ x[a], 8);
    x[c] += x[d];
    x[b] = std::rotl(x[b] ^ x[c], 7);
}

std::array<std::byte, chachaBlockSize> makeKeyStream(const std::array<std::uint32_t, 16>& state) {
    std::array<std::uint32_t, 16> x = state;
    for (int round = 0; round < chachaRounds; round += 2) {
        quarterRound(x, 0, 4, 8, 12);
        quarterRound(x, 1, 5, 9, 13);
        quarterRound(x, 2, 6, 10, 14);
        quarterRound(x, 3, 7, 11, 15);
        quarterRound(x, 0, 5, 10, 15);
        quarterRound(x, 1, 6, 11, 12);
        quarterRound(x, 2, 7, 8, 13);
        quarterRound(x, 3, 4, 9, 14);
    }
    std::array<std::byte, chachaBlockSize> stream{};
    for (std::size_t i = 0; i < x.size(); i++) {
        std::uint32_t word = x[i] + state[i];
        std::memcpy(stream.data() + i * 4, &word, 4);
    }
    return stream;
}

}

void decryptChasingKaleidoRider(std::span<std::byte> data, const AesKey& key, std::uint64_t streamStart, std::uint64_t streamOffset) {
    std::array<std::uint32_t, 16> state{0x61707865, 0x3320646E, 0x79622D32, 0x6B206574};
    std::memcpy(state.data() + 4, key.data(), key.size());
    state[14] = static_cast<std::uint32_t>(streamStart);
    state[15] = static_cast<std::uint32_t>(streamStart >> 32);
    std::uint64_t position = streamOffset;
    for (std::size_t offset = 0; offset < data.size();) {
        std::uint64_t counter = position / chachaBlockSize;
        std::size_t skip = static_cast<std::size_t>(position % chachaBlockSize);
        state[12] = static_cast<std::uint32_t>(counter);
        state[13] = static_cast<std::uint32_t>(counter >> 32);
        std::array<std::byte, chachaBlockSize> stream = makeKeyStream(state);
        std::size_t count = std::min(chachaBlockSize - skip, data.size() - offset);
        for (std::size_t i = 0; i < count; i++)
            data[offset + i] ^= stream[skip + i];
        offset += count;
        position += count;
    }
}

}
