#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Source/Runtime/CoreUObject/UObject/UObjectGlobals.h"
#include "Engine/Source/Runtime/Engine/Sound/SoundNodeWave.h"
#include "Test.h"
#include "UE3PackageBuilder.h"

namespace {

namespace rt = ue5parse::runtime;
using ue5parse::EGame;
using ue3test::ObjectWriter;
using ue3test::PackageBuilder;
using ue3test::Writer;

std::vector<std::byte> pattern(std::size_t size, std::uint8_t seed) {
    std::vector<std::byte> bytes(size);
    for (std::size_t index = 0; index < size; index++)
        bytes[index] = static_cast<std::byte>(seed + index * 5);
    return bytes;
}

void putBulkData(Writer& out, std::span<const std::byte> payload) {
    ue3test::putInlineBulkData(out, 0, payload, static_cast<std::int32_t>(payload.size()));
}

struct WavePayloads {
    std::vector<std::byte> raw = pattern(12, 1);
    std::vector<std::byte> pc = pattern(24, 40);
    std::vector<std::byte> xbox360 = pattern(6, 80);
    std::vector<std::byte> ps3 = pattern(4, 120);
};

std::vector<std::byte> writeWave(std::int32_t version, const WavePayloads& payloads) {
    PackageBuilder package(version);
    const std::int32_t waveClass = package.addClass("Engine", "SoundNodeWave");
    const std::int32_t wave = package.addExport(waveClass, 0, "MyWave");
    ObjectWriter object(package);
    object.intProperty("NumChannels", 1);
    Writer& out = object.end();
    const bool hasChannelLayout = version >= 385 && version < 420;
    if (hasChannelLayout) {
        out.put<std::int32_t>(1);
        out.put<std::int32_t>(0);
        out.put<std::int32_t>(1);
        out.put<std::int32_t>(12);
    }
    putBulkData(out, payloads.raw);
    if (version >= 390 && version < 420)
        out.put<std::int32_t>(1);
    putBulkData(out, payloads.pc);
    putBulkData(out, payloads.xbox360);
    putBulkData(out, payloads.ps3);
    if (version >= 845)
        putBulkData(out, {});
    package.setExportData(wave, out.bytes);
    return package.build();
}

struct LoadedWave {
    std::unique_ptr<ue5parse::FileProvider> provider;
    std::unique_ptr<rt::FRuntime> runtime;
    rt::USoundNodeWave* wave = nullptr;
};

LoadedWave loadWave(std::vector<std::byte> package) {
    LoadedWave loaded;
    std::vector<std::pair<std::string, std::vector<std::byte>>> sources;
    sources.emplace_back("WavePackage.upk", std::move(package));
    loaded.provider = ue3test::mountFiles(EGame::GAME_UE3_0, std::move(sources));
    if (loaded.provider == nullptr)
        return loaded;
    loaded.runtime = std::make_unique<rt::FRuntime>(*loaded.provider);
    loaded.wave = rt::LoadObject<rt::USoundNodeWave>(nullptr, rt::FString("WavePackage.MyWave"));
    return loaded;
}

void checkPayload(const rt::FByteBulkData& bulkData, const std::vector<std::byte>& expected) {
    auto bytes = bulkData.Read();
    REQUIRE(bytes.has_value());
    CHECK(*bytes == expected);
}

}

TEST(ue3SoundNodeWaveReadsItsRawAndPlatformData) {
    const WavePayloads payloads;
    LoadedWave loaded = loadWave(writeWave(845, payloads));
    REQUIRE(loaded.wave != nullptr);
    checkPayload(loaded.wave->RawData, payloads.raw);
    checkPayload(loaded.wave->CompressedPCData, payloads.pc);
    checkPayload(loaded.wave->CompressedXbox360Data, payloads.xbox360);
    checkPayload(loaded.wave->CompressedPS3Data, payloads.ps3);
    CHECK(loaded.wave->CompressedWiiUData.GetElementCount() == 0);
}

TEST(ue3SoundNodeWaveSkipsTheChannelLayoutOfOlderVersions) {
    const WavePayloads payloads;
    LoadedWave loaded = loadWave(writeWave(400, payloads));
    REQUIRE(loaded.wave != nullptr);
    checkPayload(loaded.wave->RawData, payloads.raw);
    checkPayload(loaded.wave->CompressedPCData, payloads.pc);
    checkPayload(loaded.wave->CompressedPS3Data, payloads.ps3);
}
