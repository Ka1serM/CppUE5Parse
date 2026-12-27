#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

#include "CppUE5Parse/Compress/Decompressor.h"
#include "CppUE5Parse/Core/FGuid.h"
#include "CppUE5Parse/Core/Result.h"
#include "CppUE5Parse/Crypto/Decryptor.h"
#include "CppUE5Parse/IO/FileSource.h"

namespace ue5parse {

enum class EIoChunkType : std::uint8_t {
    Invalid = 0,
    ExportBundleData = 1,
    BulkData = 2,
    OptionalBulkData = 3,
    MemoryMappedBulkData = 4,
    ScriptObjects = 5,
    ContainerHeader = 6,
    ExternalFile = 7,
    ShaderCodeLibrary = 8,
    ShaderCode = 9,
    PackageStoreEntry = 10,
    DerivedData = 11,
    EditorDerivedData = 12,
    PackageResource = 13,
};

//! UE 4.26 and 4.27 number the chunk types differently and store the script objects in several global chunks.
enum class EIoChunkTypeUE4 : std::uint8_t {
    ExportBundleData = 2,
    BulkData = 3,
    OptionalBulkData = 4,
    MemoryMappedBulkData = 5,
    LoaderInitialLoadMeta = 7,
    LoaderGlobalNames = 8,
    LoaderGlobalNameHashes = 9,
    ContainerHeader = 10,
};

struct FIoChunkId {
    std::uint8_t bytes[12] = {};

    static FIoChunkId create(std::uint64_t id, std::uint16_t index, EIoChunkType type);
    static FIoChunkId create(std::uint64_t id, std::uint16_t index, EIoChunkType type, EGame game);
    static FIoChunkId createUE4(std::uint64_t id, EIoChunkTypeUE4 type);
    std::uint64_t getId() const;
    std::uint16_t getIndex() const { return static_cast<std::uint16_t>((bytes[8] << 8) | bytes[9]); }
    EIoChunkType getType() const { return static_cast<EIoChunkType>(bytes[11]); }
    std::uint64_t hashWithSeed(std::int32_t seed) const;
    bool operator==(const FIoChunkId&) const = default;
};
static_assert(sizeof(FIoChunkId) == 12);

enum class EIoStoreTocVersion : std::uint8_t {
    Invalid = 0,
    Initial,
    DirectoryIndex,
    PartitionSize,
    PerfectHash,
    PerfectHashWithOverflow,
    OnDemandMetaData,
    RemovedOnDemandMetaData,
    ReplaceIoChunkHashWithIoHash,
    AddedSourceHashes,
    ContainerEncryptionMethod,
    TocPatchFlags,
    EncryptedTocSections,
};

enum class EIoContainerFlags : std::uint8_t { None = 0, Compressed = 1, Encrypted = 2, Signed = 4, Indexed = 8, OnDemand = 16, Patch = 32 };

struct FIoStoreTocCompressedBlockEntry {
    std::uint64_t offset;
    std::uint32_t compressedSize;
    std::uint32_t uncompressedSize;
    std::uint8_t compressionMethodIndex;
};

struct FIoOffsetAndLength {
    std::uint64_t offset;
    std::uint64_t length;
};

struct FIoDirectoryIndexEntry {
    std::uint32_t name;
    std::uint32_t firstChild;
    std::uint32_t nextSibling;
    std::uint32_t firstFile;
};
struct FIoFileIndexEntry {
    std::uint32_t name;
    std::uint32_t nextFile;
    std::uint32_t userData;
};

//! Fortnite has 54 MB of block entries, so a page of them stays on disk until a chunk needs it.
class TocBlockTable {
public:
    TocBlockTable() = default;
    TocBlockTable(std::uint64_t tableOffset, std::size_t count, std::size_t stride);

    std::size_t getCount() const { return count; }
    Result<FIoStoreTocCompressedBlockEntry> getBlock(const FileSource& file, std::size_t index) const;

private:
    struct Page {
        std::once_flag once;
        Result<std::unique_ptr<std::byte[]>> entries;
    };

    std::uint64_t tableOffset = 0;
    std::size_t count = 0;
    std::size_t stride = 0;
    std::unique_ptr<Page[]> pages;
};

class IoStoreToc {
public:
    IoStoreToc() = default;
    IoStoreToc(IoStoreToc&&) noexcept = default;
    IoStoreToc& operator=(IoStoreToc&&) noexcept = default;

