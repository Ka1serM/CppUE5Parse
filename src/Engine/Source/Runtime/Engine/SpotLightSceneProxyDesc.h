#pragma once

#include "Engine/Source/Runtime/Engine/PointLightSceneProxyDesc.h"

namespace ue5parse::runtime {

struct FSpotLightSceneProxyDesc : FPointLightSceneProxyDesc {
    float InnerConeAngle = 0.0f;
    float OuterConeAngle = 0.0f;

    void Serialize(FArchive& Ar);
};

}
