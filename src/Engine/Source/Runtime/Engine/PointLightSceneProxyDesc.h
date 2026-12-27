#pragma once

#include "Engine/Source/Runtime/Engine/LocalLightSceneProxyDesc.h"

namespace ue5parse::runtime {

struct FPointLightSceneProxyDesc : FLocalLightSceneProxyDesc {
    float LightFalloffExponent = 0.0f;
    float SourceRadius = 0.0f;
    float SoftSourceRadius = 0.0f;
    float SourceLength = 0.0f;
    bool bUseInverseSquaredFalloff = false;

    void Serialize(FArchive& Ar);
};

}
