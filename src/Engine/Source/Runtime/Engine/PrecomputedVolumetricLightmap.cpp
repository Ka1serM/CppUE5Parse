#include "Engine/Source/Runtime/Engine/PrecomputedVolumetricLightmap.h"

#include "Engine/Source/Runtime/Core/UObject/DevObjectVersion.h"
#include "Engine/Source/Runtime/CoreUObject/Serialization/BulkData.h"
#include "Engine/Source/Runtime/Engine/Engine/Texture.h"

namespace ue5parse::runtime {

FArchive& operator<<(FArchive& Ar, FVolumetricLightmapDataLayer& Layer) {
    FString PixelFormatString;
    if (Ar.GetGame() == EGame::GAME_DeadIsland2) {
        FByteBulkData BulkData;
        BulkData.Serialize(Ar);
        Result<std::vector<std::byte>> Bytes = BulkData.Read();
        if (Bytes) {
            Layer.Data.Empty(static_cast<int32>(Bytes->size()));
            for (std::byte Byte : *Bytes)
                Layer.Data.Add(static_cast<uint8>(Byte));
        }
    } else {
        Ar << Layer.Data;
    }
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
    const EGame Game = Ar.GetGame();
    if (Game == EGame::GAME_NeedForSpeedMobile)
        Ar.SkipBytes(4);
    else if (Game == EGame::GAME_StarWarsJediSurvivor)
        Ar.SkipBytes(8);
    else if (Game == EGame::GAME_ValorantSource)
        Ar.SkipBytes(16);
    Ar << Volume.Bounds << Volume.IndirectionTextureDimensions << Volume.IndirectionTexture;
    Ar << Volume.BrickSize << Volume.BrickDataDimensions;
    FVolumetricLightmapBrickData& BrickData = Volume.BrickData;
    Ar << BrickData.AmbientVector;
    for (FVolumetricLightmapDataLayer& Coefficients : BrickData.SHCoefficients)
        Ar << Coefficients;
    Ar << BrickData.SkyBentNormal << BrickData.DirectionalLightShadowing;
    const bool bKeepsLowQualityLayers = !Ar.CustomVerAtLeast(FUE5MainStreamObjectVersion::GUID, FUE5MainStreamObjectVersion::MobileStationaryLocalLights,
                                                             EGame::GAME_UE5_1)
                                        || Game == EGame::GAME_SilverPalace || Game == EGame::GAME_TamasShadowveil;
    if (Ar.CustomVerAtLeast(FMobileObjectVersion::GUID, FMobileObjectVersion::LQVolumetricLightmapLayers, EGame::GAME_UE4_19) && bKeepsLowQualityLayers) {
        FVolumetricLightmapDataLayer LQLightColor;
        FVolumetricLightmapDataLayer LQLightDirection;
        Ar << LQLightColor << LQLightDirection;
    }
    if (Game == EGame::GAME_TamasShadowveil) {
        FVolumetricLightmapDataLayer GameLayer;
        Ar << GameLayer;
        Ar.SkipBytes(4);
    }
    if (Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::VolumetricLightmapStreaming, EGame::GAME_UE4_24)) {
        Ar << Volume.SubLevelBrickPositions << Volume.IndirectionTextureOriginalValues;
        if (Game == EGame::GAME_SilverPalace) {
            Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(1)));
            Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(4)) * 4);
        }
    }
    if (Game == EGame::GAME_SplitFiction)
        Ar.SkipBytes(8);
    return Ar;
}

FArchive& operator<<(FArchive& Ar, std::unique_ptr<FPrecomputedVolumetricLightmapData>& Volume) {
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
