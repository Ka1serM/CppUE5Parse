#include "Engine/Source/Runtime/Engine/PrecomputedLightVolume.h"

#include "Engine/Source/Runtime/Core/UObject/DevObjectVersion.h"

namespace ue5parse::runtime {

namespace {

template <int32 SHOrder>
void LoadConvertedSamples(FArchive& Ar, TArray<FVolumeLightingSample>& Samples) {
    TArray<TVolumeLightingSample<SHOrder>> LoadedSamples;
    Ar << LoadedSamples;
    Samples.Empty(LoadedSamples.Num());
    for (const TVolumeLightingSample<SHOrder>& LoadedSample : LoadedSamples)
        Samples.Add(FVolumeLightingSample(LoadedSample));
}

void LoadVolumeLightSamples(FArchive& Ar, int32 ArchiveNumSHSamples, TArray<FVolumeLightingSample>& Samples) {
    if (ArchiveNumSHSamples == 9) {
        Ar << Samples;
        return;
    }
    if (ArchiveNumSHSamples != 4) {
        Ar.SetError(ErrorCode::InvalidData, "FPrecomputedLightVolumeData.NumSHSamples");
        return;
    }
    LoadConvertedSamples<2>(Ar, Samples);
}

}

namespace {

//! Arena Breakout Mobile writes the lighting last and only when the flag before it is -1.
template <int32 SHOrder>
bool SerializeArenaBreakoutSample(FArchive& Ar, TVolumeLightingSample<SHOrder>& Sample) {
    if (Ar.GetGame() != EGame::GAME_ArenaBreakoutMobile)
        return false;
    Ar << Sample.Position << Sample.Radius << Sample.PackedSkyBentNormal << Sample.DirectionalLightShadowing;
    Ar.SkipBytes(4);
    if (Ar.Read<int32>() == -1)
        Ar << Sample.Lighting;
    return true;
}

void SkipGameSampleData(FArchive& Ar) {
    if (Ar.GetGame() == EGame::GAME_RocoKingdomWorld)
        Ar.SkipBytes(116);
    if (Ar.GetGame() == EGame::GAME_DeadIsland2)
        Ar.SkipBytes(8);
}

}

FArchive& operator<<(FArchive& Ar, TVolumeLightingSample<2>& Sample) {
    if (SerializeArenaBreakoutSample(Ar, Sample))
        return Ar;
    Ar << Sample.Position << Sample.Radius << Sample.Lighting;
    if (Ar.UEVer() >= EUnrealEngineObjectUE4Version::SKY_BENT_NORMAL)
        Ar << Sample.PackedSkyBentNormal;
    if (Ar.UEVer() >= EUnrealEngineObjectUE4Version::VOLUME_SAMPLE_LOW_QUALITY_SUPPORT)
        Ar << Sample.DirectionalLightShadowing;
    SkipGameSampleData(Ar);
    return Ar;
}

FArchive& operator<<(FArchive& Ar, TVolumeLightingSample<3>& Sample) {
    if (SerializeArenaBreakoutSample(Ar, Sample))
        return Ar;
    Ar << Sample.Position << Sample.Radius << Sample.Lighting << Sample.PackedSkyBentNormal << Sample.DirectionalLightShadowing;
    SkipGameSampleData(Ar);
    return Ar;
}

FArchive& operator<<(FArchive& Ar, FPrecomputedLightVolumeData& Volume) {
    Ar << Volume.bInitialized;
    if (!Volume.bInitialized)
        return Ar;
    float SampleSpacing = 0.0f;
    Ar << Volume.Bounds;
    const EGame Game = Ar.GetGame();
    if (Game == EGame::GAME_ArenaBreakoutMobile) {
        TArray<FBox> Boxes;
        Ar << Boxes;
    }
    Ar << SampleSpacing;
    int32 NumSHSamples = 4;
    if (Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::IndirectLightingCache3BandSupport, EGame::GAME_UE4_12))
        Ar << NumSHSamples;
    LoadVolumeLightSamples(Ar, NumSHSamples, Volume.HighQualitySamples);
    if (Game == EGame::GAME_DeadIsland2)
        Ar.SkipBytes(4);
    if (Ar.UEVer() >= EUnrealEngineObjectUE4Version::VOLUME_SAMPLE_LOW_QUALITY_SUPPORT)
        LoadVolumeLightSamples(Ar, NumSHSamples, Volume.LowQualitySamples);
    if (Game == EGame::GAME_RocoKingdomWorld) {
        Ar.SkipBytes(20);
        Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(4)) * 4);
        Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(144)) * 144);
    }
    if (Game == EGame::GAME_ArenaBreakoutMobile) {
        Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(76)) * 76);
        Ar.SkipBytes(8);
        Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(324)) * 324);
    }
    return Ar;
}

FArchive& operator<<(FArchive& Ar, std::unique_ptr<FPrecomputedLightVolumeData>& Volume) {
    bool bValid = false;
    Ar << bValid;
    Volume.reset();
    if (!bValid)
        return Ar;
    Volume = std::make_unique<FPrecomputedLightVolumeData>();
    return Ar << *Volume;
}

}
