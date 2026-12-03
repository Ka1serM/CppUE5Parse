#include "CppUE5Parse/Crypto/XxHash3.h"

#include <array>
#include <bit>
#include <cstring>

#include "CppUE5Parse/Core/Check.h"

namespace ue5parse {

namespace {

constexpr std::array<std::uint8_t, 192> secret = {
    0xb8, 0xfe, 0x6c, 0x39, 0x23, 0xa4, 0x4b, 0xbe, 0x7c, 0x01, 0x81, 0x2c, 0xf7, 0x21, 0xad, 0x1c, 0xde, 0xd4, 0x6d, 0xe9, 0x83, 0x90, 0x97, 0xdb,
    0x72, 0x40, 0xa4, 0xa4, 0xb7, 0xb3, 0x67, 0x1f, 0xcb, 0x79, 0xe6, 0x4e, 0xcc, 0xc0, 0xe5, 0x78, 0x82, 0x5a, 0xd0, 0x7d, 0xcc, 0xff, 0x72, 0x21,
    0xb8, 0x08, 0x46, 0x74, 0xf7, 0x43, 0x24, 0x8e, 0xe0, 0x35, 0x90, 0xe6, 0x81, 0x3a, 0x26, 0x4c, 0x3c, 0x28, 0x52, 0xbb, 0x91, 0xc3, 0x00, 0xcb,
    0x88, 0xd0, 0x65, 0x8b, 0x1b, 0x53, 0x2e, 0xa3, 0x71, 0x64, 0x48, 0x97, 0xa2, 0x0d, 0xf9, 0x4e, 0x38, 0x19, 0xef, 0x46, 0xa9, 0xde, 0xac, 0xd8,
    0xa8, 0xfa, 0x76, 0x3f, 0xe3, 0x9c, 0x34, 0x3f, 0xf9, 0xdc, 0xbb, 0xc7, 0xc7, 0x0b, 0x4f, 0x1d, 0x8a, 0x51, 0xe0, 0x4b, 0xcd, 0xb4, 0x59, 0x31,
    0xc8, 0x9f, 0x7e, 0xc9, 0xd9, 0x78, 0x73, 0x64, 0xea, 0xc5, 0xac, 0x83, 0x34, 0xd3, 0xeb, 0xc3, 0xc5, 0x81, 0xa0, 0xff, 0xfa, 0x13, 0x63, 0xeb,
    0x17, 0x0d, 0xdd, 0x51, 0xb7, 0xf0, 0xda, 0x49, 0xd3, 0x16, 0x55, 0x26, 0x29, 0xd4, 0x68, 0x9e, 0x2b, 0x16, 0xbe, 0x58, 0x7d, 0x47, 0xa1, 0xfc,
    0x8f, 0xf8, 0xb8, 0xd1, 0x7a, 0xd0, 0x31, 0xce, 0x45, 0xcb, 0x3a, 0x8f, 0x95, 0x16, 0x04, 0x28, 0xaf, 0xd7, 0xfb, 0xca, 0xbb, 0x4b, 0x40, 0x7e,
};

constexpr std::uint64_t prime64First = 0x9E3779B185EBCA87;
constexpr std::uint64_t prime64Second = 0xC2B2AE3D27D4EB4F;
constexpr std::uint64_t prime64Third = 0x165667B19E3779F9;
constexpr std::uint64_t primeMx1 = 0x165667919E3779F9;
constexpr std::uint64_t primeMx2 = 0x9FB21C651E98DF25;
constexpr std::size_t midSizeMax = 240;
constexpr std::size_t midSizeStartOffset = 3;
constexpr std::size_t midSizeLastOffset = 17;
constexpr std::size_t secretSizeMin = 136;

std::uint64_t read64(const std::uint8_t* data) {
    std::uint64_t value;
    std::memcpy(&value, data, 8);
    return value;
}

std::uint32_t read32(const std::uint8_t* data) {
    std::uint32_t value;
    std::memcpy(&value, data, 4);
    return value;
}

std::uint64_t foldedMultiply(std::uint64_t left, std::uint64_t right) {
    std::uint64_t lowLow = (left & 0xFFFFFFFF) * (right & 0xFFFFFFFF);
    std::uint64_t highLow = (left >> 32) * (right & 0xFFFFFFFF);
    std::uint64_t lowHigh = (left & 0xFFFFFFFF) * (right >> 32);
    std::uint64_t highHigh = (left >> 32) * (right >> 32);
    std::uint64_t cross = (lowLow >> 32) + (highLow & 0xFFFFFFFF) + lowHigh;
    std::uint64_t high = (highLow >> 32) + (cross >> 32) + highHigh;
    std::uint64_t low = (cross << 32) | (lowLow & 0xFFFFFFFF);
    return low ^ high;
}

std::uint64_t avalanche64(std::uint64_t hash) {
    hash ^= hash >> 33;
    hash *= prime64Second;
    hash ^= hash >> 29;
    hash *= prime64Third;
    hash ^= hash >> 32;
    return hash;
}

std::uint64_t avalanche(std::uint64_t hash) {
    hash ^= hash >> 37;
    hash *= primeMx1;
    return hash ^ (hash >> 32);
}

std::uint64_t rrmxmx(std::uint64_t hash, std::uint64_t length) {
    hash ^= std::rotl(hash, 49) ^ std::rotl(hash, 24);
    hash *= primeMx2;
    hash ^= (hash >> 35) + length;
    hash *= primeMx2;
    return hash ^ (hash >> 28);
}

std::uint64_t mix16(const std::uint8_t* input, const std::uint8_t* key, std::uint64_t seed) {
    return foldedMultiply(read64(input) ^ (read64(key) + seed), read64(input + 8) ^ (read64(key + 8) - seed));
}

std::uint64_t hashUpTo16(const std::uint8_t* input, std::size_t length, std::uint64_t seed) {
    const std::uint8_t* key = secret.data();
    if (length > 8) {
        std::uint64_t low = read64(input) ^ ((read64(key + 24) ^ read64(key + 32)) + seed);
        std::uint64_t high = read64(input + length - 8) ^ ((read64(key + 40) ^ read64(key + 48)) - seed);
        return avalanche(length + std::byteswap(low) + high + foldedMultiply(low, high));
    }
    if (length >= 4) {
        seed ^= static_cast<std::uint64_t>(std::byteswap(static_cast<std::uint32_t>(seed))) << 32;
        std::uint64_t combined = read32(input + length - 4) + (static_cast<std::uint64_t>(read32(input)) << 32);
        return rrmxmx(combined ^ ((read64(key + 8) ^ read64(key + 16)) - seed), length);
    }
    if (length > 0) {
        std::uint32_t combined = (static_cast<std::uint32_t>(input[0]) << 16) | (static_cast<std::uint32_t>(input[length >> 1]) << 24) | input[length - 1]
                                 | (static_cast<std::uint32_t>(length) << 8);
        return avalanche64(combined ^ ((static_cast<std::uint64_t>(read32(key) ^ read32(key + 4))) + seed));
    }
    return avalanche64(seed ^ read64(key + 56) ^ read64(key + 64));
}

std::uint64_t hashUpTo128(const std::uint8_t* input, std::size_t length, std::uint64_t seed) {
    const std::uint8_t* key = secret.data();
    std::uint64_t hash = length * prime64First;
    if (length > 32) {
        if (length > 64) {
            if (length > 96) {
                hash += mix16(input + 48, key + 96, seed);
                hash += mix16(input + length - 64, key + 112, seed);
            }
            hash += mix16(input + 32, key + 64, seed);
            hash += mix16(input + length - 48, key + 80, seed);
        }
        hash += mix16(input + 16, key + 32, seed);
        hash += mix16(input + length - 32, key + 48, seed);
    }
    hash += mix16(input, key, seed);
    hash += mix16(input + length - 16, key + 16, seed);
    return avalanche(hash);
}

std::uint64_t hashUpTo240(const std::uint8_t* input, std::size_t length, std::uint64_t seed) {
    const std::uint8_t* key = secret.data();
    std::uint64_t hash = length * prime64First;
    for (std::size_t i = 0; i < 8; i++)
        hash += mix16(input + 16 * i, key + 16 * i, seed);
    std::uint64_t end = mix16(input + length - 16, key + secretSizeMin - midSizeLastOffset, seed);
    hash = avalanche(hash);
    for (std::size_t i = 8; i < length / 16; i++)
        end += mix16(input + 16 * i, key + 16 * (i - 8) + midSizeStartOffset, seed);
    return avalanche(hash + end);
}

}

std::uint64_t hashXxh3(std::span<const std::byte> input, std::uint64_t seed) {
    UE5PARSE_CHECK(input.size() <= midSizeMax);
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(input.data());
    if (input.size() <= 16)
        return hashUpTo16(bytes, input.size(), seed);
    if (input.size() <= 128)
        return hashUpTo128(bytes, input.size(), seed);
    return hashUpTo240(bytes, input.size(), seed);
}

}
