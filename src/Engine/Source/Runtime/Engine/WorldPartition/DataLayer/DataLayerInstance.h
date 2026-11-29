#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/Object.h"

#include "DataLayerInstance.generated.h"

namespace ue5parse::runtime {

UENUM()
enum class EDataLayerRuntimeState : uint8 {
    Unloaded,
    Loaded,
    Activated,
};

UCLASS(Abstract)
class UDataLayerInstance : public UObject {
    GENERATED_BODY()
public:
    explicit UDataLayerInstance(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    virtual FName GetDataLayerFName() const { return GetFName(); }
    virtual bool IsRuntime() const { return false; }
    const UDataLayerInstance* GetParent() const { return Parent; }
    EDataLayerRuntimeState GetInitialRuntimeState() const { return InitialRuntimeState; }

    UPROPERTY()
    EDataLayerRuntimeState InitialRuntimeState = EDataLayerRuntimeState::Unloaded;
    UPROPERTY()
    TObjectPtr<UDataLayerInstance> Parent = nullptr;
    UPROPERTY()
    TArray<TObjectPtr<UDataLayerInstance>> Children;
};

}
