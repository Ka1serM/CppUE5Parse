#pragma once

#include "Engine/Source/Runtime/Engine/Components/MeshComponent.h"

#include "MFLandscapeProxyMeshComponent.generated.h"

namespace ue5parse::runtime {

struct FMFLandscapeProxyMeshTile {
    FIntPoint Coordinates;
    FBox Bounds;
    TArray<int32> TriangleIndices;
    TArray<int32> EdgeVertexIndices[4];

    friend FArchive& operator<<(FArchive& Ar, FMFLandscapeProxyMeshTile& Tile) {
        Ar << Tile.Coordinates << Tile.Bounds;
        BulkSerialize(Ar, Tile.TriangleIndices);
        for (TArray<int32>& Edge : Tile.EdgeVertexIndices)
            BulkSerialize(Ar, Edge);
        return Ar;
    }
};

//! Arena Breakout Infinite saves the tiles and vertices of the landscape proxy mesh after the properties.
UCLASS()
class UMFLandscapeProxyMeshComponent : public UMeshComponent {
    GENERATED_BODY()
public:
    explicit UMFLandscapeProxyMeshComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override {
        Super::Serialize(Ar);
        if (Ar.IsError() || Ar.GetGame() != EGame::GAME_ArenaBreakoutInfinite || Ar.GetRemaining() <= 0)
            return;
        Ar << Tiles;
        BulkSerialize(Ar, Vertices);
    }

    TArray<FMFLandscapeProxyMeshTile> Tiles;
    TArray<FVector3f> Vertices;
};

}
