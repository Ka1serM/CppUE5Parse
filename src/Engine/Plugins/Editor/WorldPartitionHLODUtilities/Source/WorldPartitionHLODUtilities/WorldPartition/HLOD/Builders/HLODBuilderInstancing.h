#pragma once

#include "Engine/Source/Runtime/Engine/WorldPartition/HLOD/HLODBuilder.h"

#include "HLODBuilderInstancing.generated.h"

namespace ue5parse::runtime {

UENUM()
enum class EInstanceFilteringType : uint8 {
    FilterNone,
    FilterMinimumExtent,
    FilterMinimumArea,
    FilterMinimumVolume,
};

UCLASS()
class UHLODBuilderInstancingSettings : public UHLODBuilderSettings {
    GENERATED_BODY()
public:
    UPROPERTY()
    bool bDisallowNanite = false;

    UPROPERTY()
    EInstanceFilteringType InstanceFilteringType = EInstanceFilteringType::FilterNone;

    UPROPERTY()
    double MinimumExtent = 0.0;

    UPROPERTY()
    double MinimumArea = 0.0;

    UPROPERTY()
    double MinimumVolume = 0.0;
};

UCLASS()
class UHLODBuilderInstancing : public UHLODBuilder {
    GENERATED_BODY()
};

}
