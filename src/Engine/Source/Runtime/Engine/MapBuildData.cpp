#include "Engine/Source/Runtime/Core/UObject/DevObjectVersion.h"
#include "Engine/Source/Runtime/Engine/Engine/MapBuildDataRegistry.h"
#include "Engine/Source/Runtime/Engine/EngineUtils.h"
#include "Engine/Source/Runtime/Engine/StaticMeshResources.h"

namespace ue5parse::runtime {

FArchive& operator<<(FArchive& Ar, FMeshMapBuildData& MeshMapBuildData) {
    const EGame Game = Ar.GetGame();
    Ar << MeshMapBuildData.LightMap;
    //! Arena Breakout appends a transfer light map to the light map.
    if (Game == EGame::GAME_ArenaBreakoutInfinite || Game == EGame::GAME_ArenaBreakoutMobile)
        Ar.SkipBytes(Ar.Read<int32>() == 2 ? 156 : 4);
    if (Game == EGame::GAME_NeedForSpeedMobile)
        Ar.SkipBytes(92);
    const bool bDarkPicturesOrQuarry =
        Game == EGame::GAME_DarkPicturesAnthologyManofMedan || Game == EGame::GAME_DarkPicturesAnthologyLittleHope || Game == EGame::GAME_TheQuarry;
    if (bDarkPicturesOrQuarry && MeshMapBuildData.LightMap != nullptr)
        Ar.SkipBytes(4);
    Ar << MeshMapBuildData.ShadowMap;
    if (Game == EGame::GAME_LordOfMysteries) {
        Ar.SkipBytes(12);
        Ar << MeshMapBuildData.IrrelevantLights;
        SkipBulkSerializedArray(Ar);
        SkipBulkSerializedArray(Ar);
        return Ar;
    }
    Ar << MeshMapBuildData.IrrelevantLights;
    if (Game != EGame::GAME_NeedForSpeedMobile) {
        BulkSerialize(Ar, MeshMapBuildData.PerInstanceLightmapData);
        return Ar;
    }
    for (int32 i = 0; i < 3; i++)
        SkipBulkSerializedArray(Ar);
    SerializeRaw(Ar, MeshMapBuildData.PerInstanceLightmapData, Ar.ReadCount(sizeof(FPerInstanceLightmapData)));
    return Ar;
}

FArchive& operator<<(FArchive& Ar, FStaticShadowDepthMapData& ShadowMap) {
    return Ar << ShadowMap.WorldToLight << ShadowMap.ShadowMapSizeX << ShadowMap.ShadowMapSizeY << ShadowMap.DepthSamples;
}

FArchive& operator<<(FArchive& Ar, FLightComponentMapBuildData& LightBuildData) {
    Ar << LightBuildData.ShadowMapChannel << LightBuildData.DepthMap;
    //! Tony Hawk's Pro Skater 3 + 4 appends an identity matrix and a zero vector.
    if (Ar.GetGame() == EGame::GAME_TonyHawkProSkater34)
        Ar.SkipBytes(76);
    return Ar;
}

FArchive& operator<<(FArchive& Ar, FReflectionCaptureMapBuildData& ReflectionCaptureMapBuildData) {
    Ar << ReflectionCaptureMapBuildData.CubemapSize << ReflectionCaptureMapBuildData.AverageBrightness;
    const bool bStoresBrightness =
        Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::StoreReflectionCaptureBrightnessForCooking, EGame::GAME_UE4_19);
    const bool bExcludesBrightness =
        Ar.CustomVerAtLeast(FUE5ReleaseStreamObjectVersion::GUID, FUE5ReleaseStreamObjectVersion::ExcludeBrightnessFromEncodedHDRCubemap, EGame::GAME_UE5_0);
    if (bStoresBrightness && !bExcludesBrightness)
        Ar << ReflectionCaptureMapBuildData.Brightness;
    const EGame Game = Ar.GetGame();
    if (Game == EGame::GAME_MortalKombat1) {
        Ar.SkipBytes(60);
        return Ar << ReflectionCaptureMapBuildData.EncodedCaptureData;
    }
    Ar << ReflectionCaptureMapBuildData.FullHDRCapturedData;
    if (Game == EGame::GAME_FinalFantasy7Rebirth || Game == EGame::GAME_ArenaBreakoutInfinite || Game == EGame::GAME_ArenaBreakoutMobile)
        Ar.SkipBytes(4);
    //! Hogwarts Legacy appends two arrays of byte arrays.
    if (Ar.GetGame() == EGame::GAME_HogwartsLegacy) {
        TArray<TArray<uint8>> First, Second;
        Ar << First << Second;
    }
    const bool bStoresTextureCube =
        Ar.CustomVerAtLeast(FMobileObjectVersion::GUID, FMobileObjectVersion::StoreReflectionCaptureCompressedMobile, EGame::GAME_UE4_26);
    const bool bStoresRG11B10Data = Ar.CustomVerAtLeast(FUE5ReleaseStreamObjectVersion::GUID,
                                                        FUE5ReleaseStreamObjectVersion::StoreReflectionCaptureEncodedHDRDataInRG11B10Format, EGame::GAME_UE5_1);
    if (bStoresTextureCube && !bStoresRG11B10Data)
        Ar << ReflectionCaptureMapBuildData.EncodedCaptureData;
    else
        Ar << ReflectionCaptureMapBuildData.EncodedHDRCapturedData;
    //! Valorant and Tamas: Shadowveil append a byte array to the reflection capture data.
    if (Game == EGame::GAME_Valorant
        && Ar.CustomVerAtLeast(FReflectionCaptureObjectVersion::GUID, FReflectionCaptureObjectVersion::StoreCompressedHDRCapturedData, EGame::GAME_Valorant))
        Ar << ReflectionCaptureMapBuildData.CompressedHDRCapturedData;
    if (Game == EGame::GAME_TamasShadowveil)
        Ar.SkipBytes(static_cast<int64>(Ar.ReadCount()));
    if (Game == EGame::GAME_LordOfMysteries)
        Ar.SkipBytes(4);
    if (Ar.GetGame() != EGame::GAME_BlackMythWukong)
        return Ar;
    //! Black Myth: Wukong appends a byte array and four bytes to the reflection capture data.
    Ar.SkipBytes(static_cast<int64>(Ar.ReadCount()) + 4);
    return Ar;
}

