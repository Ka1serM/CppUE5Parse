#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Source/Runtime/CoreUObject/UObject/UObjectGlobals.h"
#include "Engine/Source/Runtime/Engine/Engine/Texture2D.h"
#include "Test.h"
#include "UE3PackageBuilder.h"

namespace {

namespace rt = ue5parse::runtime;
using ue5parse::EGame;
using ue3test::ObjectWriter;
using ue3test::PackageBuilder;
using ue3test::Writer;

constexpr std::uint32_t separateFile = 0x1;
constexpr std::uint32_t compressedZlib = 0x2;

std::vector<std::byte> pattern(std::size_t size, std::uint8_t seed) {
    std::vector<std::byte> bytes(size);
    for (std::size_t index = 0; index < size; index++)
        bytes[index] = static_cast<std::byte>(seed + index * 7);
    return bytes;
}

struct TexturePackage {
    std::vector<std::byte> package;
    std::vector<std::byte> cache;
};

//! A texture of two DXT1 mips: the first in the texture file cache Textures, the second in the export.
TexturePackage writeTexture(std::span<const std::byte> firstMip, std::span<const std::byte> secondMip, std::uint32_t cacheFlags) {
    PackageBuilder package;
    const std::int32_t textureClass = package.addClass("Engine", "Texture2D");
    const std::int32_t texture = package.addExport(textureClass, 0, "MyTexture");
    ObjectWriter object(package);
    object.intProperty("SizeX", 8);
    object.intProperty("SizeY", 8);
    object.enumProperty("Format", "EPixelFormat", "PF_DXT1");
    object.nameProperty("TextureFileCacheName", "Textures");
    Writer& out = object.end();
    ue3test::putInlineBulkData(out, 0, {}, 0);
    TexturePackage result;
    result.cache.resize(16);
    const std::vector<std::byte> stored = (cacheFlags & compressedZlib) != 0 ? ue3test::writeCompressedBlocks(firstMip)
                                                                              : std::vector<std::byte>(firstMip.begin(), firstMip.end());
    const std::int32_t cacheOffset = static_cast<std::int32_t>(result.cache.size());
    result.cache.insert(result.cache.end(), stored.begin(), stored.end());
    out.put<std::int32_t>(2);
    out.put(cacheFlags);
    out.put(static_cast<std::int32_t>(firstMip.size()));
    out.put(static_cast<std::int32_t>(stored.size()));
    out.put(cacheOffset);
    out.put<std::int32_t>(8);
    out.put<std::int32_t>(8);
    ue3test::putInlineBulkData(out, 0, secondMip, static_cast<std::int32_t>(secondMip.size()));
    out.put<std::int32_t>(4);
    out.put<std::int32_t>(4);
    out.zeros(16);
    out.put<std::int32_t>(0);
    package.setExportData(texture, out.bytes);
    result.package = package.build();
    return result;
}

struct LoadedTexture {
    std::unique_ptr<ue5parse::FileProvider> provider;
    std::unique_ptr<rt::FRuntime> runtime;
    rt::UTexture2D* texture = nullptr;
};

LoadedTexture loadTexture(TexturePackage files) {
    LoadedTexture loaded;
    std::vector<std::pair<std::string, std::vector<std::byte>>> sources;
    sources.emplace_back("TexturePackage.upk", std::move(files.package));
    sources.emplace_back("Textures.tfc", std::move(files.cache));
    loaded.provider = ue3test::mountFiles(EGame::GAME_UE3_0, std::move(sources));
    if (loaded.provider == nullptr)
        return loaded;
    loaded.runtime = std::make_unique<rt::FRuntime>(*loaded.provider);
    loaded.texture = rt::LoadObject<rt::UTexture2D>(nullptr, rt::FString("TexturePackage.MyTexture"));
    return loaded;
}

}

TEST(ue3TextureReadsMipsFromTheTextureFileCacheAndTheExport) {
    const std::vector<std::byte> firstMip = pattern(32, 1);
    const std::vector<std::byte> secondMip = pattern(8, 90);
    LoadedTexture loaded = loadTexture(writeTexture(firstMip, secondMip, separateFile));
    REQUIRE(loaded.texture != nullptr);
    const rt::FTexturePlatformData* data = loaded.texture->GetPlatformData();
    REQUIRE(data != nullptr);
    CHECK(data->SizeX == 8);
    CHECK(data->SizeY == 8);
    CHECK(data->PixelFormat == rt::EPixelFormat::PF_DXT1);
    REQUIRE(data->Mips.Num() == 2);
    CHECK(data->Mips[0].SizeX == 8);
    CHECK(data->Mips[1].SizeY == 4);
    REQUIRE(data->Mips[0].BulkData.IsAvailable());
    auto first = data->Mips[0].BulkData.Read();
    REQUIRE(first.has_value());
    CHECK(*first == firstMip);
    auto second = data->Mips[1].BulkData.Read();
    REQUIRE(second.has_value());
    CHECK(*second == secondMip);
}

TEST(ue3TextureDecompressesMipsOfTheTextureFileCache) {
    const std::vector<std::byte> firstMip = pattern(32, 3);
    LoadedTexture loaded = loadTexture(writeTexture(firstMip, pattern(8, 5), separateFile | compressedZlib));
    REQUIRE(loaded.texture != nullptr);
    const rt::FTexturePlatformData* data = loaded.texture->GetPlatformData();
    REQUIRE(data != nullptr);
    REQUIRE(data->Mips.Num() == 2);
    CHECK(data->Mips[0].BulkData.GetPayloadSize() == firstMip.size());
    auto first = data->Mips[0].BulkData.Read();
    REQUIRE(first.has_value());
    CHECK(*first == firstMip);
}
