#pragma once

#include "Engine/Source/Runtime/CoreUObject/Serialization/BulkData.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/Object.h"

#include "SparseVoxelDataRawAsset.generated.h"

namespace ue5parse::runtime {

//! Arena Breakout Infinite saves the voxel data as bulk data after the properties.
UCLASS()
class USparseVoxelDataRawAsset : public UObject {
    GENERATED_BODY()
public:
    explicit USparseVoxelDataRawAsset(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override {
        Super::Serialize(Ar);
        if (Ar.IsError() || Ar.GetGame() != EGame::GAME_ArenaBreakoutInfinite || Ar.GetRemaining() <= 0)
            return;
        VoxelData.Serialize(Ar);
    }

    FByteBulkData VoxelData;
};

}
