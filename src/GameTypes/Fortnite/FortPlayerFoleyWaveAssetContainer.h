#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/Object.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/ObjectPtr.h"

#include "FortPlayerFoleyWaveAssetContainer.generated.h"

namespace ue5parse::runtime {

//! Fortnite saves the cooked wave assets as object references after the properties.
UCLASS()
class UFortPlayerFoleyWaveAssetContainer : public UObject {
    GENERATED_BODY()
public:
    explicit UFortPlayerFoleyWaveAssetContainer(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override {
        Super::Serialize(Ar);
        if (!Ar.IsError())
            Ar << CookedWaveAssets;
    }

    UPROPERTY()
    TArray<TObjectPtr<UObject>> CookedWaveAssets;
};

}
