#include "CppUE5Parse/VFS/IoStore.h"

#include <algorithm>
#include <array>
#include <cstring>

#include "CppUE5Parse/Core/ByteReader.h"
#include "CppUE5Parse/Core/Check.h"
#include "CppUE5Parse/GameTypes/MarvelRivals/MarvelRivalsAes.h"
#include "CppUE5Parse/GameTypes/ProSpi/ProSpiDecrypt.h"
#include "CppUE5Parse/GameTypes/SleeplessWilds/SleeplessWildsOodle.h"
#include "CppUE5Parse/VFS/BlockReader.h"

namespace ue5parse {

namespace {

constexpr std::size_t tocHeaderSize = 144;
constexpr std::size_t blocksPerPage = 256;
constexpr std::uint8_t tocMagic[16] = {0x2D, 0x3D, 0x3D, 0x2D, 0x2D, 0x3D, 0x3D, 0x2D, 0x2D, 0x3D, 0x3D, 0x2D, 0x2D, 0x3D, 0x3D, 0x2D};

std::uint64_t readBigEndian40(const std::byte* bytes) {
    std::uint64_t value = 0;
    for (int i = 0; i < 5; i++)
        value = (value << 8) | static_cast<std::uint8_t>(bytes[i]);
    return value;
}

std::int32_t readInt32At(std::span<const std::byte> bytes, std::size_t index) {
    std::int32_t value;
    std::memcpy(&value, bytes.data() + index * 4, 4);
    return value;
}

}

FIoChunkId FIoChunkId::create(std::uint64_t id, std::uint16_t index, EIoChunkType type) {
    FIoChunkId chunk;
    std::memcpy(chunk.bytes, &id, 8);
    chunk.bytes[8] = static_cast<std::uint8_t>(index >> 8);
    chunk.bytes[9] = static_cast<std::uint8_t>(index);
    chunk.bytes[11] = static_cast<std::uint8_t>(type);
    return chunk;
}

FIoChunkId FIoChunkId::createUE4(std::uint64_t id, EIoChunkTypeUE4 type) {
    return create(id, 0, static_cast<EIoChunkType>(type));
}

FIoChunkId FIoChunkId::create(std::uint64_t id, std::uint16_t index, EIoChunkType type, EGame game) {
    if (game >= EGame::GAME_UE5_0)
        return create(id, index, type);
    switch (type) {
    case EIoChunkType::ExportBundleData:
        return createUE4(id, EIoChunkTypeUE4::ExportBundleData);
    case EIoChunkType::BulkData:
        return createUE4(id, EIoChunkTypeUE4::BulkData);
    case EIoChunkType::OptionalBulkData:
        return createUE4(id, EIoChunkTypeUE4::OptionalBulkData);
    case EIoChunkType::MemoryMappedBulkData:
        return createUE4(id, EIoChunkTypeUE4::MemoryMappedBulkData);
    case EIoChunkType::ContainerHeader:
        return createUE4(id, EIoChunkTypeUE4::ContainerHeader);
    default:
        return {};
    }
}

std::uint64_t FIoChunkId::getId() const {
    std::uint64_t id;
    std::memcpy(&id, bytes, 8);
    return id;
}

std::uint64_t FIoChunkId::hashWithSeed(std::int32_t seed) const {
    std::uint64_t hash = seed != 0 ? static_cast<std::uint64_t>(static_cast<std::int64_t>(seed)) : 0xcbf29ce484222325ull;
    for (std::uint8_t byte : bytes)
        hash = (hash * 0x00000100000001B3ull) ^ byte;
    return hash;
}

FIoOffsetAndLength IoStoreToc::getOffsetAndLength(std::size_t index) const {
    const std::byte* entry = offsetLengths.data() + index * 10;
    return {readBigEndian40(entry), readBigEndian40(entry + 5)};
}

TocBlockTable::TocBlockTable(std::uint64_t tableOffset, std::size_t count, std::size_t stride)
    : tableOffset(tableOffset), count(count), stride(stride), pages(std::make_unique<Page[]>((count + blocksPerPage - 1) / blocksPerPage)) {}

Result<FIoStoreTocCompressedBlockEntry> TocBlockTable::getBlock(const FileSource& file, std::size_t index) const {
    std::size_t pageIndex = index / blocksPerPage;
    Page& page = pages[pageIndex];
    std::call_once(page.once, [&] {
        std::size_t first = pageIndex * blocksPerPage;
        std::size_t size = std::min(blocksPerPage, count - first) * stride;
        auto entries = std::make_unique_for_overwrite<std::byte[]>(size);
        Result<void> read = file.read(tableOffset + std::uint64_t(first) * stride, {entries.get(), size});
        if (read)
            page.entries = std::move(entries);
        else
            page.entries = std::unexpected(read.error());
    });
    if (!page.entries)
        return std::unexpected(page.entries.error());
    const std::byte* entry = page.entries->get() + index % blocksPerPage * stride;
    std::uint64_t offsetAndSize;
    std::uint32_t sizeAndMethod;
    std::memcpy(&offsetAndSize, entry, 8);
    std::memcpy(&sizeAndMethod, entry + 8, 4);
    return FIoStoreTocCompressedBlockEntry{offsetAndSize & ((1ull << 40) - 1), static_cast<std::uint32_t>((offsetAndSize >> 40) & 0xFFFFFF),
                                           sizeAndMethod & 0xFFFFFF, static_cast<std::uint8_t>(sizeAndMethod >> 24)};
}

std::int64_t IoStoreToc::findChunk(const FIoChunkId& id) const {
    std::size_t count = chunkIds.size();
    if (count == 0)
        return -1;
    std::size_t seedCount = perfectHashSeeds.size() / 4;
    if (seedCount > 0) {
        std::int32_t seed = readInt32At(perfectHashSeeds, id.hashWithSeed(0) % seedCount);
        if (seed == 0)
            return -1;
        std::size_t slot;
        if (seed < 0) {
            std::uint64_t direct = static_cast<std::uint64_t>(-static_cast<std::int64_t>(seed) - 1);
            if (direct >= count) {
                for (std::size_t i = 0; i < chunksWithoutPerfectHash.size() / 4; i++) {
                    std::int32_t index = readInt32At(chunksWithoutPerfectHash, i);
                    if (index >= 0 && static_cast<std::size_t>(index) < count && chunkIds[index] == id)
                        return index;
                }
                return -1;
            }
            slot = static_cast<std::size_t>(direct);
        } else {
            slot = static_cast<std::size_t>(id.hashWithSeed(seed) % count);
        }
        return chunkIds[slot] == id ? static_cast<std::int64_t>(slot) : -1;
    }
    for (std::size_t i = 0; i < count; i++)
        if (chunkIds[i] == id)
            return static_cast<std::int64_t>(i);
    return -1;
}

namespace {

struct TocCounts {
    EIoStoreTocVersion version = EIoStoreTocVersion::Invalid;
    std::uint64_t containerId = 0;
    FGuid encryptionKeyGuid;
    std::uint8_t flags = 0;
    EncryptionMethod encryptionMethod = EncryptionMethod::None;
    std::uint32_t compressionBlockSize = 0;
    std::uint32_t partitionCount = 1;
    std::uint64_t partitionSize = ~0ull;
    std::uint32_t entries = 0;
    std::uint32_t blocks = 0;
    std::uint32_t methodNames = 0;
    std::uint32_t methodNameLength = 0;
    std::uint32_t blockStride = 12;
    std::uint32_t directoryIndexSize = 0;
    std::uint32_t perfectHashSeeds = 0;
    std::uint32_t withoutPerfectHash = 0;
    std::uint32_t ivs = 0;
    std::uint32_t sectionIvs = 0;
    std::uint64_t chunkIdsSize = 0;

