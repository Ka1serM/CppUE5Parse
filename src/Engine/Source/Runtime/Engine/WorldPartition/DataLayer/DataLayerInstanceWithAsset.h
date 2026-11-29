#pragma once

#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/DataLayerAsset.h"
#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/DataLayerInstance.h"

#include "DataLayerInstanceWithAsset.generated.h"

namespace ue5parse::runtime {

UCLASS()
class UDataLayerInstanceWithAsset : public UDataLayerInstance {
    GENERATED_BODY()
public:
    explicit UDataLayerInstanceWithAsset(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    bool IsRuntime() const override { return DataLayerAsset != nullptr && DataLayerAsset->IsRuntime(); }

    UPROPERTY()
    TObjectPtr<UDataLayerAsset> DataLayerAsset = nullptr;
};

}
