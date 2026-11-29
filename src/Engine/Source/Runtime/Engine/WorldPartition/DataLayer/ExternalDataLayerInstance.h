#pragma once

#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/DataLayerInstanceWithAsset.h"

#include "ExternalDataLayerInstance.generated.h"

namespace ue5parse::runtime {

UCLASS()
class UExternalDataLayerInstance : public UDataLayerInstanceWithAsset {
    GENERATED_BODY()
public:
    explicit UExternalDataLayerInstance(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}
};

}
