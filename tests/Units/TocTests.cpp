#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <memory>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include <mbedtls/aes.h>

#include "CppUE5Parse/Crypto/Decryptor.h"
#include "CppUE5Parse/VFS/IoStore.h"
#include "Test.h"

using namespace ue5parse;

namespace {

constexpr std::uint32_t entryCount = 5;
constexpr std::uint32_t blockCount = 600;
constexpr std::size_t headerSize = 144;

class TocSource final : public FileSource {
public:
    explicit TocSource(std::vector<std::byte> bytes) : bytes(std::move(bytes)) {}

    std::string_view getName() const noexcept override { return "test.utoc"; }
    std::uint64_t getSize() const noexcept override { return bytes.size(); }
    Result<void> read(std::uint64_t offset, std::span<std::byte> buffer) const noexcept override {
        if (offset > bytes.size() || buffer.size() > bytes.size() - offset)
            return fail(ErrorCode::ReadPastEnd, "TocSource.read", offset);
        std::memcpy(buffer.data(), bytes.data() + offset, buffer.size());
        return {};
    }

private:
    std::vector<std::byte> bytes;
};

FIoStoreTocCompressedBlockEntry makeBlock(std::uint32_t index) {
    return {std::uint64_t(index) * 0x10001 + 3, index + 1, 0x10000 - index, static_cast<std::uint8_t>(index % 2)};
}

template <class T>
void put(std::vector<std::byte>& out, T value) {
    auto bytes = std::as_bytes(std::span(&value, 1));
    out.insert(out.end(), bytes.begin(), bytes.end());
}

template <class T>
void putAt(std::vector<std::byte>& out, std::size_t offset, T value) {
    std::memcpy(out.data() + offset, &value, sizeof(T));
}

std::vector<std::byte> makeToc() {
    constexpr std::string_view magic = "-==--==--==--==-";
    std::vector<std::byte> toc(headerSize);
    std::memcpy(toc.data(), magic.data(), magic.size());
    putAt(toc, 16, EIoStoreTocVersion::PartitionSize);
    putAt(toc, 20, std::uint32_t(headerSize));
    putAt(toc, 24, entryCount);
    putAt(toc, 28, blockCount);
    putAt(toc, 32, std::uint32_t(12));
    putAt(toc, 36, std::uint32_t(1));
    putAt(toc, 40, std::uint32_t(32));
    putAt(toc, 44, std::uint32_t(0x10000));
    putAt(toc, 52, std::uint32_t(1));
    putAt(toc, 88, ~std::uint64_t(0));
    for (std::uint32_t i = 0; i < entryCount; i++)
        put(toc, FIoChunkId::create(i + 100, 0, EIoChunkType::ExportBundleData));
    for (std::uint32_t i = 0; i < entryCount * 10; i++)
        put(toc, static_cast<std::uint8_t>(i));
    for (std::uint32_t i = 0; i < blockCount; i++) {
        const FIoStoreTocCompressedBlockEntry block = makeBlock(i);
        put(toc, block.offset | (std::uint64_t(block.compressedSize) << 40));
        put(toc, block.uncompressedSize | (std::uint32_t(block.compressionMethodIndex) << 24));
    }
    std::array<char, 32> method{"Zlib"};
    put(toc, method);
    return toc;
}

bool readsBack(std::vector<std::byte> bytes, EGame game) {
    Result<IoStoreToc> toc = readToc(std::make_unique<TocSource>(std::move(bytes)), game);
    if (!toc || toc->getChunkCount() != entryCount || toc->getBlockCount() != blockCount || toc->getCompressionMethodName(1) != "Zlib")
        return false;
    for (std::uint32_t i = 0; i < entryCount; i++)
        if (toc->findChunk(FIoChunkId::create(i + 100, 0, EIoChunkType::ExportBundleData)) != i)
            return false;
    if (toc->getOffsetAndLength(1).offset != 0x0A0B0C0D0Eull)
        return false;
    for (std::uint32_t i = blockCount; i-- > 0;) {
        const Result<FIoStoreTocCompressedBlockEntry> block = toc->getBlock(i);
        const FIoStoreTocCompressedBlockEntry expected = makeBlock(i);
        if (!block || block->offset != expected.offset || block->compressedSize != expected.compressedSize
            || block->uncompressedSize != expected.uncompressedSize || block->compressionMethodIndex != expected.compressionMethodIndex)
            return false;
    }
    return true;
}

std::vector<std::byte> encryptAfterHeader(std::vector<std::byte> toc, std::string_view keyText) {
    const AesKey key = *parseAesKey(keyText);
    mbedtls_aes_context context;
    mbedtls_aes_init(&context);
    mbedtls_aes_setkey_enc(&context, reinterpret_cast<const unsigned char*>(key.data()), 256);
    for (std::size_t at = headerSize; at + 16 <= toc.size(); at += 16) {
        auto* block = reinterpret_cast<unsigned char*>(toc.data() + at);
        mbedtls_aes_crypt_ecb(&context, MBEDTLS_AES_ENCRYPT, block, block);
    }
    mbedtls_aes_free(&context);
    return toc;
}

}

