#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "CppUE5Parse/Crypto/Decryptor.h"

namespace ue5parse {

//! Chasing Kaleido RIDER encrypts with ChaCha12; the nonce is the file offset where the encrypted stream starts.
void decryptChasingKaleidoRider(std::span<std::byte> data, const AesKey& key, std::uint64_t streamStart, std::uint64_t streamOffset);

}