    std::uint64_t getBlocksStart() const {
        return tocHeaderSize + chunkIdsSize + std::uint64_t(entries) * 10 + std::uint64_t(perfectHashSeeds) * 4 + std::uint64_t(withoutPerfectHash) * 4;
    }
    std::uint64_t getBlocksEnd() const { return getBlocksStart() + std::uint64_t(blocks) * blockStride; }
    std::uint64_t getTablesEnd() const { return getBlocksEnd() + (std::uint64_t(ivs) + sectionIvs) * 12 + std::uint64_t(methodNames) * methodNameLength; }
};

Result<TocCounts> parseTocHeader(std::span<const std::byte> data, EGame game) {
    ByteReader reader{data};
    if (std::memcmp(data.data(), tocMagic, sizeof(tocMagic)) != 0)
        return fail(ErrorCode::BadMagic, "parseToc.magic");
    reader.skip(16);
    TocCounts counts;
    EIoStoreTocVersion version = static_cast<EIoStoreTocVersion>(reader.read<std::uint8_t>());
    reader.skip(3);
    std::uint32_t headerSize = reader.read<std::uint32_t>();
    counts.entries = reader.read<std::uint32_t>();
    counts.blocks = reader.read<std::uint32_t>();
    std::uint32_t blockEntrySize = reader.read<std::uint32_t>();
    counts.methodNames = reader.read<std::uint32_t>();
    counts.methodNameLength = reader.read<std::uint32_t>();
    std::uint32_t compressionBlockSize = reader.read<std::uint32_t>();
    counts.directoryIndexSize = reader.read<std::uint32_t>();
    std::uint32_t partitionCount = reader.read<std::uint32_t>();
    std::uint64_t containerId = reader.read<std::uint64_t>();
    FGuid encryptionKeyGuid = reader.read<FGuid>();
    std::uint8_t flags = reader.read<std::uint8_t>();
    std::uint8_t storedMethod = reader.read<std::uint8_t>();
    reader.skip(2);
    EncryptionMethod encryptionMethod = EncryptionMethod::None;
    counts.perfectHashSeeds = reader.read<std::uint32_t>();
    std::uint64_t partitionSize = reader.read<std::uint64_t>();
    counts.withoutPerfectHash = reader.read<std::uint32_t>();
    reader.skip(4);
    counts.ivs = reader.read<std::uint32_t>();
    std::uint32_t storedChunkIdsSize = reader.read<std::uint32_t>();
    if (reader.hasFailed())
        return std::unexpected(reader.getError());

    if (version == EIoStoreTocVersion::Invalid)
        return fail(ErrorCode::UnsupportedVersion, "parseToc.version");
    if (headerSize != tocHeaderSize)
        return fail(ErrorCode::InvalidData, "parseToc.headerSize");
    //! FragPunk follows each 12-byte block entry with four more bytes.
    if (game == EGame::GAME_FragPunk)
        counts.blockStride = 16;
    else if (blockEntrySize != 12)
        return fail(ErrorCode::InvalidData, "parseToc.blockEntrySize");
    if (compressionBlockSize == 0)
        return fail(ErrorCode::InvalidData, "parseToc.blockSize");
    if (version < EIoStoreTocVersion::PartitionSize) {
        partitionCount = 1;
        partitionSize = ~0ull;
    }
    if (partitionCount == 0 || partitionSize == 0)
        return fail(ErrorCode::InvalidData, "parseToc.partitions");
    bool encrypted = (flags & static_cast<std::uint8_t>(EIoContainerFlags::Encrypted)) != 0;
    bool indexed = (flags & static_cast<std::uint8_t>(EIoContainerFlags::Indexed)) != 0;
    if (version < EIoStoreTocVersion::ContainerEncryptionMethod) {
        encryptionMethod = encrypted ? EncryptionMethod::AesEcb : EncryptionMethod::None;
        counts.ivs = 0;
    } else {
        encryptionMethod = static_cast<EncryptionMethod>(storedMethod);
    }
    if (version < EIoStoreTocVersion::PerfectHash)
        counts.perfectHashSeeds = 0;
    if (version < EIoStoreTocVersion::PerfectHashWithOverflow)
        counts.withoutPerfectHash = 0;
    if (version < EIoStoreTocVersion::DirectoryIndex || !indexed)
        counts.directoryIndexSize = 0;
    const bool sectionsLayout = version >= EIoStoreTocVersion::EncryptedTocSections;
    std::size_t expectedIvs = 0;
    if (encryptionMethod == EncryptionMethod::AesCtr)
        expectedIvs = std::size_t(counts.blocks) + (indexed && !sectionsLayout ? 1 : 0);
    counts.chunkIdsSize = std::uint64_t(counts.entries) * sizeof(FIoChunkId);
    if (sectionsLayout && encrypted && encryptionMethod == EncryptionMethod::AesCtr) {
        if (storedChunkIdsSize < counts.chunkIdsSize)
            return fail(ErrorCode::InvalidData, "parseToc.chunkIdsSize");
        counts.chunkIdsSize = storedChunkIdsSize;
        counts.sectionIvs = 2;
    }
    if (counts.ivs != expectedIvs)
        return fail(ErrorCode::InvalidData, "parseToc.ivCount");

    counts.version = version;
    counts.compressionBlockSize = compressionBlockSize;
    counts.partitionCount = partitionCount;
    counts.partitionSize = partitionSize;
    counts.containerId = containerId;
    counts.encryptionKeyGuid = encryptionKeyGuid;
    counts.flags = flags;
    counts.encryptionMethod = encryptionMethod;
    return counts;
}

}

namespace {

constexpr std::string_view theFinalsTocKey = "0x5A4741BC469E10E569D48057B7AB43320388C9748759663BB5D13E201CA2052E";
constexpr std::string_view needForSpeedMobileTocKey = "0xB71C91417A3790F27BE3852C6775EBF39D88BEABC0CDDCF721F7B2F0CA69FA12";

//! The Finals and Arc Raiders encrypt the TOC after its header with a built-in key.
class EncryptedTocSource final : public FileSource {
public:
    EncryptedTocSource(std::unique_ptr<FileSource> file, const AesKey& key)
        : file(std::move(file)), key(key), encryptedEnd(this->file->getSize() / aesBlock * aesBlock) {}

