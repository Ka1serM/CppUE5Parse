#include "Engine/Source/Runtime/Engine/Components/StaticMeshComponent.h"

#include "Engine/Source/Runtime/Core/UObject/DevObjectVersion.h"
#include "Engine/Source/Runtime/Engine/Engine/StaticMesh.h"
#include "Engine/Source/Runtime/Engine/Engine/Texture.h"
#include "Engine/Source/Runtime/Engine/EngineUtils.h"
#include "Engine/Source/Runtime/Engine/LightMap.h"
#include "Engine/Source/Runtime/Engine/ShadowMap.h"

namespace ue5parse::runtime {

namespace {

void SkipArray(FArchive& Ar, int32 ElementSize) {
    Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(ElementSize)) * ElementSize);
}

FArchive& SerializeLegacyLODInfo(FArchive& Ar, FStaticMeshComponentLODInfo& Info) {
    using V3 = EUnrealEngineObjectUE3Version;
    constexpr int32 PackageIndexSize = 4;
    constexpr int32 LegacyVectorSize = 12;
    //! A UE3 FPaintedVertex: an FVector position, an FPackedNormal and an FColor.
    constexpr int32 LegacyPaintedVertexSize = 20;
    SkipArray(Ar, PackageIndexSize);
    SkipArray(Ar, PackageIndexSize);
    FLightMapRef LightMap;
    Ar << LightMap;
    if (Ar.UEVer() >= V3::OVERWRITE_VERTEX_COLORS_MEM_OPTIMIZED) {
        uint8 bLoadVertexColorData = 0;
        Ar << bLoadVertexColorData;
        if (bLoadVertexColorData == 1) {
            Info.OverrideVertexColors = std::make_shared<FColorVertexBuffer>();
            Info.OverrideVertexColors->Serialize(Ar);
        }
    } else if (Ar.UEVer() >= V3::MESH_PAINT_SYSTEM) {
        TArray<FColor> Colors;
        Ar << Colors;
        Info.OverrideVertexColors = std::make_shared<FColorVertexBuffer>();
        Info.OverrideVertexColors->Init(std::move(Colors));
    }
    if (Ar.UEVer() < V3::PRESERVE_SMC_VERT_COLORS)
        return Ar;
    if (Ar.UEVer() < V3::STATIC_MESH_SOURCE_DATA_COPY) {
        //! Dishonored ends the LOD info before the vertex color positions.
        if (Ar.GetGame() == EGame::GAME_Dishonored)
            return Ar;
        SkipArray(Ar, LegacyVectorSize);
    }
    if (!Ar.IsFilterEditorOnly())
        SkipArray(Ar, LegacyPaintedVertexSize);
    return Ar;
}

}

FArchive& operator<<(FArchive& Ar, FStaticMeshComponentLODInfo& Info) {
    if (Ar.GetGame() < EGame::GAME_UE4_0)
        return SerializeLegacyLODInfo(Ar, Info);
    constexpr uint8 OverrideColorsStripFlag = 1;
    FStripDataFlags StripFlags(Ar);
    const bool bLegacyMapBuildData =
        !Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::MapBuildDataSeparatePackage, EGame::GAME_UE4_14);
    if (!StripFlags.IsAudioVisualDataStripped() && bLegacyMapBuildData) {
        FLightMapRef LightMap;
        FShadowMapRef ShadowMap;
        Ar << LightMap << ShadowMap;
    } else if (!StripFlags.IsAudioVisualDataStripped()) {
        //! From UE 5.5 only cooked packages store the MapBuildDataId next to the OriginalMapBuildDataId.
        if (Ar.GetGame() < EGame::GAME_UE5_5 || Ar.IsFilterEditorOnly())
            Ar << Info.MapBuildDataId;
        if (Ar.GetGame() >= EGame::GAME_UE5_5)
            Ar << Info.OriginalMapBuildDataId;
    }
    if (!StripFlags.IsClassDataStripped(OverrideColorsStripFlag)) {
        uint8 bLoadVertexColorData = 0;
        Ar << bLoadVertexColorData;
        if (bLoadVertexColorData) {
            if (Ar.GetGame() == EGame::GAME_HonorofKingsWorld)
                Ar.SkipBytes(4);
            Info.OverrideVertexColors = std::make_shared<FColorVertexBuffer>();
            Info.OverrideVertexColors->Serialize(Ar);
        }
    }
    if (Ar.GetGame() == EGame::GAME_StarWarsJediSurvivor)
        Ar.SkipBytes(20);
    return Ar;
}

