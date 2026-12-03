#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace ue5parse {

//! Game for Peace XORs ini files that start with a known value; the plain file starts with an eight byte header that CUE4Parse drops.
void decryptGameForPeaceIni(std::vector<std::byte>& file);
//! The size of the ini file after decryptGameForPeaceIni, from its first eight bytes.
std::uint64_t getGameForPeaceIniSize(std::span<const std::byte, 8> start, std::uint64_t size);

}
