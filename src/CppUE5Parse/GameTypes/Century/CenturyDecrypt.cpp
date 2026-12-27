#include "CppUE5Parse/GameTypes/Century/CenturyDecrypt.h"

#include <array>
#include <cstdint>

namespace ue5parse {

namespace {

//! High half: distance to the next key byte. Low half: distance from there to the byte that it decrypts.
constexpr std::array<std::uint8_t, 24> centurySteps = {
    0x53, 0x74, 0x62, 0x83, 0x72, 0x75, 0x61, 0xA3, 0x24, 0x35, 0x33, 0x44, 0x43, 0x36, 0x32, 0x64, 0x45, 0x58, 0x54, 0x67, 0x64, 0x59, 0x53, 0x87,
};
constexpr int centuryRounds = 10;

}

void decryptCenturyPwc(std::span<std::byte> block) {
    std::byte key{0};
    std::size_t position = block.size();
    for (int round = 0; round < centuryRounds; round++) {
        for (std::uint8_t step : centurySteps) {
            std::size_t toKey = step >> 4;
            std::size_t toTarget = step & 0xF;
            if (position < toKey)
                return;
            position -= toKey;
            key ^= block[position];
            if (position < toTarget)
                return;
            position -= toTarget;
            block[position] ^= key;
        }
    }
}

}
