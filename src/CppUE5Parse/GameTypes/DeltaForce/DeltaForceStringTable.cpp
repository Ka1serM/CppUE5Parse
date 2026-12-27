#include "CppUE5Parse/GameTypes/DeltaForce/DeltaForceStringTable.h"

#include <algorithm>
#include <cstdint>

#include "CppUE5Parse/Compress/Decompressor.h"
#include "CppUE5Parse/Core/ByteReader.h"

namespace ue5parse {

namespace {

constexpr std::uint64_t chunkTag = 0x9E2A83C1;
//! No deflate stream expands its input by more than this factor.
constexpr std::uint64_t maxDeflateRatio = 1032;

struct ChunkSizes {
    std::uint64_t compressed = 0;
    std::uint64_t uncompressed = 0;
};

ChunkSizes readChunkSizes(ByteReader& reader) {
    ChunkSizes sizes;
    sizes.compressed = reader.read<std::uint64_t>();
    sizes.uncompressed = reader.read<std::uint64_t>();
    return sizes;
}

Result<void> appendChunk(ByteReader& reader, const Decompressor& zlib, std::vector<std::byte>& output) {
    const ChunkSizes tag = readChunkSizes(reader);
    const ChunkSizes total = readChunkSizes(reader);
    if (reader.hasFailed())
        return std::unexpected(reader.getError());
    if (tag.compressed != chunkTag || tag.uncompressed == 0)
        return fail(ErrorCode::InvalidData, "decompressDeltaForceStringTable.tag");
    if (total.uncompressed / maxDeflateRatio > reader.getRemaining())
        return fail(ErrorCode::InvalidData, "decompressDeltaForceStringTable.size");
    const std::uint64_t blockCount = total.uncompressed / tag.uncompressed + (total.uncompressed % tag.uncompressed != 0 ? 1 : 0);
    if (blockCount > reader.getRemaining() / sizeof(ChunkSizes))
        return fail(ErrorCode::ReadPastEnd, "decompressDeltaForceStringTable.blocks");
    std::vector<ChunkSizes> blocks(static_cast<std::size_t>(blockCount));
    for (ChunkSizes& block : blocks)
        block = readChunkSizes(reader);
    std::size_t outputOffset = output.size();
    output.resize(outputOffset + static_cast<std::size_t>(total.uncompressed));
    for (const ChunkSizes& block : blocks) {
        if (block.compressed > reader.getRemaining() || block.uncompressed > output.size() - outputOffset)
            return fail(ErrorCode::InvalidData, "decompressDeltaForceStringTable.block");
        const auto size = static_cast<std::size_t>(block.uncompressed);
        Result<void> done = zlib.decompress(reader.readBytes(static_cast<std::size_t>(block.compressed)), std::span(output).subspan(outputOffset, size));
        if (!done)
            return done;
        outputOffset += size;
    }
    if (outputOffset != output.size())
        return fail(ErrorCode::InvalidData, "decompressDeltaForceStringTable.sum");
    return {};
}

}

Result<std::vector<std::byte>> decompressDeltaForceStringTable(std::span<const std::byte> file) {
    const Codecs codecs;
    const Decompressor& zlib = *codecs.find("Zlib");
    ByteReader reader{file};
    std::vector<std::byte> output;
    while (reader.getRemaining() > 0) {
        Result<void> chunk = appendChunk(reader, zlib, output);
        if (!chunk)
            return std::unexpected(chunk.error());
    }
    return output;
}

}
