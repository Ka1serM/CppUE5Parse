#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ue5parse::Sm4 {

using Sbox = std::array<std::uint8_t, 256>;
using RoundKeys = std::array<std::uint32_t, 32>;

constexpr std::array<std::uint32_t, 4> familyKey = {0xA3B1BAC6, 0x56AA3350, 0x677D9197, 0xB27022DC};

constexpr std::array<std::uint32_t, 32> makeConstantKey() {
    std::array<std::uint32_t, 32> constants{};
    for (std::uint32_t i = 0; i < 32; i++)
        for (std::uint32_t j = 0; j < 4; j++)
            constants[i] = (constants[i] << 8) | (((i * 4 + j) * 7) & 0xFF);
    return constants;
}

constexpr std::array<std::uint32_t, 32> constantKey = makeConstantKey();

RoundKeys expandKey(std::span<const std::byte, 16> key, const Sbox& sbox, const std::array<std::uint32_t, 4>& familyKey,
                    std::span<const std::uint32_t, 32> constantKey);
void decrypt(std::span<std::byte> data, const RoundKeys& roundKeys, const Sbox& sbox);

}
