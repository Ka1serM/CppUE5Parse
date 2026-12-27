#include "Engine/Source/Runtime/Engine/InstanceDataSceneProxy.h"

namespace ue5parse::runtime {

namespace {

constexpr int32 PaddingSize = sizeof(int32);

int32 GetSerializedSize(const FArchive& Ar) {
    constexpr int32 BaseSize = sizeof(FInt64Vector) + 2 * sizeof(int32) + PaddingSize;
    if (Ar.GetGame() >= EGame::GAME_UE6_0)
        return BaseSize + 2 * sizeof(FVector3f) + sizeof(FVector2f);
    if (Ar.GetGame() >= EGame::GAME_UE5_8)
        return BaseSize + 2 * sizeof(FVector3f);
    return BaseSize;
}

}

//! The cell location is aligned to 8 bytes, so 4 bytes of padding follow the level.
FArchive& operator<<(FArchive& Ar, FCompressedSpatialHashItem& Item) {
    Ar << Item.Coord << Item.Level;
    Ar.SkipBytes(PaddingSize);
    Ar << Item.NumInstances;
    if (Ar.GetGame() >= EGame::GAME_UE5_8)
        Ar << Item.ExplicitBoundsMin << Item.ExplicitBoundsMax;
    if (Ar.GetGame() >= EGame::GAME_UE6_0)
        Ar << Item.MinMaxInstanceScale;
    return Ar;
}

//! A bulk array stores the items as they are in memory, so padding also follows each item.
void BulkSerialize(FArchive& Ar, TArray<FCompressedSpatialHashItem>& Items) {
    const int32 ElementSize = GetSerializedSize(Ar) + PaddingSize;
    int32 SerializedElementSize = 0;
    Ar << SerializedElementSize;
    if (!Ar.IsError() && SerializedElementSize != ElementSize) {
        Ar.SetError(ErrorCode::InvalidData, "FCompressedSpatialHashItem.ElementSize");
        return;
    }
    const int32 Count = Ar.ReadCount(ElementSize);
    Items.Empty(Count);
    for (int32 Index = 0; Index < Count && !Ar.IsError(); Index++) {
        Ar << Items[Items.AddDefaulted()];
        Ar.SkipBytes(PaddingSize);
    }
}

}
