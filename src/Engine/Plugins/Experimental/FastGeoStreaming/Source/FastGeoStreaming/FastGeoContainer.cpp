#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoContainer.h"

#include "Engine/Source/Runtime/Core/Serialization/ArchiveProxy.h"

namespace ue5parse::runtime {

namespace {

//! The components store the index of each object in the container's asset array.
class FAssetRemapArchive : public FArchiveProxy {
public:
    FAssetRemapArchive(FArchive& InInnerArchive, const TArray<TObjectPtr<UObject>>& InAssets) : FArchiveProxy(InInnerArchive), Assets(InAssets) {}

    using FArchiveProxy::operator<<;
    FArchive& operator<<(UObject*& Value) override {
        FObjectPtr Object;
        *this << Object;
        Value = Object.Get();
        return *this;
    }
    FArchive& operator<<(FObjectPtr& Value) override {
        int32 Index = INDEX_NONE;
        *this << Index;
        Value = Assets.IsValidIndex(Index) ? reinterpret_cast<const FObjectPtr&>(Assets[Index]) : FObjectPtr();
        return *this;
    }

private:
    const TArray<TObjectPtr<UObject>>& Assets;
};

}

void UFastGeoContainer::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    FAssetRemapArchive AssetRemapAr(Ar, Assets);
    AssetRemapAr << ComponentClusters;
    if (Ar.GetGame() != EGame::GAME_SilverPalace)
        AssetRemapAr << HLODs;
    AssetRemapAr.ReportErrorTo(Ar);
    if (Ar.IsError() || Ar.GetGame() < EGame::GAME_UE5_8)
        return;
    //! The mask of the assets that a dedicated server keeps.
    const int32 NumMaskBits = Ar.ReadCount(0);
    Ar.SkipBytes((static_cast<int64>(NumMaskBits) + 31) / 32 * sizeof(uint32));
    Ar << MaterialAssetHardRefs;
}

}
