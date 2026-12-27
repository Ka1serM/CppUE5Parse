#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

#include "CppUE5Parse/Compress/Decompressor.h"
#include "CppUE5Parse/Core/Arena.h"
#include "CppUE5Parse/Core/Result.h"
#include "CppUE5Parse/Crypto/ChaCha.h"
#include "CppUE5Parse/IO/FileSource.h"

namespace ue5parse {

struct CinderCityFile {
    std::string_view path;
    std::uint64_t size = 0;
    std::uint64_t compressedSize = 0;
    std::uint64_t headerOffset = 0;
    std::uint32_t crc = 0;
    bool compressed = false;
};

//! A Cinder City .zip archive: a header with a salt and a nonce, then a zip file that is encrypted with XChaCha20.
class CinderCityArchive {
public:
    CinderCityArchive(std::unique_ptr<FileSource> source, XChaCha20 cipher, const Decompressor& deflate);

    Result<void> readDirectory(Arena& storage);

    std::string getMountPoint() const;
    std::span<const CinderCityFile> getFiles() const { return files; }
    std::uint64_t getFileSize(std::uint32_t file) const { return files[file].size; }
    Result<void> read(std::uint32_t file, std::uint64_t offset, std::span<std::byte> output, std::stop_token stop = {}) const;

private:
    struct DirectoryRange {
        std::uint64_t offset = 0;
        std::uint64_t size = 0;
        std::uint64_t entryCount = 0;
    };

    std::uint64_t getSize() const;
    Result<void> readDecrypted(std::uint64_t offset, std::span<std::byte> output) const;
    Result<DirectoryRange> findDirectory() const;
    Result<DirectoryRange> readZip64Directory(std::uint64_t endOffset) const;
    Result<std::uint64_t> findData(const CinderCityFile& file) const;

    std::unique_ptr<FileSource> source;
    XChaCha20 cipher;
    const Decompressor* deflate;
    std::vector<CinderCityFile> files;
};

//! Copies the file paths into the arena.
Result<std::unique_ptr<CinderCityArchive>> openCinderCityArchive(std::unique_ptr<FileSource> source, const Decompressor& deflate, Arena& storage);

}
