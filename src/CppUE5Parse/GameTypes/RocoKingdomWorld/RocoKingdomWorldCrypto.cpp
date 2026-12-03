#include "CppUE5Parse/GameTypes/RocoKingdomWorld/RocoKingdomWorldCrypto.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <numeric>
#include <vector>

#include <mbedtls/md5.h>
#include <mbedtls/sha1.h>

#include "CppUE5Parse/Crypto/Sm4.h"
#include "CppUE5Parse/Crypto/XxHash3.h"

namespace ue5parse {

namespace {

constexpr std::uint64_t fileHeaderMagic = 0x7C3F9A215E8B4D26;
constexpr std::size_t strategyCount = 46;
constexpr std::size_t keysPerAlgorithm = 5;
constexpr std::size_t chunkSize = 0x1000;
constexpr std::uint64_t zeroKeyReplacement = 0x9E3779B97F4A7C15;
constexpr std::string_view derivationSeed{"NRC_CRYPTO_OBFUSCATION_SEED2026\x07", 32};

enum class Algorithm : std::uint8_t { Aes, Sm4, Mle };

constexpr std::array<std::array<std::uint8_t, 32>, 4> keyMaterial = {{
    {0xDF, 0x1B, 0x06, 0x73, 0xB2, 0xF4, 0x1A, 0x73, 0x5B, 0xC4, 0xCE, 0x06, 0x84, 0xDC, 0x6F, 0x15,
     0xAD, 0x4F, 0xC6, 0x84, 0xF6, 0x88, 0xB4, 0x74, 0x54, 0x32, 0x19, 0x34, 0xEA, 0xB3, 0x7A, 0xFF},
    {0x7C, 0xE3, 0x61, 0x9C, 0xC9, 0x04, 0xE1, 0xFE, 0xE2, 0xEE, 0x03, 0x77, 0xBB, 0xDE, 0xC0, 0xE5,
     0xBC, 0xB7, 0x61, 0xE8, 0xFC, 0xCF, 0x8E, 0x81, 0x62, 0x03, 0x21, 0x55, 0x4A, 0x96, 0x41, 0xF7},
    {0xE0, 0x8E, 0x51, 0x6E, 0xB7, 0xA3, 0x88, 0x8E, 0xAD, 0x93, 0x8C, 0xD6, 0xAA, 0x9C, 0x82, 0x8A,
     0x25, 0x85, 0x87, 0x7E, 0xAB, 0x46, 0xC9, 0x69, 0x4A, 0x62, 0x5D, 0x1B, 0xA2, 0xFF, 0x05, 0x9F},
    {0x60, 0xD2, 0xF9, 0x57, 0x8A, 0x03, 0x22, 0xED, 0x62, 0x31, 0xED, 0xC8, 0xD7, 0x5D, 0x03, 0x2E,
     0x80, 0x54, 0x33, 0x9D, 0x37, 0x13, 0x2F, 0x6F, 0x52, 0xBA, 0xAB, 0xA6, 0xFE, 0xEA, 0x11, 0x55},
}};

constexpr Sm4::Sbox sm4Sbox = {
    0xD6, 0x90, 0xE9, 0xFE, 0xCC, 0xE1, 0x3D, 0xB7, 0x16, 0xB6, 0x14, 0xC2, 0x28, 0xFB, 0x2C, 0x05,
    0x2B, 0x67, 0x9A, 0x76, 0x2A, 0xBE, 0x04, 0xC3, 0xAA, 0x44, 0x13, 0x26, 0x49, 0x86, 0x06, 0x99,
    0x9C, 0x42, 0x50, 0xF4, 0x91, 0xEF, 0x98, 0x7A, 0x33, 0x54, 0x0B, 0x43, 0xED, 0xCF, 0xAC, 0x62,
    0xE4, 0xB3, 0x1C, 0xA9, 0xC9, 0x08, 0xE8, 0x95, 0x80, 0xDF, 0x94, 0xFA, 0x75, 0x8F, 0x3F, 0xA6,
    0x47, 0x07, 0xA7, 0xFC, 0xF3, 0x73, 0x17, 0xBA, 0x83, 0x59, 0x3C, 0x19, 0xE6, 0x85, 0x4F, 0xA8,
    0x68, 0x6B, 0x81, 0xB2, 0x71, 0x64, 0xDA, 0x8B, 0xF8, 0xEB, 0x0F, 0x4B, 0x70, 0x56, 0x9D, 0x35,
    0x1E, 0x24, 0x0E, 0x5E, 0x63, 0x58, 0xD1, 0xA2, 0x25, 0x22, 0x7C, 0x3B, 0x01, 0x21, 0x78, 0x87,
    0xD4, 0x00, 0x46, 0x57, 0x9F, 0xD3, 0x27, 0x52, 0x4C, 0x36, 0x02, 0xE7, 0xA0, 0xC4, 0xC8, 0x9E,
    0xEA, 0xBF, 0x8A, 0xD2, 0x40, 0xC7, 0x38, 0xB5, 0xE3, 0x39, 0x4A, 0x4D, 0x20, 0x0A, 0x90, 0x08,
    0x38, 0x57, 0xDE, 0x24, 0x45, 0xC0, 0x77, 0x0E, 0x65, 0xB9, 0x70, 0xC1, 0x10, 0x9B, 0x18, 0x5A,
    0xE0, 0x9C, 0xA3, 0xBC, 0x48, 0xE5, 0xD7, 0x05, 0x41, 0x34, 0x8D, 0x28, 0x82, 0x2E, 0x42, 0xC5,
    0x6F, 0xA1, 0x72, 0xE2, 0xD5, 0x12, 0x4E, 0x28, 0x73, 0x97, 0x6D, 0x37, 0x92, 0x8E, 0xAE, 0x95,
    0x7D, 0xBD, 0x4A, 0x21, 0x29, 0x9B, 0x6A, 0x8D, 0x0C, 0x16, 0x8E, 0xB0, 0x45, 0x05, 0xE7, 0xFA,
    0x7C, 0x5B, 0xCA, 0xA8, 0x30, 0x53, 0x96, 0xA9, 0x5E, 0x9B, 0x2F, 0xCC, 0x99, 0x46, 0x68, 0x40,
    0xE4, 0x4E, 0xD2, 0xC0, 0x20, 0x4A, 0x9F, 0xA5, 0x36, 0x60, 0x08, 0x1E, 0x9A, 0xE3, 0xF7, 0xFB,
    0x7E, 0xC1, 0x2C, 0x9D, 0x66, 0x33, 0xA8, 0x5F, 0xC9, 0xB2, 0x1B, 0x53, 0x7B, 0x84, 0x0E, 0x16,
};

const unsigned char* seedBytes(std::size_t offset = 0) {
    return reinterpret_cast<const unsigned char*>(derivationSeed.data()) + offset;
}

//! The static keys hash the key material, the seed and a round byte with SHA-1 until 32 bytes are filled.
AesKey deriveStaticKey(const std::array<std::uint8_t, 32>& material) {
    AesKey key{};
    std::size_t done = 0;
    for (unsigned char round = 0; done < key.size(); round++) {
        mbedtls_sha1_context context;
        mbedtls_sha1_init(&context);
        mbedtls_sha1_starts(&context);
        mbedtls_sha1_update(&context, material.data(), material.size());
        mbedtls_sha1_update(&context, seedBytes(), derivationSeed.size());
        mbedtls_sha1_update(&context, &round, 1);
        unsigned char digest[20];
        mbedtls_sha1_finish(&context, digest);
        mbedtls_sha1_free(&context);
        std::size_t count = std::min(key.size() - done, sizeof(digest));
        std::memcpy(key.data() + done, digest, count);
        done += count;
    }
    return key;
}

//! The file key comes from the lower-case UTF-16 name without directory and extension; only ASCII letters are lowered.
AesKey deriveFileKey(std::string_view fileName) {
    std::size_t slash = fileName.find_last_of("/\\");
    if (slash != std::string_view::npos)
        fileName.remove_prefix(slash + 1);
    std::size_t dot = fileName.rfind('.');
    if (dot != std::string_view::npos)
        fileName = fileName.substr(0, dot);
    std::vector<unsigned char> utf16;
    auto append = [&](std::uint32_t unit) {
        utf16.push_back(static_cast<unsigned char>(unit));
        utf16.push_back(static_cast<unsigned char>(unit >> 8));
    };
    for (std::size_t i = 0; i < fileName.size();) {
        auto lead = static_cast<std::uint8_t>(fileName[i]);
        std::size_t length = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
        std::uint32_t point = length == 1 ? lead : lead & (0x7F >> length);
        for (std::size_t j = 1; j < length && i + j < fileName.size(); j++)
            point = (point << 6) | (static_cast<std::uint8_t>(fileName[i + j]) & 0x3F);
        i += length;
        if (point >= 'A' && point <= 'Z')
            point += 'a' - 'A';
        if (point < 0x10000) {
            append(point);
            continue;
        }
        point -= 0x10000;
        append(0xD800 | (point >> 10));
        append(0xDC00 | (point & 0x3FF));
    }
    unsigned char shaDigest[20];
    mbedtls_sha1_context sha;
    mbedtls_sha1_init(&sha);
    mbedtls_sha1_starts(&sha);
    mbedtls_sha1_update(&sha, utf16.data(), utf16.size());
    mbedtls_sha1_update(&sha, seedBytes(), 16);
    mbedtls_sha1_finish(&sha, shaDigest);
    mbedtls_sha1_free(&sha);
    unsigned char mask[16];
    mbedtls_md5_context md5;
    mbedtls_md5_init(&md5);
    mbedtls_md5_starts(&md5);
    mbedtls_md5_update(&md5, shaDigest, sizeof(shaDigest));
    mbedtls_md5_update(&md5, seedBytes(16), 16);
    mbedtls_md5_finish(&md5, mask);
    mbedtls_md5_free(&md5);
    AesKey key{};
    for (std::size_t i = 0; i < 16; i++) {
        key[i] = static_cast<std::byte>(mask[i] ^ seedBytes()[i]);
        key[16 + i] = static_cast<std::byte>(mask[i] ^ seedBytes()[derivationSeed.size() - i - 1]);
    }
    return key;
}

std::uint8_t permuteAesByte(std::uint8_t value) {
    auto stage1 = static_cast<std::uint8_t>(((value & 0xD5) << 1) | ((value >> 1) & 0x55));
    auto stage2 = static_cast<std::uint8_t>(((stage1 & 0xF3) << 2) | ((stage1 >> 2) & 0x33));
    return static_cast<std::uint8_t>((stage2 >> 4) | (stage2 << 4));
}

//! The AES algorithm swaps bit pairs, bit quads and nibbles of each stored byte and reverses all key bytes but the last.
void decryptAes(std::span<std::byte> data, const AesKey& key) {
    for (std::byte& value : data)
        value = static_cast<std::byte>(permuteAesByte(static_cast<std::uint8_t>(value)));
    AesKey mutated{};
    for (std::size_t i = 0; i + 1 < key.size(); i++)
        mutated[i] = key[key.size() - i - 2];
    mutated.back() = key.back();
    decryptAesEcb(mutated, data);
}

std::uint64_t nextXorshift(std::uint64_t value) {
    std::uint64_t mixed = value ^ (value << 13) ^ ((value ^ (value << 13)) >> 7);
    return mixed ^ (mixed << 17);
}

//! MLE moves the blocks by a key-seeded shuffle and XORs each with a xorshift stream; a block's stream starts at the XXH3 of another stored block.
void decryptMleSlice(std::span<const std::byte> stored, std::span<const std::byte> key, std::span<std::byte> output, std::size_t blockSize,
                     std::uint64_t keySeed) {
    std::size_t totalCount = (stored.size() + blockSize - 1) / blockSize;
    if (totalCount == 0)
        return;
    std::size_t fullCount = totalCount - 1;
    std::size_t hashSize = std::min<std::size_t>(0x40, blockSize);
    std::vector<std::size_t> indices(fullCount);
    std::iota(indices.begin(), indices.end(), 0);
    std::uint64_t shuffleKey = hashXxh3(key, keySeed);
    if (shuffleKey == 0)
        shuffleKey = zeroKeyReplacement;
    for (std::size_t i = fullCount; i-- > 1;) {
        shuffleKey = nextXorshift(shuffleKey);
        std::swap(indices[static_cast<std::size_t>(shuffleKey % (i + 1))], indices[i]);
    }
    std::vector<std::uint64_t> keys(totalCount);
    std::vector<std::byte> seeded(key.begin(), key.end());
    for (std::size_t i = 0; i < 8; i++)
        seeded.push_back(static_cast<std::byte>(keySeed >> (8 * i)));
    keys[0] = hashXxh3(seeded);
    for (std::size_t i = 0; i < fullCount; i++)
        keys[i + 1] = hashXxh3(stored.subspan(indices[i] * blockSize, hashSize));
    for (std::size_t i = 0; i < totalCount; i++) {
        bool last = i == fullCount;
        std::size_t size = last ? stored.size() - fullCount * blockSize : blockSize;
        std::size_t source = last ? fullCount : indices[i];
        std::uint64_t stream = keys[i] == 0 ? zeroKeyReplacement : keys[i];
        for (std::size_t offset = 0; offset < size; offset += 8) {
            stream = nextXorshift(stream);
            for (std::size_t j = 0; j < 8 && offset + j < size; j++)
                output[i * blockSize + offset + j] = stored[source * blockSize + offset + j] ^ static_cast<std::byte>(stream >> (8 * j));
        }
    }
}

void decryptMle(std::span<std::byte> data, std::span<const std::byte> key) {
    std::uint64_t keySeed = hashXxh3(key);
    auto root = static_cast<std::uint32_t>(std::ceil(std::sqrt(static_cast<double>(data.size()))));
    std::size_t blockSize = root == 0 ? 0 : static_cast<std::size_t>(std::bit_ceil(root)) << 1;
    blockSize = std::min<std::size_t>(std::max<std::size_t>(std::min<std::size_t>(blockSize, chunkSize << 1), 0x10), chunkSize);
    std::vector<std::byte> stored(data.begin(), data.end());
    decryptMleSlice(stored, key, data, blockSize, keySeed);
}

}

Result<void> decryptRocoKingdomWorld(std::span<std::byte> data, std::uint8_t strategy, const AesKey& userKey, std::string_view fileName, bool chunked) {
    if (strategy >= strategyCount)
        return fail(ErrorCode::InvalidData, "decryptRocoKingdomWorld.strategy", strategy);
    auto algorithm = static_cast<Algorithm>(strategy == 0 ? 0 : (strategy - 1) / keysPerAlgorithm);
    std::size_t slot = strategy == 0 ? 0 : (strategy - 1) % keysPerAlgorithm;
    if (algorithm > Algorithm::Mle)
        return fail(ErrorCode::InvalidData, "decryptRocoKingdomWorld.algorithm", strategy);
    AesKey key = strategy == 0 ? userKey : slot + 1 == keysPerAlgorithm ? deriveFileKey(fileName) : deriveStaticKey(keyMaterial[slot]);
    if (algorithm == Algorithm::Mle) {
        std::size_t step = chunked ? chunkSize : data.size();
        for (std::size_t offset = 0; offset < data.size(); offset += step)
            decryptMle(data.subspan(offset, std::min(step, data.size() - offset)), key);
        return {};
    }
    if (data.size() % 16 != 0)
        return fail(ErrorCode::InvalidData, "decryptRocoKingdomWorld.size", data.size());
    if (algorithm == Algorithm::Aes) {
        decryptAes(data, key);
        return {};
    }
    Sm4::decrypt(data, Sm4::expandKey(std::span<const std::byte, 32>(key).first<16>(), sm4Sbox, Sm4::familyKey, Sm4::constantKey), sm4Sbox);
    return {};
}

std::optional<RocoKingdomWorldFileHeader> readRocoKingdomWorldFileHeader(std::span<const std::byte> start) {
    if (start.size() < rocoKingdomWorldFileHeaderSize)
        return std::nullopt;
    std::uint64_t magic;
    std::memcpy(&magic, start.data(), sizeof(magic));
    if (magic != fileHeaderMagic)
        return std::nullopt;
    RocoKingdomWorldFileHeader header;
    header.strategy = static_cast<std::uint8_t>(start[8]);
    std::memcpy(&header.size, start.data() + 12, sizeof(header.size));
    return header;
}

}
