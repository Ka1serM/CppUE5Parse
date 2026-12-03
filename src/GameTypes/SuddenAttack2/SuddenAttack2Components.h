#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/Component.h"

#include "SuddenAttack2Components.generated.h"

namespace ue5parse::runtime {

//! The components of Sudden Attack 2 that add nothing to the binary data of a UE3 component.
UCLASS()
class USA2PickupComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class USA2PartMeshToActorComp : public UComponent { GENERATED_BODY() };
UCLASS()
class USA2WeaponAIComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class USA2AK47MuzzleFlashLight : public UComponent { GENERATED_BODY() };
UCLASS()
class USA2MuzzleFlashStatModComp : public UComponent { GENERATED_BODY() };
UCLASS()
class USA2WeapBayonetStatModComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class USA2WeapLaserSightStatModComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class USA2WeapSoundStatModComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class USA2WeapActionStatModComp : public UComponent { GENERATED_BODY() };
UCLASS()
class USA2PartMeshToMeshComp : public UComponent { GENERATED_BODY() };
UCLASS()
class USA2RocketExplosionLight : public UComponent { GENERATED_BODY() };
UCLASS()
class USA2WeapForegripStatModComponent : public UComponent { GENERATED_BODY() };
UCLASS()
class USA2WeapStringStatModComponent : public UComponent { GENERATED_BODY() };

}
