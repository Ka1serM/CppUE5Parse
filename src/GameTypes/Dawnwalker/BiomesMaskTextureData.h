#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/Object.h"

#include "BiomesMaskTextureData.generated.h"

namespace ue5parse::runtime {

//! The Blood of Dawnwalker saves the biome mask as a flag, the size and a PNG file, followed by 8 more bytes.
UCLASS()
class UBiomesMaskTextureData : public UObject {
    GENERATED_BODY()
public:
    explicit UBiomesMaskTextureData(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override {
        Super::Serialize(Ar);
        if (Ar.IsError() || Ar.GetGame() != EGame::GAME_TheBloodofDawnwalker)
            return;
        bool bUnknown = false;
        int64 Size = 0;
        Ar << bUnknown << Size;
        if (Size < 0 || Size > Ar.GetRemaining()) {
            Ar.SetError(ErrorCode::ReadPastEnd, "UBiomesMaskTextureData.MaskData");
            return;
        }
        MaskData.SetNum(static_cast<int32>(Size));
        Ar.Serialize(MaskData.GetData(), Size);
        Ar.SkipBytes(8);
    }

    TArray<uint8> MaskData;
};

}
