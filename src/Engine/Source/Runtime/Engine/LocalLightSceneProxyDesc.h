#pragma once

#include "Engine/Source/Runtime/Engine/LightSceneProxyDesc.h"

namespace ue5parse::runtime {

struct FLocalLightSceneProxyDesc : FLightSceneProxyDesc {
    float MaxDrawDistance = 0.0f;
    float MaxDistanceFadeRange = 0.0f;
    float ShadowMaxDrawDistance = 0.0f;
    float InverseExposureBlend = 0.0f;
    float AttenuationRadius = 0.0f;
    FVector3f ClipMin;
    FVector3f ClipMax;

    void Serialize(FArchive& Ar);
};

}
