#include "Engine/Source/Runtime/Engine/Engine/SkeletalMesh.h"

#include "Engine/Source/Runtime/Core/UObject/DevObjectVersion.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/UnknownProperties.h"
#include "Engine/Source/Runtime/Engine/Animation/Skeleton.h"
#include "Engine/Source/Runtime/Engine/EngineUtils.h"
#include "Engine/Source/Runtime/Engine/Materials/MaterialInterface.h"
#include "Engine/Source/Runtime/Engine/PhysicsEngine/BodySetup.h"
#include "Engine/Source/Runtime/Engine/StaticMeshResources.h"

namespace ue5parse::runtime {

namespace {

void SkipArray(FArchive& Ar, int32 ElementSize) {
    Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(ElementSize)) * ElementSize);
}

const FReferenceSkeleton& GetEmptyRefSkeleton() {
    static const FReferenceSkeleton Empty;
    return Empty;
}

}

const FReferenceSkeleton& USkinnedAsset::GetRefSkeleton() const {
    return GetEmptyRefSkeleton();
}

const TArray<FSkeletalMaterial>& USkinnedAsset::GetMaterials() const {
    static const TArray<FSkeletalMaterial> Empty;
    return Empty;
}

namespace {

//! Data that games add after each skeletal material.
void SkipMaterialGameData(FArchive& Ar) {
    switch (Ar.GetGame()) {
    case EGame::GAME_MarvelRivals: {
        TArray<FName> GameplayTags;
        Ar << GameplayTags;
        return;
    }
    case EGame::GAME_FragPunk:
    case EGame::GAME_DaysGone:
    case EGame::GAME_WorldofJadeDynasty:
    case EGame::GAME_AssaultFireFuture:
    case EGame::GAME_SleeplessWilds:
        Ar.SkipBytes(4);
        return;
    case EGame::GAME_Strinova:
        Ar.SkipBytes(8);
        return;
    default:
        return;
    }
}

void SkipArray(FArchive& Ar, int32 ElementSize) {
    Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(ElementSize)) * ElementSize);
}

void SkipGearsofWarRenderGameData(FArchive& Ar) {
    SkipBulkSerializedArray(Ar);
    SkipArray(Ar, 4);
    const int32 Count = Ar.ReadCount(16);
    for (int32 Index = 0; Index < Count && !Ar.IsError(); Index++) {
        Ar.SkipBytes(8);
        SkipArray(Ar, 4);
        Ar.SkipBytes(4);
    }
    Ar.SkipBytes(32);
}

void SkipGearsofWarMeshGameData(FArchive& Ar) {
    bool bHasData = false;
    Ar << bHasData;
    if (!bHasData)
        return;
    Ar.SkipBytes(16);
    for (const int32 ElementSize : {3, 32}) {
        const int32 Count = Ar.ReadCount(4);
        for (int32 Index = 0; Index < Count && !Ar.IsError(); Index++)
            SkipArray(Ar, ElementSize);
    }
}

}

FArchive& operator<<(FArchive& Ar, FSkeletalMaterial& Material) {
    UObject* Interface = nullptr;
    Ar << Interface;
    Material.MaterialInterface = Cast<UMaterialInterface>(Interface);
    if (Ar.CustomVerAtLeast(FEditorObjectVersion::GUID, FEditorObjectVersion::RefactorMeshEditorMaterials, EGame::GAME_UE4_14)) {
        Ar << Material.MaterialSlotName;
        //! Before UE 4.22 cooked packages omit ImportedMaterialSlotName.
        bool bSerializeImportedMaterialSlotName = false;
        if (Ar.CustomVerAtLeast(FCoreObjectVersion::GUID, FCoreObjectVersion::SkeletalMaterialEditorDataStripping, EGame::GAME_UE4_22))
            Ar << bSerializeImportedMaterialSlotName;
        if (bSerializeImportedMaterialSlotName)
            Ar << Material.ImportedMaterialSlotName;
    } else {
        bool bDeprecatedFlag = false;
        if (Ar.UEVer() >= EUnrealEngineObjectUE4Version::MOVE_SKELETALMESH_SHADOWCASTING)
            Ar << bDeprecatedFlag;
        if (Ar.CustomVerAtLeast(FRecomputeTangentCustomVersion::GUID, FRecomputeTangentCustomVersion::RuntimeRecomputeTangent, EGame::GAME_UE4_12))
            Ar << bDeprecatedFlag;
    }
    if (Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::TextureStreamingMeshUVChannelData, EGame::GAME_UE4_14))
        Ar << Material.UVChannelData;
    if (Ar.CustomVerAtLeast(FFortniteMainBranchObjectVersion::GUID, FFortniteMainBranchObjectVersion::MeshMaterialSlotOverlayMaterialAdded,
                            EGame::GAME_UE5_6)) {
        UObject* OverlayInterface = nullptr;
        Ar << OverlayInterface;
        Material.OverlayMaterialInterface = Cast<UMaterialInterface>(OverlayInterface);
    }
    SkipMaterialGameData(Ar);
    return Ar;
}

