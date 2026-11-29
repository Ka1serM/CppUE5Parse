#pragma once

#include "Engine/Source/Runtime/Engine/Components/MeshComponent.h"

#include "GeometryCollectionDebugDrawComponent.generated.h"

namespace ue5parse::runtime {

//! UE 4.22 derives the component from UMeshComponent and UE 4.23 from UActorComponent, so later cooks leave the scene props at their defaults.
UCLASS()
class UGeometryCollectionDebugDrawComponent : public UMeshComponent {
    GENERATED_BODY()
public:
    explicit UGeometryCollectionDebugDrawComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}
};

}
