#include "Engine/Source/Runtime/Engine/Animation/AnimCurveCompressionCodec_UniformlySampled.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "Engine/Source/Runtime/Engine/Animation/AnimCurveTypes.h"

namespace ue5parse::runtime {

namespace {

//! The stream keeps the constant curves as a bit set and the animated samples one frame after the other.
class FUniformlySampledCurves {
public:
    explicit FUniformlySampledCurves(const FCompressedAnimSequence& AnimSeq) : NumCurves(AnimSeq.IndexedCurveNames.Num()) {
        const TArray<uint8>& Stream = AnimSeq.CompressedCurveByteStream;
        if (NumCurves == 0 || Stream.Num() < 12)
            return;
        Buffer = Stream.GetData();
        Size = Stream.Num();
        NumConstantCurves = ReadInt32(0);
        NumSamples = ReadInt32(4);
        std::memcpy(&SampleRate, Buffer + 8, sizeof(float));
        BitsetOffset = 12;
        ConstantOffset = BitsetOffset + static_cast<int64>(sizeof(uint32)) * ((NumCurves + 31) / 32);
        AnimatedOffset = ConstantOffset + static_cast<int64>(NumConstantCurves) * 4;
        const int64 NumAnimatedCurves = NumCurves - NumConstantCurves;
        bValid = NumConstantCurves >= 0 && NumConstantCurves <= NumCurves && NumSamples > 0
                 && AnimatedOffset + NumAnimatedCurves * NumSamples * 4 <= Size;
    }

    bool IsValid() const { return bValid; }
    int32 GetNumCurves() const { return NumCurves; }

    void BeginFrame(float CurrentTime) {
        const float SamplePoint = CurrentTime * SampleRate;
        SampleIndex0 = std::clamp(static_cast<int32>(std::floor(SamplePoint)), 0, NumSamples - 1);
        SampleIndex1 = std::min(SampleIndex0 + 1, NumSamples - 1);
        Alpha = SamplePoint - static_cast<float>(SampleIndex0);
        ConstantCurveIndex = 0;
        AnimatedCurveIndex = 0;
    }

    float Next(int32 CurveIndex) {
        uint32 Word = 0;
        std::memcpy(&Word, Buffer + BitsetOffset + (CurveIndex / 32) * 4, sizeof(uint32));
        if ((Word >> (CurveIndex % 32)) & 1u)
            return ReadFloat(ConstantOffset + static_cast<int64>(ConstantCurveIndex++) * 4);
        const int64 NumAnimatedCurves = NumCurves - NumConstantCurves;
        const float Sample0 = ReadFloat(AnimatedOffset + (SampleIndex0 * NumAnimatedCurves + AnimatedCurveIndex) * 4);
        const float Sample1 = ReadFloat(AnimatedOffset + (SampleIndex1 * NumAnimatedCurves + AnimatedCurveIndex) * 4);
        AnimatedCurveIndex++;
        return Sample0 + (Sample1 - Sample0) * Alpha;
    }

private:
    int32 ReadInt32(int64 Offset) const {
        int32 Value = 0;
        std::memcpy(&Value, Buffer + Offset, sizeof(int32));
        return Value;
    }

    float ReadFloat(int64 Offset) const {
        float Value = 0;
        std::memcpy(&Value, Buffer + Offset, sizeof(float));
        return Value;
    }

    const uint8* Buffer = nullptr;
    int64 Size = 0;
    int32 NumCurves = 0;
    int32 NumConstantCurves = 0;
    int32 NumSamples = 0;
    float SampleRate = 0;
    int64 BitsetOffset = 0;
    int64 ConstantOffset = 0;
    int64 AnimatedOffset = 0;
    bool bValid = false;
    int32 SampleIndex0 = 0;
    int32 SampleIndex1 = 0;
    float Alpha = 0;
    int32 ConstantCurveIndex = 0;
    int64 AnimatedCurveIndex = 0;
};

}

//! UE visits the curves in name order through CurveIndex, and the sample counters advance in that order.
void UAnimCurveCompressionCodec_UniformlySampled::DecompressCurves(const FCompressedAnimSequence& AnimSeq, FBlendedCurve& Curves, float CurrentTime) const {
    FUniformlySampledCurves Reader(AnimSeq);
    if (!Reader.IsValid())
        return;
    Reader.BeginFrame(CurrentTime);
    const int32 NumCurves = Reader.GetNumCurves();
    for (const FAnimCompressedCurveIndexedName& Indexed : AnimSeq.IndexedCurveNames) {
        const int32 CurveIndex = Indexed.CurveIndex;
        if (CurveIndex < 0 || CurveIndex >= NumCurves)
            return;
        Curves.Set(AnimSeq.IndexedCurveNames[CurveIndex].CurveName, Reader.Next(CurveIndex));
    }
}

float UAnimCurveCompressionCodec_UniformlySampled::DecompressCurve(const FCompressedAnimSequence& AnimSeq, FName CurveName, float CurrentTime) const {
    FUniformlySampledCurves Reader(AnimSeq);
    if (!Reader.IsValid())
        return 0.0f;
    Reader.BeginFrame(CurrentTime);
    for (int32 CurveIndex = 0; CurveIndex < Reader.GetNumCurves(); CurveIndex++) {
        const float Value = Reader.Next(CurveIndex);
        if (AnimSeq.IndexedCurveNames[CurveIndex].CurveName == CurveName)
            return Value;
    }
    return 0.0f;
}

}