void USkeletalMesh::Serialize(FArchive& Ar) {
    if (Ar.GetGame() == EGame::GAME_WorldofJadeDynasty)
        Ar.SkipBytes(8);
    Super::Serialize(Ar);
    if (Ar.IsError())
        return;
    if (Ar.GetGame() < EGame::GAME_UE4_0) {
        SerializeUE3(Ar);
        return;
    }
    FStripDataFlags StripFlags(Ar);
    Ar << ImportedBounds << Materials;
    if (Ar.GetGame() == EGame::GAME_LordOfMysteries) {
        TArray<FSkeletalMaterial> GameMaterials;
        Ar << GameMaterials;
    }
    Ar << RefSkeleton;
    if (Ar.IsError())
        return;
    RefSkeleton.RebuildRefSkeleton(Skeleton, false);
    if (!StripFlags.IsEditorDataStripped()) {
        Ar.SetError(ErrorCode::UnsupportedVersion, "USkeletalMesh.EditorData");
        return;
    }
    //! Before UE 4.19 the imported resource holds the render data, without a cooked flag.
    bool bCooked = true;
    if (Ar.CustomVerAtLeast(FSkeletalMeshCustomVersion::GUID, FSkeletalMeshCustomVersion::SplitModelAndRenderData, EGame::GAME_UE4_19)) {
        Ar << bCooked;
        bCooked = bCooked && !IsTemplate();
    }
    if (Ar.GetGame() == EGame::GAME_GearsofWarEDay)
        SkipGearsofWarRenderGameData(Ar);
    if (bCooked) {
        RenderData = std::make_unique<FSkeletalMeshRenderData>();
        if (Ar.GetGame() == EGame::GAME_GameForPeace)
            RenderData->SerializeGameForPeace(Ar, bHasVertexColors, GetLoadedBoolPropertyValue(Ar, this, FName("bIsStreamable")), SkinWeightProfiles.Num() > 0);
        else
            RenderData->Serialize(Ar, bHasVertexColors, GetLoadedBytePropertyValue(Ar, this, FName("NumVertexColorChannels")));
        if (Ar.IsError())
            return;
        for (FSkeletalMeshLODRenderData& LOD : RenderData->LODRenderData)
            LOD.StaticVertexBuffers.PositionVertexBuffer.ApplyBounds(ImportedBounds);
        if (Ar.GetGame() == EGame::GAME_RocoKingdomWorld)
            ScaleRocoKingdomWorldPositions();
    }
    if (Ar.GetGame() == EGame::GAME_WorldofJadeDynasty) {
        FStripDataFlags DistanceFieldFlags(Ar);
        const int32 LODCount = RenderData ? RenderData->LODRenderData.Num() : 0;
        for (int32 i = 0; i < LODCount && !Ar.IsError(); i++) {
            bool bHasDistanceField = false;
            Ar << bHasDistanceField;
            if (bHasDistanceField && GetLoadedBoolPropertyValue(Ar, this, FName("bGenerateMeshDistanceField")))
                SkipDistanceField5(Ar);
        }
    }
    if (Ar.GetGame() == EGame::GAME_GearsofWarEDay)
        SkipGearsofWarMeshGameData(Ar);
    if (Ar.GetGame() == EGame::GAME_MonsterHunterOutlanders)
        Ar.SkipBytes(8);
    TArray<UObject*> DummyObjs;
    if (Ar.GetGame() == EGame::GAME_Back4Blood)
        Ar.SkipBytes(8);
    else
        Ar << DummyObjs;
    if (!Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::TextureStreamingMeshUVChannelData, EGame::GAME_UE4_14)) {
        TArray<float> CachedStreamingTextureFactors;
        Ar << CachedStreamingTextureFactors;
    }
    if (Ar.GetGame() == EGame::GAME_OutlastTrials)
        Ar.SkipBytes(1);
    if (Ar.GetGame() == EGame::GAME_WeHappyFew)
        Ar.SkipBytes(20);
    //! UE 4.6 moves the per poly collision body setup from the component to the mesh.
    if (!bEnablePerPolyCollision || Ar.GetGame() < EGame::GAME_UE4_6)
        return;
    UObject* LocalBodySetup = nullptr;
    Ar << LocalBodySetup;
    BodySetup = Cast<UBodySetup>(LocalBodySetup);
}

