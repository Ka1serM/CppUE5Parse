#include <array>
#include <cstddef>
#include <cstring>

#include "CppUE5Parse/Provider/FileProvider.h"
#include "Engine/Source/Runtime/CoreUObject/CoreUObjectPrivate.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/UObjectGlobals.h"
#include "Engine/Source/Runtime/Engine/Animation/AnimSequence.h"
#include "Engine/Source/Runtime/Engine/Particles/ParticleModuleLocation.h"
#include "Test.h"

namespace {

namespace rt = ue5parse::runtime;
using ue5parse::EGame;

ue5parse::MountedGame newStateGame() {
    ue5parse::MountOptions options;
    options.game = EGame::GAME_PUBGNewState;
    auto mounted = ue5parse::mount(std::move(options));
    UE5PARSE_CHECK(mounted.has_value());
    return std::move(*mounted);
}

}

TEST(newStateReadsAnimationFieldsAfterTheProperties) {
    ue5parse::FileProvider provider(newStateGame());
    rt::FRuntime runtime(provider);
    std::array<std::byte, 31> bytes{};
    const float rateScale = 2.0f;
    const std::int32_t numFrames = 7;
    std::memcpy(bytes.data(), &rateScale, sizeof(rateScale));
    std::memcpy(bytes.data() + sizeof(rateScale), &numFrames, sizeof(numFrames));
    rt::FMemoryReaderView Ar(bytes);
    Ar.SetGame(EGame::GAME_PUBGNewState);
    rt::UAnimSequence* Sequence = rt::NewObject<rt::UAnimSequence>(nullptr);
    rt::SerializeNewStateFields(*Sequence, Ar);
    CHECK(!Ar.IsError());
    CHECK(Ar.AtEnd());
    CHECK(Sequence->RateScale == 2.0f);
    CHECK(Sequence->NumFrames == 7);
}

TEST(newStateUsesTheLayoutOfTheClosestParentClass) {
    ue5parse::FileProvider provider(newStateGame());
    rt::FRuntime runtime(provider);
    const std::array<std::byte, 9> bytes{};
    rt::FMemoryReaderView Ar(bytes);
    Ar.SetGame(EGame::GAME_PUBGNewState);
    rt::SerializeNewStateFields(*rt::NewObject<rt::UParticleModuleLocationWorldOffset>(nullptr), Ar);
    CHECK(!Ar.IsError());
    CHECK(Ar.AtEnd());
}
