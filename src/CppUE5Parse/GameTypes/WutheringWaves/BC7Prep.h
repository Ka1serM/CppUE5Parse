#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "CppUE5Parse/Core/Result.h"

namespace ue5parse {

//! Oodle Texture BC7Prep reorders the bits of BC7 blocks by mode so they compress better; the per-mode block counts and flags come from the mip header.
inline constexpr std::size_t bc7PrepModeCount = 10;

Result<std::vector<std::byte>> decodeBC7Prep(std::span<const std::byte> payload, const std::array<std::int32_t, bc7PrepModeCount>& modeCounts, std::uint32_t flags);

}
