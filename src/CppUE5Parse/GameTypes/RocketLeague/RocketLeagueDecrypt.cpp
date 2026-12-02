#include "CppUE5Parse/GameTypes/RocketLeague/RocketLeagueDecrypt.h"

#include <algorithm>
#include <array>
#include <vector>

#include "CppUE5Parse/Crypto/Decryptor.h"

namespace ue5parse {

namespace {

constexpr AesKey makeKey(std::array<std::uint8_t, 32> bytes) {
    AesKey key{};
    for (std::size_t i = 0; i < key.size(); i++)
        key[i] = static_cast<std::byte>(bytes[i]);
    return key;
}

//! CUE4Parse also downloads newer keys from the network; only the key built into the game is used here.
constexpr AesKey defaultKey = makeKey({0xC7, 0xDF, 0x6B, 0x13, 0x25, 0x2A, 0xCC, 0x71, 0x47, 0xBB, 0x51, 0xC9, 0x8A, 0xD7, 0xE3, 0x4B,
                                       0x7F, 0xE5, 0x00, 0xB7, 0x7F, 0xA5, 0xFA, 0xB2, 0x93, 0xE2, 0xF2, 0x4E, 0x6B, 0x17, 0xE7, 0x79});

//! The checksum bytes count up by one modulo 255.
bool hasValidChecksum(std::span<const std::byte> data, std::int64_t offset, std::int64_t size) {
    if (offset < 0 || static_cast<std::uint64_t>(offset) >= data.size())
        return false;
    std::int64_t end = std::min<std::int64_t>(offset + size, static_cast<std::int64_t>(data.size()));
    auto previous = static_cast<std::uint8_t>(data[static_cast<std::size_t>(offset)]);
    for (std::int64_t i = offset + 1; i < end; i++) {
        auto current = static_cast<std::uint8_t>(data[static_cast<std::size_t>(i)]);
        if (current != static_cast<std::uint8_t>((previous + 1) % 255))
            return false;
        previous = current;
    }
    return true;
}

}

Result<void> decryptRocketLeaguePackage(std::span<std::byte> data, std::int64_t checksumOffset, std::int64_t checksumSize) {
    if (data.size() % 16 != 0)
        return fail(ErrorCode::InvalidData, "decryptRocketLeaguePackage.size");
    std::vector<std::byte> decrypted(data.begin(), data.end());
    decryptAesEcb(defaultKey, decrypted);
    if (!hasValidChecksum(decrypted, checksumOffset, checksumSize - 16))
        return fail(ErrorCode::BadAesKey, "decryptRocketLeaguePackage.checksum");
    std::ranges::copy(decrypted, data.begin());
    return {};
}

}
