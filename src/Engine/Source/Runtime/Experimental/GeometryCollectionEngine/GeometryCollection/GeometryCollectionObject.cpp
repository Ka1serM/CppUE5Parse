#include "Engine/Source/Runtime/Experimental/GeometryCollectionEngine/GeometryCollection/GeometryCollectionObject.h"

#include "Engine/Source/Runtime/Core/UObject/DevObjectVersion.h"
#include "Engine/Source/Runtime/CoreUObject/Serialization/BulkData.h"
#include "Engine/Source/Runtime/Engine/EngineUtils.h"

namespace ue5parse::runtime {

namespace {

bool HasLegacyNaniteData(const FArchive& Ar) {
    const int32 Version = Ar.CustomVer(FUE5MainStreamObjectVersion::GUID);
    return Version == FUE5MainStreamObjectVersion::GeometryCollectionNaniteData
        || (Version >= FUE5MainStreamObjectVersion::GeometryCollectionNaniteCooked && Version < FUE5MainStreamObjectVersion::GeometryCollectionNaniteTransient);
}

//! The early UE 5.0 Nanite data is transient, so the reader skips it.
void SkipLegacyNaniteData(FArchive& Ar) {
    const int32 NumResources = Ar.ReadCount(1);
    for (int32 i = 0; i < NumResources && !Ar.IsError(); i++) {
        FStripDataFlags StripFlags(Ar);
        if (StripFlags.IsAudioVisualDataStripped())
            continue;
        Ar.SkipBytes(4);
        Ar.SkipBytes(Ar.ReadCount(1));
        FByteBulkData StreamableClusterPages;
        StreamableClusterPages.Serialize(Ar);
        Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(20)) * 20);
        constexpr int64 HierarchyNodeSize = 64 * 2 * 16 + 3 * 4;
        Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(HierarchyNodeSize)) * HierarchyNodeSize);
        Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(4)) * 4);
        Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(2)) * 2);
    }
}

}

void UGeometryCollection::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    if (Ar.IsError())
        return;
    if (!Ar.CustomVerAtLeast(FDestructionObjectVersion::GUID, FDestructionObjectVersion::DensityUnitsChanged, EGame::GAME_UE4_23) && bMassAsDensity)
        Mass *= 1000000.0f;
    bool bIsCookedOrCooking = false;
    if (Ar.CustomVerAtLeast(FDestructionObjectVersion::GUID, FDestructionObjectVersion::GeometryCollectionInDDC, EGame::GAME_UE4_23))
        Ar << bIsCookedOrCooking;
    Chaos::FChaosArchive ChaosAr(Ar);
    if (Ar.CustomVerAtLeast(FDestructionObjectVersion::GUID, FDestructionObjectVersion::GeometryCollectionInDDCAndAsset, EGame::GAME_UE4_23))
        GeometryCollection.Serialize(ChaosAr);
    if (ChaosAr.IsError()) {
        ChaosAr.ReportErrorTo(Ar);
        return;
    }
    if (HasLegacyNaniteData(Ar))
        SkipLegacyNaniteData(Ar);
    if (Ar.CustomVerAtLeast(FUE5MainStreamObjectVersion::GUID, FUE5MainStreamObjectVersion::GeometryCollectionNaniteTransient, EGame::GAME_UE5_0)) {
        bool bCooked = false;
        Ar << bCooked;
        if (bCooked) {
            RenderData = std::make_unique<FGeometryCollectionRenderData>();
            RenderData->Serialize(Ar, bStripRenderDataOnCook, EnableNanite);
        }
    }
    if (!Ar.CustomVerAtLeast(FUE5MainStreamObjectVersion::GUID, FUE5MainStreamObjectVersion::GeometryCollectionPerChildDamageThreshold, EGame::GAME_UE5_1))
        PerClusterOnlyDamageThreshold = true;
    if (!Ar.CustomVerAtLeast(FUE5MainStreamObjectVersion::GUID, FUE5MainStreamObjectVersion::GeometryCollectionDamagePropagationData, EGame::GAME_UE5_1))
        DamagePropagationData.bEnabled = false;
    if (!Ar.CustomVerAtLeast(FFortniteMainBranchObjectVersion::GUID, FFortniteMainBranchObjectVersion::GeometryCollectionConvertVertexColorToSRGB, EGame::GAME_UE5_3))
        bConvertVertexColorsToSRGB = false;
}

}
