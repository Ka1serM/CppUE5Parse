#pragma once

#include "Engine/Source/Runtime/Engine/Components/StaticMeshComponent.h"

#include "FurnitureMeshComponent.generated.h"

namespace ue5parse::runtime {

UCLASS()
class UFurnitureMeshComponent : public UStaticMeshComponent {
    GENERATED_BODY()
public:
    explicit UFurnitureMeshComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}
};

}
