#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/Component.h"

#include "DishonoredComponents.generated.h"

namespace ue5parse::runtime {

//! The components of Dishonored that add nothing to the binary data of a UE3 component.
UCLASS()
class UDisFogComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class UDisRatLightComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class UDishonoredObjectivesComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class UDishonoredDecalComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class UDishonoredPlayerSkeletalComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class UDishonoredItemSkeletalComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class UDisThreatPerceptionComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class UDisSpawnerRenderProxyComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class UDisSkeletalMeshComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class UDisRiverKrustComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class UDishonoredVisibilityComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class UDishonoredSearchCrumbsComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class UDishonoredPowersComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class UDishonoredMantleEdgeFinderComponent : public UComponent { GENERATED_BODY() };

}
