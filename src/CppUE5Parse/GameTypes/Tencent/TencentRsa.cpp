#include "CppUE5Parse/GameTypes/Tencent/TencentRsa.h"

#include <algorithm>

#include <mbedtls/bignum.h>
#include <mbedtls/sha1.h>

namespace ue5parse {

std::array<std::byte, tencentSha1Size> hashTencentSha1(std::span<const std::byte> input) {
    std::array<std::byte, tencentSha1Size> hash{};
    mbedtls_sha1(reinterpret_cast<const unsigned char*>(input.data()), input.size(), reinterpret_cast<unsigned char*>(hash.data()));
    return hash;
}

namespace {

void xorRepeatedHash(std::span<const std::byte> source, std::span<std::byte> target) {
    std::array<std::byte, tencentSha1Size> hash = hashTencentSha1(source);
    for (std::size_t i = 0; i < target.size(); i++)
        target[i] ^= hash[i % tencentSha1Size];
}

//! Tencent writes the OAEP block in little-endian order, so the zero byte is the lowest byte of the number.
Result<std::vector<std::byte>> decodeOaep(std::span<std::byte> encoded) {
    if (encoded.size() < tencentSha1Size * 2 + 2 || encoded[0] != std::byte{0})
        return fail(ErrorCode::BadAesKey, "decodeTencentOaep.block");
    std::span<std::byte> seed = encoded.subspan(1, tencentSha1Size);
    std::span<std::byte> database = encoded.subspan(1 + tencentSha1Size);
    xorRepeatedHash(database, seed);
    xorRepeatedHash(seed, database);
    std::array<std::byte, tencentSha1Size> zeroLabel{};
    std::array<std::byte, tencentSha1Size> labelHash = hashTencentSha1(zeroLabel);
    if (!std::ranges::equal(database.first(tencentSha1Size), labelHash))
        return fail(ErrorCode::BadAesKey, "decodeTencentOaep.label");
    std::span<std::byte> padding = database.subspan(tencentSha1Size);
    auto marker = std::ranges::find(padding, std::byte{1});
    if (marker == padding.end())
        return fail(ErrorCode::BadAesKey, "decodeTencentOaep.padding");
    return std::vector<std::byte>(marker + 1, padding.end());
}

}

Result<std::vector<std::byte>> decryptTencentRsaOaep(std::span<const std::byte> encrypted, std::span<const std::uint8_t, tencentRsaSize> modulus) {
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
        return fail(ErrorCode::BadAesKey, "decryptTencentRsa");
    return decodeOaep(encoded);
}

}
