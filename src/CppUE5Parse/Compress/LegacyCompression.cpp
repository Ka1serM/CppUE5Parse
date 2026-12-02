#include "CppUE5Parse/Compress/LegacyCompression.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

#include "CppUE5Parse/Core/ByteReader.h"

namespace ue5parse {

namespace {

constexpr std::uint32_t packageFileTag = 0x9E2A83C1;
constexpr std::uint32_t legacyBlockSize = 131072;

struct BlockSizes {
    std::uint32_t compressed = 0;
    std::uint32_t uncompressed = 0;
};

BlockSizes readBlockSizes(ByteReader& reader) {
    BlockSizes sizes;
    sizes.compressed = reader.read<std::uint32_t>();
    sizes.uncompressed = reader.read<std::uint32_t>();
    return sizes;
}

}

Result<void> decompressLegacyBlocks(std::span<const std::byte> input, std::span<std::byte> output, const Decompressor& decompressor) {
    ByteReader reader{input};
    BlockSizes tag = readBlockSizes(reader);
    if (tag.compressed != packageFileTag)
        return fail(ErrorCode::InvalidData, "decompressLegacyBlocks.tag");
    std::uint32_t blockSize = tag.uncompressed == packageFileTag ? legacyBlockSize : tag.uncompressed;
    BlockSizes total = readBlockSizes(reader);
    if (reader.hasFailed())
        return std::unexpected(reader.getError());
    if (blockSize == 0 || total.uncompressed > output.size())
        return fail(ErrorCode::InvalidData, "decompressLegacyBlocks.size");
    std::size_t blockCount = (std::size_t(total.uncompressed) + blockSize - 1) / blockSize;
    if (blockCount > reader.getRemaining() / sizeof(BlockSizes))
        return fail(ErrorCode::ReadPastEnd, "decompressLegacyBlocks.blocks");
    std::vector<BlockSizes> blocks(blockCount);
    std::uint64_t compressedSum = 0;
    std::uint64_t uncompressedSum = 0;
    for (BlockSizes& block : blocks) {
        block = readBlockSizes(reader);
        compressedSum += block.compressed;
        uncompressedSum += block.uncompressed;
    }
    if (compressedSum != total.compressed || uncompressedSum != total.uncompressed)
        return fail(ErrorCode::InvalidData, "decompressLegacyBlocks.sum");
    std::vector<std::byte> inputCopy;
    std::vector<std::byte> outputCopy;
    std::size_t outputOffset = 0;
    for (const BlockSizes& block : blocks) {
        std::span<const std::byte> compressed = reader.readBytes(block.compressed);
        if (reader.hasFailed())
            return std::unexpected(reader.getError());
        std::span<std::byte> target = output.subspan(outputOffset, block.uncompressed);
        if (decompressor.getInputSlack() > 0) {
            inputCopy.assign(compressed.size() + decompressor.getInputSlack(), std::byte{0});
            std::ranges::copy(compressed, inputCopy.begin());
            compressed = std::span<const std::byte>(inputCopy).first(block.compressed);
        }
        if (decompressor.getOutputSlack() == 0) {
            Result<void> result = decompressor.decompress(compressed, target);
            if (!result)
                return result;
        } else {
            outputCopy.resize(target.size() + decompressor.getOutputSlack());
            Result<void> result = decompressor.decompress(compressed, std::span<std::byte>(outputCopy).first(target.size()));
            if (!result)
                return result;
            std::memcpy(target.data(), outputCopy.data(), target.size());
        }
        outputOffset += block.uncompressed;
    }
    return {};
}

}
