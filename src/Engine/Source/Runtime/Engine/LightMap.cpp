#include "Engine/Source/Runtime/Engine/LightMap.h"

#include "Engine/Source/Runtime/Core/UObject/DevObjectVersion.h"
#include "Engine/Source/Runtime/CoreUObject/Serialization/BulkData.h"

namespace ue5parse::runtime {

namespace {

//! A UE3 1D light map keeps its samples per vertex in bulk data, which UE5 components do not use.
void SkipUE3LightMap1D(FArchive& Ar) {
    using V3 = EUnrealEngineObjectUE3Version;
    constexpr int32 LegacyVectorSize = 12;
    TArray<FGuid> LightGuids;
    int32 Owner = 0;
    Ar << LightGuids << Owner;
    FByteBulkData DirectionalSamples;
    DirectionalSamples.Serialize(Ar);
    const bool bFourScaleVectors = Ar.UEVer() > V3::CHANGED_COMPRESSION_CHUNK_SIZE_TO_128 && Ar.UEVer() < V3::MAXCOMPONENT_LIGHTMAP_ENCODING;
    Ar.SkipBytes((bFourScaleVectors ? 4 : 3) * LegacyVectorSize);
    if (Ar.UEVer() < V3::ADDED_SIMPLE_LIGHTING)
        return;
    FByteBulkData SimpleSamples;
    SimpleSamples.Serialize(Ar);
}

}

void FLightMap2D::Serialize(FArchive& Ar) {
    Ar << LightGuids;
    if (Ar.GetGame() < EGame::GAME_UE4_0) {
        //! A UE3 2D light map has 3 coefficients of 36 bytes before its coordinate scale and bias.
        Ar.SkipBytes(3 * 36);
        Ar << CoordinateScale << CoordinateBias;
        return;
    }
    if (Ar.UEVer() < EUnrealEngineObjectUE4Version::COMBINED_LIGHTMAP_TEXTURES) {
        Ar.SetError(ErrorCode::UnsupportedVersion, "FLightMap2D.COMBINED_LIGHTMAP_TEXTURES");
        return;
    }
    const EGame Game = Ar.GetGame();
    if (Game == EGame::GAME_ArenaBreakoutMobile || Game == EGame::GAME_ValorantSource || Game == EGame::GAME_TheVanishingofEthanCarter)
        Ar.SkipBytes(4);
    Ar << Textures[0] << Textures[1];
    if (Ar.UEVer() >= EUnrealEngineObjectUE4Version::SKY_LIGHT_COMPONENT) {
        Ar << SkyOcclusionTexture;
        if (Ar.UEVer() >= EUnrealEngineObjectUE4Version::AO_MATERIAL_MASK)
            Ar << AOMaterialMaskTexture;
    }
    if (Game == EGame::GAME_RocoKingdomWorld)
        Ar.SkipBytes(72);
    else if (Game == EGame::GAME_LordOfMysteries)
        Ar.SkipBytes(12);
    else if (Game == EGame::GAME_ValorantSource)
        Ar.SkipBytes(4);
    for (int32 CoefficientIndex = 0; CoefficientIndex < NUM_STORED_LIGHTMAP_COEF; CoefficientIndex++)
        Ar << ScaleVectors[CoefficientIndex] << AddVectors[CoefficientIndex];
    if (Game == EGame::GAME_TamasShadowveil)
        Ar.SkipBytes(4);
    Ar << CoordinateScale << CoordinateBias;
    if (Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::LightmapHasShadowmapData, EGame::GAME_UE4_23)) {
        for (bool& bValid : bShadowChannelValid)
            Ar << bValid;
        Ar << InvUniformPenumbraSize;
    }
    SerializeVirtualTextures(Ar);
    if (Game == EGame::GAME_RacingMaster)
        Ar.SkipBytes(20);
    if (Game == EGame::GAME_MetroAwakening || Game == EGame::GAME_TheVanishingofEthanCarter)
        Ar.SkipBytes(4);
}

void FLightMap2D::SerializeVirtualTextures(FArchive& Ar) {
    if (!Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::VirtualTexturedLightmaps, EGame::GAME_UE4_21))
        return;
    Ar << VirtualTextures[0];
    if (Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::VirtualTexturedLightmapsV3, EGame::GAME_UE4_27))
        Ar << VirtualTextures[1];
}

namespace {

//! A legacy 1D light map keeps its owner, two sample arrays and five scale vectors.
void SkipLegacyLightMap1D(FArchive& Ar) {
    TArray<FGuid> LightGuids;
    Ar << LightGuids;
    Ar.SkipBytes(4);
    FByteBulkData DirectionalSamples;
    DirectionalSamples.Serialize(Ar);
    Ar.SkipBytes(5 * 12);
    FByteBulkData SimpleSamples;
    SimpleSamples.Serialize(Ar);
}

}

FArchive& operator<<(FArchive& Ar, FLightMapRef& LightMap) {
    uint32 LightMapType = FLightMap::LMT_None;
    Ar << LightMapType;
    LightMap.reset();
    if (LightMapType == FLightMap::LMT_None)
        return Ar;
    //! Arena Breakout saves 24 bytes for a light map of type 3.
    if ((Ar.GetGame() == EGame::GAME_ArenaBreakoutInfinite || Ar.GetGame() == EGame::GAME_ArenaBreakoutMobile) && LightMapType == 3) {
        Ar.SkipBytes(24);
        return Ar;
    }
    if (LightMapType == FLightMap::LMT_1D) {
        if (Ar.GetGame() < EGame::GAME_UE4_0)
            SkipUE3LightMap1D(Ar);
        else
            SkipLegacyLightMap1D(Ar);
        return Ar;
    }
    if (LightMapType != FLightMap::LMT_2D) {
        Ar.SetError(ErrorCode::UnsupportedVersion, "FLightMap.LightMapType");
        return Ar;
    }
    LightMap = std::make_shared<FLightMap2D>();
    LightMap->Serialize(Ar);
    return Ar;
}

}
