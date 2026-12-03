#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace ue5parse {

inline constexpr std::size_t mogKeyCount = 256;
//! Each entry is a 32-byte AES key and a flag; a key whose flag is not 1 is all zeros.
inline constexpr std::size_t mogKeyEntrySize = 33;

extern const std::array<std::uint8_t, mogKeyCount * mogKeyEntrySize> mogKeyPool;

}
