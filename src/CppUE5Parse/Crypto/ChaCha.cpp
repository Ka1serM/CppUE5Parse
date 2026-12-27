#include "CppUE5Parse/Crypto/ChaCha.h"

#include <algorithm>
#include <bit>
#include <cstring>

namespace ue5parse {

namespace {

constexpr std::uint32_t roundCount = 20;

void quarterRound(ChaChaState& x, std::size_t a, std::size_t b, std::size_t c, std::size_t d) {
    x[a] += x[b];
    x[d] = std::rotl(x[d] ^ x[a], 16);
    x[c] += x[d];
    x[b] = std::rotl(x[b] ^ x[c], 12);
    x[a] += x[b];
    x[d] = std::rotl(x[d] ^ x[a], 8);
    x[c] += x[d];
    x[b] = std::rotl(x[b] ^ x[c], 7);
}

}

void permuteChaCha(ChaChaState& state, std::uint32_t rounds) {
    for (std::uint32_t i = 0; i < rounds; i += 2) {
        quarterRound(state, 0, 4, 8, 12);
        quarterRound(state, 1, 5, 9, 13);
        quarterRound(state, 2, 6, 10, 14);
        quarterRound(state, 3, 7, 11, 15);
        quarterRound(state, 0, 5, 10, 15);
        quarterRound(state, 1, 6, 11, 12);
        quarterRound(state, 2, 7, 8, 13);
        quarterRound(state, 3, 4, 9, 14);
    }
}

void makeChaChaBlock(const ChaChaState& state, std::uint32_t rounds, ChaChaBlock& block) {
    ChaChaState working = state;
    permuteChaCha(working, rounds);
    for (std::size_t i = 0; i < working.size(); i++)
        working[i] += state[i];
    std::memcpy(block.data(), working.data(), block.size());
}

XChaCha20::XChaCha20(std::span<const std::byte, 32> key, std::span<const std::byte, 24> nonce) : state{0x61707865, 0x3320646E, 0x79622D32, 0x6B206574} {
    ChaChaState derived = state;
    std::memcpy(&derived[4], key.data(), key.size());
    std::memcpy(&derived[12], nonce.data(), 16);
    permuteChaCha(derived, roundCount);
    std::copy_n(derived.begin(), 4, state.begin() + 4);
    std::copy_n(derived.begin() + 12, 4, state.begin() + 8);
    std::memcpy(&state[14], nonce.data() + 16, 8);
}

void XChaCha20::apply(std::uint64_t offset, std::span<std::byte> data) const {
    ChaChaState current = state;
    ChaChaBlock block;
    std::size_t skipped = offset % block.size();
    for (std::uint64_t counter = offset / block.size(); !data.empty(); counter++) {
        current[12] = static_cast<std::uint32_t>(counter);
        current[13] = static_cast<std::uint32_t>(counter >> 32);
        makeChaChaBlock(current, roundCount, block);
        const std::size_t size = std::min(block.size() - skipped, data.size());
        for (std::size_t i = 0; i < size; i++)
            data[i] ^= block[skipped + i];
        data = data.subspan(size);
        skipped = 0;
    }
}

}
