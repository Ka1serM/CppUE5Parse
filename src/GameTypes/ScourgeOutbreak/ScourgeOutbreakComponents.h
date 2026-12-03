#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/Component.h"

#include "ScourgeOutbreakComponents.generated.h"

namespace ue5parse::runtime {

//! The components of Scourge: Outbreak that add nothing to the binary data of a UE3 component.
UCLASS()
class UScParticleSystemComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class UScSkeletalMeshComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class UScAudioComponent : public UComponent { GENERATED_BODY() };

}
