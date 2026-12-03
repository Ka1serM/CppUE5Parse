#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/Source/Runtime/CoreUObject/UObject/LinkerLoad.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/UObjectGlobals.h"
#include "Engine/Source/Runtime/Engine/Engine/Texture2D.h"
#include "Engine/Source/Runtime/Engine/Materials/Material.h"
#include "Engine/Source/Runtime/Engine/Materials/MaterialInstanceConstant.h"
#include "Test.h"
#include "UE3PackageBuilder.h"

namespace {

namespace rt = ue5parse::runtime;
using ue5parse::EGame;
using ue3test::ObjectWriter;
using ue3test::PackageBuilder;
using ue3test::Writer;

//! Writes the tagged properties of a UE3 object, arrays of structs included.
class TagWriter {
public:
    explicit TagWriter(PackageBuilder& package) : package(package) {}

    void tag(std::string_view name, std::string_view type, std::size_t size) {
        package.putName(out, name);
        package.putName(out, type);
        out.put(static_cast<std::int32_t>(size));
        out.put<std::int32_t>(0);
    }

    void name(std::string_view propertyName, std::string_view value) {
        tag(propertyName, "NameProperty", 8);
        package.putName(out, value);
    }

    void object(std::string_view propertyName, std::int32_t value) {
        tag(propertyName, "ObjectProperty", sizeof(value));
        out.put(value);
    }

    void floatValue(std::string_view propertyName, float value) {
        tag(propertyName, "FloatProperty", sizeof(value));
        out.put(value);
    }

    void boolValue(std::string_view propertyName, bool value) {
        tag(propertyName, "BoolProperty", 0);
        out.put<std::uint8_t>(value ? 1 : 0);
    }

    void structValue(std::string_view propertyName, std::string_view structName, std::span<const std::byte> value) {
        tag(propertyName, "StructProperty", value.size());
        package.putName(out, structName);
        out.append(value);
    }

    void guid(std::uint8_t seed) {
        Writer value;
        for (std::uint8_t index = 0; index < 16; index++)
            value.put<std::uint8_t>(seed + index);
        structValue("ExpressionGUID", "Guid", value.bytes);
    }

    void arrayOfStructs(std::string_view propertyName, std::span<const std::vector<std::byte>> elements) {
        Writer value;
        value.put(static_cast<std::int32_t>(elements.size()));
        for (const std::vector<std::byte>& element : elements)
            value.append(element);
        tag(propertyName, "ArrayProperty", value.size());
        out.append(value.bytes);
    }