    std::string_view getName() const noexcept override { return file->getName(); }
    std::uint64_t getSize() const noexcept override { return file->getSize(); }
    Result<void> read(std::uint64_t offset, std::span<std::byte> buffer) const noexcept override {
        static_assert(tocHeaderSize % aesBlock == 0);
        std::uint64_t end = offset + buffer.size();
        std::uint64_t alignedStart = offset / aesBlock * aesBlock;
        std::uint64_t alignedEnd = std::max(end, std::min(alignUp(end, aesBlock), encryptedEnd));
        std::vector<std::byte> bytes(static_cast<std::size_t>(alignedEnd - alignedStart));
        Result<void> read = file->read(alignedStart, bytes);
        if (!read)
            return read;
        std::uint64_t decryptStart = std::max<std::uint64_t>(alignedStart, tocHeaderSize);
        std::uint64_t decryptEnd = std::min(alignedEnd, encryptedEnd);
        if (decryptStart < decryptEnd)
            decryptAesEcb(key,
                          std::span(bytes).subspan(static_cast<std::size_t>(decryptStart - alignedStart), static_cast<std::size_t>(decryptEnd - decryptStart)));
        std::memcpy(buffer.data(), bytes.data() + (offset - alignedStart), buffer.size());
        return {};
    }

private:
    std::unique_ptr<FileSource> file;
    AesKey key;
    std::uint64_t encryptedEnd;
};

//! ArcheAge Chronicles writes its own TOC magic and eight more bytes after the version; this view drops them so the header has the engine layout.
class ArcheAgeChroniclesTocSource final : public FileSource {
public:
    static constexpr std::string_view magic = "X5=IoStore=Toc=!";
    static constexpr std::size_t extraOffset = 20;
    static constexpr std::size_t extraSize = 8;
    using Header = std::array<std::byte, tocHeaderSize>;

