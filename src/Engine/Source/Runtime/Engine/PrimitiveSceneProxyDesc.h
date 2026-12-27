#pragma once

#include "Engine/Source/Runtime/Engine/Components/PrimitiveComponent.h"
#include "Engine/Source/Runtime/Engine/Engine/EngineTypes.h"
#include "Engine/Source/Runtime/Engine/SceneTypes.h"
#include "Engine/Source/Runtime/Engine/VT/RuntimeVirtualTextureEnum.h"

namespace ue5parse::runtime {

struct FPrimitiveSceneProxyDesc {
    bool CastShadow = false;
    bool bReceivesDecals = true;
    bool bOnlyOwnerSee = false;
    bool bOwnerNoSee = false;
    bool bUseViewOwnerDepthPriorityGroup = false;
    bool bVisibleInReflectionCaptures = true;
    bool bVisibleInRealTimeSkyCaptures = true;
    bool bVisibleInRayTracing = true;
    bool bVisibleInReflections = true;
    bool bRenderInDepthPass = true;
    bool bRenderInMainPass = true;
    bool bTreatAsBackgroundForOcclusion = false;
    bool bCastDynamicShadow = true;
    bool bCastStaticShadow = true;
    bool bEmissiveLightSource = false;
    bool bAffectDynamicIndirectLighting = true;
    bool bAffectIndirectLightingWhileHidden = false;
    bool bAffectDistanceFieldLighting = true;
    bool bCastVolumetricTranslucentShadow = false;
    bool bCastContactShadow = true;
    bool bCastHiddenShadow = false;
    bool bCastShadowAsTwoSided = false;
    bool bSelfShadowOnly = false;
    bool bCastInsetShadow = false;
    bool bCastCinematicShadow = false;
    bool bCastFarShadow = false;
    bool bLightAttachmentsAsGroup = false;
    bool bSingleSampleShadowFromStationaryLights = false;
    bool bUseAsOccluder = false;
    bool bHasPerInstanceHitProxies = false;
    bool bReceiveMobileCSMShadows = true;
    bool bRenderCustomDepth = false;
    bool bVisibleInSceneCaptureOnly = false;
    bool bHiddenInSceneCapture = false;
    bool bForceMipStreaming = false;
    bool bRayTracingFarField = false;
    bool bHoldout = false;
    bool bIsFirstPerson = false;
    bool bIsFirstPersonWorldSpaceRepresentation = false;
    bool bCollisionEnabled = false;
    bool bIsHidden = false;
    bool bSupportsWorldPositionOffsetVelocity = true;
    bool bIsInstancedStaticMesh = false;
    bool bHasStaticLighting = false;
    bool bHasValidSettingsForStaticLighting = false;
    bool bIsPrecomputedLightingValid = false;
    bool bShadowIndirectOnly = false;
    TEnumAsByte<EComponentMobility::Type> Mobility = EComponentMobility::Movable;
    int32 TranslucencySortPriority = 0;
    float TranslucencySortDistanceOffset = 0.0f;
    ELightmapType LightmapType = ELightmapType::Default;
    TEnumAsByte<ESceneDepthPriorityGroup> ViewOwnerDepthPriorityGroup = SDPG_World;
    int32 CustomDepthStencilValue = 0;
    ERendererStencilMask CustomDepthStencilWriteMask = ERendererStencilMask::ERSM_Default;
    FLightingChannels LightingChannels;
    ERayTracingGroupCullingPriority RayTracingGroupCullingPriority = ERayTracingGroupCullingPriority::CP_4_DEFAULT;
    TEnumAsByte<EIndirectLightingCacheQuality> IndirectLightingCacheQuality = ILCQ_Point;
    EShadowCacheInvalidationBehavior ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Auto;
    TEnumAsByte<ESceneDepthPriorityGroup> DepthPriorityGroup = SDPG_World;
    int8 VirtualTextureLodBias = 0;
    int32 VirtualTextureCullMips = 0;
    int8 VirtualTextureMinCoverage = 0;
    int32 VisibilityId = 0;
    float CachedMaxDrawDistance = 0.0f;
    float MinDrawDistance = 0.0f;
    float BoundsScale = 1.0f;
    int32 RayTracingGroupId = -1;
    ERuntimeVirtualTextureMainPassType VirtualTextureRenderPassType = ERuntimeVirtualTextureMainPassType::Exclusive;
    float VirtualTextureMainPassMaxDrawDistance = 0.0f;
};

}
