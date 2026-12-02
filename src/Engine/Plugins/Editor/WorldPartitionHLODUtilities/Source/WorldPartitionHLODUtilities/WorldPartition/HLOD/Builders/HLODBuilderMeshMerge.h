#pragma once

#include "Engine/Source/Runtime/Engine/Materials/MaterialInterface.h"
#include "Engine/Source/Runtime/Engine/WorldPartition/HLOD/HLODBuilder.h"

#include "HLODBuilderMeshMerge.generated.h"

namespace ue5parse::runtime {

UCLASS()
class UHLODBuilderMeshMergeSettings : public UHLODBuilderSettings {
    GENERATED_BODY()
public:
    UPROPERTY()
    TObjectPtr<UMaterialInterface> HLODMaterial = nullptr;
};

UCLASS()
class UHLODBuilderMeshMerge : public UHLODBuilder {
    GENERATED_BODY()
};

}