    ArcheAgeChroniclesTocSource(std::unique_ptr<FileSource> file, const Header& header) : file(std::move(file)), header(header) {}

    std::string_view getName() const noexcept override { return file->getName(); }
    std::uint64_t getSize() const noexcept override { return file->getSize() - extraSize; }
    Result<void> read(std::uint64_t offset, std::span<std::byte> buffer) const noexcept override {
        if (offset >= header.size())
            return file->read(offset + extraSize, buffer);
        std::size_t start = static_cast<std::size_t>(offset);
        std::size_t inHeader = std::min(buffer.size(), header.size() - start);
        std::memcpy(buffer.data(), header.data() + start, inHeader);
        if (inHeader == buffer.size())
            return {};
        return file->read(header.size() + extraSize, buffer.subspan(inHeader));
    }

private:
    std::unique_ptr<FileSource> file;
    Header header;
};

Result<std::unique_ptr<FileSource>> openArcheAgeChroniclesToc(std::unique_ptr<FileSource> file) {
    using Source = ArcheAgeChroniclesTocSource;
    std::array<std::byte, tocHeaderSize + Source::extraSize> stored;
    if (file->getSize() < stored.size())
        return fail(ErrorCode::ReadPastEnd, "parseToc.header");
    Result<void> read = file->read(0, stored);
    if (!read)
        return std::unexpected(read.error());
    if (std::memcmp(stored.data(), Source::magic.data(), Source::magic.size()) != 0)
        return fail(ErrorCode::BadMagic, "parseToc.magic");
    Source::Header header;
    std::memcpy(header.data(), stored.data(), Source::extraOffset);
    std::memcpy(header.data() + Source::extraOffset, stored.data() + Source::extraOffset + Source::extraSize, header.size() - Source::extraOffset);
    std::memcpy(header.data(), tocMagic, sizeof(tocMagic));
    std::uint32_t headerSize = 0;
    std::memcpy(&headerSize, header.data() + Source::extraOffset, sizeof(headerSize));
    headerSize -= Source::extraSize;
    std::memcpy(header.data() + Source::extraOffset, &headerSize, sizeof(headerSize));
    return std::make_unique<Source>(std::move(file), header);
}

Result<std::unique_ptr<FileSource>> openToc(std::unique_ptr<FileSource> file, EGame game) {
    if (game == EGame::GAME_ArcheAgeChronicles)
        return openArcheAgeChroniclesToc(std::move(file));
    if (game != EGame::GAME_TheFinals && game != EGame::GAME_ArcRaiders)
        return file;
    Result<AesKey> key = parseAesKey(theFinalsTocKey);
    if (!key)
        return std::unexpected(key.error());
    return std::make_unique<EncryptedTocSource>(std::move(file), *key);
}

}

Result<IoStoreToc> readToc(std::unique_ptr<FileSource> storedFile, EGame game) {
    Result<std::unique_ptr<FileSource>> opened = openToc(std::move(storedFile), game);
    if (!opened)
        return std::unexpected(opened.error());
    std::unique_ptr<FileSource> file = std::move(*opened);
    std::uint64_t fileSize = file->getSize();
    if (fileSize < tocHeaderSize)
        return fail(ErrorCode::ReadPastEnd, "parseToc.header");
    std::byte header[tocHeaderSize];
    Result<void> headerRead = file->read(0, header);
    if (!headerRead)
        return std::unexpected(headerRead.error());
    Result<TocCounts> counts = parseTocHeader(header, game);
    if (!counts)
        return std::unexpected(counts.error());
    IoStoreToc toc;
    toc.version = counts->version;
    toc.containerId = counts->containerId;
    toc.encryptionKeyGuid = counts->encryptionKeyGuid;
    toc.flags = counts->flags;
    toc.encryptionMethod = counts->encryptionMethod;
    toc.compressionBlockSize = counts->compressionBlockSize;
    toc.partitionCount = counts->partitionCount;
    toc.partitionSize = counts->partitionSize;
    toc.game = game;
    toc.name = std::string(file->getName());

    std::uint64_t tablesEnd = counts->getTablesEnd();
    std::uint64_t directoryStart = tablesEnd;
    if ((toc.flags & static_cast<std::uint8_t>(EIoContainerFlags::Signed)) != 0) {
        std::uint32_t hashSize = 0;
        if (tablesEnd + 4 > fileSize)
            return fail(ErrorCode::ReadPastEnd, "parseToc.signatures");
        Result<void> read = file->read(tablesEnd, std::as_writable_bytes(std::span(&hashSize, 1)));
        if (!read)
            return std::unexpected(read.error());
        //! A TOC with encrypted sections has a third signature, over the IVs.
        directoryStart += 4 + std::uint64_t(hashSize) * (counts->sectionIvs > 0 ? 3 : 2) + std::uint64_t(counts->blocks) * 20;
    }
    if (toc.version >= EIoStoreTocVersion::TocPatchFlags && (toc.flags & static_cast<std::uint8_t>(EIoContainerFlags::Patch)) != 0)
        directoryStart += counts->entries;
    if (tablesEnd > fileSize || directoryStart + counts->directoryIndexSize > fileSize)
        return fail(ErrorCode::ReadPastEnd, "parseToc.tables");
    //! A 32-bit target (WebAssembly) cannot hold tables above 4 GiB in memory.
    if (tablesEnd > SIZE_MAX)
        return fail(ErrorCode::InvalidData, "readToc.size");

    std::size_t blocksStart = static_cast<std::size_t>(counts->getBlocksStart());
    std::size_t size = blocksStart + static_cast<std::size_t>(tablesEnd - counts->getBlocksEnd());
    auto bytes = std::make_unique_for_overwrite<std::byte[]>(size);
    Result<void> read = file->read(0, {bytes.get(), blocksStart});
    if (read)
        read = file->read(counts->getBlocksEnd(), {bytes.get() + blocksStart, size - blocksStart});
    if (!read)
        return std::unexpected(read.error());
    if (counts->directoryIndexSize > 0) {
        toc.directoryIndex.resize(counts->directoryIndexSize);
        Result<void> index = file->read(directoryStart, toc.directoryIndex);
        if (!index)
            return std::unexpected(index.error());
    }

    ByteReader reader{{bytes.get(), size}};
    reader.seek(tocHeaderSize);
    std::span<const std::byte> ids = reader.readBytes(static_cast<std::size_t>(counts->chunkIdsSize));
    toc.offsetLengths = reader.readBytes(std::size_t(counts->entries) * 10);
    //! Need for Speed Mobile encrypts the chunk offsets of every container but the global one with a built-in key.
    if (game == EGame::GAME_NeedForSpeedMobile && !file->getName().ends_with("global.utoc") && !reader.hasFailed()) {
        std::size_t stored = toc.offsetLengths.size();
        std::size_t aligned = static_cast<std::size_t>(alignUp(stored, aesBlock));
        std::size_t start = static_cast<std::size_t>(toc.offsetLengths.data() - bytes.get());
        if (start + aligned > tablesEnd)
            return fail(ErrorCode::ReadPastEnd, "parseToc.offsets");
        Result<AesKey> key = parseAesKey(needForSpeedMobileTocKey);
        if (!key)
            return std::unexpected(key.error());
        toc.decodedOffsetLengths.resize(aligned);
        Result<void> encrypted = file->read(start, toc.decodedOffsetLengths);
        if (!encrypted)
            return std::unexpected(encrypted.error());
        decryptAesEcb(*key, toc.decodedOffsetLengths);
        toc.decodedOffsetLengths.resize(stored);
        toc.offsetLengths = toc.decodedOffsetLengths;
    }
    toc.perfectHashSeeds = reader.readBytes(std::size_t(counts->perfectHashSeeds) * 4);
    toc.chunksWithoutPerfectHash = reader.readBytes(std::size_t(counts->withoutPerfectHash) * 4);
    toc.blocks = TocBlockTable(counts->getBlocksStart(), counts->blocks, counts->blockStride);
    toc.ivs = reader.readBytes(std::size_t(counts->ivs) * 12);
    if (counts->sectionIvs > 0) {
        toc.encryptedChunkIds = {bytes.get() + tocHeaderSize, ids.size()};
        toc.runtimeSectionIv = reader.read<std::array<std::byte, 12>>();
        reader.skip(12);
    }
    std::span<const std::byte> names = reader.readBytes(std::size_t(counts->methodNames) * counts->methodNameLength);
    if (reader.hasFailed())
        return std::unexpected(reader.getError());
    static_assert(alignof(FIoChunkId) == 1);
    toc.chunkIds = {reinterpret_cast<const FIoChunkId*>(ids.data()), counts->entries};
    toc.methodNames.push_back("None");
    for (std::uint32_t i = 0; i < counts->methodNames; i++) {
        const char* name = reinterpret_cast<const char*>(names.data() + std::size_t(i) * counts->methodNameLength);
        toc.methodNames.push_back(std::string_view(name, strnlen(name, counts->methodNameLength)));
    }
    toc.bytes = std::move(bytes);
    toc.file = std::move(file);
    return toc;
}

IoStoreContainer::IoStoreContainer(IoStoreToc toc, std::vector<std::unique_ptr<FileSource>> partitions, std::vector<const Decompressor*> decompressors,
                                   const Decryptor* decryptor)
    : toc(std::move(toc)), partitions(std::move(partitions)), decompressors(std::move(decompressors)), decryptor(decryptor) {
    UE5PARSE_CHECK(this->partitions.size() == this->toc.getPartitionCount());
    UE5PARSE_CHECK(this->decompressors.size() == this->toc.getCompressionMethodCount());
}

IoStoreContainer::~IoStoreContainer() {
    forgetDecodedBlocks();
}

namespace {

class IoStoreBlocks final : public BlockList {
public:
    IoStoreBlocks(const IoStoreToc& toc, std::span<const std::unique_ptr<FileSource>> partitions, std::span<const Decompressor* const> decompressors,
                  const Decryptor* decryptor, std::size_t firstChunkBlock, std::uint64_t encryptedLimit)
        : toc(toc), partitions(partitions), decompressors(decompressors), decryptor(decryptor), firstChunkBlock(firstChunkBlock),
          encryptedLimit(encryptedLimit) {}

