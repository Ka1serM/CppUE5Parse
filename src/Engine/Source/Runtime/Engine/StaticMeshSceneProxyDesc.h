#pragma once

#include "Engine/Source/Runtime/Engine/PrimitiveSceneProxyDesc.h"

namespace ue5parse::runtime {

class UMaterialInterface;
class UStaticMesh;
class UTexture;

struct FStaticMeshSceneProxyDesc : FPrimitiveSceneProxyDesc {
    TObjectPtr<UStaticMesh> StaticMesh;
    TObjectPtr<UTexture> MeshPaintTexture;
    TObjectPtr<UMaterialInterface> OverlayMaterial;
    TArray<TObjectPtr<UMaterialInterface>> MaterialSlotsOverlayMaterial;
    float OverlayMaterialMaxDrawDistance = 0.0f;
    int32 ForcedLodModel = 0;
    int32 MinLOD = 0;
    int32 WorldPositionOffsetDisableDistance = 0;
    float NanitePixelProgrammableDistance = 0.0f;
    float DistanceFieldSelfShadowBias = 0.0f;
    float DistanceFieldIndirectShadowMinVisibility = 0.1f;
    int32 StaticLightMapResolution = 0;
    int32 MeshPaintTextureCoordinateIndex = 0;
    bool bReverseCulling = false;
    bool bEvaluateWorldPositionOffset = true;
    bool bOverrideMinLOD = false;
    bool bCastDistanceFieldIndirectShadow = false;
    bool bOverrideDistanceFieldSelfShadowBias = false;
    bool bEvaluateWorldPositionOffsetInRayTracing = false;
    bool bSortTriangles = false;
    bool bDisallowNanite = false;
    bool bForceDisableNanite = false;
    bool bForceNaniteForMasked = false;
};

}
