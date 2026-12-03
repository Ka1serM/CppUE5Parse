#pragma once

#include "Engine/Source/Runtime/Engine/Engine/CurveTable.h"

#include "CompositeCurveTable.generated.h"

namespace ue5parse::runtime {

UCLASS()
class UCompositeCurveTable : public UCurveTable {
    GENERATED_BODY()
public:
    UPROPERTY()
    TArray<TObjectPtr<UCurveTable>> ParentTables;

    void Serialize(FArchive& Ar) override;
    void PostLoad() override;

private:
    enum class ERowRebuildState : uint8 { NotRequired, Pending, Running, Complete, CyclicDependency };

    ERowRebuildState RowRebuildState = ERowRebuildState::NotRequired;

    bool TryRebuildRows();
};

}