    Result<StoredBlock> getBlock(std::size_t index) const override {
        if (index >= toc.getBlockCount())
            return fail(ErrorCode::InvalidData, "IoStoreContainer.read.blocks", index);
        Result<FIoStoreTocCompressedBlockEntry> found = toc.getBlock(index);
        if (!found)
            return std::unexpected(found.error());
        const FIoStoreTocCompressedBlockEntry& entry = *found;
        if (entry.compressionMethodIndex >= decompressors.size())
            return fail(ErrorCode::UnknownCompression, "IoStoreContainer.read.method", entry.offset);
        std::uint64_t partition = entry.offset / toc.getPartitionSize();
        if (partition >= partitions.size())
            return fail(ErrorCode::InvalidData, "IoStoreContainer.partition", entry.offset);
        if (toc.isEncrypted() && decryptor == nullptr)
            return fail(ErrorCode::MissingKey, "IoStoreContainer.decryptor", entry.offset);
        StoredBlock block;
        block.file = partitions[partition].get();
        block.position = entry.offset % toc.getPartitionSize();
        block.compressedSize = entry.compressedSize;
        block.storedSize = toc.isEncrypted() ? static_cast<std::size_t>(alignUp(entry.compressedSize, aesBlock)) : entry.compressedSize;
        if (toc.isEncrypted() && toc.getGame() == EGame::GAME_eBaseballProSpirit)
            block.storedSize = static_cast<std::size_t>(alignUp(entry.compressedSize + proSpiTrailerSize, aesBlock));
        block.uncompressedSize = entry.uncompressedSize;
        block.decompressor = decompressors[entry.compressionMethodIndex];
        block.encrypted = toc.isEncrypted() || hasSleeplessWildsHeader(entry);
        return block;
    }

