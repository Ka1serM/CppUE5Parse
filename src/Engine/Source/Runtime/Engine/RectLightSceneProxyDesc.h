#pragma once

#include "Engine/Source/Runtime/Engine/LocalLightSceneProxyDesc.h"

namespace ue5parse::runtime {

class UTexture;

struct FRectLightSceneProxyDesc : FLocalLightSceneProxyDesc {
    float SourceWidth = 0.0f;
    float SourceHeight = 0.0f;
    float BarnDoorAngle = 0.0f;
    float BarnDoorLength = 0.0f;
    float LightFunctionConeAngle = 0.0f;
    TObjectPtr<UTexture> SourceTexture;
    FVector2f SourceTextureScale = FVector2f(1.0f, 1.0f);
    FVector2f SourceTextureOffset;

    void Serialize(FArchive& Ar);
};

}
