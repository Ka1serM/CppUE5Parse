#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/ObjectPtr.h"

namespace ue5parse::runtime {

class UMaterialInterface;

struct FDeferredDecalSceneProxyDesc {
    TObjectPtr<UMaterialInterface> DecalMaterial;
    FTransform TransformWithDecalScale;
    FBoxSphereBounds Bounds;
    FLinearColor DecalColor = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
    float InitializationWorldTimeSeconds = 0.0f;
    float FadeScreenSize = 0.0f;
    float FadeDuration = 0.0f;
    float FadeStartDelay = 0.0f;
    float FadeInDuration = 0.0f;
    float FadeInStartDelay = 0.0f;
    int32 SortOrder = INDEX_NONE;
    bool bDrawInGame = false;
    bool bDrawInEditor = false;
    bool bShouldFade = true;
};

}
