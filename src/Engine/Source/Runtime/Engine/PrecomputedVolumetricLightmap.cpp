#include "Engine/Source/Runtime/Engine/PrecomputedVolumetricLightmap.h"

#include "Engine/Source/Runtime/Core/UObject/DevObjectVersion.h"
#include "Engine/Source/Runtime/CoreUObject/Serialization/BulkData.h"
#include "Engine/Source/Runtime/Engine/Engine/Texture.h"

namespace ue5parse::runtime {

namespace {

//! Dead Island 2 keeps the volumetric lightmap layers in bulk data.
void ReadBulkLayerData(FArchive& Ar, TArray<uint8>& Data) {
    FByteBulkData BulkData;
    BulkData.Serialize(Ar);
    Data.Empty();
    if (Ar.IsError() || BulkData.GetElementCount() <= 0)
        return;
    Result<std::vector<std::byte>> Bytes = BulkData.Read();
    if (!Bytes) {
        Ar.SetError(ErrorCode::InvalidData, "FVolumetricLightmapDataLayer.BulkData");
        return;
    }
    Data.Reserve(static_cast<int32>(Bytes->size()));
    for (std::byte Byte : *Bytes)
        Data.Add(static_cast<uint8>(Byte));
}

}

FArchive& operator<<(FArchive& Ar, FVolumetricLightmapDataLayer& Layer) {
    FString PixelFormatString;
    if (Ar.GetGame() == EGame::GAME_DeadIsland2)
        ReadBulkLayerData(Ar, Layer.Data);
    else
        Ar << Layer.Data;
    Ar << PixelFormatString;
    if (Ar.IsError())
        return Ar;
    const int64 PixelFormatValue = UTexture::GetPixelFormatEnum()->GetValueByName(FName(PixelFormatString.ToUtf8()));
    if (PixelFormatValue == INDEX_NONE) {
        Ar.SetError(ErrorCode::InvalidData, "FVolumetricLightmapDataLayer.Format");
        return Ar;
    }
    Layer.Format = static_cast<EPixelFormat>(PixelFormatValue);
    return Ar;
}

FArchive& operator<<(FArchive& Ar, FPrecomputedVolumetricLightmapData& Volume) {
    if (Ar.GetGame() == EGame::GAME_NeedForSpeedMobile)
        Ar.SkipBytes(4);
    if (Ar.GetGame() == EGame::GAME_StarWarsJediSurvivor)
        Ar.SkipBytes(8);
    if (Ar.GetGame() == EGame::GAME_ValorantSource)
        Ar.SkipBytes(16);
    Ar << Volume.Bounds << Volume.IndirectionTextureDimensions << Volume.IndirectionTexture;
    Ar << Volume.BrickSize << Volume.BrickDataDimensions;
    FVolumetricLightmapBrickData& BrickData = Volume.BrickData;
    Ar << BrickData.AmbientVector;
    for (FVolumetricLightmapDataLayer& Coefficients : BrickData.SHCoefficients)
        Ar << Coefficients;
    Ar << BrickData.SkyBentNormal << BrickData.DirectionalLightShadowing;
    const bool bHasLowQualityLayers =
        Ar.CustomVerAtLeast(FMobileObjectVersion::GUID, FMobileObjectVersion::LQVolumetricLightmapLayers, EGame::GAME_UE4_19)
        && (!Ar.CustomVerAtLeast(FUE5MainStreamObjectVersion::GUID, FUE5MainStreamObjectVersion::MobileStationaryLocalLights, EGame::GAME_UE5_1)
            || Ar.GetGame() == EGame::GAME_TamasShadowveil);
    if (bHasLowQualityLayers) {
        FVolumetricLightmapDataLayer LQLightColor;
        FVolumetricLightmapDataLayer LQLightDirection;
        Ar << LQLightColor << LQLightDirection;
    }
    if (Ar.GetGame() == EGame::GAME_TamasShadowveil) {
        FVolumetricLightmapDataLayer Unused;
        Ar << Unused;
        Ar.SkipBytes(4);
    }
    if (Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::VolumetricLightmapStreaming, EGame::GAME_UE4_24))
        Ar << Volume.SubLevelBrickPositions << Volume.IndirectionTextureOriginalValues;
    if (Ar.GetGame() == EGame::GAME_SplitFiction)
        Ar.SkipBytes(8);
    return Ar;
}

FArchive& operator<<(FArchive& Ar, std::unique_ptr<FPrecomputedVolumetricLightmapData>& Volume) {
    //! Dead Island 2 saves no valid flag, as every volume is valid.
    bool bValid = Ar.GetGame() == EGame::GAME_DeadIsland2;
    if (!bValid)
        Ar << bValid;
    Volume.reset();
    if (!bValid)
        return Ar;
    Volume = std::make_unique<FPrecomputedVolumetricLightmapData>();
    return Ar << *Volume;
}

}
