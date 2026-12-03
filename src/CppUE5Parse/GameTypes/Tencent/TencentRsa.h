#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "CppUE5Parse/Core/Result.h"

namespace ue5parse {

constexpr std::size_t tencentSha1Size = 20;
constexpr std::size_t tencentRsaSize = 256;

std::array<std::byte, tencentSha1Size> hashTencentSha1(std::span<const std::byte> input);
//! Tencent games decrypt a key block with the public exponent 65537 and a 2048-bit modulus, all in little-endian order, then remove the OAEP padding.
Result<std::vector<std::byte>> decryptTencentRsaOaep(std::span<const std::byte> encrypted, std::span<const std::uint8_t, tencentRsaSize> modulus);

}
