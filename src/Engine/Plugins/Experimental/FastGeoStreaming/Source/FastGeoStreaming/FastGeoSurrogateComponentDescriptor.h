#pragma once

#include "Engine/Source/Runtime/Engine/Components/PrimitiveComponent.h"
#include "Engine/Source/Runtime/Engine/Engine/EngineTypes.h"
#include "Engine/Source/Runtime/Engine/PhysicsEngine/BodySetup.h"

#include "FastGeoSurrogateComponentDescriptor.generated.h"

namespace ue5parse::runtime {

USTRUCT()
struct FFastGeoSurrogateComponentDescriptor {
    GENERATED_BODY()
    UPROPERTY()
    TEnumAsByte<ECollisionEnabled::Type> CollisionEnabled = ECollisionEnabled::NoCollision;
    UPROPERTY()
    TEnumAsByte<ECollisionChannel> ObjectType = ECC_WorldStatic;
    UPROPERTY()
    FCollisionResponseContainer ResponseContainer;
    UPROPERTY()
    FWalkableSlopeOverride WalkableSlopeOverride;
    UPROPERTY()
    TEnumAsByte<ECanBeCharacterBase> CanCharacterStepUpOn = ECB_No;
};

}
