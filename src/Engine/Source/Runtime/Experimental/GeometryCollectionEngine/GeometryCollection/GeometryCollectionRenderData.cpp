#include "Engine/Source/Runtime/Experimental/GeometryCollectionEngine/GeometryCollection/GeometryCollectionRenderData.h"

#include <utility>

#include "Engine/Source/Runtime/CoreUObject/Serialization/BulkData.h"

namespace ue5parse::runtime {

void FBoneMapVertexBuffer::Serialize(FArchive& Ar) {
    Ar << NumVertices;
    BulkSerialize(Ar, BoneMapData);
}

void FGeometryCollectionMeshResources::Serialize(FArchive& Ar) {
    IndexBuffer.Serialize(Ar);
    PositionVertexBuffer.Serialize(Ar);
    StaticMeshVertexBuffer.Serialize(Ar);
    ColorVertexBuffer.Serialize(Ar);
    BoneMapVertexBuffer.Serialize(Ar);
}

void FGeometryCollectionMeshDescription::Serialize(FArchive& Ar) {
    Ar << NumVertices << NumTriangles;
    if (Ar.GetGame() < EGame::GAME_UE5_7)
        Ar << PreSkinnedBounds;
    Ar << Sections << SectionsNoInternal << SubSections;
}

//! Marvel Rivals writes one mesh entry for each flag that is not zero, and the mesh can be in bulk data.
void FGeometryCollectionRenderData::SerializeMarvelRivals(FArchive& Ar, bool bNanite) {
    bool bHasEntry = false;
    while (Ar.Tell() < Ar.TotalSize() - 4 && !Ar.IsError()) {
        if (Ar.Read<int32>() == 0)
            continue;
        TArray<bool> Flags;
        bool bInlined = false;
        Ar << Flags << bInlined;
        if (bNanite) {
            NaniteResources.Serialize(Ar);
            bHasNaniteData = true;
            return;
        }
        const int64 SizeOffset = Ar.Tell();
        const int32 Size = Ar.Read<int32>();
        if (Flags.Num() == 0 && !bInlined && Size < 5) {
            Ar.Seek(SizeOffset);
            continue;
        }
        FGeometryCollectionMeshResources Mesh;
        if (bInlined) {
            Mesh.Serialize(Ar);
        } else {
            FByteBulkData BulkData;
            BulkData.Serialize(Ar);
            Result<std::vector<std::byte>> Bytes = BulkData.Read();
            if (Bytes) {
                FMemoryReaderView BulkAr(*Bytes);
                BulkAr.CopyStateFrom(Ar);
                Mesh.Serialize(BulkAr);
            }
            Ar.SkipBytes(44);
        }
        FGeometryCollectionMeshDescription Description;
        Description.Serialize(Ar);
        if (bHasEntry)
            continue;
        MeshResource = std::move(Mesh);
        MeshDescription = std::move(Description);
        bHasEntry = true;
    }
    bHasMeshData = bHasEntry;
}

void FGeometryCollectionRenderData::Serialize(FArchive& Ar, bool bStripRenderDataOnCook, bool bNanite) {
    const EGame Game = Ar.GetGame();
    if (Game < EGame::GAME_UE5_3) {
        NaniteResources.Serialize(Ar);
        bHasNaniteData = true;
        return;
    }
    if (Game == EGame::GAME_MarvelRivals) {
        SerializeMarvelRivals(Ar, bNanite);
        return;
    }
    Ar << bHasMeshData << bHasNaniteData;
    //! Before UE 5.7 a cook that strips the render data keeps only the flags.
    if (Game < EGame::GAME_UE5_7 && bStripRenderDataOnCook)
        return;
    if (bHasMeshData) {
        MeshResource.Serialize(Ar);
        MeshDescription.Serialize(Ar);
    }
    if (bHasNaniteData)
        NaniteResources.Serialize(Ar);
    if (Ar.GetGame() >= EGame::GAME_UE5_7)
        Ar << PreSkinnedBounds;
    //! Gears of War: E-Day saves an empty vertex buffer when the mesh data is not used.
    if (Ar.GetGame() == EGame::GAME_GearsofWarEDay && MeshResource.StaticMeshVertexBuffer.GetNumVertices() == 0)
        bHasMeshData = false;
}

}
