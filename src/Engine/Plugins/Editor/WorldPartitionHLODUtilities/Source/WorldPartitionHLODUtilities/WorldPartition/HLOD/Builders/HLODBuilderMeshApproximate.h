#pragma once

#include "Engine/Source/Runtime/Engine/Materials/MaterialInterface.h"
#include "Engine/Source/Runtime/Engine/WorldPartition/HLOD/HLODBuilder.h"

#include "HLODBuilderMeshApproximate.generated.h"

namespace ue5parse::runtime {

UCLASS()
class UHLODBuilderMeshApproximateSettings : public UHLODBuilderSettings {
    GENERATED_BODY()
public:
    UPROPERTY()
    TObjectPtr<UMaterialInterface> HLODMaterial = nullptr;
};

UCLASS()
class UHLODBuilderMeshApproximate : public UHLODBuilder {
    GENERATED_BODY()
};

}
