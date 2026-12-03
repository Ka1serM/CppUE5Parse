#pragma once

#include <vector>

#include "Engine/Source/Runtime/Core/PixelFormat.h"
#include "Engine/Source/Runtime/Engine/Engine/AssetUserData.h"
#include "Engine/Source/Runtime/Engine/Engine/StreamableRenderAsset.h"
#include "Engine/Source/Runtime/Engine/Engine/TextureDefines.h"
#include "Engine/Source/Runtime/Engine/TextureResource.h"
#include "Engine/Source/Runtime/Engine/VT/VirtualTextureBuiltData.h"

#include "Texture.generated.h"

namespace ue5parse::runtime {

struct FTextureCpuImage {
    int32 SizeX = 0;
    int32 SizeY = 0;
    int32 NumSlices = 0;
    uint8 Format = 0;
    uint8 GammaSpace = 0;
    std::vector<uint8> RawData;

    void Serialize(FArchive& Ar);
};

struct FTexturePlatformData {
    int32 SizeX = 0;
    int32 SizeY = 0;
    uint32 PackedData = 0;
    EPixelFormat PixelFormat = EPixelFormat::PF_Unknown;
    uint32 ExtData = 0;
    uint32 NumMipsInTail = 0;
    FTextureCpuImage CPUCopy;
    TArray<FTexture2DMipMap> Mips;
    bool bIsVirtual = false;
    FVirtualTextureBuiltData VTData;

    bool GetHasOptData() const { return (PackedData & (1u << 30)) != 0; }
    int32 GetNumSlices() const { return static_cast<int32>(PackedData & ((1u << 29) - 1)); }
    void SerializeCooked(FArchive& Ar, bool bSerializeMipData);

private:
    void SerializeMips(FArchive& Ar, bool bSerializeMipData);
};

UCLASS(Abstract)
class UTexture : public UStreamableRenderAsset {
    GENERATED_BODY()
public:
    UPROPERTY()
    FGuid LightingGuid;
    UPROPERTY()
    int32 LODBias = 0;
    UPROPERTY()
    TEnumAsByte<TextureCompressionSettings> CompressionSettings = TC_Default;
    UPROPERTY()
    TEnumAsByte<TextureFilter> Filter = TF_Default;
    UPROPERTY()
    TEnumAsByte<TextureGroup> LODGroup = TEXTUREGROUP_World;
    UPROPERTY()
    bool SRGB = true;
    UPROPERTY()
    bool VirtualTextureStreaming = false;
    UPROPERTY()
    bool CompressionYCoCg = false;
    UPROPERTY()
    TArray<TObjectPtr<UAssetUserData>> AssetUserData;

    void Serialize(FArchive& Ar) override;
    static UEnum* GetPixelFormatEnum();
    const FTexturePlatformData* GetPlatformData() const { return PlatformData.Mips.Num() || PlatformData.SizeX ? &PlatformData : nullptr; }
    int32 GetFirstMipIndex() const;

protected:
    void SerializeCookedPlatformData(FArchive& Ar, bool bSerializeMipData);
    void SerializeLegacyPlatformData(FArchive& Ar);

    FTexturePlatformData PlatformData;
};

}