    EIoStoreTocVersion getVersion() const { return version; }
    std::uint64_t getContainerId() const { return containerId; }
    FGuid getEncryptionKeyGuid() const { return encryptionKeyGuid; }
    //! FragPunk encrypts the global container without setting its flag.
    bool isEncrypted() const {
        return (flags & static_cast<std::uint8_t>(EIoContainerFlags::Encrypted)) != 0 || (game == EGame::GAME_FragPunk && name.contains("global"));
    }
    bool isIndexed() const { return (flags & static_cast<std::uint8_t>(EIoContainerFlags::Indexed)) != 0; }
    EncryptionMethod getEncryptionMethod() const { return encryptionMethod; }
    std::uint32_t getCompressionBlockSize() const { return compressionBlockSize; }
    std::uint32_t getPartitionCount() const { return partitionCount; }
    std::uint64_t getPartitionSize() const { return partitionSize; }

    std::size_t getChunkCount() const { return chunkIds.size(); }
    const FIoChunkId& getChunkId(std::size_t index) const { return chunkIds[index]; }
    FIoOffsetAndLength getOffsetAndLength(std::size_t index) const;
    std::size_t getBlockCount() const { return blocks.getCount(); }
    Result<FIoStoreTocCompressedBlockEntry> getBlock(std::size_t index) const { return blocks.getBlock(*file, index); }
    std::span<const std::byte> getIv(std::size_t index) const { return ivs.subspan(index * 12, 12); }
    std::size_t getCompressionMethodCount() const { return methodNames.size(); }
    std::string_view getCompressionMethodName(std::size_t index) const { return methodNames[index]; }
    std::int64_t findChunk(const FIoChunkId& id) const;

    bool hasDirectoryIndex() const { return !directoryIndex.empty(); }
    EGame getGame() const { return game; }
    std::string_view getName() const { return name; }

private:
    friend Result<IoStoreToc> readToc(std::unique_ptr<FileSource> file, EGame game);
    friend class IoStoreContainer;

    std::unique_ptr<FileSource> file;
    std::unique_ptr<std::byte[]> bytes;
    EIoStoreTocVersion version = EIoStoreTocVersion::Invalid;
    std::uint64_t containerId = 0;
    FGuid encryptionKeyGuid;
    std::uint8_t flags = 0;
    EncryptionMethod encryptionMethod = EncryptionMethod::None;
    std::uint32_t compressionBlockSize = 0;
    std::uint32_t partitionCount = 1;
    std::uint64_t partitionSize = ~0ull;
    std::span<const FIoChunkId> chunkIds;
    std::span<const std::byte> offsetLengths;
    std::span<const std::byte> perfectHashSeeds;
    std::span<const std::byte> chunksWithoutPerfectHash;
    TocBlockTable blocks;
    std::span<const std::byte> ivs;
    std::span<std::byte> encryptedChunkIds;
    std::array<std::byte, 12> runtimeSectionIv{};
    std::vector<std::string_view> methodNames;
    std::vector<std::byte> directoryIndex;
    std::vector<std::byte> decodedOffsetLengths;
    EGame game = EGame::GAME_UE4_0;
    std::string name;
};

Result<IoStoreToc> readToc(std::unique_ptr<FileSource> file, EGame game);

class IoStoreContainer {
public:
    IoStoreContainer(IoStoreToc toc, std::vector<std::unique_ptr<FileSource>> partitions, std::vector<const Decompressor*> decompressors,
                     const Decryptor* decryptor);
    IoStoreContainer(IoStoreContainer&&) noexcept = default;
    ~IoStoreContainer();

    const IoStoreToc& getToc() const { return toc; }
    std::size_t getChunkCount() const { return toc.getChunkCount(); }
    std::uint64_t getChunkSize(std::size_t index) const { return toc.getOffsetAndLength(index).length; }

    Result<void> read(std::size_t chunkIndex, std::uint64_t offset, std::span<std::byte> output, std::stop_token stop = {}) const;
    Result<void> decryptChunkIds();
    Result<std::vector<std::byte>> takeDirectoryIndex();

private:
    DecryptRequest makeTocRequest(std::span<std::byte> data) const;

    IoStoreToc toc;
    std::vector<std::unique_ptr<FileSource>> partitions;
    std::vector<const Decompressor*> decompressors;
    const Decryptor* decryptor;
};

}
