#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "CppUE5Parse/Core/Result.h"
#include "CppUE5Parse/Crypto/Decryptor.h"

namespace ue5parse {

//! Roco Kingdom World picks the algorithm and the key of each pak entry from a table of 46 strategies; strategy 0 is AES with the user key.
Result<void> decryptRocoKingdomWorld(std::span<std::byte> data, std::uint8_t strategy, const AesKey& userKey, std::string_view fileName, bool chunked);

struct RocoKingdomWorldFileHeader {
    std::uint8_t strategy = 0;
    std::uint32_t size = 0;
};

constexpr std::size_t rocoKingdomWorldFileHeaderSize = 16;

//! Some files are encrypted again inside the pak data, after a header with a magic, the strategy and the decrypted size.
std::optional<RocoKingdomWorldFileHeader> readRocoKingdomWorldFileHeader(std::span<const std::byte> start);

}
