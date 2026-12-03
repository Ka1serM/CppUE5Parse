#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "CppUE5Parse/Core/Result.h"

namespace ue5parse {

constexpr std::uint8_t pubgMobileChainedXor = 16;
constexpr std::uint8_t pubgMobileSm4 = 17;
constexpr std::uint8_t pubgMobileLiteSaltSm4 = 18;
constexpr std::uint8_t pubgMobileSaltSm4Min = 31;
constexpr std::uint8_t pubgMobileSaltSm4Max = 222;
//! Compression method 152 is Zstd with the dictionary in Content/Config/zstddic/mini_obbzsdic_obb.
constexpr std::uint32_t pubgMobileZstdDictionaryMethod = 152;
constexpr std::string_view pubgMobileZstdDictionary = "ZstdDictionary";
constexpr std::string_view pubgMobileZstdDictionaryPath = "Content/Config/zstddic/mini_obbzsdic_obb";
//! The key and IV blocks end this far from the end of the file: an integrity block, 28 bytes of checks and the footer follow them; PUBG Lite has 8 bytes of padding in place of the checks.
constexpr std::size_t pubgMobileKeyBlocksEnd = 45 + 28 + 256;
constexpr std::size_t pubgLiteKeyBlocksEnd = 45 + 8 + 256;
constexpr std::size_t pubgMobileKeyBlocksSize = 512;

//! The 256-bit AES key, then the 16-byte IV.
using PubgMobileIndexKey = std::array<std::byte, 48>;

//! PUBG Mobile and PUBG Lite store the AES key and the IV of the index as two RSA-OAEP blocks before the footer.
Result<PubgMobileIndexKey> derivePubgMobileIndexKey(std::span<const std::byte> keyBlocks, bool lite);
//! The index is AES-256-CBC; the PKCS#7 padding stays at the end.
Result<void> decryptPubgMobileIndex(std::span<std::byte> data, const PubgMobileIndexKey& key);
//! Each entry names its encryption method; the SM4 keys come from fixed salts, the file name or a dynamic key index.
Result<void> decryptPubgMobile(std::span<std::byte> data, std::string_view path, std::uint8_t method, std::uint32_t keyId);
//! Entries with salted or dynamic keys store their compressed blocks in a shuffled order.
bool hasPubgMobileShuffledBlocks(std::uint8_t method, std::uint32_t keyId);
//! The logical block index at each stored position.
Result<std::vector<std::uint32_t>> getPubgMobileBlockOrder(std::uint32_t count);

}