namespace {

void SerializeLegacyVertexPositionVersion(FArchive& Ar) {
    using V3 = EUnrealEngineObjectUE3Version;
    //! Dishonored ends the component after its LOD data.
    if (Ar.GetGame() == EGame::GAME_Dishonored)
        return;
    if (Ar.UEVer() >= V3::PRESERVE_SMC_VERT_COLORS && Ar.UEVer() < V3::DEPRECATE_DOUBLY_SERIALISED_SMC)
        Ar.SkipBytes(sizeof(int32));
}

//! Suicide Squad stores a list of bit arrays after the LOD data.
void SkipSuicideSquadData(FArchive& Ar) {
    const int32 Count = Ar.ReadCount(12);
    for (int32 i = 0; i < Count && !Ar.IsError(); i++) {
        SkipArray(Ar, 12);
        int32 NumBits = 0;
        Ar << NumBits;
        Ar.SkipBytes((static_cast<int64>(NumBits) + 31) / 32 * 4);
        SkipArray(Ar, 2);
    }
}

}

UStaticMeshComponent::UStaticMeshComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {
    PrimaryComponentTick.bCanEverTick = false;
    BodyInstance.CollisionProfileName = FName("BlockAllDynamic");
    bBoundsChangeTriggersStreamingDataRebuild = true;
    bHasCustomNavigableGeometry = EHasCustomNavigableGeometry::Yes;
}

void UStaticMeshComponent::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    if (Ar.IsError() || Ar.AtEnd())
        return;
    if (Ar.GetGame() == EGame::GAME_Borderlands3) {
        bool bUnknown = false;
        Ar << bUnknown;
    }
    if (Ar.GetGame() == EGame::GAME_WorldofJadeDynasty)
        Ar.SkipBytes(12);
    Ar << LODData;
    if (Ar.GetGame() < EGame::GAME_UE4_0) {
        SerializeLegacyVertexPositionVersion(Ar);
        return;
    }
    if (Ar.GetGame() == EGame::GAME_SuicideSquad)
        SkipSuicideSquadData(Ar);
    if (!Ar.CustomVerAtLeast(FFortniteMainBranchObjectVersion::GUID, FFortniteMainBranchObjectVersion::MeshPaintTextureUsesEditorOnly, EGame::GAME_UE5_5))
        return;
    bool bSerializeAsCookedData = false;
    Ar << bSerializeAsCookedData;
    if (!bSerializeAsCookedData)
        return;
    UObject* Texture = nullptr;
    Ar << Texture;
    MeshPaintTextureCooked = Cast<UTexture>(Texture);
}

int32 UStaticMeshComponent::GetNumMaterials() const {
    return StaticMesh ? StaticMesh->GetStaticMaterials().Num() : 0;
}

int32 UStaticMeshComponent::GetMaterialIndex(FName MaterialSlotName) const {
    return StaticMesh ? StaticMesh->GetMaterialIndex(MaterialSlotName) : INDEX_NONE;
}

UMaterialInterface* UStaticMeshComponent::GetMaterial(int32 MaterialIndex) const {
    if (UMaterialInterface* Override = Super::GetMaterial(MaterialIndex))
        return Override;
    return StaticMesh ? StaticMesh->GetMaterial(MaterialIndex) : nullptr;
}

bool UStaticMeshComponent::SetStaticMesh(UStaticMesh* NewMesh) {
    if (NewMesh == GetStaticMesh())
        return false;
    StaticMesh = NewMesh;
    return true;
}

void UStaticMeshComponent::OnRep_StaticMesh(UStaticMesh* OldStaticMesh) {
    if (OldStaticMesh == StaticMesh)
        return;
    UStaticMesh* NewStaticMesh = StaticMesh;
    StaticMesh = OldStaticMesh;
    SetStaticMesh(NewStaticMesh);
}

}
