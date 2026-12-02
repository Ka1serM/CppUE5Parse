#pragma once

#include "Engine/Source/Runtime/Engine/Materials/MaterialInterface.h"
#include "Engine/Source/Runtime/Engine/WorldPartition/HLOD/HLODBuilder.h"

#include "HLODBuilderMeshSimplify.generated.h"

namespace ue5parse::runtime {

UCLASS()
class UHLODBuilderMeshSimplifySettings : public UHLODBuilderSettings {
    GENERATED_BODY()
public:
    UPROPERTY()
    TObjectPtr<UMaterialInterface> HLODMaterial = nullptr;
};

UCLASS()
class UHLODBuilderMeshSimplify : public UHLODBuilder {
    GENERATED_BODY()
};

}
