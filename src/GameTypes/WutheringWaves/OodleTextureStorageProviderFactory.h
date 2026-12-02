#pragma once

#include "Engine/Source/Runtime/Engine/Engine/Texture.h"
#include "Engine/Source/Runtime/Engine/Engine/TextureAllMipDataProviderFactory.h"
#include "Engine/Source/Runtime/Engine/TextureResource.h"

#include "OodleTextureStorageProviderFactory.generated.h"

namespace ue5parse::runtime {

//! Wuthering Waves stores Oodle Texture encoded mips with the RDO settings that encoded them.
struct FOodleTexture2DMipMap : FTexture2DMipMap {
    bool bHasOodleSettings = false;
    int32 Version = 0;
    uint32 OodleFlags = 0;
    int32 Modes[10] = {};

    friend FArchive& operator<<(FArchive& Ar, FOodleTexture2DMipMap& Mip) {
        Ar << Mip.SizeX << Mip.SizeY << Mip.SizeZ << Mip.bHasOodleSettings;
        if (Mip.bHasOodleSettings) {
            Ar << Mip.Version << Mip.OodleFlags;
            for (int32& Mode : Mip.Modes)
                Ar << Mode;
        }
        Mip.BulkData.Serialize(Ar);
        return Ar;
    }
};

UCLASS()
class UOodleTextureStorageProviderFactory : public UTextureAllMipDataProviderFactory {
    GENERATED_BODY()
public:
    explicit UOodleTextureStorageProviderFactory(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    EPixelFormat Format = EPixelFormat::PF_Unknown;
    TArray<FOodleTexture2DMipMap> Mips;
    TObjectPtr<UObject> Texture = nullptr;

    void Serialize(FArchive& Ar) override {
        Super::Serialize(Ar);
        if (Ar.IsError() || Ar.GetGame() != EGame::GAME_WutheringWaves)
            return;
        FName PixelFormatName;
        Ar << PixelFormatName;
        while (!Ar.IsError() && !PixelFormatName.isNone()) {
            const int64 SkipOffsetPosition = Ar.Tell();
            int64 SkipOffset = 0;
            Ar << SkipOffset;
            const int64 Next = SkipOffsetPosition + SkipOffset;
            if (Next < SkipOffsetPosition || Next > Ar.TotalSize()) {
                Ar.SetError(ErrorCode::InvalidData, "UOodleTextureStorageProviderFactory.Skip");
                return;
            }
            if (Format == EPixelFormat::PF_Unknown) {
                const int32 NumMips = Ar.ReadCount(13);
                Mips.Empty(NumMips);
                for (int32 MipIndex = 0; MipIndex < NumMips && !Ar.IsError(); MipIndex++)
                    Ar << Mips[Mips.AddDefaulted()];
                const int64 PixelFormatValue = UTexture::GetPixelFormatEnum()->GetValueByName(PixelFormatName);
                Format = PixelFormatValue == INDEX_NONE ? EPixelFormat::PF_Unknown : static_cast<EPixelFormat>(PixelFormatValue);
            }
            Ar.Seek(Next);
            Ar << PixelFormatName;
        }
        Ar << Texture;
    }
};

}
