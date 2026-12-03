#include <cstdint>
#include <cstring>
#include <utility>

#include "CppUE5Parse/Provider/FileProvider.h"

#include "Engine/Source/Runtime/Engine/Animation/AnimCurveCompressionCodec_UniformIndexable.h"
#include "Engine/Source/Runtime/Engine/Animation/AnimCurveCompressionCodec_UniformlySampled.h"
#include "Engine/Source/Runtime/Engine/Animation/AnimCurveTypes.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/UObjectGlobals.h"
#include "Test.h"

namespace {

namespace rt = ue5parse::runtime;

template <typename T>
void put(rt::TArray<std::uint8_t>& bytes, T value) {
    const int32_t at = bytes.Num();
    bytes.SetNum(at + static_cast<int32_t>(sizeof(T)));
    std::memcpy(bytes.GetData() + at, &value, sizeof(T));
}

ue5parse::MountedGame emptyGame() {
    ue5parse::MountOptions options;
    options.game = ue5parse::EGame::GAME_UE5_6;
    auto mounted = ue5parse::mount(std::move(options));
    UE5PARSE_CHECK(mounted.has_value());
    return std::move(*mounted);
}

rt::FCompressedAnimSequence makeSequence(const char* first, const char* second) {
    rt::FCompressedAnimSequence sequence;
    rt::FAnimCompressedCurveIndexedName firstName;
    firstName.CurveName = rt::FName(first);
    firstName.CurveIndex = 0;
    rt::FAnimCompressedCurveIndexedName secondName;
    secondName.CurveName = rt::FName(second);
    secondName.CurveIndex = 1;
    sequence.IndexedCurveNames.Add(firstName);
    sequence.IndexedCurveNames.Add(secondName);
    return sequence;
}

}

TEST(uniformlySampledCurvesInterpolateFrames) {
    rt::FCompressedAnimSequence sequence = makeSequence("Blink", "Smile");
    rt::TArray<std::uint8_t>& stream = sequence.CompressedCurveByteStream;
    put<std::int32_t>(stream, 1);
    put<std::int32_t>(stream, 2);
    put<float>(stream, 1.0f);
    put<std::uint32_t>(stream, 0b01);
    put<float>(stream, 0.25f);
    put<float>(stream, 2.0f);
    put<float>(stream, 4.0f);
    ue5parse::FileProvider provider(emptyGame());
    rt::FRuntime runtime(provider);
    auto* codec = rt::NewObject<rt::UAnimCurveCompressionCodec_UniformlySampled>(rt::GetTransientPackage());
    CHECK(codec->DecompressCurve(sequence, rt::FName("Blink"), 0.5f) == 0.25f);
    CHECK(codec->DecompressCurve(sequence, rt::FName("Smile"), 0.5f) == 3.0f);
    CHECK(codec->DecompressCurve(sequence, rt::FName("Smile"), 5.0f) == 4.0f);
}

TEST(uniformlySampledCurvesFollowTheSortedCurveIndex) {
    rt::FCompressedAnimSequence sequence = makeSequence("Blink", "Smile");
    sequence.IndexedCurveNames[0].CurveIndex = 1;
    sequence.IndexedCurveNames[1].CurveIndex = 0;
    rt::TArray<std::uint8_t>& stream = sequence.CompressedCurveByteStream;
    put<std::int32_t>(stream, 0);
    put<std::int32_t>(stream, 2);
    put<float>(stream, 1.0f);
    put<std::uint32_t>(stream, 0);
    put<float>(stream, 1.0f);
    put<float>(stream, 10.0f);
    put<float>(stream, 3.0f);
    put<float>(stream, 30.0f);
    ue5parse::FileProvider provider(emptyGame());
    rt::FRuntime runtime(provider);
    auto* codec = rt::NewObject<rt::UAnimCurveCompressionCodec_UniformlySampled>(rt::GetTransientPackage());
    rt::FBlendedCurve curves;
    codec->DecompressCurves(sequence, curves, 0.5f);
    CHECK(curves.Num() == 2);
    CHECK(curves.Get(rt::FName("Smile")) == 2.0f);
    CHECK(curves.Get(rt::FName("Blink")) == 20.0f);
    CHECK(codec->DecompressCurve(sequence, rt::FName("Blink"), 0.5f) == 2.0f);
    CHECK(codec->DecompressCurve(sequence, rt::FName("Smile"), 0.5f) == 20.0f);
}

TEST(uniformIndexableCurvesKeepSamplesPerCurve) {
    rt::FCompressedAnimSequence sequence = makeSequence("Blink", "Smile");
    rt::TArray<std::uint8_t>& stream = sequence.CompressedCurveByteStream;
    put<std::int32_t>(stream, 2);
    put<float>(stream, 2.0f);
    put<float>(stream, 0.0f);
    put<float>(stream, 1.0f);
    put<float>(stream, 10.0f);
    put<float>(stream, 20.0f);
    ue5parse::FileProvider provider(emptyGame());
    rt::FRuntime runtime(provider);
    auto* codec = rt::NewObject<rt::UAnimCurveCompressionCodec_UniformIndexable>(rt::GetTransientPackage());
    CHECK(codec->DecompressCurve(sequence, rt::FName("Blink"), 0.25f) == 0.5f);
    CHECK(codec->DecompressCurve(sequence, rt::FName("Smile"), 0.25f) == 15.0f);
    CHECK(codec->DecompressCurve(sequence, rt::FName("Other"), 0.25f) == 0.0f);
}
