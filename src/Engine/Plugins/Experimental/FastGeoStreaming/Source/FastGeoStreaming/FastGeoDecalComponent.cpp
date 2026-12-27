#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoDecalComponent.h"

namespace ue5parse::runtime {

void FFastGeoDecalComponent::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    Ar << DecalSize;
    if (Ar.GetGame() >= EGame::GAME_UE5_8) {
        Ar << bIsVisible << bDestroyOwnerAfterFade;
    } else {
        //! Games that brought this component to an older engine store both flags in one integer.
        const uint32 Flags = Ar.Read<uint32>();
        bIsVisible = (Flags & 1) != 0;
        bDestroyOwnerAfterFade = (Flags & 2) != 0;
    }
    Ar << SceneProxyDesc.DecalMaterial << SceneProxyDesc.TransformWithDecalScale << SceneProxyDesc.Bounds << SceneProxyDesc.DecalColor
       << SceneProxyDesc.InitializationWorldTimeSeconds << SceneProxyDesc.FadeScreenSize << SceneProxyDesc.FadeDuration << SceneProxyDesc.FadeStartDelay
       << SceneProxyDesc.FadeInDuration << SceneProxyDesc.FadeInStartDelay << SceneProxyDesc.SortOrder << SceneProxyDesc.bDrawInGame
       << SceneProxyDesc.bDrawInEditor << SceneProxyDesc.bShouldFade;
}

}
