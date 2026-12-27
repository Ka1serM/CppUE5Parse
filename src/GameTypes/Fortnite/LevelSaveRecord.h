#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/Object.h"

#include "LevelSaveRecord.generated.h"

namespace ue5parse::runtime {

enum class ELevelSaveRecordVersion : int16 {
    AddedIslandTemplateId = 14,
    SwitchingToCoreSerialization = 21,
    AddedNavmeshRequired = 22,
    AddedLevelInstance = 25,
    AddedCreationVkSemanticVersion = 41,
    Version42 = 42,
};

//! Fortnite saves a header before the properties of the record.
UCLASS()
class ULevelSaveRecord : public UObject {
    GENERATED_BODY()
public:
    explicit ULevelSaveRecord(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override;

    FName PackageName;
    ELevelSaveRecordVersion SaveVersion{};
    bool bCompressed = false;
    FString SemanticVersion;
    FString IslandTemplateId;
    uint8 NavmeshRequired = 0;

private:
    void SerializeHeader(FArchive& Ar);
};

}
