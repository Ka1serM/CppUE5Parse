#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/Object.h"

#include "RelightableData.generated.h"

namespace ue5parse::runtime {

//! Arena Breakout Infinite saves a shadow mask header and the shadow mask bytes after the properties.
UCLASS()
class URelightableData : public UObject {
    GENERATED_BODY()
public:
    explicit URelightableData(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override {
        Super::Serialize(Ar);
        if (Ar.IsError() || Ar.GetGame() != EGame::GAME_ArenaBreakoutInfinite || Ar.GetRemaining() <= 0)
            return;
        Ar << ShadowMaskHeader;
        BulkSerialize(Ar, ShadowMaskData);
    }

    UPROPERTY()
    int32 ShadowMaskHeader = 0;
    UPROPERTY()
    TArray<uint8> ShadowMaskData;
};

}
