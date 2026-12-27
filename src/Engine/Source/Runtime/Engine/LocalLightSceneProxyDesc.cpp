#include "Engine/Source/Runtime/Engine/LocalLightSceneProxyDesc.h"

namespace ue5parse::runtime {

void FLocalLightSceneProxyDesc::Serialize(FArchive& Ar) {
    FLightSceneProxyDesc::Serialize(Ar);
    Ar << MaxDrawDistance << MaxDistanceFadeRange;
    if (Ar.GetGame() >= EGame::GAME_UE6_0)
        Ar << ShadowMaxDrawDistance;
    Ar << InverseExposureBlend << AttenuationRadius;
    if (Ar.GetGame() >= EGame::GAME_UE6_0)
        Ar << ClipMin << ClipMax;
}

}
