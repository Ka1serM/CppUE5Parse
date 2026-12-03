#include "CppUE5Parse/GameTypes/MarchOfGiants/MogArchive.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>

#include "CppUE5Parse/Core/ByteReader.h"
#include "CppUE5Parse/Core/Text.h"
#include "CppUE5Parse/GameTypes/MarchOfGiants/MogKeyPool.h"

namespace ue5parse {

namespace {

constexpr std::size_t headerSize = 0x70;
constexpr std::size_t indexBlockOffset = 0x40;
constexpr std::size_t aesBlockSize = 16;
constexpr std::size_t blockIndexEntrySize = 40;
constexpr std::string_view magic = "M0Giants";
constexpr std::uint64_t headerKeyPrefix = 0x5424B1A93FB9678A;
constexpr std::uint64_t golden = 0x9E3779B97F4A7C15;

using Hash = std::array<std::byte, 16>;

AesKey getPoolKey(std::size_t index) {
    AesKey key;
    std::memcpy(key.data(), mogKeyPool.data() + index * mogKeyEntrySize, key.size());
    return key;
}

std::uint64_t alignToAes(std::uint64_t size) {
    return (size + aesBlockSize - 1) / aesBlockSize * aesBlockSize;
}

bool isCompressed(const MogBlock& block) {
    return block.compressedSize != block.size;
}

Result<MogBlock> readBlock(ByteReader& reader, std::uint64_t offset, Hash& hash) {
    reader.readInto(std::span<std::byte>(hash));
    reader.skip(8);
    std::int32_t compressedSize = reader.read<std::int32_t>();
    std::int32_t size = reader.read<std::int32_t>();
    if (reader.hasFailed())
        return std::unexpected(reader.getError());
    if (compressedSize < 0 || size < 0)
        return fail(ErrorCode::InvalidData, "openMogArchive.blockSize");
    return MogBlock{getMogBlockKey(hash), offset, static_cast<std::uint32_t>(compressedSize), static_cast<std::uint32_t>(size)};
}

Result<std::vector<std::byte>> decodeBlock(const FileSource& source, const Decompressor& zstd, const MogBlock& block) {
    std::size_t encryptedSize = alignToAes(block.compressedSize);
    std::vector<std::byte> data(encryptedSize + zstd.getInputSlack());
    std::span<std::byte> encrypted(data.data(), encryptedSize);
    Result<void> read = source.read(block.offset, encrypted);
    if (!read)
        return std::unexpected(read.error());
    decryptAesEcb(block.key, encrypted);
    if (!isCompressed(block)) {
        data.resize(block.size);
        return data;
    }
    if (block.compressedSize > encryptedSize)
        return fail(ErrorCode::InvalidData, "openMogArchive.compressedSize");
    std::vector<std::byte> output(block.size + zstd.getOutputSlack());
    Result<void> done = zstd.decompress({data.data(), block.compressedSize}, {output.data(), block.size});
    if (!done)
        return std::unexpected(done.error());
    output.resize(block.size);
    return output;
}

std::string normalizePath(std::string_view path) {
    std::string normalized(path.substr(std::min(path.find_first_not_of('/'), path.size())));
    std::ranges::replace(normalized, '\\', '/');
    return normalized;
}

}

AesKey getMogHeaderKey(std::size_t index) {
    AesKey key = getPoolKey(index);
    std::memcpy(key.data(), &headerKeyPrefix, sizeof(headerKeyPrefix));
    return key;
}

AesKey getMogBlockKey(std::span<const std::byte, 16> hash) {
    std::uint64_t seedA;
    std::uint64_t seedB;
    std::memcpy(&seedA, hash.data(), 8);
    std::memcpy(&seedB, hash.data() + 8, 8);
    std::uint64_t mixed = golden * seedB;
    std::uint64_t prefix = seedA ^ mixed;
    std::size_t index = 0;
    for (std::size_t bit = 0; bit < 8; bit++)
        index |= static_cast<std::size_t>((prefix >> (bit * 9)) & 1) << bit;
    if (mogKeyPool[index * mogKeyEntrySize + 32] != 1)
        return AesKey{};
    AesKey key = getPoolKey(index);
    if (mixed != seedA)
        std::memcpy(key.data(), &prefix, sizeof(prefix));
    return key;
}

MogArchive::MogArchive(std::unique_ptr<FileSource> source, const Decompressor& zstd, std::vector<MogBlock> blocks, std::vector<MogChunk> chunks,
                       std::vector<MogFile> files)
    : source(std::move(source)), zstd(&zstd), blocks(std::move(blocks)), chunks(std::move(chunks)), files(std::move(files)) {}

Result<void> MogArchive::readRaw(const MogBlock& block, std::uint32_t offset, std::span<std::byte> output) const {
    std::uint64_t start = offset / aesBlockSize * aesBlockSize;
    std::vector<std::byte> buffer(alignToAes(offset + output.size()) - start);
    Result<void> read = source->read(block.offset + start, buffer);
    if (!read)
        return read;
    decryptAesEcb(block.key, buffer);
    std::memcpy(output.data(), buffer.data() + (offset - start), output.size());
    return {};
}

Result<void> MogArchive::read(std::uint32_t file, std::uint64_t offset, std::span<std::byte> output, std::stop_token stop) const {
    const MogFile& entry = files[file];
    if (offset > entry.size || output.size() > entry.size - offset)
        return fail(ErrorCode::ReadPastEnd, "MogArchive.read");
    std::size_t written = 0;
    for (const MogChunk& chunk : std::span(chunks).subspan(entry.firstChunk, entry.chunkCount)) {
        if (written == output.size())
            break;
        if (stop.stop_requested())
            return fail(ErrorCode::Cancelled, "MogArchive.read");
        if (offset >= chunk.size) {
            offset -= chunk.size;
            continue;
        }
        std::span<std::byte> target = output.subspan(written, std::min<std::size_t>(chunk.size - offset, output.size() - written));
        std::uint32_t inBlock = chunk.offset + static_cast<std::uint32_t>(offset);
        if (chunk.block == mogNoBlock) {
            std::ranges::fill(target, std::byte{0});
        } else if (isCompressed(blocks[chunk.block])) {
            Result<std::vector<std::byte>> data = decodeBlock(*source, *zstd, blocks[chunk.block]);
            if (!data)
                return std::unexpected(data.error());
            std::memcpy(target.data(), data->data() + inBlock, target.size());
        } else {
            Result<void> read = readRaw(blocks[chunk.block], inBlock, target);
            if (!read)
                return read;
        }
        written += target.size();
        offset = 0;
    }
    return {};
}

Result<std::unique_ptr<MogArchive>> openMogArchive(std::unique_ptr<FileSource> source, const Decompressor& zstd, Arena& storage) {
    std::array<std::byte, headerSize> header;
    Result<void> read = source->read(0, header);
    if (!read)
        return std::unexpected(read.error());
    std::size_t keyIndex = 0;
    for (; keyIndex < mogKeyCount; keyIndex++) {
        std::array<std::byte, aesBlockSize> probe;
        std::memcpy(probe.data(), header.data(), probe.size());
        decryptAesEcb(getMogHeaderKey(keyIndex), probe);
        if (std::memcmp(probe.data(), magic.data(), magic.size()) == 0)
            break;
    }
    if (keyIndex == mogKeyCount)
        return fail(ErrorCode::BadAesKey, "openMogArchive.header");
    decryptAesEcb(getMogHeaderKey(keyIndex), header);

    Hash hash;
    ByteReader headerReader{header};
    headerReader.seek(indexBlockOffset);
    Result<MogBlock> indexBlock = readBlock(headerReader, headerSize, hash);
    if (!indexBlock)
        return std::unexpected(indexBlock.error());
    Result<std::vector<std::byte>> indexBytes = decodeBlock(*source, zstd, *indexBlock);
    if (!indexBytes)
        return std::unexpected(indexBytes.error());
    ByteReader indexReader{*indexBytes};
    std::int32_t blockCount = indexReader.read<std::int32_t>();
    if (indexReader.hasFailed() || blockCount <= 0 || static_cast<std::size_t>(blockCount) > indexReader.getRemaining() / blockIndexEntrySize)
        return fail(ErrorCode::InvalidData, "openMogArchive.blockCount");
    std::uint64_t dataOffset = headerSize + alignToAes(indexBlock->compressedSize);
    std::vector<MogBlock> blocks;
    std::map<Hash, std::uint32_t> blockByHash;
    for (std::int32_t i = 0; i < blockCount; i++) {
        std::int64_t offset = indexReader.read<std::int64_t>();
        Result<MogBlock> block = readBlock(indexReader, dataOffset + static_cast<std::uint64_t>(offset), hash);
        if (!block)
            return std::unexpected(block.error());
        if (blockByHash.try_emplace(hash, static_cast<std::uint32_t>(blocks.size())).second)
            blocks.push_back(*block);
    }

    Result<std::vector<std::byte>> tocBytes = decodeBlock(*source, zstd, blocks[0]);
    if (!tocBytes)
        return std::unexpected(tocBytes.error());
    ByteReader toc{*tocBytes};
    std::int32_t fileCount = toc.read<std::int32_t>();
    if (toc.hasFailed() || fileCount < 0)
        return fail(ErrorCode::InvalidData, "openMogArchive.fileCount");
    std::vector<MogChunk> chunks;
    std::vector<MogFile> files;
    std::unordered_map<std::string_view, std::size_t> fileByPath;
    for (std::int32_t i = 0; i < fileCount; i++) {
        bool wide = false;
        std::span<const std::byte> pathBytes = toc.readStringBytes(wide);
        std::int64_t size = toc.read<std::int64_t>();
        toc.skip(16);
        std::int32_t chunkCount = toc.read<std::int32_t>();
        if (toc.hasFailed())
            return std::unexpected(toc.getError());
        if (size < 0 || chunkCount < 0)
            return fail(ErrorCode::InvalidData, "openMogArchive.fileSize");
        MogFile file{storage.copy(normalizePath(StringView(pathBytes, wide).toString())), static_cast<std::uint64_t>(size),
                     static_cast<std::uint32_t>(chunks.size()), static_cast<std::uint32_t>(chunkCount)};
        std::uint64_t total = 0;
        for (std::int32_t j = 0; j < chunkCount; j++) {
            toc.readInto(std::span<std::byte>(hash));
            std::int32_t offset = toc.read<std::int32_t>();
            std::int32_t chunkSize = toc.read<std::int32_t>();
            if (toc.hasFailed())
                return std::unexpected(toc.getError());
            if (offset < -1 || chunkSize < 0)
                return fail(ErrorCode::InvalidData, "openMogArchive.chunkRange");
            MogChunk chunk{mogNoBlock, static_cast<std::uint32_t>(std::max(offset, 0)), static_cast<std::uint32_t>(chunkSize)};
            if (std::ranges::any_of(hash, [](std::byte value) { return value != std::byte{0}; })) {
                auto found = blockByHash.find(hash);
                if (found == blockByHash.end())
                    return fail(ErrorCode::InvalidData, "openMogArchive.missingBlock");
                if (static_cast<std::uint64_t>(chunk.offset) + chunk.size > blocks[found->second].size)
                    return fail(ErrorCode::InvalidData, "openMogArchive.chunkPastBlock");
                chunk.block = found->second;
            }
            chunks.push_back(chunk);
            total += chunk.size;
        }
        if (total != file.size)
            return fail(ErrorCode::InvalidData, "openMogArchive.chunkTotal");
        auto [found, inserted] = fileByPath.try_emplace(file.path, files.size());
        if (inserted)
            files.push_back(file);
        else
            files[found->second] = file;
    }
    return std::make_unique<MogArchive>(std::move(source), zstd, std::move(blocks), std::move(chunks), std::move(files));
}

}
