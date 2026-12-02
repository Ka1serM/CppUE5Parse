#include "Engine/Source/Runtime/Engine/Animation/AnimCurveCompressionCodec_UniformIndexable.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "Engine/Source/Runtime/Engine/Animation/AnimCurveTypes.h"

namespace ue5parse::runtime {

namespace {

//! The stream keeps the sample count, the sample rate and then all samples of each curve together.
struct FUniformIndexableCurves {
    explicit FUniformIndexableCurves(const FCompressedAnimSequence& AnimSeq, float CurrentTime) {
        const TArray<uint8>& Stream = AnimSeq.CompressedCurveByteStream;
        const int32 NumCurves = AnimSeq.IndexedCurveNames.Num();
        if (NumCurves == 0 || Stream.Num() < 8)
            return;
        Buffer = Stream.GetData();
        std::memcpy(&NumSamples, Buffer, sizeof(int32));
        float SampleRate = 0;
        std::memcpy(&SampleRate, Buffer + 4, sizeof(float));
        if (NumSamples <= 0 || 8 + static_cast<int64>(NumCurves) * NumSamples * 4 > Stream.Num())
            return;
        const float SamplePoint = CurrentTime * SampleRate;
        SampleIndex0 = std::clamp(static_cast<int32>(std::floor(SamplePoint)), 0, NumSamples - 1);
        SampleIndex1 = std::min(SampleIndex0 + 1, NumSamples - 1);
        Alpha = SamplePoint - static_cast<float>(SampleIndex0);
        bValid = true;
    }

    float Evaluate(int32 CurveIndex) const {
        const int64 Base = 8 + static_cast<int64>(CurveIndex) * NumSamples * 4;
        float Sample0 = 0, Sample1 = 0;
        std::memcpy(&Sample0, Buffer + Base + static_cast<int64>(SampleIndex0) * 4, sizeof(float));
        std::memcpy(&Sample1, Buffer + Base + static_cast<int64>(SampleIndex1) * 4, sizeof(float));
        return Sample0 + (Sample1 - Sample0) * Alpha;
    }

    const uint8* Buffer = nullptr;
    int32 NumSamples = 0;
    int32 SampleIndex0 = 0;
    int32 SampleIndex1 = 0;
    float Alpha = 0;
    bool bValid = false;
};

}

void UAnimCurveCompressionCodec_UniformIndexable::DecompressCurves(const FCompressedAnimSequence& AnimSeq, FBlendedCurve& Curves, float CurrentTime) const {
    const FUniformIndexableCurves Reader(AnimSeq, CurrentTime);
    if (!Reader.bValid)
        return;
    for (int32 CurveIndex = 0; CurveIndex < AnimSeq.IndexedCurveNames.Num(); CurveIndex++)
        Curves.Set(AnimSeq.IndexedCurveNames[CurveIndex].CurveName, Reader.Evaluate(CurveIndex));
}

float UAnimCurveCompressionCodec_UniformIndexable::DecompressCurve(const FCompressedAnimSequence& AnimSeq, FName CurveName, float CurrentTime) const {
    const FUniformIndexableCurves Reader(AnimSeq, CurrentTime);
    if (!Reader.bValid)
        return 0.0f;
    for (int32 CurveIndex = 0; CurveIndex < AnimSeq.IndexedCurveNames.Num(); CurveIndex++)
        if (AnimSeq.IndexedCurveNames[CurveIndex].CurveName == CurveName)
            return Reader.Evaluate(CurveIndex);
    return 0.0f;
}

}
