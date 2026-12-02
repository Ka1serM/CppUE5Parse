#pragma once

#include <vector>

#include "GameTypes/OuterWorlds2/PropertyDataWithObjects.h"
#include "Engine/Source/Runtime/Engine/Engine/DataAsset.h"

#include "LiveWorldData.generated.h"

namespace ue5parse::runtime {

//! Ace Combat 8 saves a description as the name, the type, the unit count and the inner descriptions.
struct FACE8Description {
    FName Name;
    uint8 Type = 0;
    int32 UnitCount = 0;
    std::vector<FACE8Description> Inner;
};

//! Ace Combat 8 saves a description array as the count and, when the count is not zero, the capacity, which must be the same.
void SerializeACE8Descriptions(FArchive& Ar, std::vector<FACE8Description>& Descriptions);

UCLASS()
class ULiveWorldData : public UDataAsset {
    GENERATED_BODY()
public:
    explicit ULiveWorldData(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override;

    TArray<int32> Index;
    std::vector<FACE8Description> Description;
};

//! Ace Combat 8 saves the trigger table and the execution table after the properties, as arrays of tagged structs.
UCLASS()
class ULiveEventPackage : public UDataAsset {
    GENERATED_BODY()
public:
    explicit ULiveEventPackage(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override;

    TArray<FInstancedStruct> CustomEventTriggerTable;
    TArray<FInstancedStruct> CustomEventExecutionTable;
};

}
