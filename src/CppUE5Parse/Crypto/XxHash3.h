#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace ue5parse {

//! The 64-bit XXH3 hash for inputs of up to 240 bytes, which is all that the game ciphers hash.
std::uint64_t hashXxh3(std::span<const std::byte> input, std::uint64_t seed = 0);

}
