#include "Engine/Source/Runtime/Engine/LightSceneProxyDesc.h"

namespace ue5parse::runtime {

void FLightSceneProxyDesc::Serialize(FArchive& Ar) {
    Ar << bContactShadowLengthInWS << bMovable << bStaticLighting << bStaticShadowing << bCastDynamicShadow << bCastStaticShadow << bCastTranslucentShadows
       << bTransmission << bCastVolumetricShadow << bCastHairStrandsDeepShadow << bCastShadowsFromCinematicObjectsOnly
       << bForceCachedShadowsForMovablePrimitives << bAffectReflection << bAffectGlobalIllumination << bAffectTranslucentLighting << bUsedAsAtmosphereSunLight
       << bUseRayTracedDistanceFieldShadows << bAllowMegaLights << bIsPrecomputedLightingValid << bEnableLightShaftBloom;
    Ar << Color << IndirectLightingScale << VolumetricScatteringIntensity << RayEndBias << ShadowResolutionScale << ShadowBias << ShadowSlopeBias
       << ShadowSharpen << ContactShadowLength << ContactShadowCastingIntensity << ContactShadowNonCastingIntensity << SpecularScale << DiffuseScale
       << LightGuid << MapBuildDataShadowMapChannel << PreviewShadowMapChannel << RayStartOffsetDepthScale << LightFunctionScale << LightFunctionFadeDistance
       << LightFunctionDisabledBrightness << LightFunctionMaterial << IESTexture << CastRaytracedShadow;
    if (Ar.GetGame() >= EGame::GAME_UE6_0)
        Ar << LightRenderingQuality;
    Ar << BloomScale << BloomThreshold << BloomMaxBrightness << BloomTint << MegaLightsShadowMethod << AtmosphereSunLightIndex << AtmosphereSunDiskColorScale
       << LightType << LightingChannelMask << ViewLightingChannelMask << ComponentName << LevelName << SamplesPerPixel << DeepShadowLayerDistribution;
}

}
