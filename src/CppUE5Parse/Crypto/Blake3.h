#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ue5parse {

std::array<std::uint8_t, 32> hashBlake3(std::span<const std::byte> input);
//! The BLAKE3 compression function with its full 64-byte output, which Theia uses as a key stream.
std::array<std::uint32_t, 16> compressBlake3(std::span<const std::uint32_t, 8> chaining, std::span<const std::uint32_t, 16> block, std::uint64_t counter,
                                             std::uint32_t length, std::uint32_t flags);

}
