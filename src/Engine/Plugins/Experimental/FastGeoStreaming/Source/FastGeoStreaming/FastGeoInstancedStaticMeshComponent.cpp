#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoInstancedStaticMeshComponent.h"

#include "Engine/Source/Runtime/Engine/StaticMeshResources.h"

namespace ue5parse::runtime {

namespace {

//! In memory the translation and the scale of a FTransform3f are vector registers of 16 bytes.
void BulkSerialize(FArchive& Ar, TArray<FTransform3f>& Transforms) {
    constexpr int32 PaddingSize = sizeof(float);
    constexpr int32 ElementSize = sizeof(FQuat4f) + 2 * (sizeof(FVector3f) + PaddingSize);
    int32 SerializedElementSize = 0;
    Ar << SerializedElementSize;
    if (!Ar.IsError() && SerializedElementSize != ElementSize) {
        Ar.SetError(ErrorCode::InvalidData, "FFastGeoInstancedStaticMeshComponent.ElementSize");
        return;
    }
    const int32 Count = Ar.ReadCount(ElementSize);
    Transforms.Empty(Count);
    for (int32 Index = 0; Index < Count && !Ar.IsError(); Index++) {
        FTransform3f& Transform = Transforms[Transforms.AddDefaulted()];
        Ar << Transform.Rotation << Transform.Translation;
        Ar.SkipBytes(PaddingSize);
        Ar << Transform.Scale3D;
        Ar.SkipBytes(PaddingSize);
    }
}

}

void SerializeInstancedStaticMeshSceneProxyDesc(FArchive& Ar, FInstancedStaticMeshSceneProxyDesc& Desc) {
    Ar << Desc.InstanceLODDistanceScale;
    if (Ar.GetGame() != EGame::GAME_Splitgate2)
        Ar << Desc.InstanceMinDrawDistance;
    Ar << Desc.InstanceStartCullDistance << Desc.InstanceEndCullDistance << Desc.bUseGpuLodSelection;
}

void FFastGeoInstancedStaticMeshComponent::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    const EGame Game = Ar.GetGame();
    SerializeInstances(Ar);
    if (Game >= EGame::GAME_UE5_8)
        Ar << LastInstanceBodyIndex;
    Ar << InstancingRandomSeed;
    runtime::BulkSerialize(Ar, PerInstanceSMCustomData);
    Ar << AdditionalRandomSeeds;
    if (Game == EGame::GAME_SilverPalace) {
        Ar.SkipBytes(16);
        return;
    }
    if (Game == EGame::GAME_PhantomBladeZero)
        SkipBulkSerializedArray(Ar);
    Ar << NavigationBounds;
    SerializeInstancedStaticMeshSceneProxyDesc(Ar, SceneProxyDesc);
    if (Game == EGame::GAME_PhantomBladeZero)
        Ar.SkipBytes(4);
    if (Game >= EGame::GAME_UE5_8)
        SerializeSpatialHashes(Ar);
}

//! Cinder City stores packed elements after a bulk element size that does not match them.
void FFastGeoInstancedStaticMeshComponent::SerializeInstances(FArchive& Ar) {
    if (Ar.GetGame() >= EGame::GAME_UE5_8)
        Ar << bUseHighPrecisionPerInstanceSMData;
    if (Ar.GetGame() == EGame::GAME_GearsofWarEDay)
        SkipBulkSerializedArray(Ar);
    if (bUseHighPrecisionPerInstanceSMData) {
        SerializePerInstanceData(Ar, HighPrecisionPerInstanceSMData);
        return;
    }
    if (Ar.GetGame() != EGame::GAME_CinderCity) {
        BulkSerialize(Ar, LowPrecisionPerInstanceSMData);
        return;
    }
    Ar.SkipBytes(sizeof(int32));
    Ar << LowPrecisionPerInstanceSMData;
}

void FFastGeoInstancedStaticMeshComponent::SerializeSpatialHashes(FArchive& Ar) {
    if (Ar.GetGame() == EGame::GAME_CinderCity) {
        Ar.SkipBytes(sizeof(int32));
        Ar << SpatialHashes;
    } else {
        runtime::BulkSerialize(Ar, SpatialHashes);
    }
    runtime::BulkSerialize(Ar, PerInstanceRandomIDs);
}

}
