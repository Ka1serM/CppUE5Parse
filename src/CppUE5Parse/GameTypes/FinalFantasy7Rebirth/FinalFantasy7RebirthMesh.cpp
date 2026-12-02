#include "CppUE5Parse/GameTypes/FinalFantasy7Rebirth/FinalFantasy7RebirthMesh.h"

//! The tangent decode follows shader_decode.py of github.com/nikolaybutnik/FFVII-Rebirth-Mesh-Patcher, Copyright (c) 2026 nikolaybutnik, MIT License.

#include <cmath>

#include "CppUE5Parse/Core/ByteReader.h"

namespace ue5parse {

namespace {

struct Batch {
    std::uint32_t vertexCount;
    std::uint32_t firstVertex;
    std::uint32_t triangleCount;
    std::uint32_t firstTriangle;
};

struct SectionRange {
    std::uint32_t firstBatch;
    std::uint32_t batchCount;
};

constexpr std::size_t headerSize = 28;
constexpr std::size_t batchInfoSize = 80;
constexpr std::size_t lodSize = 64;
constexpr std::size_t boundsSetSize = 416;
constexpr std::size_t lodInfoSize = 96;
constexpr std::size_t lodInfoBatchesOffset = 24;

template <class T>
std::vector<T> readArray(ByteReader& reader) {
    std::vector<T> values(reader.readCount(sizeof(T)));
    reader.readInto(std::span<T>(values));
    return values;
}

void skipArray(ByteReader& reader, std::size_t elementSize) {
    reader.skip(std::size_t(reader.readCount(elementSize)) * elementSize);
}

std::vector<SectionRange> readSectionRanges(ByteReader& reader) {
    std::uint32_t count = reader.readCount(lodInfoSize);
    std::vector<SectionRange> ranges(count);
    for (SectionRange& range : ranges) {
        std::span<const std::byte> info = reader.readBytes(lodInfoSize);
        if (reader.hasFailed())
            break;
        std::memcpy(&range, info.data() + lodInfoBatchesOffset, sizeof(range));
    }
    return ranges;
}

}

Result<std::optional<FinalFantasy7RebirthIndexBuffer>> decodeFinalFantasy7RebirthIndexBuffer(std::span<const std::byte> data) {
    ByteReader reader(data);
    reader.skip(headerSize);
    std::vector<Batch> batches = readArray<Batch>(reader);
    if (reader.hasFailed())
        return std::unexpected(reader.getError());
    if (batches.empty())
        return std::nullopt;
    std::vector<std::uint32_t> vertices = readArray<std::uint32_t>(reader);
    std::vector<std::uint32_t> triangles = readArray<std::uint32_t>(reader);
    skipArray(reader, batchInfoSize);
    skipArray(reader, lodSize);
    skipArray(reader, sizeof(std::int32_t));
    skipArray(reader, boundsSetSize);
    reader.skip(sizeof(std::int32_t));
    std::vector<std::uint32_t> sectionLods = readArray<std::uint32_t>(reader);
    std::vector<SectionRange> lods = readSectionRanges(reader);
    if (reader.hasFailed())
        return std::unexpected(reader.getError());

    std::vector<std::uint32_t> all;
    all.reserve(triangles.size() * 3);
    for (const Batch& batch : batches) {
        if (batch.firstTriangle > triangles.size() || batch.triangleCount > triangles.size() - batch.firstTriangle)
            return fail(ErrorCode::InvalidData, "decodeFinalFantasy7RebirthIndexBuffer.batch");
        for (std::uint32_t i = 0; i < batch.triangleCount; i++) {
            std::uint32_t packed = triangles[batch.firstTriangle + i];
            for (int corner = 0; corner < 3; corner++) {
                std::size_t vertex = std::size_t(batch.firstVertex) + ((packed >> (corner * 10)) & 0x3FF);
                if (vertex >= vertices.size())
                    return fail(ErrorCode::InvalidData, "decodeFinalFantasy7RebirthIndexBuffer.vertex");
                all.push_back(vertices[vertex]);
            }
        }
    }

    FinalFantasy7RebirthIndexBuffer buffer;
    buffer.sectionTriangleCounts.reserve(sectionLods.size());
    for (std::uint32_t lodIndex : sectionLods) {
        if (lodIndex >= lods.size())
            return fail(ErrorCode::InvalidData, "decodeFinalFantasy7RebirthIndexBuffer.section");
        const SectionRange& range = lods[lodIndex];
        std::size_t begin = std::size_t(range.firstBatch) * 3;
        std::size_t end = begin + std::size_t(range.batchCount) * 3;
        if (end > all.size())
            return fail(ErrorCode::InvalidData, "decodeFinalFantasy7RebirthIndexBuffer.range");
        buffer.sectionTriangleCounts.push_back(range.batchCount);
        buffer.indices.insert(buffer.indices.end(), all.begin() + static_cast<std::ptrdiff_t>(begin), all.begin() + static_cast<std::ptrdiff_t>(end));
    }
    return buffer;
}

namespace {

using Vector3 = std::array<float, 3>;

Vector3 safeNormal(Vector3 vector) {
    float lengthSquared = vector[0] * vector[0] + vector[1] * vector[1] + vector[2] * vector[2];
    if (lengthSquared < 1e-8f)
        return {};
    float scale = 1.0f / std::sqrt(lengthSquared);
    return {vector[0] * scale, vector[1] * scale, vector[2] * scale};
}

}

DecodedTangents decodeFinalFantasy7RebirthTangents(std::uint32_t packed) {
    constexpr std::uint32_t componentMask = 0x3FF;
    float u = static_cast<float>(packed & componentMask) / componentMask;
    float v = static_cast<float>(packed >> 10 & componentMask) / componentMask;
    float x = u - v;
    float y = u + v - 1.0f;
    float z = 1.0f - std::abs(x) - std::abs(y);
    Vector3 normal = safeNormal({x, y, (packed & 1u << 30) != 0 ? z : -z});

    float sign = normal[2] >= 0.0f ? -1.0f : 1.0f;
    float a = 1.0f / (normal[2] - sign);
    Vector3 basisX = {1.0f + sign * normal[0] * normal[0] * a, sign * normal[0] * normal[1] * a, sign * normal[0]};
    Vector3 basisY = {normal[0] * normal[1] * a, sign + normal[1] * normal[1] * a, normal[1]};
    std::uint32_t angle = packed >> 20 & componentMask;
    float t = static_cast<float>(angle & 0xFF) / 255.0f;
    Vector3 direction = safeNormal({(angle & 0x100) != 0 ? t : -t, (angle & 0x200) != 0 ? 1.0f - t : -(1.0f - t), 0.0f});
    Vector3 tangent = safeNormal({basisX[0] * direction[0] + basisY[0] * direction[1], basisX[1] * direction[0] + basisY[1] * direction[1],
                                  basisX[2] * direction[0] + basisY[2] * direction[1]});

    DecodedTangents tangents;
    tangents.tangentX = {tangent[0], tangent[1], tangent[2], 0.0f};
    tangents.tangentZ = {normal[0], normal[1], normal[2], (packed & 1u << 31) != 0 ? 1.0f : -1.0f};
    return tangents;
}

}
