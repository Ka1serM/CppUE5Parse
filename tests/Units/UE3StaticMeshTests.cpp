#include <cmath>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Source/Runtime/CoreUObject/UObject/UObjectGlobals.h"
#include "Engine/Source/Runtime/Engine/Engine/StaticMesh.h"
#include "Engine/Source/Runtime/Engine/Materials/MaterialInterface.h"
#include "Test.h"
#include "UE3PackageBuilder.h"

namespace {

namespace rt = ue5parse::runtime;
using ue5parse::EGame;
using ue3test::ObjectWriter;
using ue3test::PackageBuilder;
using ue3test::Writer;

constexpr std::int32_t vertexCount = 3;
constexpr float positions[vertexCount][3] = {{0, 0, 0}, {100, 0, 0}, {0, 50, 25}};
constexpr float uvs[vertexCount][2] = {{0, 0}, {1, 0}, {0.25f, 0.75f}};
constexpr std::uint16_t indices[vertexCount] = {0, 2, 1};
//! UE3 packs a normal as unsigned bytes: 0xFF is 1 and 0x80 is about 0.
constexpr std::uint32_t tangentX = 0x808080FF;
constexpr std::uint32_t tangentZ = 0xFFFF8080;

bool near(float value, float expected) {
    return std::fabs(value - expected) < 0.01f;
}

bool hasElementSize(std::int32_t version) {
    return version >= 453;
}

void putBulkHeader(Writer& out, std::int32_t version, std::int32_t elementSize, std::int32_t count) {
    if (hasElementSize(version))
        out.put(elementSize);
    out.put(count);
}

void putPosition(Writer& out, std::int32_t vertex) {
    for (float value : positions[vertex])
        out.put(value);
}

void putIndexBuffer(Writer& out, std::int32_t version, std::span<const std::uint16_t> values) {
    putBulkHeader(out, version, 2, static_cast<std::int32_t>(values.size()));
    for (std::uint16_t value : values)
        out.put(value);
}

//! The section of one triangle with a material, as UE3 writes it at the version.
void putSection(Writer& out, std::int32_t version, std::int32_t material) {
    out.put(material);
    out.put<std::int32_t>(1);
    out.put<std::int32_t>(1);
    if (version >= 473)
        out.put<std::int32_t>(1);
    out.put<std::int32_t>(0);
    out.put<std::int32_t>(1);
    out.put<std::int32_t>(0);
    out.put<std::int32_t>(vertexCount - 1);
    if (version >= 492)
        out.put<std::int32_t>(0);
    if (version >= 514)
        out.put<std::int32_t>(0);
    if (version >= 618)
        out.put<std::uint8_t>(0);
}

void putVertexBuffers(Writer& out, std::int32_t version) {
    const bool separatePositions = version >= 466;
    if (separatePositions) {
        out.put<std::int32_t>(12);
        out.put(vertexCount);
        putBulkHeader(out, version, 12, vertexCount);
        for (std::int32_t vertex = 0; vertex < vertexCount; vertex++)
            putPosition(out, vertex);
    }
    const bool positionInItem = version < 472;
    const bool tangentY = version < 477;
    const bool colorInItem = version >= 434 && version < 615;
    const std::int32_t itemSize = (positionInItem ? 16 : 0) + (tangentY ? 12 : 8) + (colorInItem ? 4 : 0) + 8;
    out.put<std::int32_t>(1);
    out.put(itemSize);
    out.put(vertexCount);
    if (version >= 474)
        out.put<std::int32_t>(1);
    putBulkHeader(out, version, itemSize, vertexCount);
    for (std::int32_t vertex = 0; vertex < vertexCount; vertex++) {
        if (positionInItem) {
            putPosition(out, vertex);
            out.put<std::uint32_t>(0xFF102030);
        }
        out.put(tangentX);
        if (tangentY)
            out.put<std::uint32_t>(0x80FF8080);
        out.put(tangentZ);
        if (colorInItem)
            out.put<std::uint32_t>(0xFF405060);
        out.put(uvs[vertex][0]);
        out.put(uvs[vertex][1]);
    }
    if (version >= 615) {
        out.put<std::int32_t>(4);
        out.put<std::int32_t>(0);
    }
    if (version >= 472 && version < 686) {
        out.put<std::int32_t>(16);
        out.put<std::int32_t>(0);
    }
    out.put(vertexCount);
}

void putLOD(Writer& out, std::int32_t version, std::int32_t material) {
    ue3test::putInlineBulkData(out, 0, {}, 0);
    out.put<std::int32_t>(1);
    putSection(out, version, material);
    putVertexBuffers(out, version);
    putIndexBuffer(out, version, indices);
    putIndexBuffer(out, version, {});
    if (version < 686) {
        putBulkHeader(out, version, 16, 0);
        out.put<std::int32_t>(0);
    }
    if (version > 841)
        putIndexBuffer(out, version, {});
}

//! A UE3 static mesh with one LOD of one triangle in one section.
std::vector<std::byte> writeStaticMesh(std::int32_t version) {
    PackageBuilder package(version);
    const std::int32_t meshClass = package.addClass("Engine", "StaticMesh");
    const std::int32_t materialClass = package.addClass("Engine", "MaterialInstanceConstant");
    const std::int32_t mesh = package.addExport(meshClass, 0, "MyMesh");
    const std::int32_t material = package.addExport(materialClass, 0, "MyMaterial");
    package.setExportData(material, ObjectWriter(package).end().bytes);
    ObjectWriter object(package);
    Writer& out = object.end();
    for (float value : {50.0f, 25.0f, 12.5f, 50.0f, 25.0f, 12.5f, 57.3f})
        out.put(value);
    out.put<std::int32_t>(0);
    if (version < 315)
        out.put<std::int32_t>(0);
    const bool shortCollision = version < 209 || version > 420;
    if (version < 770) {
        putBulkHeader(out, version, shortCollision ? 32 : 36, 0);
    } else {
        out.zeros(24);
        putBulkHeader(out, version, 6, 0);
    }
    putBulkHeader(out, version, shortCollision ? 8 : 16, 0);
    out.put<std::int32_t>(18);
    if (version < 593)
        out.put<std::int32_t>(0);
    if (version >= 823) {
        out.put<std::int32_t>(0);
        out.put<std::int32_t>(0);
        out.put<std::int32_t>(0);
    }
    if (version >= 859)
        out.put<std::int32_t>(0);
    out.put<std::int32_t>(1);
    putLOD(out, version, material);
    out.put<std::int32_t>(0);
    out.zeros(12);
    if (version >= 226)
        out.put<float>(0);
    if (version >= 532) {
        out.string("");
        out.put<std::uint32_t>(0);
    }
    if (version >= 600)
        out.zeros(16);
    if (version >= 801)
        out.put<std::int32_t>(0);
    if (version >= 797)
        out.put<std::int32_t>(0);
    if (version >= 804)
        out.put<std::int32_t>(0);
    if (version >= 848)
        out.zeros(8);
    package.setExportData(mesh, out.bytes);
    return package.build();
}

struct LoadedMesh {
    std::unique_ptr<ue5parse::FileProvider> provider;
    std::unique_ptr<rt::FRuntime> runtime;
    rt::UStaticMesh* mesh = nullptr;
};

LoadedMesh loadStaticMesh(std::int32_t version) {
    LoadedMesh loaded;
    std::vector<std::pair<std::string, std::vector<std::byte>>> sources;
    sources.emplace_back("MeshPackage.upk", writeStaticMesh(version));
    loaded.provider = ue3test::mountFiles(EGame::GAME_UE3_0, std::move(sources));
    if (loaded.provider == nullptr)
        return loaded;
    loaded.runtime = std::make_unique<rt::FRuntime>(*loaded.provider);
    loaded.mesh = rt::LoadObject<rt::UStaticMesh>(nullptr, rt::FString("MeshPackage.MyMesh"));
    return loaded;
}

void checkStaticMesh(const LoadedMesh& loaded) {
    REQUIRE(loaded.mesh != nullptr);
    const rt::FStaticMeshRenderData* renderData = loaded.mesh->GetRenderData();
    REQUIRE(renderData != nullptr);
    CHECK(near(renderData->Bounds.SphereRadius, 57.3f));
    REQUIRE(renderData->LODResources.Num() == 1);
    const rt::FStaticMeshLODResources& lod = renderData->LODResources[0];
    CHECK(lod.bHasBuffers);
    REQUIRE(lod.GetNumVertices() == vertexCount);
    REQUIRE(lod.GetNumTexCoords() == 1);
    const rt::FStaticMeshVertexBuffer& vertices = lod.VertexBuffers.StaticMeshVertexBuffer;
    for (std::int32_t vertex = 0; vertex < vertexCount; vertex++) {
        const rt::FVector3f& position = lod.VertexBuffers.PositionVertexBuffer.GetVertexData()[vertex];
        CHECK(position.X == positions[vertex][0]);
        CHECK(position.Y == positions[vertex][1]);
        CHECK(position.Z == positions[vertex][2]);
        const rt::FVector2f& uv = vertices.GetVertexUV(static_cast<std::uint32_t>(vertex), 0);
        CHECK(uv.X == uvs[vertex][0]);
        CHECK(uv.Y == uvs[vertex][1]);
        const rt::FVector4f normal = vertices.VertexTangentZ(static_cast<std::uint32_t>(vertex));
        CHECK(near(normal.Z, 1.0f));
        CHECK(near(normal.X, 0.0f));
        CHECK(near(vertices.GetTangentData()[vertex].TangentX.X, 1.0f));
    }
    REQUIRE(lod.IndexBuffer.GetNumIndices() == vertexCount);
    for (std::int32_t index = 0; index < vertexCount; index++)
        CHECK(lod.IndexBuffer.GetIndex(index) == indices[index]);
    REQUIRE(lod.Sections.Num() == 1);
    const rt::FStaticMeshSection& section = lod.Sections[0];
    CHECK(section.FirstIndex == 0);
    CHECK(section.NumTriangles == 1);
    CHECK(section.MaxVertexIndex == vertexCount - 1);
    CHECK(section.bEnableCollision);
    CHECK(section.MaterialIndex == 0);
    REQUIRE(loaded.mesh->GetStaticMaterials().Num() == 1);
    const rt::UMaterialInterface* material = loaded.mesh->GetMaterial(0);
    REQUIRE(material != nullptr);
    CHECK(material->GetFName() == rt::FName("MyMaterial"));
    CHECK(loaded.mesh->GetStaticMaterials()[0].MaterialSlotName == rt::FName("MyMaterial"));
}

}

TEST(ue3StaticMeshReadsTheLODOfSeparatePositionBuffers) {
    checkStaticMesh(loadStaticMesh(845));
}

TEST(ue3StaticMeshReadsTheColorsOfTheVerticesBeforeVersion615) {
    LoadedMesh loaded = loadStaticMesh(520);
    checkStaticMesh(loaded);
    REQUIRE(loaded.mesh != nullptr);
    const rt::FColorVertexBuffer& colors = loaded.mesh->GetRenderData()->LODResources[0].VertexBuffers.ColorVertexBuffer;
    REQUIRE(colors.GetNumVertices() == vertexCount);
    CHECK(colors.VertexColor(0) == rt::FColor(0x40, 0x50, 0x60, 0xFF));
}