void UMapBuildDataRegistry::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    if (Ar.IsError())
        return;
    FStripDataFlags StripFlags(Ar);
    const EGame Game = Ar.GetGame();
    //! These games save their own map build data format.
    if (Game == EGame::GAME_Farlight84 || Game == EGame::GAME_OutlastTrials || Game == EGame::GAME_DuetNightAbyss || Game == EGame::GAME_CrystalOfAtlan
        || Game == EGame::GAME_HonorofKingsWorld || Game == EGame::GAME_NeedForSpeedMobile)
        return;
    if (StripFlags.IsAudioVisualDataStripped())
        return;
    Ar << MeshBuildData << LevelPrecomputedLightVolumeBuildData;
    if (Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::VolumetricLightmaps, EGame::GAME_UE4_18))
        Ar << LevelPrecomputedVolumetricLightmapBuildData;
    Ar << LightBuildData;
    if (Ar.CustomVerAtLeast(FReflectionCaptureObjectVersion::GUID, FReflectionCaptureObjectVersion::MoveReflectionCaptureDataToMapBuildData,
                            EGame::GAME_UE4_19)) {
        if (Game == EGame::GAME_TheFirstDescendant)
            return;
        if (Game == EGame::GAME_SilverPalace)
            Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(17)) * 17 + 8);
        Ar << ReflectionCaptureBuildData;
    }
    if (Game == EGame::GAME_ArenaBreakoutInfinite || Game == EGame::GAME_ArenaBreakoutMobile || Game == EGame::GAME_TamasShadowveil)
        return;
    if (Game == EGame::GAME_TheDivisionResurgence)
        Ar.SkipBytes(12);
    //! Hogwarts Legacy saves a block that starts with its own size.
    if (Game == EGame::GAME_HogwartsLegacy)
        Ar.SkipBytes(Ar.Read<int32>() - 4);
    if (Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::SkyAtmosphereStaticLightingVersioning, EGame::GAME_UE4_24))
        Ar << SkyAtmosphereBuildData;
    if (!Ar.CustomVerAtLeast(FFortniteMainBranchObjectVersion::GUID, FFortniteMainBranchObjectVersion::VolumetricLightMapGridDescSupport, EGame::GAME_UE5_5)
        && Game != EGame::GAME_SilverPalace)
        return;
    bool bHasGrid = false;
    Ar << bHasGrid;
    if (!bHasGrid)
        return;
    VolumetricLightMapGridDesc = std::make_unique<FVolumetricLightMapGridDesc>();
    FVolumetricLightMapGridDesc::StaticStruct()->SerializeItem(Ar, VolumetricLightMapGridDesc.get());
    VolumetricLightMapGridDesc->SerializeBulkData(Ar);
}

}
