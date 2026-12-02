#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "CppUE5Parse/Core/Result.h"
#include "CppUE5Parse/Crypto/Decryptor.h"

namespace ue5parse {

enum class ArenaBreakoutInfiniteFile : std::uint8_t { Other, Ini, Lua, Package };

//! Arena Breakout Infinite decrypts its pak indexes with SM4 and the user key, Arena Breakout Mobile with SM4 and a fixed key; both XOR the file data with 0x93.
void decryptArenaBreakoutInfinite(std::span<std::byte> data, const AesKey& key, bool isIndex, bool mobile);
ArenaBreakoutInfiniteFile getArenaBreakoutInfiniteFile(std::string_view path);
//! The size of the package summary that the game encrypts, read from the first eight bytes of the file.
std::size_t getArenaBreakoutInfiniteSummarySize(std::span<const std::byte, 8> start);
Result<void> decryptArenaBreakoutInfinitePackage(std::span<std::byte> file);
//! The size of an ini file after decryption, read from its first eight bytes.
std::uint64_t getArenaBreakoutInfiniteIniSize(std::span<const std::byte, 8> start, std::uint64_t storedSize);
Result<std::vector<std::byte>> decryptArenaBreakoutInfiniteIni(std::span<const std::byte> file, bool mobile);
Result<void> decryptArenaBreakoutInfiniteLua(std::span<std::byte> file, bool mobile);

struct ArenaBreakoutMobileIndexInfo {
    std::int64_t offset = 0;
    std::int64_t size = 0;
};

//! The Chinese Arena Breakout Mobile encrypts the index offset and size in its pak footer; the low byte of the magic picks the key.
Result<ArenaBreakoutMobileIndexInfo> decryptArenaBreakoutMobileIndexInfo(std::span<const std::byte, 16> stored, std::uint8_t tag);
//! Arena Breakout Infinite from season 7 masks the index offset and size in its pak footer.
std::int64_t decodeArenaBreakoutInfiniteIndexInfo(std::uint64_t encoded, std::uint64_t finalXor);

}
