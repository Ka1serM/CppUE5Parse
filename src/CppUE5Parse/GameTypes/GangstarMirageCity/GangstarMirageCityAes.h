#pragma once

#include <array>
#include <cstddef>
#include <span>

namespace ue5parse {

//! Gangstar Mirage City XORs its pak footer and its decrypted indexes with a fixed 16-byte key.
inline void xorGangstarMirageCity(std::span<std::byte> data) {
    constexpr std::array<unsigned char, 16> key = {0xC7, 0x3A, 0x8B, 0x5D, 0x1F, 0x9E, 0x4C, 0x2D, 0xA6, 0xB3, 0xD8, 0xE1, 0x3F, 0x7C, 0x2B, 0x9A};
    for (std::size_t i = 0; i < data.size(); i++)
        data[i] ^= static_cast<std::byte>(key[i % key.size()]);
}

}