void USkeletalMesh::SerializeUE3(FArchive& Ar) {
    using UE3 = EUnrealEngineObjectUE3Version;
    if (Ar.UEVer() < UE3::USE_FLOAT16_SKELETAL_MESH_UVS) {
        Ar.SetError(ErrorCode::UnsupportedVersion, "USkeletalMesh.UE3Version");
        return;
    }
    const bool bDishonored = Ar.GetGame() == EGame::GAME_Dishonored;
    if (bDishonored && Ar.UEVer() >= UE3::ADDED_SCALES2) {
        FName BoneName;
        Ar << BoneName;
        Ar.SkipBytes(Ar.UEVer() >= UE3::OPTIMIZED_ANIMSEQ ? 16 : 4);
    }
    TArray<UObject*> MaterialObjects;
    Ar << ImportedBounds << MaterialObjects;
    Materials.Empty(MaterialObjects.Num());
    for (UObject* Object : MaterialObjects)
        Materials[Materials.AddDefaulted()].MaterialInterface = Cast<UMaterialInterface>(Object);
    Ar.SkipBytes(24);
    if (bDishonored && Ar.UEVer() >= UE3::FIXCLAMP_NON_TONEMAP)
        SkipArray(Ar, 1);
    RefSkeleton.SerializeUE3(Ar);
    int32 SkeletalDepth = 0;
    Ar << SkeletalDepth;
    if (Ar.IsError())
        return;
    RenderData = std::make_unique<FSkeletalMeshRenderData>();
    RenderData->Serialize(Ar, bHasVertexColors);
    SkipArray(Ar, 12);
    if (Ar.ReadCount(4) > 0) {
        Ar.SetError(ErrorCode::UnsupportedVersion, "USkeletalMesh.PerPolyBoneKDOPs");
        return;
    }
    if (Ar.UEVer() >= UE3::ADDED_EXTRA_SKELMESH_VERTEX_INFLUENCE_MAPPING) {
        TArray<FString> BoneBreakNames;
        Ar << BoneBreakNames;
    }
    if (Ar.UEVer() >= UE3::ADDED_EXTRA_SKELMESH_VERTEX_INFLUENCE_CUSTOM_MAPPING)
        SkipArray(Ar, 4);
    if (Ar.UEVer() >= UE3::APEX_CLOTHING) {
        const int32 ClothingAssetCount = Ar.ReadCount(4);
        for (int32 i = 0; i < ClothingAssetCount && !Ar.IsError(); i++) {
            bool bAssetValid = false;
            Ar << bAssetValid;
            if (!bAssetValid)
                continue;
            SkipArray(Ar, 1);
            SkipArray(Ar, 1);
        }
    }
    if (Ar.UEVer() >= UE3::DYNAMICTEXTUREINSTANCES)
        SkipArray(Ar, 4);
    if (Ar.UEVer() < UE3::SKELETAL_MESH_SIMPLIFICATION)
        return;
    bool bHasSourceData = false;
    Ar << bHasSourceData;
    if (!bHasSourceData)
        return;
    FSkeletalMeshLODRenderData SourceLOD;
    SourceLOD.Serialize(Ar, bHasVertexColors);
}

void USkeletalMesh::PostLoad() {
    Super::PostLoad();
    if (!LODInfo.IsEmpty()) {
        SourceModels.SetNum(LODInfo.Num());
        for (int32 LODIndex = 0; LODIndex < LODInfo.Num(); LODIndex++)
            static_cast<FSkeletalMeshLODInfo&>(SourceModels[LODIndex]) = LODInfo[LODIndex];
        LODInfo.Empty();
    }
    RefSkeleton.RebuildRefSkeleton(Skeleton, false);
    CalculateInvRefMatrices();
    CalculateExtendedBounds();
    if (RenderData == nullptr)
        return;
    for (int32 LODIndex = 0; LODIndex < RenderData->LODRenderData.Num(); LODIndex++) {
        const FSkeletalMeshLODInfo* Info = GetLODInfo(LODIndex);
        if (Info == nullptr)
            continue;
        TArray<FSkelMeshRenderSection>& Sections = RenderData->LODRenderData[LODIndex].RenderSections;
        for (int32 SectionIndex = 0; SectionIndex < Sections.Num() && SectionIndex < Info->LODMaterialMap.Num(); SectionIndex++) {
            const int32 Mapped = Info->LODMaterialMap[SectionIndex];
            if (Materials.IsValidIndex(Mapped))
                Sections[SectionIndex].MaterialIndex = static_cast<uint16>(Mapped);
        }
    }
}

