#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "CppUE5Parse/Crypto/Decryptor.h"

namespace ue5parse {

//! Marvel Rivals and Tamas: Shadowveil use this AES for NetEase.
void decryptMarvelRivals(std::span<std::byte> data, const AesKey& key);
//! NetEase hashes 0x44332211 and a value with BLAKE3 to get how many bytes of a file or chunk it encrypts.
std::uint32_t getNetEaseEncryptedSize(std::span<const std::byte> value);
//! The value of a pak entry is its lower-case path.
std::uint32_t getNetEaseEncryptedSize(std::string_view path);

}
