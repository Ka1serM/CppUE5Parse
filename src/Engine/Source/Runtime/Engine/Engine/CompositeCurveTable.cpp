#include "Engine/Source/Runtime/Engine/Engine/CompositeCurveTable.h"

#include <memory>

#include "Engine/Source/Runtime/Engine/Curves/RichCurve.h"
#include "Engine/Source/Runtime/Engine/Curves/SimpleCurve.h"

namespace ue5parse::runtime {

namespace {

std::unique_ptr<FRealCurve> CopyCurve(const FRealCurve& Curve, ECurveTableMode Mode, ECurveTableMode ParentMode) {
    if (ParentMode == ECurveTableMode::RichCurves)
        return std::make_unique<FRichCurve>(static_cast<const FRichCurve&>(Curve));
    const FSimpleCurve& Simple = static_cast<const FSimpleCurve&>(Curve);
    if (Mode == ECurveTableMode::SimpleCurves)
        return std::make_unique<FSimpleCurve>(Simple);
    auto Rich = std::make_unique<FRichCurve>();
    Rich->DefaultValue = Simple.DefaultValue;
    Rich->PreInfinityExtrap = Simple.PreInfinityExtrap;
    Rich->PostInfinityExtrap = Simple.PostInfinityExtrap;
    for (const FSimpleCurveKey& Key : Simple.Keys) {
        FRichCurveKey& RichKey = Rich->Keys.Emplace_GetRef(Key.Time, Key.Value);
        RichKey.InterpMode = Simple.InterpMode;
    }
    return Rich;
}

}

void UCompositeCurveTable::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    //! UE 6 cooks a composite curve table without rows, so the reader builds them from the parent tables.
    if (!Ar.IsError() && Ar.GetGame() >= EGame::GAME_UE6_0 && RowMap.Num() == 0)
        RowRebuildState = ERowRebuildState::Pending;
}

void UCompositeCurveTable::PostLoad() {
    Super::PostLoad();
    TryRebuildRows();
}

bool UCompositeCurveTable::TryRebuildRows() {
    if (RowRebuildState == ERowRebuildState::Running) {
        RowRebuildState = ERowRebuildState::CyclicDependency;
        return false;
    }
    if (RowRebuildState != ERowRebuildState::Pending)
        return RowRebuildState != ERowRebuildState::CyclicDependency;
    RowRebuildState = ERowRebuildState::Running;
    TArray<const UCurveTable*> Parents;
    for (const TObjectPtr<UCurveTable>& Parent : ParentTables) {
        if (!Parent)
            continue;
        Parent->ConditionalPostLoad();
        UCompositeCurveTable* Composite = Cast<UCompositeCurveTable>(Parent.Get());
        if (Composite && !Composite->TryRebuildRows())
            RowRebuildState = ERowRebuildState::CyclicDependency;
        if (RowRebuildState == ERowRebuildState::CyclicDependency) {
            RowMap.Empty();
            CurveTableMode = ECurveTableMode::Empty;
            return false;
        }
        Parents.Add(Parent.Get());
    }
    CurveTableMode = ECurveTableMode::SimpleCurves;
    for (const UCurveTable* Parent : Parents) {
        if (Parent->GetCurveTableMode() == ECurveTableMode::RichCurves)
            CurveTableMode = ECurveTableMode::RichCurves;
    }
    RowMap.Empty();
    for (const UCurveTable* Parent : Parents) {
        if (Parent->GetCurveTableMode() == ECurveTableMode::Empty)
            continue;
        for (const FName& RowName : Parent->GetRowNames()) {
            const FRealCurve* Curve = Parent->FindCurve(RowName);
            if (Curve)
                RowMap.FindOrAdd(RowName) = CopyCurve(*Curve, CurveTableMode, Parent->GetCurveTableMode());
        }
    }
    RowRebuildState = ERowRebuildState::Complete;
    return true;
}

}
