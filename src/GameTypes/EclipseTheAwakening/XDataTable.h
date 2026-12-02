#pragma once

#include <vector>

#include "GameTypes/OuterWorlds2/PropertyDataWithObjects.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/ObjectPtr.h"

#include "XDataTable.generated.h"

namespace ue5parse::runtime {

enum class EXDataTableRowValueType : int8 {
    None = -1,
    String = 0,
    Integer = 1,
    Boolean = 2,
    Name = 3,
    Float = 4,
    Asset = 5,
    Array = 6,
};

struct FXDataTableValue {
    EXDataTableRowValueType Type = EXDataTableRowValueType::None;
    FString StringValue;
    int64 IntegerValue = 0;
    bool BooleanValue = false;
    FName NameValue;
    float FloatValue = 0;
    FSoftObjectPath AssetValue;
    std::vector<FXDataTableValue> ArrayValue;

    friend FArchive& operator<<(FArchive& Ar, FXDataTableValue& Value);
};

//! Eclipse: The Awakening saves the cells of a row after the tagged properties, as rows of typed values.
USTRUCT()
struct FXDataTableRowValue {
    GENERATED_BODY()

    std::vector<std::vector<FXDataTableValue>> Value;

    bool Serialize(FArchive& Ar);
};

template <>
struct TStructOpsTypeTraits<FXDataTableRowValue> : TStructOpsTypeTraitsBase2<FXDataTableRowValue> {
    enum { WithSerializer = true };
};

//! Eclipse: The Awakening saves the rows after the properties, as a map from the row id to a struct of the row struct type.
UCLASS()
class UXDataTable : public UObject {
    GENERATED_BODY()
public:
    explicit UXDataTable(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override;

    UPROPERTY()
    TObjectPtr<UObject> RowStruct = nullptr;

    TMap<int32, FInstancedStruct> Rows;
};

}
