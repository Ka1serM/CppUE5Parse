#include "Engine/Source/Runtime/Engine/Components/DirectionalLightComponent.h"

#include "Engine/Source/Runtime/Core/UObject/DevObjectVersion.h"

namespace ue5parse::runtime {

UDirectionalLightComponent::UDirectionalLightComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {
    Intensity = 10;
    bUseRayTracedDistanceFieldShadows = true;
    CastTranslucentShadows = true;
    bCastVolumetricShadow = true;
}

void UDirectionalLightComponent::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    if (!Ar.CustomVerAtLeast(FUE5MainStreamObjectVersion::GUID, FUE5MainStreamObjectVersion::DirLightsAreAtmosphereLightsByDefault, EGame::GAME_UE5_0))
        bAtmosphereSunLight = bUsedAsAtmosphereSunLight_DEPRECATED;
}

}
