#pragma once

#include "Engine/Source/Runtime/Engine/PrimitiveSceneProxyDesc.h"

namespace ue5parse::runtime {

class UMaterialInterface;
class USkinnedAsset;

struct FSkinnedMeshSceneProxyDesc : FPrimitiveSceneProxyDesc {
    bool bForceWireframe = false;
    bool bCanHighlightSelectedSections = false;
    bool bRenderStatic = false;
    bool bPerBoneMotionBlur = false;
    bool bCastCapsuleDirectShadow = false;
    bool bCastCapsuleIndirectShadow = false;
    bool bCPUSkinning = false;
    bool bAllowAlwaysVisible = false;
    float StreamingDistanceMultiplier = 1.0f;
    float NanitePixelProgrammableDistance = 0.0f;
    float CapsuleIndirectShadowMinVisibility = 0.0f;
    float OverlayMaterialMaxDrawDistance = 0.0f;
    int32 PredictedLODLevel = 0;
    int32 ForceStreamedLOD = INDEX_NONE;
    float MaxDistanceFactor = 1.0f;
    FVector ComponentScale = FVector(1.0, 1.0, 1.0);
    TObjectPtr<USkinnedAsset> SkinnedAsset;
    TObjectPtr<UMaterialInterface> OverlayMaterial;
    TArray<TObjectPtr<UMaterialInterface>> MaterialSlotsOverlayMaterial;
};

}
