#include "CppUE5Parse/GameTypes/MarvelRivals/MarvelRivalsAes.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "CppUE5Parse/Crypto/Blake3.h"

namespace ue5parse {

namespace {

void reverseWords(std::span<std::byte> data) {
    for (std::size_t offset = 0; offset + 4 <= data.size(); offset += 4)
        std::ranges::reverse(data.subspan(offset, 4));
}

}

//! The reference rijndael.c code in the game loads and stores each 32-bit word in little-endian order.
void decryptMarvelRivals(std::span<std::byte> data, const AesKey& key) {
    AesKey swapped = key;
    reverseWords(swapped);
    reverseWords(data);
    decryptAesEcb(swapped, data);
    reverseWords(data);
}

std::uint32_t getNetEaseEncryptedSize(std::span<const std::byte> value) {
    std::vector<std::byte> seeded = {std::byte{0x11}, std::byte{0x22}, std::byte{0x33}, std::byte{0x44}};
    seeded.insert(seeded.end(), value.begin(), value.end());
    std::array<std::uint8_t, 32> hash = hashBlake3(seeded);
    std::uint64_t first = 0;
    std::memcpy(&first, hash.data(), sizeof(first));
    return static_cast<std::uint32_t>((63 * (first % 0x3D) + 319) & ~std::uint64_t{0x3F});
}

std::uint32_t getNetEaseEncryptedSize(std::string_view path) {
    std::string lower(path);
    std::ranges::transform(lower, lower.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return getNetEaseEncryptedSize(std::as_bytes(std::span(lower)));
}

}
