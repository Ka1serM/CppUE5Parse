#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Source/Runtime/CoreUObject/UObject/LinkerLoad.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/UObjectGlobals.h"
#include "Engine/Source/Runtime/Engine/Engine/SkeletalMesh.h"
#include "Engine/Source/Runtime/Engine/Materials/MaterialInterface.h"
#include "Test.h"
#include "UE3PackageBuilder.h"

namespace {

namespace rt = ue5parse::runtime;
using ue5parse::EGame;
using ue3test::ObjectWriter;
using ue3test::PackageBuilder;
using ue3test::Writer;

struct Vertex {
    std::array<float, 3> position;
    std::array<std::uint8_t, 4> bones;
    std::array<std::uint8_t, 4> weights;
    std::array<float, 2> uv;
};

const std::array<Vertex, 3> vertices = {{
    {{0.0f, 0.0f, 0.0f}, {0, 0, 0, 0}, {255, 0, 0, 0}, {0.0f, 0.0f}},
    {{10.0f, 0.0f, 0.0f}, {0, 1, 0, 0}, {128, 127, 0, 0}, {1.0f, 0.0f}},
    {{0.0f, 20.0f, 5.0f}, {1, 0, 0, 0}, {255, 0, 0, 0}, {0.0f, 1.0f}},
}};

void putFloats(Writer& out, std::initializer_list<float> values) {
    for (float value : values)
        out.put(value);
}

void putBone(PackageBuilder& package, Writer& out, std::string_view name, std::array<float, 3> position, std::int32_t children, std::int32_t parent) {
    package.putName(out, name);
    out.put<std::uint32_t>(0);
    putFloats(out, {0.0f, 0.0f, 0.0f, 1.0f});
    putFloats(out, {position[0], position[1], position[2]});
    out.put(children);
    out.put(parent);
    out.put<std::uint32_t>(0xFFFFFFFF);
}

void putLOD(Writer& out) {
    out.put<std::int32_t>(1);
    out.put<std::int16_t>(0);
    out.put<std::uint16_t>(0);
    out.put<std::int32_t>(0);
    out.put<std::int32_t>(1);
    out.put<std::uint8_t>(0);
    out.put<std::uint32_t>(0);
    out.put<std::uint8_t>(2);
    out.put<std::int32_t>(2);
    out.put<std::int32_t>(3);
    for (std::uint16_t index : {0, 2, 1})
        out.put(index);
    out.put<std::int32_t>(2);
    out.put<std::int16_t>(0);
    out.put<std::int16_t>(1);
    out.put<std::int32_t>(1);
    out.put<std::int32_t>(0);
    out.put<std::int32_t>(0);
    out.put<std::int32_t>(0);
    out.put<std::int32_t>(2);
    out.put<std::uint16_t>(0);
    out.put<std::uint16_t>(1);
    out.put<std::int32_t>(0);
    out.put<std::int32_t>(3);
    out.put<std::int32_t>(2);
    out.put<std::int32_t>(0);
    out.put<std::int32_t>(3);
    out.put<std::int32_t>(2);
    out.put<std::uint8_t>(0);
    out.put<std::uint8_t>(1);
    ue3test::putInlineBulkData(out, 0, {}, 0);
    out.put<std::int32_t>(1);
    out.put<std::int32_t>(1);
    out.put<std::uint32_t>(1);
    out.put<std::uint32_t>(0);
    putFloats(out, {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f});
    out.put<std::int32_t>(36);
    out.put<std::int32_t>(static_cast<std::int32_t>(vertices.size()));
    for (const Vertex& vertex : vertices) {
        out.put<std::uint32_t>(0x7F7F7FFF);
        out.put<std::uint32_t>(0xFFFF7F7F);
        for (std::uint8_t bone : vertex.bones)
            out.put(bone);
        for (std::uint8_t weight : vertex.weights)
            out.put(weight);
        putFloats(out, {vertex.position[0], vertex.position[1], vertex.position[2], vertex.uv[0], vertex.uv[1]});
    }
    out.put<std::int32_t>(0);
    out.put<std::uint32_t>(0);
    out.put<std::uint8_t>(2);
    out.put<std::int32_t>(2);
    out.put<std::int32_t>(0);
}

std::vector<std::byte> writeSkeletalMesh() {
    PackageBuilder package;
    const std::int32_t materialClass = package.addClass("Engine", "MaterialInstanceConstant");
    const std::int32_t meshClass = package.addClass("Engine", "SkeletalMesh");
    const std::int32_t material = package.addExport(materialClass, 0, "MyMaterial");
    const std::int32_t mesh = package.addExport(meshClass, 0, "MyMesh");
    package.setExportData(material, ObjectWriter(package).end().bytes);
    ObjectWriter object(package);
    object.boolProperty("bHasVertexColors", false);
    Writer& out = object.end();
    putFloats(out, {5.0f, 10.0f, 2.5f, 5.0f, 10.0f, 2.5f, 11.5f});
    out.put<std::int32_t>(1);
    out.put(material);
    out.zeros(24);
    out.put<std::int32_t>(2);
    putBone(package, out, "Root", {0.0f, 0.0f, 0.0f}, 1, 0);
    putBone(package, out, "Child", {0.0f, 0.0f, 30.0f}, 0, 0);
    out.put<std::int32_t>(2);
    out.put<std::int32_t>(1);
    putLOD(out);
    out.put<std::int32_t>(0);
    out.put<std::int32_t>(0);
    out.put<std::int32_t>(0);
    out.put<std::int32_t>(0);
    out.put<std::int32_t>(0);
    out.put<std::int32_t>(0);
    out.put<std::uint32_t>(0);
    package.setExportData(mesh, out.bytes);
    return package.build();
}

struct LoadedMesh {
    std::unique_ptr<ue5parse::FileProvider> provider;
    std::unique_ptr<rt::FRuntime> runtime;
    rt::USkeletalMesh* mesh = nullptr;
};

std::vector<std::string> loadProblems;

void collectLoadProblem(const char* code, const rt::FString& message) {
    loadProblems.push_back(std::string(code) + ' ' + message.ToUtf8());
}

LoadedMesh loadMesh(const std::string& packageName = "MeshPackage") {
    LoadedMesh loaded;
    std::vector<std::pair<std::string, std::vector<std::byte>>> sources;
    sources.emplace_back(packageName + ".upk", writeSkeletalMesh());
    loaded.provider = ue3test::mountFiles(EGame::GAME_UE3_0, std::move(sources));
    if (loaded.provider == nullptr)
        return loaded;
    loaded.runtime = std::make_unique<rt::FRuntime>(*loaded.provider);
    loaded.mesh = rt::LoadObject<rt::USkeletalMesh>(nullptr, rt::FString(packageName + ".MyMesh"));
    return loaded;
}

}

