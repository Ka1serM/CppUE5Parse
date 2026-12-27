#pragma once

#include "Engine/Source/Runtime/Engine/Engine/EngineTypes.h"

namespace ue5parse::runtime {

class UMaterialInterface;
class UTextureLightProfile;

struct FLightSceneProxyDesc {
    bool bContactShadowLengthInWS = false;
    bool bMovable = false;
    bool bStaticLighting = false;
    bool bStaticShadowing = false;
    bool bCastDynamicShadow = false;
    bool bCastStaticShadow = false;
    bool bCastTranslucentShadows = false;
    bool bTransmission = false;
    bool bCastVolumetricShadow = false;
    bool bCastHairStrandsDeepShadow = false;
    bool bCastShadowsFromCinematicObjectsOnly = false;
    bool bForceCachedShadowsForMovablePrimitives = false;
    bool bAffectReflection = false;
    bool bAffectGlobalIllumination = false;
    bool bAffectTranslucentLighting = false;
    bool bUsedAsAtmosphereSunLight = false;
    bool bUseRayTracedDistanceFieldShadows = false;
    bool bAllowMegaLights = false;
    bool bIsPrecomputedLightingValid = false;
    bool bEnableLightShaftBloom = false;
    FLinearColor Color;
    float IndirectLightingScale = 0.0f;
    float VolumetricScatteringIntensity = 1.0f;
    float RayEndBias = 0.0f;
    float ShadowResolutionScale = 1.0f;
    float ShadowBias = 0.0f;
    float ShadowSlopeBias = 0.0f;
    float ShadowSharpen = 0.0f;
    float ContactShadowLength = 0.0f;
    float ContactShadowCastingIntensity = 1.0f;
    float ContactShadowNonCastingIntensity = 0.0f;
    float SpecularScale = 1.0f;
    float DiffuseScale = 1.0f;
    FGuid LightGuid;
    int32 MapBuildDataShadowMapChannel = INDEX_NONE;
    int32 PreviewShadowMapChannel = INDEX_NONE;
    float RayStartOffsetDepthScale = 0.0f;
    FVector LightFunctionScale;
    float LightFunctionFadeDistance = 0.0f;
    float LightFunctionDisabledBrightness = 0.0f;
    TObjectPtr<UMaterialInterface> LightFunctionMaterial;
    TObjectPtr<UTextureLightProfile> IESTexture;
    TEnumAsByte<ECastRayTracedShadow::Type> CastRaytracedShadow = ECastRayTracedShadow::Disabled;
    ELightRenderingQuality LightRenderingQuality = ELightRenderingQuality::High;
    float BloomScale = 1.0f;
    float BloomThreshold = 1.0f;
    float BloomMaxBrightness = 1.0f;
    FColor BloomTint;
    TEnumAsByte<EMegaLightsShadowMethod::Type> MegaLightsShadowMethod = EMegaLightsShadowMethod::Default;
    uint8 AtmosphereSunLightIndex = 0xFF;
    FLinearColor AtmosphereSunDiskColorScale;
    uint8 LightType = 0xFF;
    uint8 LightingChannelMask = 0;
    uint8 ViewLightingChannelMask = 0;
    FName ComponentName;
    FName LevelName;
    uint32 SamplesPerPixel = 1;
    float DeepShadowLayerDistribution = 0.5f;

    void Serialize(FArchive& Ar);
};

}
