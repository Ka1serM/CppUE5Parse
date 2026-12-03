#include "CppUE5Parse/GameTypes/MonsterHunterOutlanders/MonsterHunterOutlandersAes.h"

#include <array>
#include <cstdint>

namespace ue5parse {

namespace {

constexpr std::array<std::uint8_t, 16> roundKeysXor = {0xA7, 0x31, 0xD9, 0x56, 0x02, 0xCE, 0x84, 0x6B, 0xF0, 0x19, 0xAD, 0x43, 0x95, 0xE2, 0x78, 0xBC};

}

//! Monster Hunter Outlanders XORs the stored data with a mask from both key halves before plain AES.
void decryptMonsterHunterOutlanders(std::span<std::byte> data, const AesKey& key) {
    std::array<std::byte, 16> mask{};
    for (std::size_t i = 0; i < mask.size(); i++) {
        auto folded = static_cast<std::uint8_t>(static_cast<std::uint8_t>(key[i]) ^ roundKeysXor[i]);
        mask[i] = static_cast<std::byte>(static_cast<std::uint8_t>(folded + static_cast<std::uint8_t>(key[i + mask.size()])));
    }
    for (std::size_t i = 0; i < data.size(); i++)
        data[i] ^= mask[i % mask.size()];
    decryptAesEcb(key, data);
}

}
