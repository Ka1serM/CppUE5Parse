#include "CppUE5Parse/GameTypes/PUBGMobile/PUBGMobileCrypto.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <string>

#include <mbedtls/aes.h>
#include <mbedtls/bignum.h>
#include <mbedtls/sha1.h>

#include "CppUE5Parse/Crypto/Sm4.h"

namespace ue5parse {

namespace {

constexpr std::size_t sha1Size = 20;
constexpr std::size_t rsaSize = 256;

constexpr std::array<std::uint8_t, rsaSize> globalModulus = {
    0xCB, 0xE8, 0xB9, 0xF2, 0x50, 0x40, 0x50, 0xEF, 0x98, 0x31, 0xB7, 0x19, 0xE9, 0xA6, 0x24, 0x9A,
    0x6D, 0x23, 0x85, 0x05, 0xAD, 0xE9, 0x09, 0xBD, 0xE7, 0x8C, 0x18, 0x0D, 0xED, 0x60, 0x72, 0xA0,
    0xC3, 0x34, 0x7B, 0x8A, 0xF4, 0x78, 0x0E, 0x1F, 0x21, 0x2D, 0x95, 0x2D, 0x82, 0xD4, 0xBF, 0x7F,
    0x23, 0x3C, 0x1E, 0xCA, 0x49, 0x9E, 0x1F, 0x9D, 0x9A, 0x85, 0xB4, 0xFA, 0xD7, 0x59, 0xF5, 0x4B,
    0xAB, 0xC1, 0x66, 0x6C, 0x5D, 0xE4, 0x11, 0xEA, 0x9E, 0x4B, 0x23, 0x74, 0x42, 0x5D, 0xD6, 0xC6,
    0xF5, 0x43, 0x33, 0xBB, 0xC8, 0xF2, 0x61, 0x0F, 0xE6, 0x06, 0x3E, 0x4D, 0x0D, 0x6C, 0x21, 0xA6,
    0x71, 0xA8, 0xF7, 0xC3, 0x74, 0x05, 0x55, 0xE5, 0xDC, 0x06, 0xD4, 0xE1, 0x69, 0x1C, 0x45, 0x6D,
    0xB4, 0x11, 0x6C, 0x0C, 0x01, 0x2B, 0xF7, 0xB2, 0x06, 0xE8, 0x31, 0x1A, 0xAA, 0xEC, 0x68, 0x99,
    0x52, 0xBF, 0x80, 0x4E, 0xF6, 0x38, 0xF0, 0x9D, 0x58, 0x22, 0xB4, 0x11, 0x7B, 0x11, 0x42, 0x08,
    0xF1, 0x4D, 0xEB, 0x45, 0x9E, 0x80, 0xCB, 0x77, 0x0E, 0x5B, 0x0D, 0x79, 0x78, 0xE2, 0x1F, 0x5E,
    0x6C, 0xED, 0x49, 0x99, 0xD3, 0x58, 0x31, 0x08, 0x22, 0x1A, 0x7A, 0xB2, 0x8B, 0x96, 0x02, 0x77,
    0xAD, 0xB5, 0x69, 0x0A, 0x33, 0x27, 0x84, 0x01, 0x9D, 0x9C, 0x19, 0x5B, 0xE4, 0xEA, 0x9E, 0xA0,
    0xA0, 0x94, 0x59, 0x01, 0x0F, 0x23, 0x64, 0x65, 0xDE, 0x0D, 0x59, 0xC3, 0xEF, 0x73, 0x24, 0xE9,
    0x54, 0xE1, 0x11, 0x8D, 0x93, 0xEE, 0x19, 0xF2, 0x99, 0x76, 0x0C, 0x2C, 0xDB, 0x96, 0x3C, 0xE8,
    0x79, 0x73, 0xEA, 0x5E, 0xCC, 0x9B, 0xBE, 0x81, 0xC2, 0x7D, 0x4C, 0x7C, 0x85, 0x72, 0xAC, 0x07,
    0xE9, 0xBC, 0xEA, 0xC9, 0xBD, 0x72, 0xAB, 0x7A, 0x56, 0xA3, 0xC0, 0xAD, 0x73, 0x6A, 0xBC, 0xE4,
};

constexpr std::array<std::uint8_t, rsaSize> liteModulus = {
    0x49, 0x2B, 0xC9, 0x0C, 0x85, 0xCA, 0xDD, 0x42, 0xEE, 0x24, 0x3E, 0x53, 0xA2, 0xEB, 0xBE, 0x06,
    0x0C, 0xC7, 0x75, 0x0B, 0x6C, 0x66, 0x98, 0x81, 0xB6, 0xEC, 0x11, 0xCF, 0xBE, 0x32, 0xFD, 0x84,
    0x48, 0x47, 0x74, 0xF1, 0xBE, 0xCC, 0xF2, 0xBE, 0xB9, 0xCF, 0x4F, 0xDF, 0x6C, 0x76, 0xC0, 0xA3,
    0xD6, 0x7D, 0x38, 0xAB, 0xFB, 0x42, 0x58, 0x1E, 0xFD, 0x0B, 0xE5, 0xA3, 0x63, 0x9B, 0x16, 0xD0,
    0x66, 0x41, 0x2A, 0x80, 0x38, 0xB4, 0x6F, 0x67, 0x16, 0x8C, 0x21, 0x6C, 0xBF, 0x59, 0xC7, 0x16,
    0x95, 0x8E, 0xFF, 0x24, 0xCC, 0x88, 0x35, 0x63, 0x84, 0xB8, 0x1D, 0x1C, 0xD9, 0xC4, 0x4E, 0x3A,
    0x16, 0x10, 0xE2, 0x26, 0x87, 0x65, 0x0B, 0x89, 0xCF, 0x47, 0x95, 0x09, 0xEB, 0x3E, 0xFE, 0xD3,
    0x05, 0xF8, 0xFC, 0x0A, 0xE2, 0x7E, 0x37, 0x34, 0x56, 0x39, 0x28, 0xED, 0xE1, 0x74, 0x0E, 0x7B,
    0xF0, 0x5F, 0x8A, 0xC3, 0x91, 0x9E, 0x45, 0x95, 0x98, 0x6F, 0x6A, 0xFC, 0x9E, 0xCC, 0xC4, 0xC1,
    0x27, 0x39, 0xD5, 0xED, 0xC6, 0x4F, 0xCC, 0x57, 0xB2, 0xFE, 0x16, 0x33, 0x23, 0x38, 0xB6, 0x7C,
    0x7B, 0x8A, 0xDE, 0xDA, 0x03, 0x28, 0x74, 0xE7, 0xEE, 0xD7, 0x19, 0xE4, 0x30, 0x7B, 0x93, 0xBA,
    0x8C, 0x2F, 0xCA, 0x41, 0x1D, 0xB2, 0xFD, 0x34, 0x03, 0xEB, 0x87, 0x74, 0x88, 0xA3, 0xDB, 0x39,
    0x78, 0x8E, 0xF0, 0xDE, 0xA8, 0x35, 0xBF, 0x18, 0xEE, 0xF9, 0x35, 0x5B, 0x9B, 0xA9, 0xF4, 0x43,
    0xB7, 0xC6, 0x28, 0x88, 0x82, 0x7C, 0x91, 0xAD, 0xE1, 0x6E, 0xCA, 0x0A, 0x33, 0x35, 0x00, 0xFB,
    0x7E, 0x20, 0x33, 0x26, 0x9B, 0x37, 0x07, 0x0B, 0xBF, 0x71, 0x5B, 0x7D, 0x1C, 0x06, 0x4F, 0x31,
    0xDB, 0x8D, 0xD9, 0xD8, 0x4A, 0xB6, 0x1F, 0xF3, 0x82, 0x24, 0x9F, 0xE4, 0x49, 0x47, 0xDC, 0xB8,
};

constexpr Sm4::Sbox sbox = {
    0x34, 0x66, 0x25, 0x74, 0x89, 0x78, 0xE4, 0xA9, 0x5A, 0x41, 0xBC, 0x7A, 0xD6, 0x16, 0x21, 0x23,
    0x4D, 0x61, 0xDA, 0x94, 0x9B, 0xDF, 0x13, 0x3C, 0x69, 0x3A, 0x31, 0x0A, 0x5F, 0xD7, 0x99, 0x95,
    0xF1, 0xAE, 0x72, 0x3D, 0x07, 0x60, 0x24, 0xB6, 0x98, 0xEE, 0xC4, 0xA2, 0x2D, 0x88, 0xDD, 0x8D,
    0x04, 0xEA, 0xBB, 0x11, 0xCA, 0x3E, 0x5D, 0xA1, 0xF6, 0x3F, 0xB0, 0x97, 0x80, 0x47, 0x2B, 0xA6,
    0xE6, 0xF7, 0xD9, 0xB1, 0x59, 0xC0, 0x7C, 0xBE, 0x54, 0x28, 0xB7, 0x7E, 0x4F, 0xF8, 0x43, 0x6E,
    0xA0, 0x50, 0x0E, 0xF5, 0x90, 0xB8, 0xFB, 0xA3, 0x7B, 0x62, 0x19, 0x46, 0x03, 0x2A, 0xB9, 0x8F,
    0x9F, 0x77, 0xB4, 0x5B, 0x83, 0x87, 0x08, 0xEB, 0xE2, 0x1E, 0x42, 0xF0, 0x0F, 0xE8, 0x71, 0x6A,
    0x75, 0xAD, 0x55, 0x1F, 0xB5, 0xAB, 0x33, 0xFA, 0x7F, 0x15, 0xBD, 0x85, 0xD8, 0x06, 0x68, 0xB3,
    0x52, 0x30, 0x48, 0x0B, 0x00, 0xED, 0xEF, 0xB2, 0x57, 0x8E, 0xE7, 0x6C, 0xD5, 0xE5, 0x2E, 0x53,
    0x82, 0x05, 0xF9, 0x81, 0xF4, 0x56, 0xBF, 0x8C, 0x4B, 0xE3, 0xDB, 0x4A, 0x91, 0x4C, 0x2C, 0xD3,
    0x40, 0x29, 0x4E, 0x20, 0x14, 0x36, 0x79, 0x09, 0x6F, 0xD1, 0x37, 0xE0, 0x39, 0x0C, 0x8A, 0x92,
    0x38, 0x12, 0x35, 0x6D, 0xE1, 0xFD, 0x93, 0x9A, 0x17, 0xD4, 0xC9, 0x9C, 0x6B, 0x84, 0x26, 0x9D,
    0xAF, 0x76, 0xC1, 0x9E, 0xD0, 0x96, 0xC5, 0xCB, 0xE9, 0x73, 0x49, 0xD2, 0xCD, 0x64, 0xC3, 0xC7,
    0x01, 0x7D, 0xF3, 0xAC, 0xFC, 0xDE, 0xA4, 0x44, 0x32, 0x1B, 0xC2, 0xBA, 0x1C, 0x02, 0xC6, 0x27,
    0x45, 0x8B, 0xF2, 0x18, 0xA7, 0x10, 0x51, 0x1D, 0xC8, 0xCF, 0x63, 0xFF, 0x2F, 0x0D, 0x58, 0xCE,
    0x65, 0xA5, 0xDC, 0x1A, 0x3B, 0x86, 0xFE, 0x22, 0x5C, 0xA8, 0x5E, 0x67, 0xAA, 0xEC, 0x70, 0xCC,
};

constexpr std::array<std::uint32_t, 4> familyKey = {0x46970E9C, 0x4BC0685E, 0x59056186, 0xBCA2491E};

constexpr std::array<std::uint32_t, 32> constantKey = {
    0x000EB92B, 0x3A0AE783, 0x9E3B5C67, 0xADDBDABF,
    0x7B7484CB, 0x49156C63, 0xC79AB5E7, 0x79EC9CFF,
    0x1725BEAB, 0x2FB89CA3, 0x24808AD7, 0xDDD28B1F,
    0x4740DA4B, 0xBBC3EA73, 0x247B30E7, 0x91BE385F,
    0x0401248B, 0x45FCD3A3, 0x530B4CE7, 0xC68DD35F,
    0xE3D16C2B, 0x4F698C13, 0x6B92C747, 0x769EFB1F,
    0x4C73BE9B, 0xC942B193, 0xAD80D827, 0x372FB33F,
    0x13CB6AAB, 0x2BDC0AA3, 0x17A4A247, 0xD5E96CAF,
};

//! PUBG Mobile names the global SM4 key c44d833f54ba436f for method 19, but no pak uses it.
constexpr std::string_view globalKeySource = "48ea7d82db9995f2";
constexpr std::string_view liteKeySalt = "Q0hVTKey$nq*3ZFlQCiA";

constexpr std::string_view staticPathKeySalts[] = {
    "xG2qW5lP7lV2iN5fN5pG", "xT1cJ6dL5wC0kK1rB4dK", "qC4jS5bZ6fL5xE6nD4zA", "gD4jQ2aL3bS3lC3xT0iW",
    "xU1yQ8wE9zY3gZ3bT5aE", "uQ3cO2dX7xY4xU7gH7iS", "gW1fR0jK6wQ4oN0oK1kZ", "aJ4pV7iZ7pU4wP2aC2cZ",
    "cX6jT3cM2oT3vK0kJ1qN", "iT2vS0cS6yT6cZ1sE1lO", "hM1pH9iY8wM9hT4lN5uJ", "kG6bC8jK0fL0dE4sH4mL",
    "dB6lB3vE0eZ8wM8rI0aC", "tP7sP7nI9rA2vQ4cV5yQ", "aT0cL1yN4pT3sZ7eM2vY", "uV6fU8fC9zN3mP5dH8mN",
    "rT6aQ6oZ1yM0gO5tO1aN", "jU5bH7lQ0fM9hK2kI0oF", "iQ0eM0mJ7uT0kV6kL5zY", "wD2rP3lP9xF4mE1eC5jS",
    "rG0lR2rZ5vM6mW5lM1rR", "fO3kW1fE6eD0pU1kY7xK", "nE1jQ6qK5tW7rM8iD5vV", "cR0hW3gJ7cA1fJ9uR0kV",
    "iK3bV6wA7jP8aN8iI9nP",
};

struct DynamicKeySalt {
    std::uint32_t index;
    std::string_view salt;
};

//! The game gets the index of a dynamic key from its server.
constexpr DynamicKeySalt dynamicKeySalts[] = {
    {0, "edbcba1dc6b11068b44a"},
    {1, "4fdf06dd5830dea4a927"},
    {2, "92bd3c6ca58d471b03df"},
    {3, "5267814520c2b1904294"},
    {4, "f31085d8cefbf7e4adaf"},
    {5, "589df0f2a3203ef9b9cc"},
    {6, "354d3b38e8e518477d8c"},
    {7, "b57b1eeeed9d590e4692"},
    {8, "2cbdd9c8cc6d20867fa2"},
    {9, "d47158ca2923a75af7ef"},
    {10, "2a1138b5e375c7c9101a"},
    {11, "c9347da5d7111fe9f1d9"},
    {12, "8e74503f8a94724dbb08"},
    {13, "0259d21abd4adf59ca05"},
    {14, "18ca7d8e7b13f4760404"},
    {15, "e9528dbafe091b886af5"},
    {16, "d6860287a330f9a92210"},
    {17, "751a5feeb49616d1cceb"},
    {18, "6955d9dfab070681d752"},
    {19, "068b4cfc607fa13a1ffb"},
    {20, "4fb7a2e36b9d156b79f8"},
    {21, "44e497e008d6789f2dbf"},
    {22, "0dc887496bb94080f2c4"},
    {23, "032a5c6c206b96db376a"},
    {24, "e4bb6ceb363e5841d946"},
    {25, "06d780b85eade141e5fd"},
    {26, "a6a915cd11add12a94e9"},
    {27, "5967e403b057bc02a8a9"},
    {28, "87bae21ce1a1631ad6c9"},
    {29, "14f8efdb5552af690d44"},
    {30, "9477ecd3fee28c7d2a34"},
    {31, "b4ecef20999b7ccb205e"},
    {32, "ec7c6575fc2a54caeb0d"},
    {33, "afa22d65c9f5a95f0f73"},
    {34, "e5901d4631734da09feb"},
    {35, "e31c6f4e994cb4330504"},
    {36, "df473da3aa9b5704ce73"},
    {37, "46e490567d02cdb312b3"},
    {38, "f838b560ec26d4ba67fd"},
    {39, "0137997eb869c94efc0e"},
    {40, "64be433e9a4d06947800"},
    {41, "c9ee4765f8e9ec35b0e7"},
    {42, "56eed0401753d9e5ee86"},
    {43, "5412cc837199fa08d229"},
    {44, "48750e47caff0540e2ee"},
    {45, "ec7f2df1f109a7f1d681"},
    {46, "d27f14b0749eb8cc2eff"},
    {47, "88317eb67e4a875f319e"},
    {54, "5a9b2fe21235ba44ff89"},
};

constexpr std::array<std::uint8_t, 4> chainedXorKey = {0xE5, 0x5B, 0x4E, 0xD1};

std::array<std::byte, sha1Size> hashSha1(std::span<const std::byte> input) {
    std::array<std::byte, sha1Size> hash{};
    mbedtls_sha1(reinterpret_cast<const unsigned char*>(input.data()), input.size(), reinterpret_cast<unsigned char*>(hash.data()));
    return hash;
}

std::array<std::byte, sha1Size> hashSha1(std::string_view text) {
    return hashSha1(std::as_bytes(std::span(text)));
}

void xorRepeatedHash(std::span<const std::byte> source, std::span<std::byte> target) {
    std::array<std::byte, sha1Size> hash = hashSha1(source);
    for (std::size_t i = 0; i < target.size(); i++)
        target[i] ^= hash[i % sha1Size];
}

//! Tencent writes the OAEP block in little-endian order, so the zero byte is the lowest byte of the number.
Result<std::vector<std::byte>> decodeOaep(std::span<std::byte> encoded) {
    if (encoded.size() < sha1Size * 2 + 2 || encoded[0] != std::byte{0})
        return fail(ErrorCode::BadAesKey, "decodePubgMobileOaep.block");
    std::span<std::byte> seed = encoded.subspan(1, sha1Size);
    std::span<std::byte> database = encoded.subspan(1 + sha1Size);
    xorRepeatedHash(database, seed);
    xorRepeatedHash(seed, database);
    std::array<std::byte, sha1Size> zeroLabel{};
    std::array<std::byte, sha1Size> labelHash = hashSha1(zeroLabel);
    if (!std::ranges::equal(database.first(sha1Size), labelHash))
        return fail(ErrorCode::BadAesKey, "decodePubgMobileOaep.label");
    std::span<std::byte> padding = database.subspan(sha1Size);
    auto marker = std::ranges::find(padding, std::byte{1});
    if (marker == padding.end())
        return fail(ErrorCode::BadAesKey, "decodePubgMobileOaep.padding");
    return std::vector<std::byte>(marker + 1, padding.end());
}

Result<std::vector<std::byte>> decryptRsaOaep(std::span<const std::byte> encrypted, std::span<const std::uint8_t, rsaSize> modulus) {
    mbedtls_mpi value;
    mbedtls_mpi exponent;
    mbedtls_mpi mod;
    mbedtls_mpi result;
    mbedtls_mpi_init(&value);
    mbedtls_mpi_init(&exponent);
    mbedtls_mpi_init(&mod);
    mbedtls_mpi_init(&result);
    std::vector<std::byte> encoded;
    bool valid = mbedtls_mpi_read_binary_le(&value, reinterpret_cast<const unsigned char*>(encrypted.data()), encrypted.size()) == 0
                 && mbedtls_mpi_read_binary_le(&mod, modulus.data(), modulus.size()) == 0 && mbedtls_mpi_lset(&exponent, 65537) == 0
                 && mbedtls_mpi_exp_mod(&result, &value, &exponent, &mod, nullptr) == 0;
    if (valid) {
        encoded.resize((mbedtls_mpi_size(&result) + 3) & ~std::size_t{3});
        valid = mbedtls_mpi_write_binary_le(&result, reinterpret_cast<unsigned char*>(encoded.data()), encoded.size()) == 0;
    }
    mbedtls_mpi_free(&value);
    mbedtls_mpi_free(&exponent);
    mbedtls_mpi_free(&mod);
    mbedtls_mpi_free(&result);
    if (!valid)
        return fail(ErrorCode::BadAesKey, "decryptPubgMobileRsa");
    return decodeOaep(encoded);
}

//! The lower-case file name without its directory and extension.
std::string getCleanName(std::string_view path) {
    std::size_t slash = path.find_last_of("/\\");
    if (slash != std::string_view::npos)
        path.remove_prefix(slash + 1);
    std::size_t dot = path.rfind('.');
    if (dot != std::string_view::npos)
        path = path.substr(0, dot);
    std::string name(path);
    for (char& c : name)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return name;
}

Result<void> decryptSm4(std::span<std::byte> data, std::span<const std::byte, sha1Size> key) {
    if (data.size() % 16 != 0)
        return fail(ErrorCode::InvalidData, "decryptPubgMobile.size");
    Sm4::RoundKeys roundKeys = Sm4::expandKey(key.first<16>(), sbox, familyKey, constantKey);
    Sm4::decrypt(data, roundKeys, sbox);
    return {};
}

bool isSaltMethod(std::uint8_t method) {
    return method >= pubgMobileSaltSm4Min && method <= pubgMobileSaltSm4Max;
}

bool isDynamicKey(std::uint32_t keyId) {
    return (keyId & 0xFF000000) == 0x01000000;
}

}

Result<PubgMobileIndexKey> derivePubgMobileIndexKey(std::span<const std::byte> keyBlocks, bool lite) {
    if (keyBlocks.size() < rsaSize * 2)
        return fail(ErrorCode::InvalidData, "derivePubgMobileIndexKey.size");
    std::span<const std::uint8_t, rsaSize> modulus = lite ? liteModulus : globalModulus;
    Result<std::vector<std::byte>> key = decryptRsaOaep(keyBlocks.first(rsaSize), modulus);
    if (!key)
        return std::unexpected(key.error());
    Result<std::vector<std::byte>> iv = decryptRsaOaep(keyBlocks.subspan(rsaSize, rsaSize), modulus);
    if (!iv)
        return std::unexpected(iv.error());
    if (key->size() != 32 || iv->size() < 16)
        return fail(ErrorCode::BadAesKey, "derivePubgMobileIndexKey.keySize");
    PubgMobileIndexKey out{};
    std::ranges::copy(*key, out.begin());
    std::ranges::copy(std::span(*iv).first(16), out.begin() + 32);
    return out;
}

Result<void> decryptPubgMobileIndex(std::span<std::byte> data, const PubgMobileIndexKey& key) {
    if (data.size() % 16 != 0)
        return fail(ErrorCode::InvalidData, "decryptPubgMobileIndex.size");
    std::array<unsigned char, 16> iv{};
    std::memcpy(iv.data(), key.data() + 32, iv.size());
    mbedtls_aes_context context;
    mbedtls_aes_init(&context);
    mbedtls_aes_setkey_dec(&context, reinterpret_cast<const unsigned char*>(key.data()), 256);
    auto* bytes = reinterpret_cast<unsigned char*>(data.data());
    int status = mbedtls_aes_crypt_cbc(&context, MBEDTLS_AES_DECRYPT, data.size(), iv.data(), bytes, bytes);
    mbedtls_aes_free(&context);
    if (status != 0)
        return fail(ErrorCode::InvalidData, "decryptPubgMobileIndex.cbc");
    return {};
}

Result<void> decryptPubgMobile(std::span<std::byte> data, std::string_view path, std::uint8_t method, std::uint32_t keyId) {
    if (isSaltMethod(method)) {
        std::size_t saltIndex = method - pubgMobileSaltSm4Min;
        if (saltIndex >= std::size(staticPathKeySalts))
            return fail(ErrorCode::MissingKey, "decryptPubgMobile.salt", saltIndex);
        std::string source = getCleanName(path);
        source += staticPathKeySalts[saltIndex];
        //! CUE4Parse adds the lower-case name of the enum value, which is the number for every salt method but the first and the last.
        source += method == pubgMobileSaltSm4Min ? "saltsm4min" : method == pubgMobileSaltSm4Max ? "saltsm4max" : std::to_string(method);
        return decryptSm4(data, hashSha1(source));
    }
    switch (method) {
    case pubgMobileLiteSaltSm4:
        return decryptSm4(data, hashSha1(getCleanName(path) + std::string(liteKeySalt)));
    case pubgMobileSm4: {
        if (!isDynamicKey(keyId))
            return decryptSm4(data, hashSha1(globalKeySource));
        std::uint32_t index = keyId & 0xFFFFFF;
        auto salt = std::ranges::find(dynamicKeySalts, index, &DynamicKeySalt::index);
        if (salt == std::end(dynamicKeySalts))
            return fail(ErrorCode::MissingKey, "decryptPubgMobile.dynamicKey", index);
        return decryptSm4(data, hashSha1(salt->salt));
    }
    case pubgMobileChainedXor:
        if (data.size() < 4)
            return {};
        for (std::size_t i = 0; i < 4; i++)
            data[i] ^= static_cast<std::byte>(chainedXorKey[(data.size() + i) & 3]);
        for (std::size_t i = 4; i < data.size(); i++)
            data[i] ^= data[i - 4];
        return {};
    default:
        return fail(ErrorCode::UnsupportedVersion, "decryptPubgMobile.method", method);
    }
}

bool hasPubgMobileShuffledBlocks(std::uint8_t method, std::uint32_t keyId) {
    return (method == pubgMobileSm4 && isDynamicKey(keyId)) || method == pubgMobileLiteSaltSm4 || isSaltMethod(method);
}

Result<std::vector<std::uint32_t>> getPubgMobileBlockOrder(std::uint32_t count) {
    constexpr std::uint32_t randomRange = 0x7FFF;
    if (count > randomRange)
        return fail(ErrorCode::InvalidData, "getPubgMobileBlockOrder.count", count);
    std::vector<std::uint32_t> order;
    order.reserve(count);
    std::vector<bool> used(count, false);
    auto state = static_cast<std::int32_t>(count);
    std::uint64_t attempts = 0;
    while (order.size() < count) {
        if (++attempts > std::uint64_t{count} * randomRange)
            return fail(ErrorCode::InvalidData, "getPubgMobileBlockOrder.cycle", count);
        auto multiplied = static_cast<std::int32_t>(0x41C64E6Du * static_cast<std::uint32_t>(state));
        state = static_cast<std::int32_t>(static_cast<std::uint32_t>(multiplied) + 0x3039u);
        std::int32_t random = state >= 0 ? state : static_cast<std::int32_t>(static_cast<std::uint32_t>(multiplied) + 0x13038u);
        std::uint32_t candidate = (static_cast<std::uint32_t>(random >> 16) % randomRange) % count;
        if (used[candidate])
            continue;
        used[candidate] = true;
        order.push_back(candidate);
    }
    return order;
}

}