    std::vector<std::byte> end() {
        package.putName(out, "None");
        return std::move(out.bytes);
    }

private:
    PackageBuilder& package;
    Writer out;
};

std::vector<std::byte> objectStart() {
    Writer out;
    out.put<std::int32_t>(-1);
    return out.bytes;
}

std::vector<std::byte> concat(std::vector<std::byte> first, std::span<const std::byte> second) {
    first.insert(first.end(), second.begin(), second.end());
    return first;
}

std::vector<std::byte> writeTexture(PackageBuilder& package) {
    ObjectWriter object(package);
    object.intProperty("SizeX", 4);
    object.intProperty("SizeY", 4);
    Writer& out = object.end();
    ue3test::putInlineBulkData(out, 0, {}, 0);
    out.put<std::int32_t>(0);
    out.zeros(16);
    out.put<std::int32_t>(0);
    return out.bytes;
}

std::vector<std::byte> writeMaterial(PackageBuilder& package) {
    TagWriter tags(package);
    tags.boolValue("TwoSided", true);
    Writer resources;
    resources.put<std::int32_t>(7);
    resources.put<std::int32_t>(9);
    return concat(concat(objectStart(), tags.end()), resources.bytes);
}

std::vector<std::byte> writeInstance(PackageBuilder& package, std::int32_t parent, std::int32_t texture) {
    TagWriter scalar(package);
    scalar.name("ParameterName", "Roughness");
    scalar.floatValue("ParameterValue", 0.25f);
    scalar.guid(1);
    TagWriter vector(package);
    vector.name("ParameterName", "Tint");
    Writer color;
    color.put(0.5f);
    color.put(0.25f);
    color.put(1.0f);
    color.put(0.75f);
    vector.structValue("ParameterValue", "LinearColor", color.bytes);
    vector.guid(2);
    TagWriter textureValue(package);
    textureValue.name("ParameterName", "Diffuse");
    textureValue.object("ParameterValue", texture);
    textureValue.guid(3);
    const std::vector<std::vector<std::byte>> scalars{scalar.end()};
    const std::vector<std::vector<std::byte>> vectors{vector.end()};
    const std::vector<std::vector<std::byte>> textures{textureValue.end()};
    TagWriter tags(package);
    tags.object("Parent", parent);
    tags.boolValue("bHasStaticPermutationResource", true);
    tags.arrayOfStructs("ScalarParameterValues", scalars);
    tags.arrayOfStructs("VectorParameterValues", vectors);
    tags.arrayOfStructs("TextureParameterValues", textures);
    Writer resources;
    resources.put<std::int32_t>(3);
    resources.put<std::int32_t>(5);
    return concat(concat(objectStart(), tags.end()), resources.bytes);
}

std::vector<std::byte> writeMaterialPackage() {
    PackageBuilder package;
    const std::int32_t textureClass = package.addClass("Engine", "Texture2D");
    const std::int32_t materialClass = package.addClass("Engine", "Material");
    const std::int32_t instanceClass = package.addClass("Engine", "MaterialInstanceConstant");
    const std::int32_t texture = package.addExport(textureClass, 0, "MyTexture");
    const std::int32_t material = package.addExport(materialClass, 0, "MyMaterial");
    const std::int32_t instance = package.addExport(instanceClass, 0, "MyInstance");
    package.setExportData(texture, writeTexture(package));
    package.setExportData(material, writeMaterial(package));
    package.setExportData(instance, writeInstance(package, material, texture));
    return package.build();
}

int loadProblems = 0;

void countLoadProblem(const char*, const rt::FString&) {
    loadProblems++;
}

}

TEST(ue3MaterialInstanceConstantFillsTheParentAndTheParameterValues) {
    std::vector<std::pair<std::string, std::vector<std::byte>>> sources;
    sources.emplace_back("MaterialPackage.upk", writeMaterialPackage());
    auto provider = ue3test::mountFiles(EGame::GAME_UE3_0, std::move(sources));
    REQUIRE(provider != nullptr);
    rt::FRuntime runtime(*provider);
    loadProblems = 0;
    rt::SetLoadProblemHandler(countLoadProblem);
    auto* instance = rt::LoadObject<rt::UMaterialInstanceConstant>(nullptr, rt::FString("MaterialPackage.MyInstance"));
    rt::SetLoadProblemHandler(nullptr);
    REQUIRE(instance != nullptr);
    CHECK(loadProblems == 0);
    auto* material = rt::Cast<rt::UMaterial>(instance->Parent.Get());
    REQUIRE(material != nullptr);
    CHECK(material->TwoSided);
    CHECK(instance->GetMaterial() == material);
    REQUIRE(instance->ScalarParameterValues.Num() == 1);
    CHECK(instance->ScalarParameterValues[0].ParameterInfo.Name == rt::FName("Roughness"));
    CHECK(instance->ScalarParameterValues[0].ExpressionGUID.a == 0x04030201u);
    CHECK(instance->K2_GetScalarParameterValue(rt::FName("Roughness")) == 0.25f);
    const rt::FLinearColor tint = instance->K2_GetVectorParameterValue(rt::FName("Tint"));
    CHECK(tint.R == 0.5f);
    CHECK(tint.G == 0.25f);
    CHECK(tint.B == 1.0f);
    CHECK(tint.A == 0.75f);
    auto* texture = rt::LoadObject<rt::UTexture2D>(nullptr, rt::FString("MaterialPackage.MyTexture"));
    REQUIRE(texture != nullptr);
    CHECK(instance->K2_GetTextureParameterValue(rt::FName("Diffuse")) == texture);
}