    Result<void> decrypt(std::size_t index, std::span<std::byte> stored) const override {
        Result<FIoStoreTocCompressedBlockEntry> entry = toc.getBlock(index);
        if (!entry)
            return std::unexpected(entry.error());
        if (toc.isEncrypted()) {
            Result<void> decrypted = decryptBlock(index, *entry, stored);
            if (!decrypted)
                return decrypted;
        }
        if (hasSleeplessWildsHeader(*entry))
            fixSleeplessWildsOodleHeader(stored);
        return {};
    }

private:
    bool hasSleeplessWildsHeader(const FIoStoreTocCompressedBlockEntry& entry) const {
        return toc.getGame() == EGame::GAME_SleeplessWilds && entry.compressionMethodIndex < toc.getCompressionMethodCount()
               && toc.getCompressionMethodName(entry.compressionMethodIndex) == "Oodle";
    }

    Result<void> decryptBlock(std::size_t index, const FIoStoreTocCompressedBlockEntry& entry, std::span<std::byte> stored) const {
        DecryptRequest request;
        request.data = stored;
        if (encryptedLimit != UINT64_MAX) {
            Result<std::size_t> encryptedSize = getPartialEncryptedSize(index);
            if (!encryptedSize)
                return std::unexpected(encryptedSize.error());
            request.data = stored.first(std::min(stored.size(), *encryptedSize));
        }
        if (request.data.empty())
            return {};
        request.keyGuid = toc.getEncryptionKeyGuid();
        request.method = toc.getEncryptionMethod();
        if (request.method == EncryptionMethod::AesCtr)
            std::memcpy(request.iv.data(), toc.getIv(index).data(), 12);
        request.part = EncryptedPart::CompressionBlock;
        request.containerId = toc.getContainerId();
        request.offset = entry.offset;
        request.game = toc.getGame();
        request.archiveName = toc.getName();
        return decryptor->decrypt(request);
    }

