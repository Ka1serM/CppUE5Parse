#include "CppUE5Parse/GameTypes/MisaOnline/MisaOnlineAes.h"

#include <algorithm>
#include <array>
#include <cstdint>

#include <mbedtls/aes.h>

namespace ue5parse {

namespace {

constexpr std::array<std::uint8_t, 32> keyMask = {
    0x6B, 0x14, 0x97, 0xF0, 0x2C, 0x27, 0xE3, 0x62, 0xAA, 0x64, 0xF5, 0xEC, 0x32, 0x75, 0x9A, 0xE9,
    0xF2, 0x93, 0x06, 0x51, 0x3A, 0x7B, 0x16, 0xCB, 0x67, 0x05, 0x3E, 0xED, 0xBF, 0xF3, 0xA5, 0x3D,
};

constexpr std::array<std::uint8_t, 64> fixedBlocks = {
    0x4F, 0x54, 0xC5, 0x85, 0x9C, 0x17, 0x3C, 0xAD, 0x97, 0x62, 0xCF, 0x9D, 0x47, 0xF0, 0x14, 0x36,
    0xCB, 0x69, 0x26, 0x34, 0x7D, 0xD7, 0xC4, 0x8A, 0x9E, 0x8E, 0x1A, 0x99, 0xC7, 0x21, 0xA0, 0x51,
    0x2D, 0xFA, 0x79, 0x41, 0xA3, 0x5D, 0xBB, 0x56, 0x37, 0xF1, 0xBB, 0x22, 0x5B, 0x5E, 0x6B, 0x47,
    0x64, 0x03, 0x7C, 0x51, 0x91, 0x09, 0x91, 0x3A, 0x27, 0xF5, 0xDE, 0xDA, 0x76, 0x9F, 0xCD, 0xCA,
};

constexpr std::size_t aesBlockSize = 16;

//! The archive key, the output mask and the input mask, in that order.
std::array<std::byte, 64> deriveKeyMaterial(const AesKey& key) {
    std::array<unsigned char, 32> processed{};
    for (std::size_t i = 0; i < processed.size(); i++)
        processed[i] = static_cast<unsigned char>(static_cast<std::uint8_t>(key[(5 * i + 29) % processed.size()]) ^ keyMask[i]);
    std::array<std::byte, 64> derived{};
    mbedtls_aes_context context;
    mbedtls_aes_init(&context);
    mbedtls_aes_setkey_enc(&context, processed.data(), 256);
    auto* output = reinterpret_cast<unsigned char*>(derived.data());
    for (std::size_t offset = 0; offset < fixedBlocks.size(); offset += aesBlockSize)
        mbedtls_aes_crypt_ecb(&context, MBEDTLS_AES_ENCRYPT, fixedBlocks.data() + offset, output + offset);
    mbedtls_aes_free(&context);
    return derived;
}

}

//! Misa Online derives the archive key and two masks from the user key; the masks wrap AES around each block.
void decryptMisaOnline(std::span<std::byte> data, const AesKey& key) {
    std::array<std::byte, 64> material = deriveKeyMaterial(key);
    AesKey archiveKey{};
    std::copy_n(material.begin(), archiveKey.size(), archiveKey.begin());
    for (std::size_t i = 0; i < data.size(); i++)
        data[i] ^= material[48 + i % aesBlockSize];
    decryptAesEcb(archiveKey, data);
    for (std::size_t i = 0; i < data.size(); i++)
        data[i] ^= material[32 + i % aesBlockSize];
}

}
