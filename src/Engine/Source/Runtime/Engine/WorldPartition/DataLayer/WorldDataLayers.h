#pragma once

#include "Engine/Source/Runtime/Engine/GameFramework/Info.h"
#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/DataLayerInstance.h"

#include "WorldDataLayers.generated.h"

namespace ue5parse::runtime {

class UDataLayer;
class UExternalDataLayerInstance;

UCLASS()
class AWorldDataLayers : public AInfo {
    GENERATED_BODY()
public:
    explicit AWorldDataLayers(const FObjectInitializer& ObjectInitializer);

    //! A runtime data layer starts in its initial state, and ResolveEffectiveRuntimeState lowers it to the minimum over its runtime parents.
    EDataLayerRuntimeState GetDataLayerEffectiveRuntimeStateByName(FName DataLayerName) const;

    UPROPERTY()
    TSet<TObjectPtr<UDataLayer>> WorldDataLayers;
    UPROPERTY()
    TSet<TObjectPtr<UDataLayerInstance>> DataLayerInstances;
    UPROPERTY()
    TObjectPtr<UExternalDataLayerInstance> RootExternalDataLayerInstance = nullptr;
};

}