//! Roco Kingdom: World stores positions relative to the imported bounds.
void USkeletalMesh::ScaleRocoKingdomWorldPositions() {
    for (FSkeletalMeshLODRenderData& LOD : RenderData->LODRenderData) {
        TArray<FVector3f> Positions = LOD.StaticVertexBuffers.PositionVertexBuffer.GetVertexData();
        for (FVector3f& Position : Positions) {
            Position.X = static_cast<float>(ImportedBounds.BoxExtent.X * Position.X + ImportedBounds.Origin.X);
            Position.Y = static_cast<float>(ImportedBounds.BoxExtent.Y * Position.Y + ImportedBounds.Origin.Y);
            Position.Z = static_cast<float>(ImportedBounds.BoxExtent.Z * Position.Z + ImportedBounds.Origin.Z);
        }
        LOD.StaticVertexBuffers.PositionVertexBuffer.Init(std::move(Positions));
    }
}

void USkeletalMesh::CalculateInvRefMatrices() {
    const int32 NumRealBones = RefSkeleton.GetRawBoneNum();
    RefBasesInvMatrix.Empty(NumRealBones);
    TArray<FMatrix> ComposedRefPoseMatrices;
    ComposedRefPoseMatrices.SetNum(NumRealBones);
    const TArray<FTransform>& RefPose = RefSkeleton.GetRawRefBonePose();
    for (int32 BoneIndex = 0; BoneIndex < NumRealBones; BoneIndex++) {
        ComposedRefPoseMatrices[BoneIndex] = RefPose[BoneIndex].ToMatrixWithScale();
        if (BoneIndex > 0) {
            const int32 ParentIndex = RefSkeleton.GetRawParentIndex(BoneIndex);
            ComposedRefPoseMatrices[BoneIndex] = ComposedRefPoseMatrices[BoneIndex] * ComposedRefPoseMatrices[ParentIndex];
        }
        RefBasesInvMatrix.Add(FMatrix44f(ComposedRefPoseMatrices[BoneIndex].Inverse()));
    }
}

void USkeletalMesh::CalculateExtendedBounds() {
    FBoxSphereBounds CalculatedBounds = ImportedBounds;
    if (!NegativeBoundsExtension.IsZero() || !PositiveBoundsExtension.IsZero()) {
        const FVector Min = CalculatedBounds.Origin - CalculatedBounds.BoxExtent - NegativeBoundsExtension;
        const FVector Max = CalculatedBounds.Origin + CalculatedBounds.BoxExtent + PositiveBoundsExtension;
        CalculatedBounds.Origin = (Min + Max) / 2.0;
        CalculatedBounds.BoxExtent = (Max - Min) / 2.0;
        CalculatedBounds.SphereRadius = CalculatedBounds.BoxExtent.Size();
    }
    ExtendedBounds = CalculatedBounds;
}

USkeletalMeshSocket* USkeletalMesh::FindSocket(FName InSocketName) const {
    int32 DummyIndex;
    return FindSocketAndIndex(InSocketName, DummyIndex);
}

USkeletalMeshSocket* USkeletalMesh::FindSocketAndIndex(FName InSocketName, int32& OutIndex) const {
    OutIndex = INDEX_NONE;
    if (InSocketName.isNone())
        return nullptr;
    for (int32 i = 0; i < Sockets.Num(); i++) {
        if (Sockets[i] != nullptr && Sockets[i]->SocketName == InSocketName) {
            OutIndex = i;
            return Sockets[i];
        }
    }
    if (Skeleton != nullptr) {
        for (int32 i = 0; i < Skeleton->Sockets.Num(); i++) {
            if (Skeleton->Sockets[i] != nullptr && Skeleton->Sockets[i]->SocketName == InSocketName) {
                OutIndex = Sockets.Num() + i;
                return Skeleton->Sockets[i];
            }
        }
    }
    return nullptr;
}

int32 USkeletalMesh::NumSockets() const {
    return Sockets.Num() + (Skeleton ? Skeleton->Sockets.Num() : 0);
}

USkeletalMeshSocket* USkeletalMesh::GetSocketByIndex(int32 Index) const {
    if (Sockets.IsValidIndex(Index))
        return Sockets[Index];
    const int32 SkeletonIndex = Index - Sockets.Num();
    if (Skeleton != nullptr && Skeleton->Sockets.IsValidIndex(SkeletonIndex))
        return Skeleton->Sockets[SkeletonIndex];
    return nullptr;
}

const FSkeletalMeshLODInfo* USkeletalMesh::GetLODInfo(int32 Index) const {
    return SourceModels.IsValidIndex(Index) ? &SourceModels[Index] : nullptr;
}

}
