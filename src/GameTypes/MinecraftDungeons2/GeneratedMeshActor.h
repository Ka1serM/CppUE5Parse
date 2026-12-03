#pragma once

#include "Engine/Source/Runtime/Engine/Components/SceneComponent.h"
#include "Engine/Source/Runtime/Engine/GameFramework/Actor.h"

#include "GeneratedMeshActor.generated.h"

namespace ue5parse::runtime {

UENUM()
enum class EMeshType : uint8 {
    Terrain = 0,
    Leaf = 1,
    Water = 2,
    OuchWater = 3,
    Lava = 4,
    Kill = 5,
    Sculk = 6,
    VoidFill = 7,
    ShadowTerrain = 8,
    ShadowLeaf = 9,
    ShadowWater = 10,
    ShadowLava = 11,
    ShadowSculk = 12,
    TerrainFill = 13,
    Count = 14,
};

//! Minecraft Dungeons 2 splits the generated terrain of a level into components that hold the meshes of each part.
UCLASS()
class UGeneratedMeshActorComponentSplit : public USceneComponent {
    GENERATED_BODY()
public:
    explicit UGeneratedMeshActorComponentSplit(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    UPROPERTY()
    TArray<TObjectPtr<UObject>> SubMeshes;
};

UCLASS()
class AGeneratedMeshActor : public AActor {
    GENERATED_BODY()
public:
    explicit AGeneratedMeshActor(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    UPROPERTY()
    TMap<EMeshType, TObjectPtr<UGeneratedMeshActorComponentSplit>> ComponentsSplit;
};

}
