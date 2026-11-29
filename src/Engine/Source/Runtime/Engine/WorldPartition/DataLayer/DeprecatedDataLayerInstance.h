#pragma once

#include "Engine/Source/Runtime/Core/Math/Color.h"
#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/DataLayerInstance.h"
#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/DataLayerType.h"

#include "DeprecatedDataLayerInstance.generated.h"

namespace ue5parse::runtime {

UCLASS()
class UDeprecatedDataLayerInstance : public UDataLayerInstance {
    GENERATED_BODY()
public:
    explicit UDeprecatedDataLayerInstance(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    FName GetDataLayerFName() const override { return DeprecatedDataLayerFName.isNone() ? GetFName() : DeprecatedDataLayerFName; }
    bool IsRuntime() const override { return DataLayerType == EDataLayerType::Runtime; }

    UPROPERTY()
    FName Label;
    UPROPERTY()
    FName DeprecatedDataLayerFName;
    UPROPERTY()
    EDataLayerType DataLayerType = EDataLayerType::Unknown;
    UPROPERTY()
    FColor DebugColor;
};

}
