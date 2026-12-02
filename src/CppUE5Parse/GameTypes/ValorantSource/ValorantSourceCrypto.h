#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "CppUE5Parse/Core/ByteReader.h"
#include "CppUE5Parse/Core/Result.h"
#include "CppUE5Parse/Crypto/Decryptor.h"

namespace ue5parse {

constexpr std::size_t valorantSourceFooterSize = 286;
//! VALORANT: Source splits the index offset and size, and the entry offset and size, between two masked words.
constexpr std::uint64_t valorantSourceLowNibbles = 0x000000000F0F0F0F;
constexpr std::uint64_t valorantSourceHighNibbles = 0xFFFFFFFFF0F0F0F0;

//! The footer is XORed with a fixed 64-byte key stream.
void xorValorantSourceFooter(std::span<std::byte> footer);
//! Each pak stores its AES key as an RSA-OAEP block: two byte strings whose SHA-1 hashes make the key.
Result<AesKey> deriveValorantSourcePakKey(std::span<const std::byte> rsaBlock);
//! AES-256-ECB; the indexes are then XORed word by word with the footer key stream.
Result<void> decryptValorantSource(std::span<std::byte> data, const AesKey& key, bool index);

}