TEST(ue3SkeletalMeshReadsAllExportBytesWithoutLoadProblems) {
    loadProblems.clear();
    rt::SetLoadProblemHandler(collectLoadProblem);
    LoadedMesh loaded = loadMesh("CleanMeshPackage");
    rt::SetLoadProblemHandler(nullptr);
    REQUIRE(loaded.mesh != nullptr);
    CHECK(loadProblems.empty());
}

TEST(ue3SkeletalMeshReadsTheReferenceSkeleton) {
    LoadedMesh loaded = loadMesh();
    REQUIRE(loaded.mesh != nullptr);
    const rt::FReferenceSkeleton& skeleton = loaded.mesh->GetRefSkeleton();
    REQUIRE(skeleton.GetRawBoneNum() == 2);
    CHECK(skeleton.GetBoneName(0) == rt::FName("Root"));
    CHECK(skeleton.GetBoneName(1) == rt::FName("Child"));
    CHECK(skeleton.GetParentIndex(0) == -1);
    CHECK(skeleton.GetParentIndex(1) == 0);
    CHECK(skeleton.GetRawRefBonePose()[1].GetTranslation().Z == 30.0);
}

TEST(ue3SkeletalMeshReadsTheMaterialsAndBounds) {
    LoadedMesh loaded = loadMesh();
    REQUIRE(loaded.mesh != nullptr);
    REQUIRE(loaded.mesh->Materials.Num() == 1);
    REQUIRE(loaded.mesh->Materials[0].MaterialInterface != nullptr);
    CHECK(loaded.mesh->Materials[0].MaterialInterface->GetName() == rt::FString("MyMaterial"));
    CHECK(loaded.mesh->GetImportedBounds().SphereRadius == 11.5);
}

TEST(ue3SkeletalMeshReadsTheLODSectionsAndIndices) {
    LoadedMesh loaded = loadMesh();
    REQUIRE(loaded.mesh != nullptr);
    const rt::FSkeletalMeshRenderData* renderData = loaded.mesh->GetResourceForRendering();
    REQUIRE(renderData != nullptr);
    REQUIRE(renderData->LODRenderData.Num() == 1);
    const rt::FSkeletalMeshLODRenderData& lod = renderData->LODRenderData[0];
    REQUIRE(lod.RenderSections.Num() == 1);
    const rt::FSkelMeshRenderSection& section = lod.RenderSections[0];
    CHECK(section.MaterialIndex == 0);
    CHECK(section.BaseIndex == 0);
    CHECK(section.NumTriangles == 1);
    CHECK(section.BaseVertexIndex == 0);
    CHECK(section.NumVertices == 3);
    CHECK(section.MaxBoneInfluences == 2);
    REQUIRE(section.BoneMap.Num() == 2);
    CHECK(section.BoneMap[1] == 1);
    REQUIRE(lod.MultiSizeIndexContainer.Num() == 3);
    CHECK(lod.MultiSizeIndexContainer.Get(1) == 2);
    REQUIRE(lod.RequiredBones.Num() == 2);
    CHECK(lod.RequiredBones[1] == 1);
}

TEST(ue3SkeletalMeshReadsTheVerticesAndInfluences) {
    LoadedMesh loaded = loadMesh();
    REQUIRE(loaded.mesh != nullptr);
    const rt::FSkeletalMeshRenderData* renderData = loaded.mesh->GetResourceForRendering();
    REQUIRE(renderData != nullptr);
    REQUIRE(renderData->LODRenderData.Num() == 1);
    const rt::FSkeletalMeshLODRenderData& lod = renderData->LODRenderData[0];
    REQUIRE(lod.GetNumVertices() == 3);
    REQUIRE(lod.GetNumTexCoords() == 1);
    const rt::TArray<rt::FVector3f>& positions = lod.StaticVertexBuffers.PositionVertexBuffer.GetVertexData();
    CHECK(positions[1].X == 10.0f);
    CHECK(positions[2].Y == 20.0f);
    CHECK(positions[2].Z == 5.0f);
    CHECK(lod.StaticVertexBuffers.StaticMeshVertexBuffer.GetVertexUV(2, 0).Y == 1.0f);
    const rt::FSkinWeightVertexBuffer& weights = lod.SkinWeightVertexBuffer;
    REQUIRE(weights.GetMaxBoneInfluences() == 4);
    CHECK(weights.GetBoneIndex(1, 1) == 1);
    CHECK(weights.GetBoneWeight(1, 0) == 128);
    CHECK(weights.GetBoneWeight(1, 1) == 127);
    CHECK(weights.GetBoneIndex(2, 0) == 1);
}
