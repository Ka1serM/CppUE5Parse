#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ue5parse {

using ChaChaState = std::array<std::uint32_t, 16>;
using ChaChaBlock = std::array<std::byte, 64>;

void permuteChaCha(ChaChaState& state, std::uint32_t rounds);
void makeChaChaBlock(const ChaChaState& state, std::uint32_t rounds, ChaChaBlock& block);

class XChaCha20 {
public:
    XChaCha20(std::span<const std::byte, 32> key, std::span<const std::byte, 24> nonce);

    void apply(std::uint64_t offset, std::span<std::byte> data) const;

private:
    ChaChaState state;
};

}
