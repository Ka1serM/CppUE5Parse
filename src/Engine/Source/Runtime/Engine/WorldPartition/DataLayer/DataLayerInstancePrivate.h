#pragma once

#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/DataLayerAsset.h"
#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/DataLayerInstance.h"

#include "DataLayerInstancePrivate.generated.h"

namespace ue5parse::runtime {

UCLASS()
class UDataLayerInstancePrivate : public UDataLayerInstance {
    GENERATED_BODY()
public:
    explicit UDataLayerInstancePrivate(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    bool IsRuntime() const override { return DataLayerAsset->IsRuntime(); }

    UPROPERTY()
    FString ShortName;
    UPROPERTY()
    TObjectPtr<UDataLayerAsset> DataLayerAsset = nullptr;
};

}
