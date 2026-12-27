#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoPrimitiveComponent.h"

namespace ue5parse::runtime {

namespace {

int32 GetGameTrailingSize(EGame Game) {
    switch (Game) {
    case EGame::GAME_GearsofWarEDay:
        return 41;
    case EGame::GAME_Splitgate2:
        return 4;
    case EGame::GAME_PhantomBladeZero:
        return 13;
    default:
        return 0;
    }
}

void SerializePrimitiveSceneProxyDesc(FArchive& Ar, FPrimitiveSceneProxyDesc& Desc) {
    Ar << Desc.CastShadow << Desc.bReceivesDecals << Desc.bOnlyOwnerSee << Desc.bOwnerNoSee << Desc.bUseViewOwnerDepthPriorityGroup
       << Desc.bVisibleInReflectionCaptures << Desc.bVisibleInRealTimeSkyCaptures << Desc.bVisibleInRayTracing;
    if (Ar.GetGame() >= EGame::GAME_UE5_8 || Ar.GetGame() == EGame::GAME_PhantomBladeZero)
        Ar << Desc.bVisibleInReflections;
    Ar << Desc.bRenderInDepthPass << Desc.bRenderInMainPass << Desc.bTreatAsBackgroundForOcclusion << Desc.bCastDynamicShadow << Desc.bCastStaticShadow
       << Desc.bEmissiveLightSource << Desc.bAffectDynamicIndirectLighting << Desc.bAffectIndirectLightingWhileHidden << Desc.bAffectDistanceFieldLighting
       << Desc.bCastVolumetricTranslucentShadow << Desc.bCastContactShadow << Desc.bCastHiddenShadow << Desc.bCastShadowAsTwoSided << Desc.bSelfShadowOnly
       << Desc.bCastInsetShadow << Desc.bCastCinematicShadow << Desc.bCastFarShadow << Desc.bLightAttachmentsAsGroup
       << Desc.bSingleSampleShadowFromStationaryLights << Desc.bUseAsOccluder << Desc.bHasPerInstanceHitProxies << Desc.bReceiveMobileCSMShadows
       << Desc.bRenderCustomDepth << Desc.bVisibleInSceneCaptureOnly << Desc.bHiddenInSceneCapture << Desc.bForceMipStreaming << Desc.bRayTracingFarField
       << Desc.bHoldout << Desc.bIsFirstPerson << Desc.bIsFirstPersonWorldSpaceRepresentation << Desc.bCollisionEnabled << Desc.bIsHidden
       << Desc.bSupportsWorldPositionOffsetVelocity << Desc.bIsInstancedStaticMesh << Desc.bHasStaticLighting << Desc.bHasValidSettingsForStaticLighting
       << Desc.bIsPrecomputedLightingValid << Desc.bShadowIndirectOnly;
    Ar << Desc.Mobility << Desc.TranslucencySortPriority << Desc.TranslucencySortDistanceOffset << Desc.LightmapType << Desc.ViewOwnerDepthPriorityGroup
       << Desc.CustomDepthStencilValue << Desc.CustomDepthStencilWriteMask << Desc.LightingChannels.bChannel0 << Desc.LightingChannels.bChannel1
       << Desc.LightingChannels.bChannel2 << Desc.RayTracingGroupCullingPriority << Desc.IndirectLightingCacheQuality << Desc.ShadowCacheInvalidationBehavior
       << Desc.DepthPriorityGroup << Desc.VirtualTextureLodBias << Desc.VirtualTextureCullMips << Desc.VirtualTextureMinCoverage << Desc.VisibilityId
       << Desc.CachedMaxDrawDistance << Desc.MinDrawDistance << Desc.BoundsScale << Desc.RayTracingGroupId << Desc.VirtualTextureRenderPassType
       << Desc.VirtualTextureMainPassMaxDrawDistance;
}

}

void FFastGeoPrimitiveComponent::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    const EGame Game = Ar.GetGame();
    Ar << LocalBounds << WorldBounds << bIsVisible << bStaticWhenNotMoveable;
    if (Game == EGame::GAME_SilverPalace) {
        SerializeSilverPalace(Ar);
        return;
    }
    Ar << bFillCollisionUnderneathForNavmesh << bRasterizeAsFilledConvexVolume << bCanEverAffectNavigation;
    if (Game == EGame::GAME_WutheringWaves) {
        SerializeWutheringWaves(Ar);
        return;
    }
    if (Game == EGame::GAME_LEGOBatmanLegacyoftheDarkKnight)
        Ar.SkipBytes(4);
    if (Game >= EGame::GAME_UE5_8)
        Ar << bMultiBodyOverlap << SurrogateComponentDescriptorIndex;
    Ar << CustomPrimitiveData.Data;
    const bool bHasUE58Layout = Game >= EGame::GAME_UE5_8 || Game == EGame::GAME_GearsofWarEDay;
    if (!bHasUE58Layout)
        Ar << DetailMode;
    Ar << bHasCustomNavigableGeometry << RuntimeVirtualTextures;
    if (!bHasUE58Layout)
        FBodyInstance::StaticStruct()->SerializeItem(Ar, &BodyInstance);
    FPrimitiveSceneProxyDesc& Desc = GetSceneProxyDesc();
    SerializePrimitiveSceneProxyDesc(Ar, Desc);
    if (Game >= EGame::GAME_UE5_8 && Desc.bCollisionEnabled) {
        FBodyInstance::StaticStruct()->SerializeItem(Ar, &BodyInstance);
        Ar << InstanceBodyIndex;
    }
    Ar.SkipBytes(GetGameTrailingSize(Game));
}

//! Silver Palace has its own layout, with a body instance that is always tagged and a name and two strings at the end.
void FFastGeoPrimitiveComponent::SerializeSilverPalace(FArchive& Ar) {
    Ar << CustomPrimitiveData.Data;
    Ar.SkipBytes(4);
    FBodyInstance::StaticStruct()->SerializeVersionedTaggedProperties(Ar, reinterpret_cast<uint8*>(&BodyInstance));
    Ar.SkipBytes(266);
    FName Name;
    FString First;
    FString Second;
    Ar << Name << First << Second;
}

void FFastGeoPrimitiveComponent::SerializeWutheringWaves(FArchive& Ar) {
    Ar << bMultiBodyOverlap << SurrogateComponentDescriptorIndex << CustomPrimitiveData.Data << DetailMode << bHasCustomNavigableGeometry
       << RuntimeVirtualTextures;
    Ar.SkipBytes(377);
}

}
