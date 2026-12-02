#include "Engine/Source/Runtime/Engine/Engine/EngineTypes.h"

#include "Engine/Source/Runtime/Engine/GameFramework/Actor.h"

namespace ue5parse::runtime {

bool FActorInstanceHandle::DoesRepresentClass(const UClass* OtherClass) const {
    AActor* Resolved = Actor.Get();
    return OtherClass != nullptr && Resolved != nullptr && Resolved->IsA(OtherClass);
}

FArchive& operator<<(FArchive& Ar, FLightmassPrimitiveSettings& Settings) {
    bool bUseTwoSidedLighting = false;
    bool bShadowIndirectOnly = false;
    bool bUseEmissiveForStaticLighting = false;
    bool bUseVertexNormalForHemisphereGather = false;
    Ar << bUseTwoSidedLighting << bShadowIndirectOnly;
    if (Ar.GetGame() == EGame::GAME_OutlastTrials)
        Ar.SkipBytes(4);
    Ar << Settings.FullyOccludedSamplesFraction << bUseEmissiveForStaticLighting;
    if (Ar.UEVer() >= EUnrealEngineObjectUE4Version::NEW_LIGHTMASS_PRIMITIVE_SETTING)
        Ar << bUseVertexNormalForHemisphereGather;
    Ar << Settings.EmissiveLightFalloffExponent << Settings.EmissiveLightExplicitInfluenceRadius << Settings.EmissiveBoost << Settings.DiffuseBoost;
    //! The Vanishing of Ethan Carter still stores the specular boost that UE4 removed.
    if (Ar.GetGame() == EGame::GAME_TheVanishingofEthanCarter) {
        float SpecularBoost = 0.0f;
        Ar << SpecularBoost;
    }
    Settings.bUseTwoSidedLighting = bUseTwoSidedLighting;
    Settings.bShadowIndirectOnly = bShadowIndirectOnly;
    Settings.bUseEmissiveForStaticLighting = bUseEmissiveForStaticLighting;
    Settings.bUseVertexNormalForHemisphereGather = bUseVertexNormalForHemisphereGather;
    return Ar;
}

}
