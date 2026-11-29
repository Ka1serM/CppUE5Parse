#pragma once

#include "Engine/Source/Runtime/Core/Math/Color.h"
#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/DataLayerInstance.h"

#include "DataLayer.generated.h"

namespace ue5parse::runtime {

//! UE 5.0 stores its data layers as UDataLayer objects; 5.1 renames the class to UDEPRECATED_DataLayer and uses data layer instances.
UCLASS()
class UDataLayer : public UObject {
    GENERATED_BODY()
public:
    explicit UDataLayer(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    FName GetDataLayerFName() const { return GetFName(); }
    bool IsRuntime() const { return bIsRuntime; }
    const UDataLayer* GetParent() const { return Parent; }
    EDataLayerRuntimeState GetInitialRuntimeState() const { return InitialRuntimeState; }

    UPROPERTY()
    FName DataLayerLabel;
    UPROPERTY()
    bool bIsRuntime = false;
    UPROPERTY()
    EDataLayerRuntimeState InitialRuntimeState = EDataLayerRuntimeState::Unloaded;
    UPROPERTY()
    FColor DebugColor;
    UPROPERTY()
    TObjectPtr<UDataLayer> Parent = nullptr;
    UPROPERTY()
    TArray<TObjectPtr<UDataLayer>> Children;
};

}
