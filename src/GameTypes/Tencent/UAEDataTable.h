#pragma once

#include "Engine/Source/Runtime/Engine/Engine/DataTable.h"

#include "UAEDataTable.generated.h"

namespace ue5parse::runtime {

//! Tencent's PUBG games save the rows of this table as tagged rows, as rows that an index finds by offset, or as raw rows after a magic.
UCLASS()
class UUAEDataTable : public UDataTable {
    GENERATED_BODY()
public:
    explicit UUAEDataTable(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override;

private:
    void SerializeRowsByOffset(FArchive& Ar, int32 RowCount);
    void SerializeRawRows(FArchive& Ar);
    void SerializeRawRow(FArchive& Ar, uint8* RowData) const;
};

}