    //! CUE4Parse decrypts whole blocks while they are smaller than the encrypted bytes left, then the rest in one block.
    Result<std::size_t> getPartialEncryptedSize(std::size_t index) const {
        std::uint64_t left = encryptedLimit;
        for (std::size_t block = firstChunkBlock; block <= index && left > 0; block++) {
            Result<FIoStoreTocCompressedBlockEntry> entry = toc.getBlock(block);
            if (!entry)
                return std::unexpected(entry.error());
            std::uint64_t stored = alignUp(entry->compressedSize, aesBlock);
            if (block == index)
                return static_cast<std::size_t>(stored < left ? stored : left);
            left = stored < left ? left - stored : 0;
        }
        return 0;
    }

    const IoStoreToc& toc;
    std::span<const std::unique_ptr<FileSource>> partitions;
    std::span<const Decompressor* const> decompressors;
    const Decryptor* decryptor;
    std::size_t firstChunkBlock;
    std::uint64_t encryptedLimit;
};

//! Minds Eye encrypts the first 0x1000 bytes of a chunk; Tamas: Shadowveil encrypts as many bytes as the hash of the chunk ID gives.
std::uint64_t getEncryptedLimit(const IoStoreToc& toc, std::size_t chunkIndex) {
    if (toc.getGame() == EGame::GAME_MindsEye)
        return 0x1000;
    if (toc.getGame() == EGame::GAME_TamasShadowveil)
        return getNetEaseEncryptedSize(std::as_bytes(std::span(toc.getChunkId(chunkIndex).bytes)));
    return UINT64_MAX;
}

}

Result<void> IoStoreContainer::read(std::size_t chunkIndex, std::uint64_t offset, std::span<std::byte> output, std::stop_token stop) const {
    if (chunkIndex >= toc.getChunkCount())
        return fail(ErrorCode::MissingChunk, "IoStoreContainer.read.index");
    FIoOffsetAndLength chunk = toc.getOffsetAndLength(chunkIndex);
    if (offset > chunk.length || output.size() > chunk.length - offset)
        return fail(ErrorCode::ReadPastEnd, "IoStoreContainer.read.range", offset);
    IoStoreBlocks blocks(toc, partitions, decompressors, decryptor, static_cast<std::size_t>(chunk.offset / toc.getCompressionBlockSize()),
                         getEncryptedLimit(toc, chunkIndex));
    return readBlocks(blocks, toc.getCompressionBlockSize(), chunk.offset + offset, output, stop);
}

DecryptRequest IoStoreContainer::makeTocRequest(std::span<std::byte> data) const {
    DecryptRequest request;
    request.data = data;
    request.keyGuid = toc.getEncryptionKeyGuid();
    request.method = toc.getEncryptionMethod();
    request.part = EncryptedPart::TocDirectoryIndex;
    request.containerId = toc.getContainerId();
    request.game = toc.game;
    request.archiveName = toc.name;
    return request;
}

Result<void> IoStoreContainer::decryptChunkIds() {
    if (toc.encryptedChunkIds.empty())
        return {};
    if (decryptor == nullptr)
        return fail(ErrorCode::MissingKey, "IoStoreContainer.chunkIds");
    DecryptRequest request = makeTocRequest(toc.encryptedChunkIds);
    request.iv = toc.runtimeSectionIv;
    return decryptor->decrypt(request);
}

Result<std::vector<std::byte>> IoStoreContainer::takeDirectoryIndex() {
    std::vector<std::byte> index = std::move(toc.directoryIndex);
    toc.directoryIndex = {};
    if (!toc.isEncrypted())
        return index;
    if (decryptor == nullptr)
        return fail(ErrorCode::MissingKey, "IoStoreContainer.directoryIndex");
    DecryptRequest request = makeTocRequest(index);
    //! Dead by Daylight XORs the directory index with 36 reserved header bytes before AES.
    if (toc.game == EGame::GAME_DeadByDaylight || toc.game == EGame::GAME_DeadByDaylight_Old) {
        constexpr std::size_t reservedOffset = 104;
        constexpr std::size_t keySize = 36;
        for (std::size_t i = 0; i < index.size(); i++)
            index[i] ^= toc.bytes[reservedOffset + i % keySize];
    }
    if (!toc.encryptedChunkIds.empty()) {
        //! The chunk IDs and the directory index are one AES-CTR stream.
        request.iv = toc.runtimeSectionIv;
        request.ctrOffset = toc.encryptedChunkIds.size();
    } else if (request.method == EncryptionMethod::AesCtr) {
        std::memcpy(request.iv.data(), toc.getIv(toc.getBlockCount()).data(), 12);
    } else if (index.size() % aesBlock != 0) {
        return fail(ErrorCode::InvalidData, "IoStoreContainer.directoryIndex.size");
    }
    Result<void> done = decryptor->decrypt(request);
    if (!done)
        return std::unexpected(done.error());
    return index;
}

}
