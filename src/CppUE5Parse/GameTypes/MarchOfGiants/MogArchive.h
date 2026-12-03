#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <stop_token>
#include <string_view>
#include <vector>

#include "CppUE5Parse/Compress/Decompressor.h"
#include "CppUE5Parse/Core/Arena.h"
#include "CppUE5Parse/Core/Result.h"
#include "CppUE5Parse/Crypto/Decryptor.h"
#include "CppUE5Parse/IO/FileSource.h"

namespace ue5parse {

//! The hash of a block picks one of the 256 pool keys and can replace the first 8 bytes of that key.
AesKey getMogBlockKey(std::span<const std::byte, 16> hash);
//! The header is encrypted with a pool key whose first 8 bytes are a constant; the reader tries each key until the magic appears.
AesKey getMogHeaderKey(std::size_t index);

struct MogBlock {
    AesKey key{};
    std::uint64_t offset = 0;
    std::uint32_t compressedSize = 0;
    std::uint32_t size = 0;
};

//! A chunk without a block reads as zeros.
inline constexpr std::uint32_t mogNoBlock = ~0u;

struct MogChunk {
    std::uint32_t block = 0;
    std::uint32_t offset = 0;
    std::uint32_t size = 0;
};

struct MogFile {
    std::string_view path;
    std::uint64_t size = 0;
    std::uint32_t firstChunk = 0;
    std::uint32_t chunkCount = 0;
};

//! A March of Giants .mog archive: an encrypted header, a block index, a file table in the first block and AES blocks that are Zstd compressed or raw.
class MogArchive {
public:
    MogArchive(std::unique_ptr<FileSource> source, const Decompressor& zstd, std::vector<MogBlock> blocks, std::vector<MogChunk> chunks, std::vector<MogFile> files);

    std::span<const MogFile> getFiles() const { return files; }
    std::uint64_t getFileSize(std::uint32_t file) const { return files[file].size; }
    Result<void> read(std::uint32_t file, std::uint64_t offset, std::span<std::byte> output, std::stop_token stop = {}) const;

private:
    Result<void> readRaw(const MogBlock& block, std::uint32_t offset, std::span<std::byte> output) const;

    std::unique_ptr<FileSource> source;
    const Decompressor* zstd;
    std::vector<MogBlock> blocks;
    std::vector<MogChunk> chunks;
    std::vector<MogFile> files;
};

//! Copies the file paths into the arena.
Result<std::unique_ptr<MogArchive>> openMogArchive(std::unique_ptr<FileSource> source, const Decompressor& zstd, Arena& storage);

}