TEST(tocWithEncryptedSectionsReadsItsChunkIdsAndDirectoryIndex) {
    constexpr std::string_view keyText = "0x000102030405060708090A0B0C0D0E0F101112131415161718191A1B1C1D1E1F";
    constexpr std::size_t idsSize = entryCount * sizeof(FIoChunkId);
    constexpr std::size_t storedIdsSize = idsSize + 4;
    constexpr std::size_t ivSize = 12;
    constexpr std::array<std::uint8_t, 8> index{1, 2, 3, 4, 5, 6, 7, 8};
    constexpr std::uint8_t encryptedIndexedPatch = 2 | 8 | 32;
    std::array<unsigned char, 16> counter{9, 8, 7, 6, 5, 4, 3, 2, 1, 0, 1, 2};

    const std::vector<std::byte> plain = makeToc();
    std::vector<std::byte> stream(plain.begin() + headerSize, plain.begin() + headerSize + idsSize);
    stream.resize(storedIdsSize);
    std::ranges::copy(std::as_bytes(std::span(index)), std::back_inserter(stream));
    const AesKey key = *parseAesKey(keyText);
    mbedtls_aes_context context;
    mbedtls_aes_init(&context);
    mbedtls_aes_setkey_enc(&context, reinterpret_cast<const unsigned char*>(key.data()), 256);
    std::size_t streamPosition = 0;
    std::array<unsigned char, 16> streamBlock{};
    std::array<unsigned char, 16> streamCounter = counter;
    auto* streamBytes = reinterpret_cast<unsigned char*>(stream.data());
    mbedtls_aes_crypt_ctr(&context, stream.size(), &streamPosition, streamCounter.data(), streamBlock.data(), streamBytes, streamBytes);
    mbedtls_aes_free(&context);

    const std::size_t methodNamesStart = plain.size() - 32;
    std::vector<std::byte> toc(plain.begin(), plain.begin() + headerSize);
    putAt(toc, 16, std::uint8_t(12));
    putAt(toc, 48, std::uint32_t(index.size()));
    putAt(toc, 80, encryptedIndexedPatch);
    putAt(toc, 81, EncryptionMethod::AesCtr);
    putAt(toc, 104, blockCount);
    putAt(toc, 108, std::uint32_t(storedIdsSize));
    toc.insert(toc.end(), stream.begin(), stream.begin() + storedIdsSize);
    toc.insert(toc.end(), plain.begin() + headerSize + idsSize, plain.begin() + static_cast<std::ptrdiff_t>(methodNamesStart));
    toc.resize(toc.size() + blockCount * ivSize);
    toc.insert(toc.end(), reinterpret_cast<const std::byte*>(counter.data()), reinterpret_cast<const std::byte*>(counter.data()) + ivSize);
    toc.resize(toc.size() + ivSize);
    toc.insert(toc.end(), plain.begin() + static_cast<std::ptrdiff_t>(methodNamesStart), plain.end());
    toc.resize(toc.size() + entryCount, std::byte{0xEE});
    toc.insert(toc.end(), stream.begin() + storedIdsSize, stream.end());

    Result<IoStoreToc> read = readToc(std::make_unique<TocSource>(std::move(toc)), EGame::GAME_UE6_0);
    REQUIRE(read.has_value());
    KeyRing keys;
    keys.add({}, key);
    const AesDecryptor decryptor(keys);
    std::vector<std::unique_ptr<FileSource>> partitions;
    partitions.push_back(std::make_unique<TocSource>(std::vector<std::byte>{}));
    std::vector<const Decompressor*> decompressors(read->getCompressionMethodCount());
    IoStoreContainer container(std::move(*read), std::move(partitions), std::move(decompressors), &decryptor);
    REQUIRE(container.decryptChunkIds().has_value());
    CHECK(container.getToc().findChunk(FIoChunkId::create(103, 0, EIoChunkType::ExportBundleData)) == 3);
    CHECK(container.getToc().getCompressionMethodName(1) == "Zlib");
    CHECK(container.getToc().getBlock(blockCount - 1)->offset == makeBlock(blockCount - 1).offset);
    const Result<std::vector<std::byte>> directoryIndex = container.takeDirectoryIndex();
    REQUIRE(directoryIndex.has_value());
    CHECK(std::ranges::equal(*directoryIndex, std::as_bytes(std::span(index))));
}

TEST(tocReadsItsBlocksOnDemand) {
    CHECK(readsBack(makeToc(), EGame::GAME_UE5_0));
}

TEST(tocReportsABlockThatItCannotRead) {
    class FailingSource final : public FileSource {
    public:
        FailingSource() : toc(makeToc()) {}
        std::string_view getName() const noexcept override { return toc.getName(); }
        std::uint64_t getSize() const noexcept override { return toc.getSize(); }
        Result<void> read(std::uint64_t offset, std::span<std::byte> buffer) const noexcept override {
            constexpr std::uint64_t blocksStart = headerSize + entryCount * 22;
            if (offset == blocksStart)
                return fail(ErrorCode::Io, "FailingSource.read", offset);
            return toc.read(offset, buffer);
        }

    private:
        TocSource toc;
    };
    Result<IoStoreToc> toc = readToc(std::make_unique<FailingSource>(), EGame::GAME_UE5_0);
    CHECK(toc.has_value());
    CHECK(!toc->getBlock(0) && toc->getBlock(0).error().code == ErrorCode::Io);
    CHECK(toc->getBlock(blockCount - 1).has_value());
}

TEST(tocOfTheFinalsDecryptsOnlyTheBytesThatItReads) {
    constexpr std::string_view key = "0x5A4741BC469E10E569D48057B7AB43320388C9748759663BB5D13E201CA2052E";
    CHECK(readsBack(encryptAfterHeader(makeToc(), key), EGame::GAME_TheFinals));
    CHECK(!readsBack(makeToc(), EGame::GAME_ArcRaiders));
}

TEST(tocOfArcheAgeChroniclesDropsItsExtraHeaderBytes) {
    constexpr std::string_view magic = "X5=IoStore=Toc=!";
    std::vector<std::byte> toc = makeToc();
    std::memcpy(toc.data(), magic.data(), magic.size());
    putAt(toc, 20, std::uint32_t(headerSize + 8));
    toc.insert(toc.begin() + 20, 8, std::byte{0xEE});
    CHECK(readsBack(std::move(toc), EGame::GAME_ArcheAgeChronicles));
}
