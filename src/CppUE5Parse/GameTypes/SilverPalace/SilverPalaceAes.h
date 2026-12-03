#pragma once

#include <cstddef>
#include <span>
#include <string_view>

#include "CppUE5Parse/Crypto/Decryptor.h"

namespace ue5parse {

//! Silver Palace decrypts with an AES that has its own tables, keyed by BLAKE3 of the user key and the lower-case archive name, then XORs each block.
void decryptSilverPalace(std::span<std::byte> data, const AesKey& key, std::string_view archiveName);

}
