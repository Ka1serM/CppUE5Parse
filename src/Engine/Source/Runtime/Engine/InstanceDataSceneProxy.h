#pragma once

#include "Engine/Source/Runtime/Core/Serialization/Archive.h"

namespace ue5parse::runtime {

struct FCompressedSpatialHashItem {
    FInt64Vector Coord;
    int32 Level = 0;
    int32 NumInstances = 0;
    FVector3f ExplicitBoundsMin;
    FVector3f ExplicitBoundsMax;
    FVector2f MinMaxInstanceScale;

    friend FArchive& operator<<(FArchive& Ar, FCompressedSpatialHashItem& Item);
};

void BulkSerialize(FArchive& Ar, TArray<FCompressedSpatialHashItem>& Items);

}
